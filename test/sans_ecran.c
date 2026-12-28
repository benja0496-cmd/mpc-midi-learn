// Le module seul, sans le plugin MIDI Learn dans le projet : un learn deja fait doit piloter.
#include "../module/vst.h"
#include <dlfcn.h>
#include <stdio.h>
#include <unistd.h>
void bt(int,int,int,int,int);
static intptr_t host(AEffect*e,int32_t op,int32_t i,intptr_t v,void*p,float o){(void)v;(void)p;if(op==0&&e)e->setParameter(e,i,o);return 2400;}
int main(void){void*h=dlopen("./gaia.so",RTLD_NOW);AEffect*e=((vst_entry)dlsym(h,"VSTPluginMain"))(host);e->dispatcher(e,effOpen,0,0,0,0);usleep(2500000);bt(131,10,2,80,127);usleep(200000);printf("sans ecran : %.1f\n",e->getParameter(e,0));return 0;}
