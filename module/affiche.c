// La page du launcher sur l'ecran de la MPC, sans l'arreter : quand elle est ouverte, l'image de la MPC est remplacee par la notre
// au moment de l'envoi a l'ecran, et le toucher est pour nous. Fermee, rien n'est change.
// Repris de Open MPC Plugin Manager (shim/src/dispswap.c, poloq, licence MIT : LICENSE-plugin-manager.txt).
#define _GNU_SOURCE
#include "affiche.h"
#include "hook.h"
#include <dlfcn.h>
#include <link.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include "pmtouch.h"
#include "pmwheel.h"
#define EXPORT __attribute__((visibility("default")))

#define DRM_MODE_ATOMIC_ALLOW_MODESET 0x400
#define DRM_MODE_ATOMIC_TEST_ONLY 0x100

struct drm_mode_atomic { uint32_t flags, count_objs; uint64_t objs_ptr, count_props_ptr, props_ptr, prop_values_ptr, reserved, user_data; };
struct ds_get_plane_res { uint64_t plane_id_ptr; uint32_t count_planes, pad; };
struct ds_obj_props { uint64_t props_ptr, prop_values_ptr; uint32_t count_props, obj_id, obj_type, pad; };
struct ds_get_property { uint64_t values_ptr, enum_blob_ptr; uint32_t prop_id, flags; char name[32]; uint32_t count_values, count_enum_blobs; };
struct ds_getfb { uint32_t fb_id, width, height, pitch, bpp, depth, handle; };
struct ds_create_dumb { uint32_t height, width, bpp, flags, handle, pitch; uint64_t size; };
struct ds_map_dumb { uint32_t handle, pad; uint64_t offset; };
struct ds_fb2 { uint32_t fb_id, width, height, pixel_format, flags, handles[4], pitches[4], offsets[4]; uint64_t modifier[4]; };

#define IOC_ATOMIC _IOWR('d', 0xBC, struct drm_mode_atomic)
#define IOC_PLANERES _IOWR('d', 0xB5, struct ds_get_plane_res)
#define IOC_OBJPROPS _IOWR('d', 0xB9, struct ds_obj_props)
#define IOC_GETPROP _IOWR('d', 0xAA, struct ds_get_property)
#define IOC_GETFB _IOWR('d', 0xAD, struct ds_getfb)
#define IOC_CREATE _IOWR('d', 0xB2, struct ds_create_dumb)
#define IOC_MAP _IOWR('d', 0xB3, struct ds_map_dumb)
#define IOC_ADDFB2 _IOWR('d', 0xB8, struct ds_fb2)
#define FOURCC_XR24 0x34325258u

typedef int (*ioctl_fn)(int, unsigned long, ...);
static ioctl_fn _Atomic real_ioctl_;
static ioctl_fn vrai_ioctl(void)
{
    ioctl_fn f = atomic_load(&real_ioctl_);
    if (!f) { f = (ioctl_fn)hook_dlsym(RTLD_NEXT, "ioctl"); atomic_store(&real_ioctl_, f); }
    return f;
}
#define real_ioctl(...) vrai_ioctl()(__VA_ARGS__)
static struct {
    int ready, dead, rot, w, h;
    uint32_t plane, fbprop, clipsprop, fb, pitch;
    uint8_t *map;
    int fd, shown, fails;        // le fichier DRM de la MPC ; 1 : notre image est a l'ecran ; essais rates
    uint32_t mpcfb;              // la derniere image demandee par la MPC : elle revient quand la page se ferme
} D = { .dead = 1 };
typedef __typeof__(D) ds_t;
static atomic_int ouvert, roue, sortir, demande;    // demande : le raccourci « MIDI Learn » de MPC Remap Control
static const char *ds_dossier(void) { const char *d = getenv("ML_TEST") ? getenv("ML_PAGE") : NULL; return d ? d : "/run/abra-midi-learn"; }
static int page_lancer(void);

/* ---- the pure part: an atomic request's value for (object, property) ---- */

/* The address of the value the request sets for property `prop` of object `obj`, or NULL. The request is MPC's own arrays in its memory:
 * objs[count_objs] object ids, count_props[count_objs] counts, then props[] and values[] for all of them in order. */
static uint64_t *ds_find(const struct drm_mode_atomic *a, uint32_t obj, uint32_t prop) {
    const uint32_t *objs = (const uint32_t *)(uintptr_t)a->objs_ptr, *cnt = (const uint32_t *)(uintptr_t)a->count_props_ptr;
    const uint32_t *props = (const uint32_t *)(uintptr_t)a->props_ptr;
    uint64_t *vals = (uint64_t *)(uintptr_t)a->prop_values_ptr;
    if (!objs || !cnt || !props || !vals) return NULL;
    size_t at = 0;
    for (uint32_t i = 0; i < a->count_objs; i++) {
        if (objs[i] == obj)
            for (uint32_t k = 0; k < cnt[i]; k++)
                if (props[at + k] == prop) return &vals[at + k];
        at += cnt[i];
    }
    return NULL;
}

