// MIDI Learn ABRACADABJA : un MIDI Learn independant de celui de la MPC, range par controleur et par plugin.
// Charge dans la MPC au demarrage (LD_PRELOAD). Ecoute les controleurs USB et Bluetooth par le sequenceur ALSA, pilote les
// plugins externes (hook.c), et lit (sans jamais ecrire) les MIDI Learn du projet enregistre.
// Verrous : mtx d'abord, registry_lock ensuite. learn_touch() n'en prend aucun.
#define _GNU_SOURCE
#include "api.h"
#include "hook.h"
#include "affiche.h"
#include "web.h"
#include "json.h"
#include <ctype.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define EXPORT __attribute__((visibility("default")))
enum { MAXMAP = 1024, MAXMPC = 1024, MAXDEV = 32, MAXATT = 1024 };
#ifndef ATTENTE_MS
#define ATTENTE_MS 12000            // la MPC ouvre d'abord ses propres ports
#endif
#ifndef SUR_MS
#define SUR_MS 60000                // la MPC a tenu une minute : demarrage reussi
#endif

struct map {
    uint32_t id, uid;
    uint8_t type, ch, num, mode, down;
    uint8_t autom;                  // 0 : mode choisi a la main ; 1 : selon la commande ; 2 : pareil, mais fait avant la 0.3 (un bouton reste en Direct)
    int idx, pct;
    float pos, lu;                  // relatif : la vraie position, meme si le plugin arrondit a ses crans
    char dev[48], plugin[48], param[48];
};
struct mpc { uint32_t id; uint8_t type, ch, num; int raw; char dev[48], track[48], param[48]; };
struct dev { char name[48]; int client, online; };
struct att { uint8_t type, ch, num; char dev[48]; };       // a qui appartient une commande d'un learn de la MPC

static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
static struct map maps[MAXMAP]; static int nmap;
static struct mpc mpcs[MAXMPC]; static int nmpc;
static struct dev devs[MAXDEV]; static int ndev;
static struct att atts[MAXATT]; static int natt;
static uint32_t next_id = 1, last_id;
static atomic_int rev, etat, learning, dirty, want_reload;
static char dir[400], projet[128];
static _Atomic uint64_t cur;                          // (instance << 48) | (parametre << 32) | ms
static _Atomic uint32_t last_ctrl, rafale_t; static atomic_int rafale_n;

static void logf_(const char *f, ...)
{
    char p[460]; snprintf(p, sizeof p, "%s/journal.txt", dir);
    struct stat s; const char *m = !stat(p, &s) && s.st_size > 100000 ? "we" : "ae";
    FILE *o = fopen(p, m); if (!o) return;
    va_list a; va_start(a, f); fprintf(o, "%lld ", now_ms()); vfprintf(o, f, a); fputc('\n', o); va_end(a); fclose(o);
}
static void cpy(char *o, size_t n, const char *s)            // une ligne, sans tabulation, UTF-8 jamais coupe
{
    size_t k = 0;
    for (; *s && k + 1 < n; s++) o[k++] = (*s == '\t' || *s == '\n' || *s == '\r') ? ' ' : *s;
    if (*s) while (k && ((unsigned char)*s & 0xC0) == 0x80) { s--; k--; }
    while (k && o[k - 1] == ' ') k--;
    o[k] = 0;
}

// ---- le parametre touche a l'ecran pendant un learn ----
void learn_touch(int id, int index, uint32_t uid)
{
    if (!atomic_load_explicit(&learning, memory_order_relaxed) || index < 0 || index > 65535) return;
    if (uid == 0x4D4C6162u || uid == 0x506A436Eu) return;    // nos propres ecrans (MLab, PjCn)
    const uint32_t t = (uint32_t)now_ms();
    if (t - atomic_load(&last_ctrl) < 300) return;           // c'est la commande qui bouge ce parametre, pas un doigt
    const uint64_t k = (uint64_t)(id & 0xFFFF) << 48 | (uint64_t)index << 32 | t;
    if (atomic_load(&cur) >> 32 != k >> 32) {
        if (t - atomic_load(&rafale_t) > 150) { atomic_store(&rafale_t, t); atomic_store(&rafale_n, 0); }
        if (atomic_fetch_add(&rafale_n, 1) >= 4) { atomic_store(&cur, 0); return; }     // un preset se charge
    }
    atomic_store(&cur, k);
}
static struct inst *inst_of(int id)                          // registry_lock tenu
{
    for (int k = 0; k < MAX_INST; k++) if (atomic_load(&insts[k].fx) && (insts[k].id & 0xFFFF) == id) return &insts[k];
    return NULL;
}
static const char *pname(struct inst *in, int i, char *b)
{
    if (in->names && i >= 0 && i < in->nparams) return in->names[i];
    snprintf(b, 24, "Param %d", i + 1); return b;
}
static int index_de(struct inst *in, int idx, const char *nom)   // le nom fait foi si le plugin a change l'ordre
{
    if (!in->names) return idx < in->nparams ? idx : -1;
    if (idx >= 0 && idx < in->nparams && !strcmp(in->names[idx], nom)) return idx;
    for (int i = 0; i < in->nparams; i++) if (!strcmp(in->names[i], nom)) return i;
    return idx >= 0 && idx < in->nparams ? idx : -1;
}
static struct inst *copie(uint32_t uid)                      // entre deux copies : la derniere affichee
{
    struct inst *b = NULL;
    for (int k = 0; k < MAX_INST; k++) {
        struct inst *in = &insts[k];
        if (!atomic_load(&in->fx) || in->uid != uid || !in->named) continue;
        if (!b || atomic_load(&in->seen_ms) > atomic_load(&b->seen_ms)) b = in;
    }
    return b;
}

// ---- chaque commande vue, et son type reconnu a ce qu'elle envoie ----
static struct ctl { char dev[48]; uint8_t type, ch, num, reg, rep; int base, val; uint32_t t, gap; uint8_t genre, tape, autres, e, p, v0, vx; } ctls[1024]; static int nctl;
static struct ctl *ctl_de(const char *dev, int type, int ch, int num)
{
    for (int i = 0; i < nctl; i++) if (ctls[i].type == type && ctls[i].ch == ch && ctls[i].num == num && !strcmp(ctls[i].dev, dev)) return &ctls[i];
    return NULL;
}
static int encodeur(int g) { return g >= MK_ENC2 && g <= MK_ENC64; }
static int mode_auto(const struct map *m)
{
    const struct ctl *c = ctl_de(m->dev, m->type, m->ch, m->num); const int g = c ? c->genre : MK_INCONNU;
    if (m->type == ML_NOTE) return ML_BASCULE;
    if (encodeur(g)) return ML_RELATIF;
    return g == MK_BOUTON && c->tape && m->autom == 1 ? ML_BASCULE : ML_DIRECT;     // tape : il renvoie 0 des qu'on le lache
}

