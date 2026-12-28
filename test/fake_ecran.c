// Un faux ecran DRM (800 x 1280), un faux ecran tactile et une fausse facade, pour essayer la page du launcher.
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <dlfcn.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <linux/input.h>
#include <linux/ioctl.h>
struct atomic { uint32_t flags, count_objs; uint64_t objs, counts, props, vals, r, u; };
int drm_fd = -1; volatile uint32_t plan_fb; volatile int commits, saisi; volatile uint32_t band_fb; uint64_t band[11]; int sans_couche, essais, refus_commun; volatile int eteint; static uint64_t mem = 0; int refus; unsigned char facade[64]; volatile int facade_n;
int ioctl(int fd, unsigned long req, ...)
{
    va_list ap; va_start(ap, req); void *a = va_arg(ap, void *); long v = (long)a; va_end(ap); uint32_t *w = a; const unsigned nr = _IOC_NR(req);
    if (fd == drm_fd && _IOC_TYPE(req) == 'd') {
        if (nr == 0xB5) { uint32_t n = w[2]; w[2] = 2; if (n) { uint32_t *o = (void *)(uintptr_t)*(uint64_t *)a; o[0] = 40; o[1] = 34; } return 0; }
        static const char *const N[] = { "FB_ID", "CRTC_ID", "SRC_X", "SRC_Y", "SRC_W", "SRC_H", "CRTC_X", "CRTC_Y", "CRTC_W", "CRTC_H", "zpos", "type", "FB_DAMAGE_CLIPS" };
        if (nr == 0xB9) { uint64_t *q = a; uint32_t n = w[4]; w[4] = 13; if (n) { uint32_t *p = (void *)(uintptr_t)q[0]; uint64_t *x = (void *)(uintptr_t)q[1];
            for (int i = 0; i < 13; i++) { p[i] = 100 + i; x[i] = 0; } x[11] = w[5] == 34 ? 1 : 0; if (w[5] == 34) { x[1] = 82; x[10] = 2; } } return 0; }
        if (nr == 0xAA) { const uint32_t id = w[4]; strcpy((char *)a + 24, N[id - 100]); if (id == 110 && w[14] == 2 && *(uint64_t *)a) { uint64_t *l = (void *)(uintptr_t)*(uint64_t *)a; l[0] = 0; l[1] = 7; } w[5] = 2; w[14] = 2; return 0; }
        if (nr == 0xA0) { w[9] = 2; uint64_t c = ((uint64_t *)a)[1]; if (c) { ((uint32_t *)(uintptr_t)c)[0] = 81; ((uint32_t *)(uintptr_t)c)[1] = 82; } return 0; }
        if (nr == 0xB6) { w[1] = band_fb ? 82 : 0; w[2] = band_fb; w[3] = sans_couche ? 1 : 2; return 0; }
        if (nr == 0xAD) { w[1] = 800; w[2] = 1280; w[4] = 32; return 0; }
        if (nr == 0xB2) { w[4] = (uint32_t)(mem / (800 * 1280 * 4)) + 1; w[5] = w[1] * 4; *(uint64_t *)(w + 6) = w[0] * w[1] * 4; mem += 800 * 1280 * 4; return ftruncate(fd, (off_t)mem); }
        if (nr == 0xB8) { w[0] = 64 + w[5]; return 0; }
        if (nr == 0xB3) { *(uint64_t *)(w + 2) = (w[0] - 1) * 800ull * 1280 * 4; return 0; }
        if (nr == 0xBC) { struct atomic *t = a; commits++; if (refus) { errno = EBUSY; return -1; }
            const uint32_t *ob = (void *)(uintptr_t)t->objs, *co = (void *)(uintptr_t)t->counts; const uint64_t *x = (void *)(uintptr_t)t->vals;
            for (uint32_t i = 0, at = 0; i < t->count_objs; at += co[i++]) if (ob[i] == 40) {
                if ((co[i] == 11 && x[at + 10] > 5) || (refus_commun && t->count_objs > 1 && x[at])) { errno = EINVAL; return -1; } }
            if (t->flags & 0x100) { essais++; return 0; }
            for (uint32_t i = 0, at = 0; i < t->count_objs; at += co[i++])
                if (ob[i] == 34) plan_fb = (uint32_t)x[at];
                else if (ob[i] == 40) { if (band_fb && !x[at]) eteint++; band_fb = (uint32_t)x[at]; for (uint32_t k = 0; k < co[i] && k < 11; k++) band[k] = x[at + k]; }
            return 0; }
        errno = EINVAL; return -1;
    }
    if (_IOC_TYPE(req) == 'E') {
        if (req == EVIOCGRAB) { saisi = v != 0; return 0; }
        if (nr == _IOC_NR(EVIOCGBIT(EV_ABS, 0))) { memset(a, 0, _IOC_SIZE(req)); ((unsigned long *)a)[0] |= 3ul << ABS_MT_POSITION_X; return 0; }
        if (nr == _IOC_NR(EVIOCGABS(ABS_MT_POSITION_X))) { memset(a, 0, 24); ((int *)a)[2] = 799; return 0; }
        if (nr == _IOC_NR(EVIOCGABS(ABS_MT_POSITION_Y))) { memset(a, 0, 24); ((int *)a)[2] = 1279; return 0; }
        if (nr == _IOC_NR(EVIOCGID)) { memset(a, 0, 8); return 0; }
    }
    return (int)syscall(SYS_ioctl, fd, req, a);
}
size_t snd_rawmidi_info_sizeof(void) { return 64; }
int snd_rawmidi_info(void *h, void *i) { (void)h; (void)i; return 0; }
const char *snd_rawmidi_info_get_subdevice_name(const void *i) { (void)i; return "MPC Live III Private"; }
int snd_rawmidi_close(void *h) { (void)h; return 0; }
long snd_rawmidi_read(void *h, void *b, size_t n) { (void)h; if (!facade_n) return -EAGAIN; const int k = facade_n; if ((size_t)k > n) abort(); memcpy(b, facade, (size_t)k); facade_n = 0; return k; }
int recus, dernier;
int snd_seq_event_output_direct(void *q, void *e) { (void)q; recus++; dernier = ((int *)e)[6]; return 28; }