/* Swap: set the plane's FB_ID (and zero its damage clips) to ours; fills `undo` so ds_restore puts MPC's values back. 1 if swapped. */
typedef struct { uint64_t *fb, *clips, fb0, clips0; } ds_undo_t;
static int ds_swap(const struct drm_mode_atomic *a, const ds_t *d, ds_undo_t *u) {
    memset(u, 0, sizeof *u);
    if (a->flags & DRM_MODE_ATOMIC_ALLOW_MODESET) return 0;
    u->fb = ds_find(a, d->plane, d->fbprop);
    if (!u->fb || *u->fb == d->fb) { u->fb = NULL; return 0; }
    u->fb0 = *u->fb;
    *u->fb = d->fb;
    if (d->clipsprop && (u->clips = ds_find(a, d->plane, d->clipsprop))) { u->clips0 = *u->clips; *u->clips = 0; }
    return 1;
}
static void ds_restore(const ds_undo_t *u) {
    if (u->fb) *u->fb = u->fb0;
    if (u->clips) *u->clips = u->clips0;
}

static void ds_log(const char *fmt, ...)
{
    char b[200]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    learn_journal(b);
}

static int prop_named(int fd, uint32_t id, char *name, size_t n) {
    struct ds_get_property g;
    memset(&g, 0, sizeof g);
    g.prop_id = id;
    if (real_ioctl(fd, IOC_GETPROP, &g) < 0) return -1;
    snprintf(name, n, "%.32s", g.name);
    return 0;
}

/* The primary plane: a plane with FB_ID whose "type" is 1 (Primary). Fills D.plane, D.fbprop, D.clipsprop. */
static int ds_find_plane(int fd) {
    struct ds_get_plane_res pr;
    memset(&pr, 0, sizeof pr);
    if (real_ioctl(fd, IOC_PLANERES, &pr) < 0 || !pr.count_planes || pr.count_planes > 64) return -1;
    uint32_t ids[64];
    pr.plane_id_ptr = (uintptr_t)ids;
    if (real_ioctl(fd, IOC_PLANERES, &pr) < 0) return -1;
    for (uint32_t i = 0; i < pr.count_planes && i < 64; i++) {
        uint32_t pid[64];
        uint64_t pv[64];
        struct ds_obj_props op;
        memset(&op, 0, sizeof op);
        op.obj_id = ids[i];
        op.obj_type = 0xeeeeeeeeu;   /* DRM_MODE_OBJECT_PLANE */
        if (real_ioctl(fd, IOC_OBJPROPS, &op) < 0 || !op.count_props || op.count_props > 64) continue;
        op.props_ptr = (uintptr_t)pid;
        op.prop_values_ptr = (uintptr_t)pv;
        if (real_ioctl(fd, IOC_OBJPROPS, &op) < 0) continue;
        uint32_t fbp = 0, clips = 0;
        int primary = 0;
        for (uint32_t k = 0; k < op.count_props; k++) {
            char nm[40];
            if (prop_named(fd, pid[k], nm, sizeof nm)) continue;
            if (!strcmp(nm, "FB_ID")) fbp = pid[k];
            else if (!strcmp(nm, "FB_DAMAGE_CLIPS")) clips = pid[k];
            else if (!strcmp(nm, "type")) primary = pv[k] == 1;
        }
        if (fbp && primary) { D.plane = ids[i]; D.fbprop = fbp; D.clipsprop = clips; return 0; }
    }
    return -1;
}

static int ds_panel_rot(int bw, int bh) {
    const char *e = getenv("ML_ROT");
    if (e && *e) { int r = atoi(e); if (r == 0 || r == 90 || r == 180 || r == 270) return r; }
    if (bh <= bw) return 0;
    static const char *const prop[] = { "inmusic,panel-rotation", "dsi@fde20000/panel@0/rotation" };   /* as splash.c panel_rotation() */
    int deg = 0;
    for (unsigned i = 0; i < sizeof prop / sizeof *prop && !deg; i++) {
        char path[256];
        unsigned char b[4];
        snprintf(path, sizeof path, "/proc/device-tree/%s", prop[i]);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        if (fread(b, 1, 4, f) == 4) deg = (int)((uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]);
        fclose(f);
    }
    return deg == 90 ? 270 : 90;
}