// ---- fichier des reglages : une ligne par learn, colonnes separees par des tabulations ----
static atomic_int web;                                        // page web pour le PC : eteinte au depart
static atomic_int langue = 1;                                 // anglais, sauf pour des reglages d'avant la 0.9
static void sauver(void)
{
    char p[460], q[460]; snprintf(p, sizeof p, "%s/learns.txt", dir); snprintf(q, sizeof q, "%s.new", p);
    FILE *f = fopen(q, "we"); if (!f) { logf_("ERREUR ecriture %s", q); return; }
    pthread_mutex_lock(&mtx);
    fprintf(f, "midi-learn\t1\nG\t%s\nW\t%d\n", atomic_load(&langue) ? "en" : "fr", atomic_load(&web));
    for (int i = 0; i < nmap; i++) { struct map *m = &maps[i];
        fprintf(f, "L\t%d\t%d\t%d\t%d\t%08x\t%d\t%s\t%s\t%s\t%d\n", m->type, m->ch, m->num, m->mode, m->uid, m->idx, m->dev, m->plugin, m->param, m->autom); }
    for (int i = 0; i < nctl; i++) if (ctls[i].genre) fprintf(f, "K\t%d\t%d\t%d\t%d\t%d\t%s\n", ctls[i].type, ctls[i].ch, ctls[i].num, ctls[i].genre, ctls[i].tape, ctls[i].dev);
    for (int i = 0; i < natt; i++) fprintf(f, "A\t%d\t%d\t%d\t%s\n", atts[i].type, atts[i].ch, atts[i].num, atts[i].dev);
    pthread_mutex_unlock(&mtx);
    int bad = fflush(f) || fsync(fileno(f)); bad |= fclose(f);
    if (bad || rename(q, p)) { unlink(q); logf_("ERREUR sauvegarde"); }
}
static int champs(char *l, char **c, int max)
{
    int n = 0; l[strcspn(l, "\r\n")] = 0;
    for (c[n++] = l; *l; l++) if (*l == '\t') { *l = 0; if (n < max) c[n++] = l + 1; }
    return n;
}
static void charger(void)
{
    char p[460], l[512], *c[12]; snprintf(p, sizeof p, "%s/learns.txt", dir);
    FILE *f = fopen(p, "re"); if (!f) return;
    atomic_store(&langue, 0);
    while (fgets(l, sizeof l, f)) {
        int n = champs(l, c, 12);
        if (n == 2 && !strcmp(c[0], "G")) atomic_store(&langue, !strcmp(c[1], "en"));
        if (n == 2 && !strcmp(c[0], "W")) atomic_store(&web, atoi(c[1]) != 0);
        if ((n == 10 || n == 11) && !strcmp(c[0], "L") && nmap < MAXMAP) {
            struct map m = { .id = next_id++, .type = (uint8_t)atoi(c[1]), .ch = (uint8_t)atoi(c[2]), .num = (uint8_t)atoi(c[3]), .mode = (uint8_t)atoi(c[4]), .pct = -1 };
            m.uid = (uint32_t)strtoul(c[5], NULL, 16); m.idx = atoi(c[6]);
            if (m.type < 1 || m.type > 3 || m.ch < 1 || m.ch > 16 || m.num > 127 || m.mode >= ML_NMODES || m.idx < 0) continue;
            cpy(m.dev, 48, c[7]); cpy(m.plugin, 48, c[8]); cpy(m.param, 48, c[9]);
            m.autom = n == 11 ? (uint8_t)(atoi(c[10]) % 3) : m.mode == ML_DIRECT ? 2 : 0; m.pos = m.lu = -1; maps[nmap++] = m;
        } else if (n == 7 && !strcmp(c[0], "K") && nctl < 1024) {
            struct ctl k = { .type = (uint8_t)atoi(c[1]), .ch = (uint8_t)atoi(c[2]), .num = (uint8_t)atoi(c[3]), .genre = (uint8_t)(atoi(c[4]) % MK_N), .tape = atoi(c[5]) != 0, .base = -1000, .val = -1000 };
            if (encodeur(k.genre)) k.e = 50;                 // deja sur : quelques valeurs rapides ne suffisent pas a changer d'avis
            cpy(k.dev, 48, c[6]); ctls[nctl++] = k;
        } else if (n == 5 && !strcmp(c[0], "A") && natt < MAXATT) {
            struct att a = { .type = (uint8_t)atoi(c[1]), .ch = (uint8_t)atoi(c[2]), .num = (uint8_t)atoi(c[3]) };
            cpy(a.dev, 48, c[4]); atts[natt++] = a;
        }
    }
    fclose(f);
}

