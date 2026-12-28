// Repris de mpc-addin-commander (jacob-sabella, licence MIT : LICENSE-commander.txt), reduit et adapte.
// dlsym interposition and the instance registry. MPC's plugin host loads a plugin with dlopen and
// dlsym("VSTPluginMain") (or "main"). This file exports dlsym: everything passes through to libc's except those two
// names in a .so, which get a per-module trampoline. The trampoline calls the plugin's real entry with a per-module
// host callback, then patches the returned AEffect in place: its dispatcher and setParameter become ours (the
// originals go in the registry slot), so effClose unregisters, and the host's and the plugin's own parameter traffic
// marks the slot dirty for the poll thread. The audio-thread paths (setParameter, the host callback) touch atomics
// only; registration and close take registry_lock.
#define _GNU_SOURCE
#include "hook.h"
#include <dlfcn.h>
#include <link.h>
#include <link.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LOG(...) fprintf(stderr, "midi-learn: " __VA_ARGS__)

struct inst insts[MAX_INST];
struct module modules[MAX_MODULES];
pthread_mutex_t registry_lock = PTHREAD_MUTEX_INITIALIZER;
atomic_int instance_rev;
static atomic_int enabled;
static int next_id = 1;

typedef void *(*dlsym_fn)(void *, const char *);
static dlsym_fn real_dlsym;

// The sanitizers' runtimes call dlsym while they initialise, before their shadow memory exists, so the lookup path
// is not instrumented and uses no lock (a racing double resolution finds the same function).
#define NO_SANITIZE __attribute__((no_sanitize("address", "thread", "undefined")))

static NO_SANITIZE void resolve(void)
{
    if (real_dlsym) return;
    // dlvsym is a different symbol, so this never re-enters our dlsym. The versions: glibc 2.34 moved dlsym into
    // libc (MPC references that one); older binaries bind the libdl versions.
    // The names are assembled here so the .so carries no "GLIBC_2.34" text: release tools that scan a library for
    // the glibc it needs would read it as a requirement.
    static const char *const vers[] = { "2.34", "2.4", "2.2.5", "2.0" };
    for (size_t i = 0; i < sizeof vers / sizeof *vers && !real_dlsym; i++) {
        char v[16] = "GLIBC_";
        strcat(v, vers[i]);
        real_dlsym = (dlsym_fn)dlvsym(RTLD_NEXT, "dlsym", v);
    }
    if (!real_dlsym) LOG("can't find libc's dlsym: plugins stay unhooked\n");
}

long long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// The slot of a live instance (audio-thread safe: atomics only), or NULL.
static struct inst *slot_of(AEffect *fx)
{
    if (!fx) return NULL;
    for (int k = 0; k < MAX_INST; k++)
        if (atomic_load_explicit(&insts[k].fx, memory_order_acquire) == fx) return &insts[k];
    return NULL;
}

// ---- the patched AEffect entry points ----
_Thread_local int hook_ours;          // > 0 : l'appel vient de nous ou d'un plugin qui bouge tout seul, pas d'un geste

static void hooked_setParameter(AEffect *fx, int32_t index, float value)
{
    struct inst *in = slot_of(fx);
    if (!in) return;                   // closed under us: the host should not be here
    if (!hook_ours) learn_touch(in->id, index, in->uid);
    in->setParameter(fx, index, value);
}

static intptr_t hooked_dispatcher(AEffect *fx, int32_t op, int32_t index, intptr_t value, void *ptr, float opt)
{
    struct inst *in = slot_of(fx);
    if (!in) return 0;
    if (op == effOpen) atomic_store(&in->opened, 1);
    else if (op == effGetParamDisplay) { if (!hook_ours) atomic_store_explicit(&in->seen_ms, now_ms(), memory_order_relaxed); }
    else if (op == effClose) {
        pthread_mutex_lock(&registry_lock);
        free(in->names);
        in->names = NULL;
        atomic_store_explicit(&in->fx, NULL, memory_order_release);
        atomic_fetch_add(&instance_rev, 1);
        pthread_mutex_unlock(&registry_lock);
        vst_dispatcher d = in->dispatcher;
        return d(fx, op, index, value, ptr, opt);   // the plugin frees itself here: nothing of ours after it
    }
    return in->dispatcher(fx, op, index, value, ptr, opt);
}