/* One-time setup on the first real commit: the plane, and a buffer the size of the framebuffer that commit shows. */
static int ds_setup(int fd, const struct drm_mode_atomic *a) {
    if (ds_find_plane(fd)) { ds_log("no primary plane with FB_ID: off"); return -1; }
    uint64_t *cur = ds_find(a, D.plane, D.fbprop);
    if (!cur || !*cur) return 1;   /* this commit does not show the plane: try the next one */
    struct ds_getfb g;
    memset(&g, 0, sizeof g);
    g.fb_id = (uint32_t)*cur;
    if (real_ioctl(fd, IOC_GETFB, &g) < 0 || g.bpp != 32 || g.width < 64 || g.height < 64 || g.width > 4096 || g.height > 4096) { ds_log("framebuffer not usable: off"); return -1; }
    struct ds_create_dumb c;
    memset(&c, 0, sizeof c);
    c.width = g.width; c.height = g.height; c.bpp = 32;
    if (real_ioctl(fd, IOC_CREATE, &c) < 0) { ds_log("no dumb buffer (%s): off", strerror(errno)); return -1; }
    struct ds_fb2 f;
    memset(&f, 0, sizeof f);
    f.width = g.width; f.height = g.height; f.pixel_format = FOURCC_XR24; f.handles[0] = c.handle; f.pitches[0] = c.pitch;
    if (real_ioctl(fd, IOC_ADDFB2, &f) < 0) { ds_log("no framebuffer for it (%s): off", strerror(errno)); return -1; }
    struct ds_map_dumb m;
    memset(&m, 0, sizeof m);
    m.handle = c.handle;
    if (real_ioctl(fd, IOC_MAP, &m) < 0) { ds_log("cannot map it: off"); return -1; }
    void *p = mmap(NULL, c.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (off_t)m.offset);
    if (p == MAP_FAILED) { ds_log("cannot map it: off"); return -1; }
    memset(p, 0, c.size);
    D.map = p; D.fb = f.fb_id; D.pitch = c.pitch; D.w = (int)g.width; D.h = (int)g.height;
    D.rot = ds_panel_rot(D.w, D.h);
    ds_log("ready: plane %u FB_ID %u, %dx%d buffer, rotation %d", D.plane, D.fbprop, D.w, D.h, D.rot);
    char st[128];
    mkdir(ds_dossier(), 0755);
    snprintf(st, sizeof st, "%s/pret", ds_dossier());
    FILE *sf = fopen(st, "we");                  // le script du launcher sait ainsi que cette MPC a la page
    if (sf) { fprintf(sf, "%d\n", (int)getpid()); fclose(sf); }
    return 0;
}

/* Our buffer on the plane, or MPC's picture back, now: a commit of our own that sets only FB_ID. It waits for the panel (one refresh), and MPC's own
 * commits wait for it (ds_mu), so neither finds the other's still pending. Does nothing when MPC's commits did it already. */
static pthread_mutex_t ds_mu = PTHREAD_MUTEX_INITIALIZER;
static void ds_sync(int want) {
    pthread_mutex_lock(&ds_mu);
    if (want == D.shown) D.fails = 0;
    else if (D.mpcfb && D.fails < 40) {   /* mpcfb 0: MPC has the plane off */
        uint32_t obj = D.plane, cnt = 1, prop = D.fbprop;
        uint64_t val = want ? D.fb : D.mpcfb;
        struct drm_mode_atomic a;
        memset(&a, 0, sizeof a);
        a.count_objs = 1; a.objs_ptr = (uintptr_t)&obj; a.count_props_ptr = (uintptr_t)&cnt; a.props_ptr = (uintptr_t)&prop; a.prop_values_ptr = (uintptr_t)&val;
        if (!real_ioctl(D.fd, IOC_ATOMIC, &a)) { D.shown = want; D.fails = 0; }
        else if (++D.fails == 40) ds_log("cannot %s the page (%s): waiting for MPC's next picture", want ? "show" : "close", strerror(errno));
    }
    pthread_mutex_unlock(&ds_mu);
}

// Copie dans l'ecran les morceaux qui ont change.
static void montrer(const uint32_t *px, uint32_t *avant, int tout)
{
    for (int cy = 0; cy < PH; cy += 16)
        for (int cx = 0; cx < PW; cx += 64) {
            int diff = tout;
            for (int y = cy; y < cy + 16 && !diff; y++) diff = memcmp(px + y * PW + cx, avant + y * PW + cx, 64 * 4) != 0;
            if (!diff) continue;
            for (int y = cy; y < cy + 16; y++) memcpy(avant + y * PW + cx, px + y * PW + cx, 64 * 4);
            for (int y = cy; y < cy + 16; y++)
                for (int x = cx; x < cx + 64; x++) {
                    int bx, by; pm_to_buf(D.rot, D.w, D.h, x, y, &bx, &by);
                    if (bx >= 0 && by >= 0 && bx < D.w && by < D.h) ((uint32_t *)(D.map + (size_t)by * D.pitch))[bx] = px[y * PW + x];
                }
        }
}