// ---- les MIDI Learn du projet enregistre (lecture seule) ----
static void *(*z_open)(const char *, const char *); static int (*z_read)(void *, void *, unsigned); static int (*z_close)(void *);
static char *lire_projet(const char *path)                   // la section midiLearnSettings, seule
{
    if (!z_open) {
        void *h = dlopen("libz.so.1", RTLD_NOW | RTLD_LOCAL); if (!h) return NULL;
        *(void **)&z_open = hook_dlsym(h, "gzopen"); *(void **)&z_read = hook_dlsym(h, "gzread"); *(void **)&z_close = hook_dlsym(h, "gzclose");
        if (!z_open || !z_read || !z_close) { z_open = NULL; return NULL; }
    }
    void *g = z_open(path, "rb"); if (!g) return NULL;
    size_t cap = 1 << 20, n = 0; char *b = malloc(cap); int r = 0;
    while (b && (r = z_read(g, b + n, (unsigned)(cap - n - 1))) > 0) {
        n += (size_t)r;
        if (cap - n < 4096) { if (cap >= 128u << 20) { r = -1; break; } char *q = realloc(b, cap *= 2); if (!q) { free(b); b = NULL; break; } b = q; }
    }
    z_close(g); if (!b) return NULL;
    b[n] = 0;
    char *s = r < 0 || strncmp(b, "ACVS", 4) ? NULL : strstr(b, "\"midiLearnSettings\"");
    if (s) s = strchr(s + 19, '{');
    char *out = NULL;
    if (s) {
        int prof = 0, txt = 0; char *e = s;
        for (; *e; e++) {
            if (txt) { if (*e == '\\' && e[1]) e++; else if (*e == '"') txt = 0; }
            else if (*e == '"') txt = 1;
            else if (*e == '{') prof++;
            else if (*e == '}' && !--prof) { out = strndup(s, (size_t)(e - s) + 1); break; }
        }
    }
    free(b); return out;
}
static int entier(const char *s, struct jtok *t, int o, const char *k, int d)
{
    double v; int i = o < 0 ? -1 : json_get(s, t, o, k);
    return i >= 0 && !json_num(s, t, i, &v) ? (int)v : d;
}
static void texte(const char *s, struct jtok *t, int o, const char *k, char *out, size_t n)
{
    out[0] = 0; int i = o < 0 ? -1 : json_get(s, t, o, k); if (i >= 0 && json_str(s, t, i, out, n)) out[0] = 0;
}
static const char *att_de(int type, int ch, int num)         // mtx tenu
{
    for (int i = 0; i < natt; i++) if (atts[i].type == type && atts[i].ch == ch && atts[i].num == num) return atts[i].dev;
    return "";
}
static int importer(const char *path)
{
    char *s = lire_projet(path); if (!s) return -1;
    const size_t len = strlen(s); struct jtok *t = NULL; int nt = -1;
    for (int max = 1 << 15; max <= 1 << 21 && nt < 0; max *= 4) { free(t); t = malloc((size_t)max * sizeof *t); if (!t) break; nt = json_parse(s, len, t, max); }
    int arr = nt > 0 ? json_get(s, t, 0, "controls") : -1;
    if (arr < 0 || t[arr].type != J_ARR) { free(t); free(s); return -1; }
    static struct mpc neuf[MAXMPC]; int n = 0;
    int i = arr + 1;
    for (int k = 0; k < t[arr].size && n < MAXMPC; k++, i = t[i].skip) {
        const int c = json_get(s, t, i, "control"), m = json_get(s, t, i, "mapping");
        int td = c < 0 ? -1 : json_get(s, t, c, "targetData");
        td = td >= 0 && t[td].type == J_ARR && t[td].size ? td + 1 : -1;
        struct mpc x = { .type = (uint8_t)entier(s, t, m, "mappingType", 0), .ch = (uint8_t)entier(s, t, m, "channel", 0), .num = (uint8_t)entier(s, t, m, "data1", 0) };
        if (x.type != ML_NOTE && x.type != ML_CC) continue;
        char nom[256], piste[256]; texte(s, t, c, "name", nom, sizeof nom); texte(s, t, td, "track", piste, sizeof piste);
        x.raw = entier(s, t, td, "parameter", -1);
        const size_t lp = strlen(piste), ln = strlen(nom);
        if (lp && ln > lp + 3 && !strncmp(nom, piste, lp) && !strncmp(nom + lp, " (", 2) && nom[ln - 1] == ')') { nom[ln - 1] = 0; cpy(x.param, 48, nom + lp + 2); }
        else cpy(x.param, 48, nom);
        cpy(x.track, 48, piste); neuf[n++] = x;
    }
    free(t); free(s);
    const char *b = strrchr(path, '/'); char nom[128]; cpy(nom, sizeof nom, b ? b + 1 : path);
    char *pt = strrchr(nom, '.'); if (pt) *pt = 0;
    pthread_mutex_lock(&mtx);
    for (int k = 0; k < n; k++) { neuf[k].id = next_id++; cpy(neuf[k].dev, 48, att_de(neuf[k].type, neuf[k].ch, neuf[k].num)); mpcs[k] = neuf[k]; }
    nmpc = n; memcpy(projet, nom, sizeof projet);
    pthread_mutex_unlock(&mtx);
    atomic_fetch_add(&rev, 1);
    logf_("projet lu : %s, %d learns MPC", nom, n);
    return n;
}
// Le projet ouvert : le plus recent entre ce que dit la copie de travail de la MPC et son dernier projet connu.
static void trouver(char *out, size_t n, time_t *quand)
{
    char l[1024], nom[512] = "", c[2][1100] = { "", "" }; FILE *f; struct stat s;
    const char *racine = getenv("ML_RACINE"); if (!racine) racine = "";
    out[0] = 0; *quand = 0;
    snprintf(l, sizeof l, "%s/data/TempProjects/original_project_data.txt", racine);
    if ((f = fopen(l, "re"))) {
        if (fgets(nom, sizeof nom, f) && fgets(l, sizeof l, f)) {
            nom[strcspn(nom, "\r\n")] = 0; l[strcspn(l, "\r\n")] = 0;
            const size_t k = strlen(l);
            if (k > 4 && !strcmp(l + k - 4, ".xpj")) snprintf(c[0], sizeof c[0], "%s", l);
            else snprintf(c[0], sizeof c[0], "%.700s/%.300s.xpj", l, nom);
        }
        fclose(f);
    }
    snprintf(l, sizeof l, "%s/data/Settings/MPC/MPC.settings", racine);
    if ((f = fopen(l, "re"))) {                              // jamais ouvert en ecriture
        while (fgets(l, sizeof l, f)) {
            char *p = strstr(l, "name=\"recentProject1\""); p = p ? strstr(p, "val=\"") : NULL; char *e = p ? strchr(p + 5, '"') : NULL;
            if (!e) continue;
            *e = 0; char *o = c[1];
            for (p += 5; *p && o < c[1] + sizeof c[1] - 1; p++) {
                static const struct { const char *e; char c; } E[] = { { "&amp;", '&' }, { "&quot;", '"' }, { "&apos;", '\'' }, { "&lt;", '<' }, { "&gt;", '>' } };
                char x = *p; for (int k = 0; k < 5; k++) if (!strncmp(p, E[k].e, strlen(E[k].e))) { x = E[k].c; p += strlen(E[k].e) - 1; break; }
                *o++ = x;
            }
            *o = 0; break;
        }
        fclose(f);
    }
    for (int k = 0; k < 2; k++) if (c[k][0] && !stat(c[k], &s) && s.st_mtime > *quand) { *quand = s.st_mtime; snprintf(out, n, "%s", c[k]); }
}

// ---- sequenceur ALSA (alsa/asoundlib.h, la partie utile) ----
typedef struct { uint8_t type, flags, tag, queue; uint32_t time[2]; uint8_t sc, sp, dc, dp; uint8_t d[12]; } seq_ev;
_Static_assert(sizeof(seq_ev) == 28, "snd_seq_event_t");
static struct {
    int (*open)(void **, const char *, int, int), (*name)(void *, const char *), (*port)(void *, const char *, unsigned, unsigned), (*id)(void *);
    int (*in)(void *, seq_ev **), (*pfds)(void *, struct pollfd *, unsigned, short), (*connect)(void *, int, int, int);
    int (*cim)(void **); void (*cif)(void *), (*cisc)(void *, int); int (*cigc)(const void *); const char *(*cign)(const void *);
    int (*cigt)(const void *), (*cipid)(const void *), (*cicard)(const void *), (*qnc)(void *, void *);
    int (*pim)(void **); void (*pif)(void *), (*pisc)(void *, int), (*pisp)(void *, int); int (*pigp)(const void *); const char *(*pign)(const void *);
    unsigned (*pigcap)(const void *); int (*qnp)(void *, void *);
} S;
static void *seq; static int port = -1;
static int alsa(void)
{
    void *h = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL); if (!h) return -1;