// ---- per-module host callback and entry trampoline ----
static intptr_t master_common(int m, AEffect *fx, int32_t op, int32_t index, intptr_t value, void *ptr, float opt)
{
    audioMasterCallback real = atomic_load_explicit(&modules[m].master, memory_order_acquire);
    if (!real) return 0;
    if (op != audioMasterAutomate) return real(fx, op, index, value, ptr, opt);
    hook_ours++;                       // MPC rappelle setParameter depuis cet appel : le plugin bouge seul
    intptr_t r = real(fx, op, index, value, ptr, opt);
    hook_ours--;
    return r;
}

static void register_instance(int m, AEffect *fx)
{
    if (!fx || fx->magic != VST_MAGIC) return;
    pthread_mutex_lock(&registry_lock);
    struct inst *in = NULL;
    for (int k = 0; k < MAX_INST && !in; k++)
        if (!atomic_load(&insts[k].fx)) in = &insts[k];
    if (!in) {
        pthread_mutex_unlock(&registry_lock);
        LOG("%d instances already: %s stays unhooked\n", MAX_INST, modules[m].path);
        return;
    }
    in->id = next_id++;
    in->module = m;
    in->created_ms = now_ms();
    in->named = 0;
    in->nparams = fx->numParams;
    in->uid = (uint32_t)fx->uniqueID;
    in->name[0] = 0;
    in->names = NULL;
    in->dispatcher = fx->dispatcher;
    in->setParameter = fx->setParameter;
    atomic_store(&in->seen_ms, 0);
    atomic_store(&in->opened, 0);
    fx->dispatcher = hooked_dispatcher;
    fx->setParameter = hooked_setParameter;
    atomic_store_explicit(&in->fx, fx, memory_order_release);
    atomic_fetch_add(&instance_rev, 1);
    pthread_mutex_unlock(&registry_lock);
}

static AEffect *main_common(int m, audioMasterCallback master)
{
    if (atomic_load(&modules[m].master) != master) atomic_store(&modules[m].master, master);   // one host: one callback
    vst_entry entry = modules[m].entry;
    if (!entry) return NULL;
    AEffect *fx = entry(modules[m].hooked_master);
    register_instance(m, fx);
    return fx;
}

#define MODULE_FNS(N) \
    static intptr_t master_##N(AEffect *fx, int32_t op, int32_t i, intptr_t v, void *p, float o) \
    { return master_common(N, fx, op, i, v, p, o); } \
    static AEffect *main_##N(audioMasterCallback master) { return main_common(N, master); }
#define MODULE_ROW(N) { master_##N, main_##N },