// ---- le bandeau LEARN, par-dessus l'ecran de la MPC : une couche d'affichage en plus, libre dans la puce video. L'image de la MPC n'est
// pas touchee, et le toucher passe au travers. Si aucune couche ne convient, il n'y a pas de bandeau et le journal dit pourquoi.
enum { BX = 400, BY = 0, V_FB = 0, V_CRTC, V_SX, V_SY, V_SW, V_SH, V_X, V_Y, V_W, V_H, V_Z, V_N };
static struct { int etat, vu, seul, rates, dit; uint64_t pris; uint32_t trace[10]; atomic_int trace_n; int x, y, w, h; uint32_t plan, crtc, fb, pitch, prop[V_N]; uint64_t z; uint8_t *map; } B;     // etat : 0 a preparer, 1 pret, -1 impossible
static uint32_t lire_props(uint32_t plan, uint32_t *prop, uint64_t *val, int *type)
{
    static const char *const nom[V_N] = { "FB_ID", "CRTC_ID", "SRC_X", "SRC_Y", "SRC_W", "SRC_H", "CRTC_X", "CRTC_Y", "CRTC_W", "CRTC_H", "zpos" };
    uint32_t id[64], vus = 0; uint64_t v[64]; struct ds_obj_props op; memset(&op, 0, sizeof op);
    op.obj_id = plan; op.obj_type = 0xeeeeeeeeu; *type = -1;
    if (real_ioctl(D.fd, IOC_OBJPROPS, &op) < 0 || !op.count_props || op.count_props > 64) return 0;
    op.props_ptr = (uintptr_t)id; op.prop_values_ptr = (uintptr_t)v;
    if (real_ioctl(D.fd, IOC_OBJPROPS, &op) < 0) return 0;
    for (uint32_t k = 0; k < op.count_props && k < 64; k++) {
        char n[40]; if (prop_named(D.fd, id[k], n, sizeof n)) continue;
        if (!strcmp(n, "type")) *type = (int)v[k];
        for (int i = 0; i < V_N; i++) if (!strcmp(n, nom[i])) { prop[i] = id[k]; val[i] = v[k]; vus |= 1u << i; }
    }
    return vus;
}
static int bandeau_envoi(uint32_t plan, const uint32_t *prop, uint32_t crtc, int montre, int avec_z, uint64_t z, uint32_t flags)
{
    const uint64_t v[V_N] = { B.fb, crtc, 0, 0, (uint64_t)B.w << 16, (uint64_t)B.h << 16, (uint64_t)B.x, (uint64_t)B.y, (uint64_t)B.w, (uint64_t)B.h, z };
    uint32_t p[V_N], n = 0; uint64_t q[V_N];
    for (int i = 0; i < (montre ? avec_z ? V_N : V_Z : V_SX); i++) { p[n] = prop[i]; q[n++] = montre ? v[i] : 0; }
    struct drm_mode_atomic a; memset(&a, 0, sizeof a);
    a.flags = flags; a.count_objs = 1; a.objs_ptr = (uintptr_t)&plan; a.count_props_ptr = (uintptr_t)&n; a.props_ptr = (uintptr_t)p; a.prop_values_ptr = (uintptr_t)q;
    pthread_mutex_lock(&ds_mu);
    const int r = real_ioctl(D.fd, IOC_ATOMIC, &a) ? errno : 0;
    if (!r && !(flags & DRM_MODE_ATOMIC_TEST_ONLY)) B.vu = montre;
    pthread_mutex_unlock(&ds_mu);
    return r;
}
// La MPC envoie une image : le bandeau part dans le meme envoi, car elle eteint les couches qu'elle ne connait pas. ds_mu est tenu.
static int bandeau_avec(int fd, struct drm_mode_atomic *a)
{
    enum { NO = 32, NP = 256 };
    const uint32_t *ob = (const uint32_t *)(uintptr_t)a->objs_ptr, *co = (const uint32_t *)(uintptr_t)a->count_props_ptr, *pr = (const uint32_t *)(uintptr_t)a->props_ptr;
    const uint64_t *va = (const uint64_t *)(uintptr_t)a->prop_values_ptr;
    if (!B.vu || B.seul || (a->flags & (DRM_MODE_ATOMIC_ALLOW_MODESET | DRM_MODE_ATOMIC_TEST_ONLY)) || !ob || !co || !pr || !va || a->count_objs >= NO) return real_ioctl(fd, IOC_ATOMIC, a);
    const uint64_t *leur = ds_find(a, B.plan, B.prop[V_FB]);
    if (leur && *leur && *leur != B.fb) {                    // la MPC a besoin de cette couche : on la lui rend, et on en cherchera une autre
        B.vu = 0; B.etat = 0; for (int i = 0; i < 64; i++) if (B.plan == (uint32_t)(i + 1)) B.pris |= 1ull << i;
        return real_ioctl(fd, IOC_ATOMIC, a);
    }
    uint32_t o2[NO], c2[NO], p2[NP], n = 0, k = 0, at = 0; uint64_t v2[NP];
    for (uint32_t i = 0; i < a->count_objs; at += co[i++]) {
        if (ob[i] == B.plan) continue;
        if (k + co[i] + V_N > NP) return real_ioctl(fd, IOC_ATOMIC, a);
        o2[n] = ob[i]; c2[n++] = co[i];
        memcpy(p2 + k, pr + at, co[i] * sizeof *p2); memcpy(v2 + k, va + at, co[i] * sizeof *v2); k += co[i];
    }
    const uint64_t v[V_N] = { B.fb, B.crtc, 0, 0, (uint64_t)B.w << 16, (uint64_t)B.h << 16, (uint64_t)B.x, (uint64_t)B.y, (uint64_t)B.w, (uint64_t)B.h, B.z };
    o2[n] = B.plan; c2[n] = B.z ? V_N : V_Z;
    for (uint32_t i = 0; i < c2[n]; i++) { p2[k] = B.prop[i]; v2[k++] = v[i]; }
    struct drm_mode_atomic b = *a;
    b.count_objs = n + 1; b.objs_ptr = (uintptr_t)o2; b.count_props_ptr = (uintptr_t)c2; b.props_ptr = (uintptr_t)p2; b.prop_values_ptr = (uintptr_t)v2;
    if (leur && !B.dit) B.dit = 1;
    if (!atomic_load(&B.trace_n)) { B.trace[0] = a->flags; for (uint32_t i = 0; i < a->count_objs && i < 9; i++) B.trace[i + 1] = ob[i]; atomic_store(&B.trace_n, (int)(a->count_objs < 9 ? a->count_objs : 9)); }
    const int r = real_ioctl(fd, IOC_ATOMIC, &b);
    if (!r || errno == EBUSY || errno == EINTR || errno == EAGAIN) return r;
    if (++B.rates >= 20) B.seul = 1;                         // refuse a chaque fois : la surveillance seule le remettra
    return real_ioctl(fd, IOC_ATOMIC, a);
}
struct ds_get_plane { uint32_t plane_id, crtc_id, fb_id, possible_crtcs, gamma, nformats; uint64_t formats; };
struct ds_card_res { uint64_t fbs, crtcs, conns, encs; uint32_t nfb, ncrtc, nconn, nenc, minw, maxw, minh, maxh; };
#define IOC_GETPLANE _IOWR('d', 0xB6, struct ds_get_plane)
#define IOC_CARDRES _IOWR('d', 0xA0, struct ds_card_res)
static int bandeau_prepare(void)
{
    uint32_t p[V_N]; uint64_t v[V_N]; int type, index = -1;
    memset(v, 0, sizeof v);
    if (!(lire_props(D.plane, p, v, &type) & 1u << V_CRTC) || !v[V_CRTC]) { ds_log("bandeau : sortie video inconnue"); return -1; }
    B.crtc = (uint32_t)v[V_CRTC]; B.z = 0; const uint64_t z0 = v[V_Z];
    uint32_t ids[64]; struct ds_card_res cr; memset(&cr, 0, sizeof cr);
    if (real_ioctl(D.fd, IOC_CARDRES, &cr) < 0 || !cr.ncrtc || cr.ncrtc > 64) { ds_log("bandeau : carte illisible"); return -1; }
    cr.crtcs = (uintptr_t)ids; cr.nfb = cr.nconn = cr.nenc = 0;
    if (real_ioctl(D.fd, IOC_CARDRES, &cr) < 0) return -1;
    for (uint32_t i = 0; i < cr.ncrtc && i < 32; i++) if (ids[i] == B.crtc) index = (int)i;
    int x0, y0, x1, y1; pm_to_buf(D.rot, D.w, D.h, BX, BY, &x0, &y0); pm_to_buf(D.rot, D.w, D.h, BX + BANDEAU_W - 1, BY + BANDEAU_H - 1, &x1, &y1);
    B.x = x0 < x1 ? x0 : x1; B.y = y0 < y1 ? y0 : y1; B.w = abs(x1 - x0) + 1; B.h = abs(y1 - y0) + 1;
    if (index < 0 || B.x < 0 || B.y < 0 || B.x + B.w > D.w || B.y + B.h > D.h) { ds_log("bandeau : ecran inattendu"); return -1; }
    if (!B.map) {
    struct ds_create_dumb c; memset(&c, 0, sizeof c); c.width = (uint32_t)B.w; c.height = (uint32_t)B.h; c.bpp = 32;
    if (real_ioctl(D.fd, IOC_CREATE, &c) < 0) { ds_log("bandeau : pas de memoire video"); return -1; }
    struct ds_fb2 f; memset(&f, 0, sizeof f); f.width = c.width; f.height = c.height; f.pixel_format = FOURCC_XR24; f.handles[0] = c.handle; f.pitches[0] = c.pitch;
    struct ds_map_dumb m; memset(&m, 0, sizeof m); m.handle = c.handle;
    if (real_ioctl(D.fd, IOC_ADDFB2, &f) < 0 || real_ioctl(D.fd, IOC_MAP, &m) < 0) { ds_log("bandeau : image refusee"); return -1; }
    void *u = mmap(NULL, c.size, PROT_READ | PROT_WRITE, MAP_SHARED, D.fd, (off_t)m.offset);
    if (u == MAP_FAILED) return -1;
    memset(u, 0, c.size); B.map = u; B.fb = f.fb_id; B.pitch = c.pitch;
    }
    struct ds_get_plane_res pr; memset(&pr, 0, sizeof pr);
    if (real_ioctl(D.fd, IOC_PLANERES, &pr) < 0 || !pr.count_planes || pr.count_planes > 64) return -1;
    pr.plane_id_ptr = (uintptr_t)ids; if (real_ioctl(D.fd, IOC_PLANERES, &pr) < 0) return -1;
    for (uint32_t i = 0; i < pr.count_planes && i < 64; i++) {
        if (ids[i] == D.plane || (ids[i] && ids[i] <= 64 && B.pris >> (ids[i] - 1) & 1)) continue;
        struct ds_get_plane g; memset(&g, 0, sizeof g); g.plane_id = ids[i];
        memset(v, 0, sizeof v);
        if (real_ioctl(D.fd, IOC_GETPLANE, &g) < 0 || g.crtc_id || g.fb_id || !(g.possible_crtcs >> index & 1)) continue;
        const uint32_t ont = lire_props(ids[i], p, v, &type);
        if (type != 0 || (ont & ((1u << V_Z) - 1)) != (1u << V_Z) - 1) continue;           // une couche « overlay », avec tout ce qu'il faut
        uint64_t lim[2] = { 0, 0 }; int fixe = 1;
        if (ont & 1u << V_Z) {
            struct ds_get_property q; memset(&q, 0, sizeof q); q.prop_id = p[V_Z]; q.values_ptr = (uintptr_t)lim; q.count_values = 2;
            if (!real_ioctl(D.fd, IOC_GETPROP, &q) && q.count_values == 2) fixe = (q.flags & 4) != 0;
        }
        if (fixe && (ont & 1u << V_Z) && v[V_Z] < z0) continue;                              // toujours sous l'image de la MPC
        int e = 0;
        if (!fixe) for (uint64_t z = lim[1] > z0 + 16 ? z0 + 16 : lim[1]; z > z0; z--)
            if (!(e = bandeau_envoi(ids[i], p, B.crtc, 1, 1, z, DRM_MODE_ATOMIC_TEST_ONLY))) { B.z = z; break; }
        if (fixe) e = bandeau_envoi(ids[i], p, B.crtc, 1, 0, 0, DRM_MODE_ATOMIC_TEST_ONLY);
        else if (!B.z) e = e ? e : EINVAL;
        ds_log("bandeau : couche %u, hauteur %llu (MPC %llu) : %s", ids[i], (unsigned long long)B.z, (unsigned long long)z0, e ? strerror(e) : "bonne");
        if (e) continue;
        B.plan = ids[i]; memcpy(B.prop, p, sizeof p);
        return 1;
    }
    ds_log("bandeau : aucune couche libre");
    return -1;
}
static void bandeau_cache(void) { if (B.vu) bandeau_envoi(B.plan, B.prop, 0, 0, 0, 0, 0); }
static void bandeau_montre(uint32_t *px)                              // px : une image de page, dont le coin sert de brouillon
{
    if (B.etat < 0) return;
    if (!B.etat && (B.etat = bandeau_prepare()) < 0) return;
    if (B.vu) {                                                       // toujours a l'ecran ?
        struct ds_get_plane g; memset(&g, 0, sizeof g); g.plane_id = B.plan;
        if (!real_ioctl(D.fd, IOC_GETPLANE, &g) && g.fb_id != B.fb) {
            pthread_mutex_lock(&ds_mu); B.vu = 0; pthread_mutex_unlock(&ds_mu);
            static int dit; if (dit++ < 5) ds_log("bandeau : eteint par la MPC (couche %u, image %u), remis", B.plan, g.fb_id);
        }
        static int trace; const int tn = atomic_load(&B.trace_n);
        if (tn && !trace) {
            char t[120]; int k = 0; trace = 1; t[0] = 0;
            for (int i = 1; i <= tn; i++) k += snprintf(t + k, sizeof t - (size_t)k, " %u", B.trace[i]);
            ds_log("bandeau : envoi de la MPC, drapeaux %x, objets%s", B.trace[0], t);
        }
        if (B.dit == 1) { B.dit = 2; ds_log("bandeau : la MPC eteint cette couche a chaque image, il est ajoute a son envoi"); }
        if (B.seul == 1) { B.seul = 2; ds_log("bandeau : l'envoi commun est refuse par la puce video"); }
    }
    if (page_bandeau(px, !B.vu))
        for (int y = 0; y < BANDEAU_H; y++) for (int x = 0; x < BANDEAU_W; x++) {
            int bx, by; pm_to_buf(D.rot, D.w, D.h, BX + x, BY + y, &bx, &by);
            ((uint32_t *)(B.map + (size_t)(by - B.y) * B.pitch))[bx - B.x] = px[y * PW + x];
        }
    if (!B.vu) {
        const int e = bandeau_envoi(B.plan, B.prop, B.crtc, 1, B.z != 0, B.z, 0);
        if (e && e != EBUSY) { ds_log("bandeau : refuse (%s)", strerror(e)); B.etat = -1; }
    }
}

