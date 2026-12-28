#define _GNU_SOURCE
#include <dlfcn.h>
#include <string.h>
static int (*out)(void*,void*); static struct{unsigned char t,f,g,q;unsigned x[2];unsigned char a[4],c,v[3];unsigned p;int val;}e;
static int cc(int p,int v){if(!out)out=(int(*)(void*,void*))dlsym(RTLD_DEFAULT,"snd_seq_event_output_direct");memset(&e,0,sizeof e);e.t=10;e.c=15;e.p=p;e.val=v;return out(0,&e);}
int action(int a){int r=a>=128?cc(111,a>>7):0;return r<0?r:cc(110,a&127);} int macro(int n){return cc(112,n);}