MODULE_FNS(0) MODULE_FNS(1) MODULE_FNS(2) MODULE_FNS(3) MODULE_FNS(4) MODULE_FNS(5) MODULE_FNS(6) MODULE_FNS(7)
MODULE_FNS(8) MODULE_FNS(9) MODULE_FNS(10) MODULE_FNS(11) MODULE_FNS(12) MODULE_FNS(13) MODULE_FNS(14) MODULE_FNS(15)
MODULE_FNS(16) MODULE_FNS(17) MODULE_FNS(18) MODULE_FNS(19) MODULE_FNS(20) MODULE_FNS(21) MODULE_FNS(22) MODULE_FNS(23)
MODULE_FNS(24) MODULE_FNS(25) MODULE_FNS(26) MODULE_FNS(27) MODULE_FNS(28) MODULE_FNS(29) MODULE_FNS(30) MODULE_FNS(31)
MODULE_FNS(32) MODULE_FNS(33) MODULE_FNS(34) MODULE_FNS(35) MODULE_FNS(36) MODULE_FNS(37) MODULE_FNS(38) MODULE_FNS(39)
MODULE_FNS(40) MODULE_FNS(41) MODULE_FNS(42) MODULE_FNS(43) MODULE_FNS(44) MODULE_FNS(45) MODULE_FNS(46) MODULE_FNS(47)
MODULE_FNS(48) MODULE_FNS(49) MODULE_FNS(50) MODULE_FNS(51) MODULE_FNS(52) MODULE_FNS(53) MODULE_FNS(54) MODULE_FNS(55)
MODULE_FNS(56) MODULE_FNS(57) MODULE_FNS(58) MODULE_FNS(59) MODULE_FNS(60) MODULE_FNS(61) MODULE_FNS(62) MODULE_FNS(63)
MODULE_FNS(64) MODULE_FNS(65) MODULE_FNS(66) MODULE_FNS(67) MODULE_FNS(68) MODULE_FNS(69) MODULE_FNS(70) MODULE_FNS(71)
MODULE_FNS(72) MODULE_FNS(73) MODULE_FNS(74) MODULE_FNS(75) MODULE_FNS(76) MODULE_FNS(77) MODULE_FNS(78) MODULE_FNS(79)
MODULE_FNS(80) MODULE_FNS(81) MODULE_FNS(82) MODULE_FNS(83) MODULE_FNS(84) MODULE_FNS(85) MODULE_FNS(86) MODULE_FNS(87)
MODULE_FNS(88) MODULE_FNS(89) MODULE_FNS(90) MODULE_FNS(91) MODULE_FNS(92) MODULE_FNS(93) MODULE_FNS(94) MODULE_FNS(95)
MODULE_FNS(96) MODULE_FNS(97) MODULE_FNS(98) MODULE_FNS(99) MODULE_FNS(100) MODULE_FNS(101) MODULE_FNS(102) MODULE_FNS(103)
MODULE_FNS(104) MODULE_FNS(105) MODULE_FNS(106) MODULE_FNS(107) MODULE_FNS(108) MODULE_FNS(109) MODULE_FNS(110) MODULE_FNS(111)
MODULE_FNS(112) MODULE_FNS(113) MODULE_FNS(114) MODULE_FNS(115) MODULE_FNS(116) MODULE_FNS(117) MODULE_FNS(118) MODULE_FNS(119)
MODULE_FNS(120) MODULE_FNS(121) MODULE_FNS(122) MODULE_FNS(123) MODULE_FNS(124) MODULE_FNS(125) MODULE_FNS(126) MODULE_FNS(127)
MODULE_FNS(128) MODULE_FNS(129) MODULE_FNS(130) MODULE_FNS(131) MODULE_FNS(132) MODULE_FNS(133) MODULE_FNS(134) MODULE_FNS(135)
MODULE_FNS(136) MODULE_FNS(137) MODULE_FNS(138) MODULE_FNS(139) MODULE_FNS(140) MODULE_FNS(141) MODULE_FNS(142) MODULE_FNS(143)
MODULE_FNS(144) MODULE_FNS(145) MODULE_FNS(146) MODULE_FNS(147) MODULE_FNS(148) MODULE_FNS(149) MODULE_FNS(150) MODULE_FNS(151)
MODULE_FNS(152) MODULE_FNS(153) MODULE_FNS(154) MODULE_FNS(155) MODULE_FNS(156) MODULE_FNS(157) MODULE_FNS(158) MODULE_FNS(159)
MODULE_FNS(160) MODULE_FNS(161) MODULE_FNS(162) MODULE_FNS(163) MODULE_FNS(164) MODULE_FNS(165) MODULE_FNS(166) MODULE_FNS(167)
MODULE_FNS(168) MODULE_FNS(169) MODULE_FNS(170) MODULE_FNS(171) MODULE_FNS(172) MODULE_FNS(173) MODULE_FNS(174) MODULE_FNS(175)
MODULE_FNS(176) MODULE_FNS(177) MODULE_FNS(178) MODULE_FNS(179) MODULE_FNS(180) MODULE_FNS(181) MODULE_FNS(182) MODULE_FNS(183)
MODULE_FNS(184) MODULE_FNS(185) MODULE_FNS(186) MODULE_FNS(187) MODULE_FNS(188) MODULE_FNS(189) MODULE_FNS(190) MODULE_FNS(191)