static void *page_fil(void *u)
{
    (void)u;
    char dem[128]; snprintf(dem, sizeof dem, "%s/ouvrir", ds_dossier());
    unlink(dem);                                                       // une demande d'avant ce demarrage
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5);
    uint32_t *px = NULL, *avant = NULL; touch_t t; int saisi = 0, x = 0, y = 0;
    t.fd = -1;
    for (;;) {
        // fermee : on attend la demande du launcher
        ds_sync(0);
        if (!atomic_exchange(&demande, 0) && access(dem, F_OK)) {
            if (learn_ecoute()) {
                if (!px) px = calloc(PW * PH, 4);
                if (px) bandeau_montre(px);
            } else bandeau_cache();
            usleep(40000); continue;
        }
        unlink(dem);
        if (!px) px = calloc(PW * PH, 4);
        if (!avant) avant = calloc(PW * PH, 4);
        if (!px || !avant || page_ouvrir()) { ds_log("page : ouverture impossible"); continue; }
        page_tour(px); montrer(px, avant, 1);
        atomic_store(&roue, 0); atomic_store(&sortir, 0); atomic_store(&demande, 0);
        saisi = 0;
        if (!touch_find(&t)) {
            if (ioctl(t.fd, EVIOCGRAB, 1)) { close(t.fd); t.fd = -1; }
            else { saisi = 1; memset(&t.rx, 0, sizeof t - offsetof(touch_t, rx)); }
        }
        if (!saisi) { ds_log("page : ecran tactile indisponible"); continue; }          // sans toucher, on ne pourrait plus la fermer
        atomic_store(&ouvert, 1);
        bandeau_cache();
        while (!atomic_load(&sortir)) {
            ds_sync(1);
            struct pollfd pf = { t.fd, POLLIN, 0 };
            if (poll(&pf, 1, 20) > 0) {
                struct input_event ev[32]; const ssize_t n = read(t.fd, ev, sizeof ev);
                if (n <= 0 && (n == 0 || (errno != EAGAIN && errno != EINTR))) { ds_log("page : ecran tactile perdu"); break; }
                for (ssize_t i = 0; i < n / (ssize_t)sizeof ev[0]; i++)
                    if (pm_touch_feed(&t, &ev[i])) {
                        pm_touch_point(&t, D.rot, D.w, D.h, &x, &y);
                        if (page_toucher(t.down, t.was, x, y)) atomic_store(&sortir, 1);
                        t.was = t.down;
                    }
            }
            const int r = atomic_exchange(&roue, 0); if (r) page_roue(r);
            if (atomic_exchange(&demande, 0)) break;                   // le meme geste referme la page
            if (!access(dem, F_OK)) unlink(dem);                       // deja ouverte
            if (page_tour(px)) montrer(px, avant, 0);
        }
        atomic_store(&ouvert, 0);
        ds_sync(0);
        ioctl(t.fd, EVIOCGRAB, 0); close(t.fd); t.fd = -1;
        page_fermer();
    }
    return NULL;
}
static int page_lancer(void)
{
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&a, SCHED_OTHER); struct sched_param sp = { 0 }; pthread_attr_setschedparam(&a, &sp); pthread_attr_setstacksize(&a, 1024 * 1024);
    sigset_t tout, av; sigfillset(&tout); pthread_sigmask(SIG_BLOCK, &tout, &av);
    pthread_t t; const int r = pthread_create(&t, &a, page_fil, NULL);
    pthread_sigmask(SIG_SETMASK, &av, NULL); pthread_attr_destroy(&a);
    return r;
}

