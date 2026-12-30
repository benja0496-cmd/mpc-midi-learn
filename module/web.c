// Un tout petit serveur HTTP dans la MPC : la page (web/index.html) et l'etat du moteur en JSON. Un seul fil, en priorite basse, qui dort
// quand personne ne demande rien. Seul le reseau local le voit ; il ne sait faire que ce que la page MIDI Learn sait faire.
#define _GNU_SOURCE
#include "web.h"
#include "api.h"
#include "affiche.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

extern const char web_page[], web_page_fin[];
__asm__(".section .rodata\n.global web_page\n.hidden web_page\nweb_page:\n.incbin \"" WEB_PAGE "\"\n.global web_page_fin\n.hidden web_page_fin\nweb_page_fin:\n.byte 0\n.previous\n");

enum { NCLI = 12, MAXROW = 2048 };
struct cli { int fd; long long fin; char in[2048]; int n; char *out; size_t taille, envoye; };
static struct cli cl[NCLI];
static atomic_int veut, vit, erreur;
static int port(void) { const char *p = getenv("ML_TEST") ? getenv("ML_PORT") : NULL; return p ? atoi(p) : WEB_PORT; }
static long long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000ll + t.tv_nsec / 1000000; }

// ---- texte qui grandit
struct buf { char *p; size_t n, max; int rate; };
static void ajoute(struct buf *b, const char *s, size_t n)
{
    if (b->rate) return;
    if (b->n + n + 1 > b->max) { const size_t m = (b->max ? b->max * 2 : 4096) + n; char *q = realloc(b->p, m); if (!q) { b->rate = 1; return; } b->p = q; b->max = m; }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
__attribute__((format(printf, 2, 3))) static void ecrit(struct buf *b, const char *f, ...)
{
    char t[512]; va_list a; va_start(a, f); int n = vsnprintf(t, sizeof t, f, a); va_end(a);
    if (n > 0) ajoute(b, t, (size_t)n < sizeof t ? (size_t)n : sizeof t - 1);
}
static void chaine(struct buf *b, const char *s)
{
    ajoute(b, "\"", 1);
    for (; *s; s++) { const unsigned char c = (unsigned char)*s; if (c < 32) ecrit(b, "\\u%04x", c); else { if (c == '"' || c == '\\') ajoute(b, "\\", 1); ajoute(b, s, 1); } }
    ajoute(b, "\"", 1);
}
static void ligne(struct buf *b, const struct ml_row *r)
{
    ecrit(b, "[%u,%d,%d,%d,%d,%d,%d,%d,%d,", r->id, r->mpc, r->type, r->ch, r->num, r->mode, r->autom, r->genre, r->live);
    chaine(b, r->dev); ajoute(b, ",", 1); chaine(b, r->plugin); ajoute(b, ",", 1); chaine(b, r->param); ajoute(b, "]", 1);
}
static void etat_json(struct buf *b, int rv, int gv, uint32_t suivi)
{
    const struct ml_api *A = ml_api(); struct ml_row g; memset(&g, 0, sizeof g);
    const int r = A->rev(), q = A->moved(&g);
    ecrit(b, "{\"rev\":%d,\"geste\":%d,\"valeur\":%d", r, q, suivi ? A->value(suivi) : -1);
    if (r != rv || q != gv) {
        ecrit(b, ",\"version\":\"" ML_TEXTE "\",\"etat\":%d,\"learn\":%d,\"langue\":%d,\"dernier\":%u,\"projet\":", A->state(), A->learning(), A->lang(-1), A->last());
        char p[300] = ""; A->project(p, sizeof p); chaine(b, p);
        ajoute(b, ",\"bouge\":", 9); if (q) ligne(b, &g); else ajoute(b, "null", 4);
        struct ml_dev d[32]; const int nd = A->devs(d, 32); ajoute(b, ",\"devs\":[", 9);
        for (int i = 0; i < nd; i++) { if (i) ajoute(b, ",", 1); ajoute(b, "[", 1); chaine(b, d[i].name); ecrit(b, ",%d]", d[i].online); }
        ajoute(b, "],\"lignes\":[", 12);
        struct ml_row *v = malloc(MAXROW * sizeof *v); const int n = v ? A->rows(v, MAXROW) : 0;
        for (int i = 0; i < n; i++) { if (i) ajoute(b, ",", 1); ligne(b, v + i); }
        free(v); ajoute(b, "]", 1);
    }
    ajoute(b, "}", 1);
}

// ---- les demandes
static const char *entete(const char *in, const char *nom, char *o, int max)
{
    const size_t k = strlen(nom); o[0] = 0;
    for (const char *l = strstr(in, "\r\n"); l; l = strstr(l + 2, "\r\n"))
        if (!strncasecmp(l + 2, nom, k) && l[2 + k] == ':') { const char *v = l + 3 + k; while (*v == ' ') v++; int i = 0; while (v[i] && v[i] != '\r' && i < max - 1) { o[i] = v[i]; i++; } o[i] = 0; return o; }
    return NULL;
}
// Une page d'un autre site ne doit pas pouvoir commander la MPC : on n'accepte qu'une adresse IP, localhost ou un nom en .local.
static int hote_bon(const char *in)
{
    char h[128]; if (!entete(in, "Host", h, sizeof h)) return 0;
    char *c = strrchr(h, ':'); if (c && !strchr(h, ']')) *c = 0;
    const size_t n = strlen(h); if (!n) return 0;
    if (!strcasecmp(h, "localhost") || (n > 6 && !strcasecmp(h + n - 6, ".local"))) return 1;
    return strspn(h, "0123456789.") == n;
}
static unsigned nombre(const char *q, const char *nom)
{
    char k[24]; snprintf(k, sizeof k, "%s=", nom); const char *p = strchr(q, '?');
    while (p) { p++; if (!strncmp(p, k, strlen(k))) return (unsigned)strtoul(p + strlen(k), NULL, 10); p = strchr(p, '&'); }
    return 0;
}
static void repond(struct cli *c, const char *statut, const char *type, const char *corps, size_t n)
{
    struct buf b = { 0 };
    ecrit(&b, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
              "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; img-src data:; frame-ancestors 'none'\r\nConnection: close\r\n\r\n", statut, type, n);
    ajoute(&b, corps, n);
    if (b.rate) { free(b.p); b.p = NULL; b.n = 0; }
    c->out = b.p; c->taille = b.n; c->envoye = 0; c->fin = ms() + 5000;
}
static void traite(struct cli *c)
{
    char m[8], u[256], x[16]; const struct ml_api *A = ml_api();
    if (sscanf(c->in, "%7s %255s", m, u) != 2 || !hote_bon(c->in)) { repond(c, "403 Forbidden", "text/plain", "", 0); return; }
    const int get = !strcmp(m, "GET"), post = !strcmp(m, "POST");
    if (get && !strcmp(u, "/")) repond(c, "200 OK", "text/html; charset=utf-8", web_page, (size_t)(web_page_fin - web_page));
    else if (get && !strncmp(u, "/etat?", 6)) { struct buf b = { 0 }; etat_json(&b, (int)nombre(u, "r"), (int)nombre(u, "g"), nombre(u, "v")); if (b.rate) b.n = 0; repond(c, "200 OK", "application/json; charset=utf-8", b.p ? b.p : "", b.n); free(b.p); }
    else if (post && !strncmp(u, "/faire?", 7) && entete(c->in, "X-MIDI-Learn", x, sizeof x)) {       // l'en-tete interdit les demandes venues d'un autre site
        const uint32_t id = nombre(u, "id"); int r = 0;
        if (strstr(u, "a=learn")) A->learn(id != 0);
        else if (strstr(u, "a=supprimer")) A->del(id);
        else if (strstr(u, "a=mode")) A->mode(id);
        else if (strstr(u, "a=reprendre")) r = A->take(id);
        else if (strstr(u, "a=relire")) A->reload();
        else { repond(c, "404 Not Found", "text/plain", "", 0); return; }
        repond(c, "200 OK", "application/json", r ? "{\"ok\":0}" : "{\"ok\":1}", 8);
    }
    else repond(c, "404 Not Found", "text/plain", "", 0);
}
static void ferme(struct cli *c) { if (c->fd >= 0) close(c->fd); free(c->out); memset(c, 0, sizeof *c); c->fd = -1; }

static int ecoute(void)
{
    const int s = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0); if (s < 0) return -1;
    const int un = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &un, sizeof un);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port()) }; a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 8)) { close(s); return -1; }
    return s;
}
static void *web_fil(void *u)
{
    (void)u; setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    for (int i = 0; i < NCLI; i++) cl[i].fd = -1;
    int s = -1;
    for (;;) {
        if (!atomic_load(&veut)) { if (s >= 0) { close(s); s = -1; for (int i = 0; i < NCLI; i++) ferme(&cl[i]); learn_journal("web : page eteinte"); } atomic_store(&erreur, 0); usleep(300000); continue; }
        if (s < 0) { s = ecoute(); if (s < 0) { if (!atomic_exchange(&erreur, 1)) learn_journal("web : port deja pris"); usleep(2000000); continue; } atomic_store(&erreur, 0); learn_journal("web : page allumee"); }
        struct pollfd f[NCLI + 1]; int q[NCLI + 1], n = 1; f[0] = (struct pollfd){ s, POLLIN, 0 }; const long long t = ms();
        for (int i = 0; i < NCLI; i++) if (cl[i].fd >= 0) { if (t > cl[i].fin) { ferme(&cl[i]); continue; } q[n] = i; f[n++] = (struct pollfd){ cl[i].fd, cl[i].out ? POLLOUT : POLLIN, 0 }; }
        if (poll(f, (nfds_t)n, 500) <= 0) continue;
        if (f[0].revents & POLLIN) {
            const int c = accept4(s, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC); int i = 0;
            if (c >= 0) { while (i < NCLI && cl[i].fd >= 0) i++; if (i == NCLI) { i = 0; for (int k = 1; k < NCLI; k++) if (cl[k].fin < cl[i].fin) i = k; ferme(&cl[i]); }      // plein : la plus ancienne
                const int un = 1; setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &un, sizeof un); cl[i].fd = c; cl[i].fin = t + 3000; for (int k = 1; k < n; k++) if (q[k] == i) f[k].revents = 0; }
        }
        for (int k = 1; k < n; k++) {
            struct cli *c = &cl[q[k]]; if (!f[k].revents || c->fd != f[k].fd) continue;
            if (!c->out) {
                const ssize_t r = recv(c->fd, c->in + c->n, sizeof c->in - 1 - (size_t)c->n, 0);
                if (r <= 0) { if (r == 0 || (errno != EAGAIN && errno != EINTR)) ferme(c); continue; }
                c->n += (int)r; c->in[c->n] = 0;
                if (strstr(c->in, "\r\n\r\n")) { traite(c); if (!c->out) { ferme(c); continue; } }
                else { if (c->n >= (int)sizeof c->in - 1) ferme(c); continue; }
            }
            const ssize_t r = send(c->fd, c->out + c->envoye, c->taille - c->envoye, MSG_NOSIGNAL);
            if (r < 0) { if (errno != EAGAIN && errno != EINTR) ferme(c); continue; }
            c->envoye += (size_t)r; if (c->envoye == c->taille) { shutdown(c->fd, SHUT_WR); ferme(c); }
        }
    }
    return NULL;
}
void web_regler(int on)
{
    atomic_store(&veut, on != 0);
    if (!on || atomic_exchange(&vit, 1)) return;
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&a, SCHED_OTHER); struct sched_param sp = { 0 }; pthread_attr_setschedparam(&a, &sp); pthread_attr_setstacksize(&a, 512 * 1024);
    sigset_t tout, av; sigfillset(&tout); pthread_sigmask(SIG_BLOCK, &tout, &av);
    pthread_t t; if (pthread_create(&t, &a, web_fil, NULL)) { atomic_store(&vit, 0); atomic_store(&erreur, 1); }
    pthread_sigmask(SIG_SETMASK, &av, NULL); pthread_attr_destroy(&a);
}
int web_etat(char *o, int n)
{
    if (n > 0) o[0] = 0;
    if (!atomic_load(&veut)) return 0;
    if (atomic_load(&erreur)) return -1;
    struct ifaddrs *l = NULL; char ip[INET_ADDRSTRLEN] = "";
    if (!getifaddrs(&l)) for (struct ifaddrs *i = l; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_RUNNING)) continue;
        const struct in_addr x = ((struct sockaddr_in *)i->ifa_addr)->sin_addr; if ((ntohl(x.s_addr) >> 16) == 0xA9FE) continue;      // 169.254 : pas de reseau
        inet_ntop(AF_INET, &x, ip, sizeof ip); break;
    }
    if (l) freeifaddrs(l);
    if (ip[0]) snprintf(o, (size_t)n, "%s:%d", ip, port());
    return 1;
}
