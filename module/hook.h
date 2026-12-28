// Les plugins charges par la MPC : dlsym("VSTPluginMain") est intercepte, chaque instance est notee dans un registre.
#ifndef HOOK_H
#define HOOK_H
#include "vst.h"
#include <pthread.h>
#include <stdatomic.h>

#define MAX_INST 160
#define MAX_MODULES 192
#define PNAME 48

struct inst {
    AEffect *_Atomic fx;            // NULL : place libre
    atomic_int opened;
    _Atomic long long seen_ms;      // dernier affichage a l'ecran : entre deux copies, la derniere affichee est pilotee
    int id, module, nparams;
    long long created_ms;
    uint32_t uid;
    // sous registry_lock
    int named;
    char name[PNAME];
    char (*names)[PNAME];           // noms des parametres, lus une fois
    vst_dispatcher dispatcher;
    void (*setParameter)(AEffect *, int32_t, float);
};
struct module {
    char path[512];
    vst_entry entry;
    audioMasterCallback _Atomic master;
    audioMasterCallback hooked_master;
};
extern struct inst insts[MAX_INST];
extern pthread_mutex_t registry_lock;
extern atomic_int instance_rev;
extern _Thread_local int hook_ours;

long long now_ms(void);
void hook_enable(void);
void *hook_dlsym(void *h, const char *name);
void hook_set(struct inst *in, int index, float value);
void learn_touch(int id, int index, uint32_t uid);   // learn.c : un parametre vient d'etre touche (tout fil, sans verrou)
#endif