static int ds_atomic(int fd, struct drm_mode_atomic *a) {
    if (D.dead) return real_ioctl(fd, IOC_ATOMIC, a);
    if (!D.ready) {
        int r = ds_setup(fd, a);
        if (!r) { D.fd = fd; D.mpcfb = (uint32_t)*ds_find(a, D.plane, D.fbprop); }
        if (r < 0) D.dead = 1;
        else if (!r) {
            if (page_lancer()) { ds_log("pas de fil : page coupee"); D.dead = 1; }
            else D.ready = 1;
        }
        return real_ioctl(fd, IOC_ATOMIC, a);
    }
    ds_undo_t u;
    pthread_mutex_lock(&ds_mu);
    const uint64_t *p = ds_find(a, D.plane, D.fbprop);
    uint32_t theirs = p ? (uint32_t)*p : 0;
    int swapped = atomic_load(&ouvert) && ds_swap(a, &D, &u);
    int r = bandeau_avec(fd, a), e = errno;
    if (swapped) ds_restore(&u);
    if (!r && p && !(a->flags & DRM_MODE_ATOMIC_TEST_ONLY)) { D.fd = fd; D.mpcfb = theirs; D.shown = swapped; }
    pthread_mutex_unlock(&ds_mu);
    errno = e;
    return r;
}