#define X(f, n) if (!(*(void **)&S.f = hook_dlsym(h, "snd_seq_" n))) { logf_("ALSA : snd_seq_" n " absent"); return -1; }
    X(open, "open") X(name, "set_client_name") X(port, "create_simple_port") X(id, "client_id") X(in, "event_input") X(pfds, "poll_descriptors")
    X(connect, "connect_from") X(cim, "client_info_malloc") X(cif, "client_info_free") X(cisc, "client_info_set_client") X(cigc, "client_info_get_client")
    X(cign, "client_info_get_name") X(cigt, "client_info_get_type") X(cipid, "client_info_get_pid") X(cicard, "client_info_get_card") X(qnc, "query_next_client")
    X(pim, "port_info_malloc") X(pif, "port_info_free") X(pisc, "port_info_set_client") X(pisp, "port_info_set_port") X(pigp, "port_info_get_port")
    X(pign, "port_info_get_name") X(pigcap, "port_info_get_capability") X(qnp, "query_next_port")
#undef X
    if (S.open(&seq, "default", 2 /* entree */, 1 /* sans attente */) < 0) { seq = NULL; return -1; }
    S.name(seq, "MIDI Learn ABRA");
    // Sans SUBS_WRITE et avec NO_EXPORT : la MPC ne voit pas ce port et ne l'ajoute pas a sa liste.
    port = S.port(seq, "In", 1u << 1 | 1u << 7, 1u << 20);
    return port < 0 ? -1 : 0;
}
// Jamais la facade de la MPC : s'y abonner avant elle lui prendrait ses propres boutons.
static int facade(const char *nom, int carte)
{
    if (strcasestr(nom, "MPC LIVE") || strcasestr(nom, "MPC X") || strcasestr(nom, "MPC One") || strcasestr(nom, "MPC Key") || strcasestr(nom, "Akai Pro Force")) return 1;
    if (carte < 0) return 0;
    char p[64], b[4096]; snprintf(p, sizeof p, "/proc/asound/card%d/midi0", carte);
    FILE *f = fopen(p, "re"); if (!f) return 0;
    const size_t n = fread(b, 1, sizeof b - 1, f); fclose(f); b[n] = 0;
    return strstr(b, "Private") != NULL;
}
static void scan(void)
{
    void *c, *p; if (S.cim(&c) < 0) return;
    if (S.pim(&p) < 0) { S.cif(c); return; }
    static struct { int c, p; } lies[64]; static int nl;
    struct { int c, p; } vus[64]; int nv = 0, change = 0;
    struct dev neuf[MAXDEV]; int nn = 0;
    S.cisc(c, -1);
    while (S.qnc(seq, c) >= 0) {
        const int cl = S.cigc(c), type = S.cigt(c); const char *nom = S.cign(c);
        if (cl == 0 || cl == 14 || cl == S.id(seq) || S.cipid(c) == getpid()) continue;     // systeme, Midi Through, nous, la MPC et ses plugins
        if (type == 2 && facade(nom, S.cicard(c))) continue;
        S.pisc(p, cl); S.pisp(p, -1);
        while (S.qnp(seq, p) >= 0) {
            if ((S.pigcap(p) & (1u << 0 | 1u << 5)) != (1u << 0 | 1u << 5)) continue;        // lisible et abonnable
            if (type != 2 && !strcasestr(S.pign(p), "bluetooth")) continue;                  // un autre programme, pas un controleur
            const int po = S.pigp(p); int deja = 0;
            for (int k = 0; k < nl; k++) if (lies[k].c == cl && lies[k].p == po) deja = 1;
            const int r = S.connect(seq, port, cl, po);      // deja abonne : refuse sans rien changer ; revenu depuis : reabonne
            if (!deja || r >= 0) { logf_("controleur %d:%d \"%s\" / \"%s\" : %s", cl, po, nom, S.pign(p), r < 0 ? "refuse" : "ecoute"); change = 1; }
            if (nv < 64) { vus[nv].c = cl; vus[nv++].p = po; }
            int k = 0; while (k < nn && neuf[k].client != cl) k++;
            if (k == nn && nn < MAXDEV) { neuf[nn].client = cl; neuf[nn].online = 1; cpy(neuf[nn].name, 48, nom); char *bt = strcasestr(neuf[nn].name, " bluetooth"); if (bt) *bt = 0; nn++; }
        }
    }
    S.pif(p); S.cif(c);
    if (nv != nl) change = 1;
    memcpy(lies, vus, sizeof(vus[0]) * (size_t)nv); nl = nv;
    if (!change) return;
    pthread_mutex_lock(&mtx);
    for (int i = 0; i < ndev; i++) { devs[i].online = 0; devs[i].client = -1; }
    for (int k = 0; k < nn; k++) {                            // deux appareils du meme nom : un seul controleur
        int i = 0; while (i < ndev && strcmp(devs[i].name, neuf[k].name)) i++;
        if (i == ndev) { if (ndev == MAXDEV) continue; ndev++; }
        devs[i] = neuf[k];
    }
    // les autres clients du meme nom gardent leur nom par source()
    pthread_mutex_unlock(&mtx);
    atomic_fetch_add(&rev, 1);
}
static int source(int client, char *nom)                      // mtx tenu
{
    for (int i = 0; i < ndev; i++) if (devs[i].client == client) { memcpy(nom, devs[i].name, 48); return 1; }
    return 0;
}

