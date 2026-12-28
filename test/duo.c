#include <stdio.h>
#include <dlfcn.h>
int snd_rawmidi_open(void**,void**,const char*,int); long snd_rawmidi_read(void*,void*,unsigned long);
int main(void){void*p=0;int r=snd_rawmidi_open(&p,0,"hw:0,0,1",0);unsigned char b[8];long k=snd_rawmidi_read(p,b,8);printf("open %d read %ld bp_ctl %d ml_api %d\n",r,k,dlsym(RTLD_DEFAULT,"bp_ctl")!=0,dlsym(RTLD_DEFAULT,"ml_api")!=0);return 0;}