void affiche_debut(void) { if (vrai_ioctl()) D.dead = 0; }

EXPORT int ioctl(int fd, unsigned long req, ...)
{
    va_list ap; va_start(ap, req); void *arg = va_arg(ap, void *); va_end(ap);
    if (!vrai_ioctl()) { errno = ENOSYS; return -1; }
    if (req == IOC_ATOMIC && arg && !D.dead) return ds_atomic(fd, arg);
    return real_ioctl(fd, req, arg);
}

// La grande molette et les boutons de la facade, pendant que la page est a l'ecran : la molette est pour elle, MENU ou MAIN la ferment.
typedef struct { void *h; int surface; pm_wheel_t w; unsigned char q[256 + PM_WHEEL_SPARE]; int qn; } ds_midi_t;
static ds_midi_t ds_midi[8];
static long (*real_rawread)(void *, void *, size_t);

static pthread_mutex_t ds_midi_mu = PTHREAD_MUTEX_INITIALIZER;   /* MPC reads its ports on several threads: one at a time takes a slot */
static ds_midi_t *ds_midi_slot(void *h);
static ds_midi_t *ds_midi_for(void *h) {
    for (int i = 0; i < 8; i++) if (ds_midi[i].h == h) return &ds_midi[i];
    pthread_mutex_lock(&ds_midi_mu);
    ds_midi_t *m = ds_midi_slot(h);
    pthread_mutex_unlock(&ds_midi_mu);
    return m;
}
static ds_midi_t *ds_midi_slot(void *h) {   /* one slot per open port; asked about once */
    ds_midi_t *m = NULL;
    for (int i = 0; i < 8; i++) {
        if (ds_midi[i].h == h) return &ds_midi[i];
        if (!ds_midi[i].h && !m) m = &ds_midi[i];
    }
    if (!m) return NULL;
    size_t (*size)(void) = (size_t (*)(void))hook_dlsym(RTLD_DEFAULT, "snd_rawmidi_info_sizeof");
    int (*get)(void *, void *) = (int (*)(void *, void *))hook_dlsym(RTLD_DEFAULT, "snd_rawmidi_info");
    const char *(*name)(const void *) = (const char *(*)(const void *))hook_dlsym(RTLD_DEFAULT, "snd_rawmidi_info_get_subdevice_name");
    if (!size || !get || !name || size() > 1024) return NULL;
    unsigned char info[1024];
    memset(info, 0, sizeof info);
    const char *n = get(h, info) ? NULL : name(info);
    m->surface = n && strstr(n, "Private") != NULL;
    if (m->surface) ds_log("the data wheel is read from %s", n);
    m->h = h;
    return m;
}