struct msg { char dev[48]; uint8_t type, ch, num; int val, on, vieux; };
// ---- la derniere commande bougee : elle est choisie dans la liste, et c'est elle qu'un learn va relier ----
static struct { int la; struct msg m; uint32_t t, map; int seq; } geste;      // map : le learn fait pendant ce geste, remplace si on touche un autre parametre
static int ecart(int a, int b) { return a > b ? a - b : b - a; }
static int petit(int v) { return v <= 3 || v >= 125; }        // pas d'un encodeur sans fin
// Un potentiometre passe par toutes les valeurs et n'envoie jamais deux fois la meme ; un encodeur sans fin repete 1, 127, 63 ou
// 65 ; un bouton n'a que deux valeurs, dont 0. On compte les indices, et on peut changer d'avis.
static void reconnaitre(struct ctl *c, int v, uint32_t gap)   // mtx tenu ; c->val : la valeur d'avant
{
    const int avant = c->genre, tape = c->tape, pv = c->val; int g = avant;
    if (c->type == ML_NOTE) g = MK_BOUTON;
    else if (c->type == ML_BEND) g = MK_POT;
    else {
        const int pres0 = (v >= 1 && v <= 15) || v >= 113, pres64 = v >= 49 && v <= 79 && v != 64;
        // indices d'encodeur
        if (v == pv && gap < 250 && (pres0 || pres64) && c->e < 200) c->e++;
        if (gap < 1500 && ((v == 1 && (pv == 127 || pv == 65)) || (v == 127 && pv == 1) || (v == 65 && (pv == 63 || pv == 1)) || (v == 63 && pv == 65)) && c->e < 200) c->e = (uint8_t)(c->e + 2);
        // indices de potentiometre
        if (v != pv && ((v >= 16 && v <= 48) || v == 64 || (v >= 80 && v <= 112)) && c->p < 200) c->p++;
        // bouton : 0 et une seule autre valeur, haute
        if (v == 0) c->v0 = 1; else if (!c->vx) { c->vx = (uint8_t)v; if (v < 64) c->autres = 1; } else if (v != c->vx) c->autres = 1;
        if (v == 0 && pv > 0 && pv == c->vx && gap < 350) c->tape = 1;
        if (c->e >= 200 || c->p >= 200) { c->e /= 2; c->p /= 2; }
        if (c->e >= 3 && c->e > c->p) {
            if (v == 63 || pv == 63) g = MK_ENC64;
            else if (v == 127 || pv == 127) g = MK_ENC2;
            else if (v == 65) { if (pv == 1 || avant == MK_ENC2 || avant == MK_ENCS) g = MK_ENCS; else g = MK_ENC64; }   // a droite d'abord : 65 seul veut dire +1
            else if (avant == MK_ENC64 && pres0) g = v >= 113 ? MK_ENC2 : MK_ENCS;
            else if (!encodeur(avant)) g = pres64 ? MK_ENC64 : MK_ENC2;
        } else if (c->p >= 2 && c->p >= c->e) g = MK_POT;
        else if (c->v0 && c->vx && !c->autres && c->e < 3) g = MK_BOUTON;
        else if (avant == MK_BOUTON && c->autres) g = MK_INCONNU;
    }
    c->genre = (uint8_t)g;
    if (g == avant && c->tape == tape) return;
    atomic_store(&dirty, 1); atomic_fetch_add(&rev, 1);
    if (g != avant) { static const char *const N[] = { "?", "bouton", "potentiometre", "encodeur 1/127", "encodeur 1/65", "encodeur 65/63" }; logf_("type : %s %d/%d/%d = %s", c->dev, c->type, c->ch, c->num, N[g]); }
    for (int i = 0; i < nmap; i++) if (maps[i].autom && maps[i].type == c->type && maps[i].ch == c->ch && maps[i].num == c->num && !strcmp(maps[i].dev, c->dev)) maps[i].mode = (uint8_t)mode_auto(&maps[i]);
}
static int pas(int g, int v) { return g == MK_ENC64 ? v - 64 : g == MK_ENCS ? (v < 64 ? v : 64 - v) : v < 64 ? v : v - 128; }
static int bouge(const struct msg *e, uint32_t t)             // un vrai geste, pas un potentiometre qui tremble ni un signe de vie
{
    struct ctl *c = ctl_de(e->dev, e->type, e->ch, e->num);
    if (!c) {
        if (nctl == 1024) return 0;
        struct ctl k = { .type = e->type, .ch = e->ch, .num = e->num, .base = e->val, .val = -1000, .t = t - 100000 }; memcpy(k.dev, e->dev, 48); ctls[nctl++] = k;
        reconnaitre(&ctls[nctl - 1], e->val, 100000); ctls[nctl - 1].t = t; ctls[nctl - 1].val = e->val;
        return e->type != ML_NOTE || e->on;
    }
    const uint32_t gap = t - c->t; int r = 0;
    reconnaitre(c, e->val, gap);
    if (gap > 300) { const uint32_t d = gap > c->gap ? gap - c->gap : c->gap - gap; if (d < gap / 8) { if (c->reg < 200) c->reg++; } else c->reg = 0; c->gap = gap; }
    if (e->type == ML_NOTE) r = e->on;
    else if (ecart(e->val, c->base) >= (e->type == ML_BEND ? 512 : 4)) { c->base = e->val; r = 1; }
    else if (e->val == c->val || (e->type == ML_CC && petit(e->val) && petit(c->val))) {
        if (gap < 500) { if (c->rep < 200) c->rep++; r = c->rep >= 2; } else { c->rep = 0; r = e->val == 127 && c->reg < 4; }   // un bouton qui n'envoie que 127
    } else c->rep = 0;
    c->t = t; c->val = e->val;
    return r;
}
static int est_geste(const struct msg *e) { return geste.la && geste.m.type == e->type && geste.m.ch == e->ch && geste.m.num == e->num && !strcmp(geste.m.dev, e->dev); }
static void suivre(const struct msg *e)                       // mtx tenu
{
    const uint32_t t = (uint32_t)now_ms(); const int vrai = bouge(e, t), lui = est_geste(e);
    if (vrai && (!lui || t - geste.t > 1500)) {
        geste.la = 1; geste.m = *e; geste.map = 0; geste.seq++;
        atomic_store(&cur, 0); atomic_fetch_add(&rev, 1);
        if (atomic_load(&learning)) logf_("bouton : %s %d/%d/%d", e->dev, e->type, e->ch, e->num);
    }
    if (lui || vrai) { geste.t = t; atomic_store(&last_ctrl, t); }
}
static void relier(uint64_t c)                                // la commande choisie + le dernier parametre touche = un learn
{
    pthread_mutex_lock(&mtx);
    if (!geste.la) { pthread_mutex_unlock(&mtx); return; }
    struct map m = { .type = geste.m.type, .ch = geste.m.ch, .num = geste.m.num, .autom = 1, .idx = (int)(c >> 32 & 0xFFFF), .pct = -1, .pos = -1, .lu = -1 };
    memcpy(m.dev, geste.m.dev, 48); m.mode = (uint8_t)mode_auto(&m);
    pthread_mutex_lock(&registry_lock);
    struct inst *in = inst_of((int)(c >> 48)); char b[24]; const int pret = in && in->named;
    if (pret) { m.uid = in->uid; cpy(m.plugin, 48, in->name); cpy(m.param, 48, pname(in, m.idx, b)); }
    pthread_mutex_unlock(&registry_lock);
    int moi = -1, deja = -1;
    for (int i = 0; pret && i < nmap; i++) {
        if (maps[i].id == geste.map) moi = i;
        if (maps[i].type == m.type && maps[i].ch == m.ch && maps[i].num == m.num && maps[i].uid == m.uid && maps[i].idx == m.idx && !strcmp(maps[i].dev, m.dev)) deja = i;
    }
    if (pret && !(deja >= 0 && deja == moi)) {
        if (deja >= 0) {                                      // ce learn existait : on le montre, et on retire l'essai precedent
            last_id = maps[deja].id;
            if (moi >= 0) { memmove(&maps[moi], &maps[moi + 1], sizeof maps[0] * (size_t)(nmap - moi - 1)); nmap--; geste.map = 0; }
        } else if (moi >= 0) { m.id = maps[moi].id; maps[moi] = m; last_id = m.id; }
        else if (nmap < MAXMAP) { m.id = last_id = geste.map = next_id++; maps[nmap++] = m; }
        atomic_store(&dirty, 1); atomic_fetch_add(&rev, 1);
        logf_("learn : %s %d/%d/%d -> %s, %s", m.dev, m.type, m.ch, m.num, m.plugin, m.param);
    }
    pthread_mutex_unlock(&mtx);
}
static void traiter(const struct msg *e)
{
    pthread_mutex_lock(&mtx);
    suivre(e);
    const int geste_ici = est_geste(e);
    for (int i = 0; i < nmpc; i++)                            // learn de la MPC : on sait maintenant quel controleur l'envoie ; le dernier qu'on bouge a raison
        if (mpcs[i].type == e->type && mpcs[i].ch == e->ch && mpcs[i].num == e->num && (!mpcs[i].dev[0] || (geste_ici && strcmp(mpcs[i].dev, e->dev)))) {
            memcpy(mpcs[i].dev, e->dev, 48);
            int k = 0; while (k < natt && !(atts[k].type == e->type && atts[k].ch == e->ch && atts[k].num == e->num)) k++;
            if (k < MAXATT) { struct att a = { e->type, e->ch, e->num, "" }; memcpy(a.dev, e->dev, 48); atts[k] = a; if (k == natt) natt++; }
            atomic_store(&dirty, 1); atomic_fetch_add(&rev, 1);
        }
    for (int i = 0; i < nmap; i++) {
        struct map *m = &maps[i];
        if (m->type != e->type || m->ch != e->ch || m->num != e->num || strcmp(m->dev, e->dev)) continue;
        const float v = e->type == ML_BEND ? (float)e->val / 16383.f : e->type == ML_NOTE ? (e->on ? 1.f : 0.f) : (float)e->val / 127.f;
        const int appui = e->on && !m->down;
        m->down = (uint8_t)e->on;
        if (e->vieux && m->mode <= ML_INVERSE) continue;      // une valeur plus recente attend deja
        if (m->mode == ML_BASCULE && !appui) continue;
        const struct ctl *ct = ctl_de(m->dev, m->type, m->ch, m->num); const int genre = ct ? ct->genre : MK_INCONNU;
        if (m->autom && m->mode == ML_DIRECT && genre == MK_INCONNU && e->type == ML_CC && ((e->val >= 1 && e->val <= 3) || e->val == 63 || e->val == 65 || e->val == 125 || e->val == 126)) continue;   // peut-etre un encodeur : on attend de savoir, plutot que de sauter a 0
        pthread_mutex_lock(&registry_lock);
        struct inst *in = copie(m->uid); AEffect *fx = in ? atomic_load(&in->fx) : NULL;
        const int k = fx ? index_de(in, m->idx, m->param) : -1;
        if (k >= 0) {
            float x = v;
            if (m->mode == ML_INVERSE) x = 1.f - v;
            else if (m->mode == ML_BASCULE) x = fx->getParameter(fx, k) >= 0.5f ? 0.f : 1.f;
            else if (m->mode == ML_RELATIF) {
                const float ici = fx->getParameter(fx, k);
                if (m->pos < 0 || ici != m->lu) m->pos = ici;      // change ailleurs : on repart de la
                x = m->pos + (float)pas(genre, e->val) / 127.f; x = x < 0 ? 0 : x > 1 ? 1 : x; m->pos = x;
            }
            hook_set(in, k, x); m->lu = fx->getParameter(fx, k);
            m->pct = (int)((x < 0 ? 0 : x > 1 ? 1 : x) * 100.f + .5f); atomic_store(&last_ctrl, (uint32_t)now_ms());
        }
        pthread_mutex_unlock(&registry_lock);
    }
    pthread_mutex_unlock(&mtx);
}
static void ecouter(void)
{
    static struct msg q[256]; int n = 0; seq_ev *e = NULL;
    pthread_mutex_lock(&mtx);
    while (n < 256 && S.in(seq, &e) >= 0 && e) {
        struct msg m = { .ch = (uint8_t)((e->d[0] & 15) + 1) }; int v; unsigned p;
        memcpy(&p, e->d + 4, 4); memcpy(&v, e->d + 8, 4);
        if (e->type == 6 || e->type == 7) { m.type = ML_NOTE; m.num = e->d[1] & 127; m.on = e->type == 6 && e->d[2]; m.val = m.on ? e->d[2] : 0; }
        else if (e->type == 10 && p < 128) { m.type = ML_CC; m.num = (uint8_t)p; m.val = v < 0 ? 0 : v > 127 ? 127 : v; m.on = m.val >= 64; }
        else if (e->type == 13) { m.type = ML_BEND; v += 8192; m.val = v < 0 ? 0 : v > 16383 ? 16383 : v; m.on = m.val >= 8192; }
        else continue;
        if (source(e->sc, m.dev)) q[n++] = m;
    }
    pthread_mutex_unlock(&mtx);
    for (int i = 0; i < n; i++) if (q[i].type != ML_NOTE)
        for (int k = i + 1; k < n && !q[i].vieux; k++) if (q[k].type == q[i].type && q[k].ch == q[i].ch && q[k].num == q[i].num && !strcmp(q[k].dev, q[i].dev)) q[i].vieux = 1;
    for (int i = 0; i < n; i++) traiter(&q[i]);
}
static void nommer(void)                                      // les noms, une fois le plugin ouvert et pose
{
    for (int k = 0; k < MAX_INST; k++) {
        struct inst *in = &insts[k];
        if (!atomic_load(&in->fx) || !atomic_load(&in->opened)) continue;
        pthread_mutex_lock(&registry_lock);
        AEffect *fx = atomic_load(&in->fx);
        if (fx && atomic_load(&in->opened) && !in->named && now_ms() - in->created_ms > 700) {
            char b[512]; hook_ours++;
            b[0] = 0; in->dispatcher(fx, effGetEffectName, 0, 0, b, 0); b[255] = 0;
            if (!b[0]) { in->dispatcher(fx, effGetProductString, 0, 0, b, 0); b[255] = 0; }
            if (!b[0]) snprintf(b, sizeof b, "Plugin %08x", in->uid);
            cpy(in->name, PNAME, b);
            if (in->nparams > 0 && in->nparams < 65536 && (in->names = calloc((size_t)in->nparams, PNAME)))
                for (int i = 0; i < in->nparams; i++) { b[0] = 0; in->dispatcher(fx, effGetParamName, i, 0, b, 0); b[255] = 0; cpy(in->names[i], PNAME, b); if (!in->names[i][0]) snprintf(in->names[i], PNAME, "Param %d", i + 1); }
            hook_ours--; in->named = 1; atomic_fetch_add(&rev, 1);
        }
        pthread_mutex_unlock(&registry_lock);
    }
}
static void garde(const char *nom, char *p, size_t n) { snprintf(p, n, "%s/%s", dir, nom); }
static void *fil(void *u)
{
    (void)u; char p[460], vu[1100] = "", c[1100]; time_t quand = 0, q; int sur = 0, midi = 0;
    const long long t0 = now_ms(); long long ascan = t0 + ATTENTE_MS, aproj = t0 + ATTENTE_MS, anom = 0;
    struct pollfd f[4]; int nf = 0; uint64_t touche = 0; long long depuis = 0;
    for (;;) {
        const long long t = now_ms();
        if (!sur && t - t0 > SUR_MS) { sur = 1; garde("demarrages", p, sizeof p); unlink(p); }
        if (t >= anom) { nommer(); anom = t + 300; if (atomic_exchange(&dirty, 0)) sauver(); }
        if (atomic_load(&learning)) {                         // un parametre touche, et rien d'autre depuis 150 ms (sinon : preset)
            uint64_t k = atomic_load(&cur);
            if (k >> 32 != touche) { touche = k >> 32; depuis = t; }
            else if (k && t - depuis >= 150) { relier(k); atomic_compare_exchange_strong(&cur, &k, 0); touche = 0; }
        }
        if (t >= ascan) {
            if (!midi) { midi = alsa() ? -1 : 1; if (midi < 0) { atomic_store(&etat, ML_SANS_MIDI); logf_("ERREUR sequenceur ALSA"); } else { nf = S.pfds(seq, f, 4, POLLIN); if (nf < 0) nf = 0; } }
            if (midi > 0) scan();
            ascan = t + 2000;
        }
        if (t >= aproj || atomic_load(&want_reload)) {
            const int force = atomic_exchange(&want_reload, 0);
            trouver(c, sizeof c, &q);
            if (c[0] && (force || q != quand || strcmp(c, vu))) { if (importer(c) >= 0) { quand = q; snprintf(vu, sizeof vu, "%s", c); } else logf_("projet illisible : %s", c); }
            aproj = t + 5000;
        }
        if (midi > 0 && nf > 0) { if (poll(f, (nfds_t)nf, atomic_load(&learning) ? 30 : 100) > 0) ecouter(); }
        else usleep(100000);
    }
    return NULL;
}