static const struct { audioMasterCallback master; vst_entry entry; } module_fns[MAX_MODULES] = {
    MODULE_ROW(0) MODULE_ROW(1) MODULE_ROW(2) MODULE_ROW(3) MODULE_ROW(4) MODULE_ROW(5) MODULE_ROW(6) MODULE_ROW(7)
    MODULE_ROW(8) MODULE_ROW(9) MODULE_ROW(10) MODULE_ROW(11) MODULE_ROW(12) MODULE_ROW(13) MODULE_ROW(14) MODULE_ROW(15)
    MODULE_ROW(16) MODULE_ROW(17) MODULE_ROW(18) MODULE_ROW(19) MODULE_ROW(20) MODULE_ROW(21) MODULE_ROW(22) MODULE_ROW(23)
    MODULE_ROW(24) MODULE_ROW(25) MODULE_ROW(26) MODULE_ROW(27) MODULE_ROW(28) MODULE_ROW(29) MODULE_ROW(30) MODULE_ROW(31)
    MODULE_ROW(32) MODULE_ROW(33) MODULE_ROW(34) MODULE_ROW(35) MODULE_ROW(36) MODULE_ROW(37) MODULE_ROW(38) MODULE_ROW(39)
    MODULE_ROW(40) MODULE_ROW(41) MODULE_ROW(42) MODULE_ROW(43) MODULE_ROW(44) MODULE_ROW(45) MODULE_ROW(46) MODULE_ROW(47)
    MODULE_ROW(48) MODULE_ROW(49) MODULE_ROW(50) MODULE_ROW(51) MODULE_ROW(52) MODULE_ROW(53) MODULE_ROW(54) MODULE_ROW(55)
    MODULE_ROW(56) MODULE_ROW(57) MODULE_ROW(58) MODULE_ROW(59) MODULE_ROW(60) MODULE_ROW(61) MODULE_ROW(62) MODULE_ROW(63)
    MODULE_ROW(64) MODULE_ROW(65) MODULE_ROW(66) MODULE_ROW(67) MODULE_ROW(68) MODULE_ROW(69) MODULE_ROW(70) MODULE_ROW(71)
    MODULE_ROW(72) MODULE_ROW(73) MODULE_ROW(74) MODULE_ROW(75) MODULE_ROW(76) MODULE_ROW(77) MODULE_ROW(78) MODULE_ROW(79)
    MODULE_ROW(80) MODULE_ROW(81) MODULE_ROW(82) MODULE_ROW(83) MODULE_ROW(84) MODULE_ROW(85) MODULE_ROW(86) MODULE_ROW(87)
    MODULE_ROW(88) MODULE_ROW(89) MODULE_ROW(90) MODULE_ROW(91) MODULE_ROW(92) MODULE_ROW(93) MODULE_ROW(94) MODULE_ROW(95)
    MODULE_ROW(96) MODULE_ROW(97) MODULE_ROW(98) MODULE_ROW(99) MODULE_ROW(100) MODULE_ROW(101) MODULE_ROW(102) MODULE_ROW(103)
    MODULE_ROW(104) MODULE_ROW(105) MODULE_ROW(106) MODULE_ROW(107) MODULE_ROW(108) MODULE_ROW(109) MODULE_ROW(110) MODULE_ROW(111)
    MODULE_ROW(112) MODULE_ROW(113) MODULE_ROW(114) MODULE_ROW(115) MODULE_ROW(116) MODULE_ROW(117) MODULE_ROW(118) MODULE_ROW(119)
    MODULE_ROW(120) MODULE_ROW(121) MODULE_ROW(122) MODULE_ROW(123) MODULE_ROW(124) MODULE_ROW(125) MODULE_ROW(126) MODULE_ROW(127)
    MODULE_ROW(128) MODULE_ROW(129) MODULE_ROW(130) MODULE_ROW(131) MODULE_ROW(132) MODULE_ROW(133) MODULE_ROW(134) MODULE_ROW(135)
    MODULE_ROW(136) MODULE_ROW(137) MODULE_ROW(138) MODULE_ROW(139) MODULE_ROW(140) MODULE_ROW(141) MODULE_ROW(142) MODULE_ROW(143)
    MODULE_ROW(144) MODULE_ROW(145) MODULE_ROW(146) MODULE_ROW(147) MODULE_ROW(148) MODULE_ROW(149) MODULE_ROW(150) MODULE_ROW(151)
    MODULE_ROW(152) MODULE_ROW(153) MODULE_ROW(154) MODULE_ROW(155) MODULE_ROW(156) MODULE_ROW(157) MODULE_ROW(158) MODULE_ROW(159)
    MODULE_ROW(160) MODULE_ROW(161) MODULE_ROW(162) MODULE_ROW(163) MODULE_ROW(164) MODULE_ROW(165) MODULE_ROW(166) MODULE_ROW(167)
    MODULE_ROW(168) MODULE_ROW(169) MODULE_ROW(170) MODULE_ROW(171) MODULE_ROW(172) MODULE_ROW(173) MODULE_ROW(174) MODULE_ROW(175)
    MODULE_ROW(176) MODULE_ROW(177) MODULE_ROW(178) MODULE_ROW(179) MODULE_ROW(180) MODULE_ROW(181) MODULE_ROW(182) MODULE_ROW(183)
    MODULE_ROW(184) MODULE_ROW(185) MODULE_ROW(186) MODULE_ROW(187) MODULE_ROW(188) MODULE_ROW(189) MODULE_ROW(190) MODULE_ROW(191)
};