EXPORT int snd_rawmidi_close(void *h) {   /* a port closed: its slot is free for the next */
    static int (*real)(void *);
    if (!real) real = (int (*)(void *))hook_dlsym(RTLD_NEXT, "snd_rawmidi_close");
    for (int i = 0; i < 8; i++) if (ds_midi[i].h == h) memset(&ds_midi[i], 0, sizeof ds_midi[i]);
    return real ? real(h) : -ENOSYS;
}

static const pm_model_t *ds_model(void) {
    static const pm_model_t *md;
    if (!md) {
        char b[96] = "";
        FILE *f = fopen("/proc/device-tree/model", "r");
        if (f) { if (!fgets(b, sizeof b, f)) b[0] = 0; fclose(f); }
        md = pm_model_of(b);
    }
    return md;
}
EXPORT long snd_rawmidi_read(void *h, void *buf, size_t size)
{
    if (!real_rawread) real_rawread = (long (*)(void *, void *, size_t))hook_dlsym(RTLD_NEXT, "snd_rawmidi_read");
    if (!real_rawread) return -ENOSYS;
    if (D.dead || !size) return real_rawread(h, buf, size);
    ds_midi_t *m = ds_midi_for(h);
    if (!m || !m->surface) return real_rawread(h, buf, size);
    if (!m->qn && !atomic_load(&ouvert) && !m->w.len) { memset(&m->w, 0, sizeof m->w); return real_rawread(h, buf, size); }
    while (!m->qn) {
        unsigned char in[256];
        const long r = real_rawread(h, in, sizeof in);
        if (r <= 0) return r;
        int pas = 0;
        m->w.model = ds_model();
        m->qn = pm_wheel_filter(&m->w, in, (int)r, m->q, &pas);
        if (m->w.leave) { m->w.leave = 0; pas = 0; atomic_store(&sortir, 1); }
        if (pas) atomic_fetch_add(&roue, pas);
        m->w.press = 0;
    }
    const int k = (size_t)m->qn < size ? m->qn : (int)size;
    memcpy(buf, m->q, (size_t)k);
    memmove(m->q, m->q + k, (size_t)(m->qn - k));
    m->qn -= k;
    return k;
}

// MPC Remap Control (ABRACADABJA) demande ses fonctions a son script par des CC, canal 16 : 112 annonce une macro de n etapes, 111 le haut
// d'un grand numero, 110 la fonction. La fonction 21, « Vue MIDI Learn » (double appui sur Locate au depart), ouvre notre page a la place
// de celle de la MPC, et la MPC ne change pas d'ecran. Une etape de macro passe telle quelle. Un fichier « sans-raccourci » coupe ceci.
static int est_remap(struct dl_phdr_info *i, size_t n, void *u) { (void)n; (void)u; return i->dlpi_name && strstr(i->dlpi_name, "boutons_pistes") != NULL; }
int affiche_remap(void) { return !learn_sans_raccourci() && dl_iterate_phdr(est_remap, NULL); }
struct ev_seq { unsigned char type, flags, tag, queue; unsigned t[2]; unsigned char adr[4]; unsigned char canal, vide[3]; unsigned param; int value; };
enum { VUE_MIDI_LEARN = 21 };
EXPORT int snd_seq_event_output_direct(void *seq, void *ev)
{
    static int (*real)(void *, void *);
    static atomic_int haut, macro;
    if (!real) real = (int (*)(void *, void *))hook_dlsym(RTLD_NEXT, "snd_seq_event_output_direct");
    const struct ev_seq *e = ev;
    if (D.ready && !D.dead && e && e->type == 10 && e->canal == 15 && e->param >= 110 && e->param <= 112) {
        Dl_info i;
        if (dladdr(__builtin_return_address(0), &i) && i.dli_fname && strstr(i.dli_fname, "boutons_pistes") && !learn_sans_raccourci()) {
            if (e->param == 112) atomic_store(&macro, e->value);
            else if (e->param == 111) atomic_store(&haut, 1);
            else {
                const int grand = atomic_exchange(&haut, 0), etape = atomic_load(&macro) > 0;
                if (etape) atomic_fetch_sub(&macro, 1);
                if (!grand && !etape && e->value == VUE_MIDI_LEARN) { atomic_store(&demande, 1); return (int)sizeof *e; }
                if (atomic_load(&ouvert)) atomic_store(&sortir, 1);          // une autre fonction : on laisse voir la MPC
            }
        }
    }
    return real ? real(seq, ev) : -ENOSYS;
}