// ---- ce que voit le plugin ----
static int a_state(void) { return atomic_load(&etat); }
static int a_rev(void) { return atomic_load(&rev) + atomic_load(&instance_rev); }
static int a_rows(struct ml_row *o, int max)
{
    int n = 0; pthread_mutex_lock(&mtx); pthread_mutex_lock(&registry_lock);
    for (int i = 0; i < nmap && n < max; i++) { struct map *m = &maps[i]; struct ml_row r = { .id = m->id, .type = m->type, .ch = m->ch, .num = m->num, .mode = m->mode, .autom = m->autom != 0, .live = copie(m->uid) != NULL };
        const struct ctl *c = ctl_de(m->dev, m->type, m->ch, m->num); r.genre = c ? c->genre : 0;
        memcpy(r.dev, m->dev, 48); memcpy(r.plugin, m->plugin, 48); memcpy(r.param, m->param, 48); o[n++] = r; }
    pthread_mutex_unlock(&registry_lock);
    for (int i = 0; i < nmpc && n < max; i++) { struct mpc *m = &mpcs[i]; struct ml_row r = { .id = m->id, .mpc = 1, .type = m->type, .ch = m->ch, .num = m->num, .live = 1 };
        memcpy(r.dev, m->dev, 48); memcpy(r.plugin, m->track, 48); memcpy(r.param, m->param, 48); o[n++] = r; }
    pthread_mutex_unlock(&mtx); return n;
}
static int a_devs(struct ml_dev *o, int max)
{
    pthread_mutex_lock(&mtx); int n = 0;
    for (; n < ndev && n < max; n++) { memcpy(o[n].name, devs[n].name, 48); o[n].online = (uint8_t)devs[n].online; }
    pthread_mutex_unlock(&mtx); return n;
}
static void a_learn(int on)
{
    pthread_mutex_lock(&mtx);
    geste.map = 0; if (on && (uint32_t)now_ms() - geste.t > 30000) geste.la = 0;      // le bouton qu'on vient de bouger reste choisi
    pthread_mutex_unlock(&mtx);
    atomic_store(&cur, 0); atomic_store(&learning, on ? 1 : 0); atomic_fetch_add(&rev, 1); logf_("LEARN %d", on);
}
static int a_learning(void) { return atomic_load(&learning); }
static int a_moved(struct ml_row *o)
{
    pthread_mutex_lock(&mtx); const int r = geste.la ? geste.seq : 0;
    if (r) { memset(o, 0, sizeof *o); o->id = geste.map; o->type = geste.m.type; o->ch = geste.m.ch; o->num = geste.m.num; memcpy(o->dev, geste.m.dev, 48); const struct ctl *c = ctl_de(o->dev, o->type, o->ch, o->num); o->genre = c ? c->genre : 0; }
    pthread_mutex_unlock(&mtx); return r;
}
static int a_value(uint32_t id)
{
    int r = -1; pthread_mutex_lock(&mtx); for (int i = 0; i < nmap; i++) if (maps[i].id == id) r = maps[i].pct; pthread_mutex_unlock(&mtx); return r;
}
static uint32_t a_last(void) { pthread_mutex_lock(&mtx); const uint32_t i = last_id; pthread_mutex_unlock(&mtx); return i; }
static void a_del(uint32_t id)
{
    pthread_mutex_lock(&mtx);
    for (int i = 0; i < nmap; i++) if (maps[i].id == id) { memmove(&maps[i], &maps[i + 1], sizeof maps[0] * (size_t)(nmap - i - 1)); nmap--; if (geste.map == id) geste.map = 0; atomic_store(&dirty, 1); break; }
    pthread_mutex_unlock(&mtx); atomic_fetch_add(&rev, 1);
}
static void a_mode(uint32_t id)
{
    pthread_mutex_lock(&mtx);
    for (int i = 0; i < nmap; i++) if (maps[i].id == id) {
        struct map *m = &maps[i]; m->pos = -1;                // Auto, Direct, Inverse, Bascule, Relatif, et retour a Auto
        const int fin = m->type == ML_CC ? ML_RELATIF : ML_BASCULE;
        if (m->autom) { m->autom = 0; m->mode = ML_DIRECT; } else if (m->mode < fin) m->mode++; else { m->autom = 1; m->mode = (uint8_t)mode_auto(m); }
        atomic_store(&dirty, 1); }
    pthread_mutex_unlock(&mtx); atomic_fetch_add(&rev, 1);
}
static int a_take(uint32_t id)
{
    int r = -1; pthread_mutex_lock(&mtx);
    for (int i = 0; i < nmpc && nmap < MAXMAP; i++) {
        struct mpc *x = &mpcs[i]; if (x->id != id || !x->param[0] || !x->dev[0]) continue;
        struct map m = { .type = x->type, .ch = x->ch, .num = x->num, .autom = 1, .idx = -1, .pct = -1, .pos = -1, .lu = -1 }; memcpy(m.dev, x->dev, 48); m.mode = (uint8_t)mode_auto(&m);
        // Le plugin est celui qui a ce parametre, au meme numero si possible ; s'il y en a deux possibles, on ne devine pas.
        pthread_mutex_lock(&registry_lock);
        const int num = x->raw >= 4096 && x->raw < 1 << 20 ? x->raw & 4095 : -1;   // 0x1000 : le plugin de la piste ; un multiple de 0x1000 par effet insert
        int sur = 0, douteux = 0;
        for (int k = 0; k < MAX_INST; k++) { struct inst *in = &insts[k]; if (!atomic_load(&in->fx) || !in->names) continue;
            int j = -1, exact = num >= 0 && num < in->nparams && !strcmp(in->names[num], x->param);
            if (exact) j = num; else for (int a = 0; a < in->nparams && j < 0; a++) if (!strcmp(in->names[a], x->param)) j = a;
            if (j < 0 || (sur && !exact)) continue;
            if (exact && !sur) { sur = 1; douteux = 0; m.uid = 0; m.idx = -1; }
            if (m.idx >= 0 && m.uid != in->uid) { douteux = 1; continue; }
            m.uid = in->uid; m.idx = j; cpy(m.plugin, 48, in->name); cpy(m.param, 48, in->names[j]); }
        pthread_mutex_unlock(&registry_lock);
        if (m.idx < 0 || douteux) break;
        m.id = last_id = next_id++; maps[nmap++] = m; atomic_store(&dirty, 1); r = 0; break;
    }
    pthread_mutex_unlock(&mtx); atomic_fetch_add(&rev, 1); return r;
}
static void a_reload(void) { atomic_store(&want_reload, 1); }
static void a_project(char *b, int n) { pthread_mutex_lock(&mtx); snprintf(b, (size_t)n, "%s", projet); pthread_mutex_unlock(&mtx); }
static void a_rearm(void) { char p[460]; garde("demarrages", p, sizeof p); unlink(p); }
static int a_lang(int l) { if (l >= 0 && l != atomic_load(&langue)) { atomic_store(&langue, l != 0); atomic_store(&dirty, 1); atomic_fetch_add(&rev, 1); } return atomic_load(&langue); }
static const struct ml_api API = { ML_VERSION, a_state, a_rev, a_rows, a_devs, a_learn, a_learning, a_moved, a_value, a_last, a_del, a_mode, a_take, a_reload, a_project, a_rearm, a_lang };
EXPORT const struct ml_api *ml_api(void) { return atomic_load(&etat) ? &API : NULL; }