// The module slot for this plugin file (made on first sight), with its entry refreshed; -1 when the table is full.
static int module_for(const char *path, vst_entry entry)
{
    pthread_mutex_lock(&registry_lock);
    int free_slot = -1, m = -1;
    for (int k = 0; k < MAX_MODULES && m < 0; k++) {
        if (!modules[k].path[0]) { if (free_slot < 0) free_slot = k; }
        else if (!strcmp(modules[k].path, path)) m = k;
    }
    if (m < 0 && free_slot >= 0) {
        m = free_slot;
        snprintf(modules[m].path, sizeof modules[m].path, "%s", path);
        modules[m].hooked_master = module_fns[m].master;
    }
    if (m >= 0) modules[m].entry = entry;
    pthread_mutex_unlock(&registry_lock);
    return m;
}

// RTLD_NEXT means "the objects after the caller's", and libc would take this library for the caller: another
// preloaded addin that wraps a function it resolves that way (the usb-audio addin does, for ALSA) would get its own
// wrapper back and recurse. libc's answer (relative to this library) is right unless it lies in the caller's own
// object; then the search goes on after the caller. A link map is not a dlsym handle unless the object was opened
// with dlopen, so each one is re-opened by name with RTLD_NOLOAD (no load, just the handle) for the lookup.
static NO_SANITIZE void *lookup_in(struct link_map *map, const char *name)
{
    if (!map->l_name || !map->l_name[0] || strstr(map->l_name, "vdso")) return NULL;
    void *h = dlopen(map->l_name, RTLD_LAZY | RTLD_NOLOAD);
    if (!h) return NULL;
    void *sym = real_dlsym(h, name);
    dlclose(h);
    return sym;
}

static NO_SANITIZE struct link_map *map_of(const void *addr)
{
    Dl_info info;
    struct link_map *map = NULL;
    return addr && dladdr1(addr, &info, (void **)&map, RTLD_DL_LINKMAP) ? map : NULL;
}

static NO_SANITIZE void *dlsym_next(const char *name, void *caller)
{
    struct link_map *cm = map_of(caller);
    // The objects loaded after the caller, in load order, each asked for the name and kept only when the object
    // itself defines it: libc's RTLD_NEXT answer is relative to this library, which is usually last among the
    // preloaded addins, so it would jump over an addin between the caller and here (another shim of the same ALSA call
    // would never be reached).
    for (struct link_map *m = cm ? cm->l_next : NULL; m; m = m->l_next) {
        void *sym = lookup_in(m, name);
        if (sym && map_of(sym) == m) return sym;
    }
    void *sym = real_dlsym(RTLD_NEXT, name);
    if (!sym || !cm || map_of(sym) != cm) return sym;
    struct link_map *me = map_of((const void *)dlsym_next);
    for (struct link_map *m = me ? me->l_next : NULL; m; m = m->l_next)   // the caller came last: anything but it
        if (m != cm && (sym = lookup_in(m, name))) return sym;
    return NULL;
}

