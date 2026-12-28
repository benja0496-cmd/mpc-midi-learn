// Faux plugin externe : NOM, UID, noms des parametres.
#include "../module/vst.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *N[] = { NOMS }; enum { K = sizeof N / sizeof *N };
typedef struct { float v[K]; int sets; audioMasterCallback m; } st;
static void set(AEffect*e,int32_t i,float v){st*s=e->object;s->v[i]=
#ifdef CRANS
 i==0?(int)(v*3+.5f)/3.f:
#endif
 v;s->sets++;}
static float get(AEffect*e,int32_t i){return((st*)e->object)->v[i];}
static intptr_t disp(AEffect*e,int32_t op,int32_t i,intptr_t v,void*p,float o){(void)v;(void)o;st*s=e->object;
 if(op==effClose){free(s);free(e);} if(op==effGetEffectName)return strcpy(p,NOM),1; if(op==effGetParamName)strcpy(p,N[i]); if(op==effGetParamDisplay)sprintf(p,"%.2f",s->v[i]); return 0;}
__attribute__((visibility("default"))) AEffect*VSTPluginMain(audioMasterCallback m){AEffect*e=calloc(1,sizeof*e);st*s=calloc(1,sizeof*s);s->m=m;e->magic=VST_MAGIC;e->object=s;e->dispatcher=disp;e->setParameter=set;e->getParameter=get;e->numParams=K;e->uniqueID=UID;return e;}