void learn_journal(const char *t) { logf_("%s", t); }
void learn_web(int on) { atomic_store(&web, on != 0); atomic_store(&dirty, 1); web_regler(on); }
int learn_ecoute(void) { return atomic_load(&learning); }
int learn_sans_raccourci(void) { char p[460]; garde("sans-raccourci", p, sizeof p); return !access(p, F_OK); }
__attribute__((constructor)) static void debut(void)
{
    char exe[256]; const ssize_t k = readlink("/proc/self/exe", exe, sizeof exe - 1); if (k <= 0) return;
    exe[k] = 0; const char *b = strrchr(exe, '/');
    if ((!b || strcmp(b, "/MPC")) && !getenv("ML_TEST")) return;     // seulement dans le programme MPC
    const char *d = getenv("ML_DIR"); Dl_info i;
    if (d) snprintf(dir, sizeof dir, "%s", d);
    else { if (!dladdr((void *)&debut, &i) || !i.dli_fname) return; snprintf(dir, sizeof dir, "%s", i.dli_fname); char *s = strrchr(dir, '/'); if (!s) return; *s = 0; }
    // Securite : trois demarrages de suite sans tenir une minute, et le module se met de cote tout seul.
    char p[460]; garde("demarrages", p, sizeof p); int n = 0; FILE *f = fopen(p, "re");
    if (f) { if (fscanf(f, "%d", &n) != 1) n = 0; fclose(f); }
    if (n >= 3) { atomic_store(&etat, ML_SECURITE); logf_("SECURITE : module coupe"); return; }
    if ((f = fopen(p, "we"))) { fprintf(f, "%d\n", n + 1); fclose(f); }
    charger(); logf_("depart " ML_TEXTE " : %d learns", nmap);
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&a, SCHED_OTHER); struct sched_param sp = { 0 }; pthread_attr_setschedparam(&a, &sp); pthread_attr_setstacksize(&a, 512 * 1024);
    sigset_t tout, avant; sigfillset(&tout); pthread_sigmask(SIG_BLOCK, &tout, &avant);
    pthread_t t; const int r = pthread_create(&t, &a, fil, NULL);
    pthread_sigmask(SIG_SETMASK, &avant, NULL); pthread_attr_destroy(&a);
    if (r) return;
    atomic_store(&etat, ML_ACTIF); hook_enable();
    if (atomic_load(&web)) web_regler(1);
    garde("sans-ecran", p, sizeof p); if (access(p, F_OK)) affiche_debut();      // un fichier « sans-ecran » coupe la page du launcher
}