// The next addin after this one that exports dlsym (not libc's or libdl's), found once, at the first plugin lookup:
// a plugin's entry is asked of it, so an addin that wraps plugins too (mpc-addin-sample-rack) sees them in either load
// order. Not at start: the sanitizers' runtimes call dlsym before dlopen may be called.
static dlsym_fn next_dlsym;
static atomic_int next_known;
static NO_SANITIZE dlsym_fn find_next_dlsym(void)
{
    if (atomic_load(&next_known)) return next_dlsym;
    dlsym_fn found = NULL;
    struct link_map *me = map_of((const void *)find_next_dlsym);
    for (struct link_map *m = me ? me->l_next : NULL; m && !found; m = m->l_next) {
        if (!m->l_name || strstr(m->l_name, "/libc.so") || strstr(m->l_name, "/libdl.so") || strstr(m->l_name, "/ld-linux")) continue;
        void *sym = lookup_in(m, "dlsym");
        if (sym && sym != (void *)real_dlsym && map_of(sym) == m) found = (dlsym_fn)sym;
    }
    next_dlsym = found;
    atomic_store(&next_known, 1);
    if (found) LOG("plugin lookups go on to %s too\n", map_of((void *)found)->l_name);
    return found;
}

// The exported dlsym. The sanitizers' runtimes resolve their interceptors with dlsym(RTLD_NEXT) while they
// initialise, before dlopen may be called, so the test builds export the hook under another name (HOOK_DLSYM) and
// the fake host calls it; the real .so is tested preloaded, unsanitised.
#ifndef HOOK_DLSYM
#define HOOK_DLSYM dlsym
#endif
__attribute__((visibility("default"))) NO_SANITIZE void *HOOK_DLSYM(void *handle, const char *name)
{
    resolve();
    if (!real_dlsym) return NULL;
    if (handle == RTLD_NEXT) return dlsym_next(name, __builtin_return_address(0));
    if (strcmp(name, "VSTPluginMain") && strcmp(name, "main")) return real_dlsym(handle, name);
    dlsym_fn next = find_next_dlsym();
    void *sym = next ? next(handle, name) : real_dlsym(handle, name);
    if (!sym || !atomic_load(&enabled)) return sym;
    // the plugin's own library (from its own entry: the next addin's trampoline lives in that addin)
    void *own = real_dlsym(handle, name);
    Dl_info info;
    if (!own || !dladdr(own, &info) || !info.dli_fname || !strstr(info.dli_fname, ".so")) return sym;   // not a plugin
    int m = module_for(info.dli_fname, (vst_entry)sym);
    if (m < 0) {
        LOG("%d plugin files already: %s stays unhooked\n", MAX_MODULES, info.dli_fname);
        return sym;
    }
    return (void *)module_fns[m].entry;
}

void hook_enable(void)
{
    resolve();
    atomic_store(&enabled, 1);
}

// Le vrai dlsym, pour le reste du module.
void *hook_dlsym(void *h, const char *name) { resolve(); return real_dlsym ? real_dlsym(h, name) : NULL; }

// Regle un parametre comme le plugin le ferait lui-meme (registry_lock tenu) : la MPC suit a l'ecran.
void hook_set(struct inst *in, int index, float value)
{
    AEffect *fx = atomic_load(&in->fx);
    if (!fx || index < 0 || index >= in->nparams) return;
    hook_ours++;
    in->setParameter(fx, index, value < 0 ? 0 : value > 1 ? 1 : value);
    audioMasterCallback real = atomic_load_explicit(&modules[in->module].master, memory_order_acquire);
    if (real) real(fx, audioMasterAutomate, index, 0, NULL, fx->getParameter(fx, index));
    hook_ours--;
}
