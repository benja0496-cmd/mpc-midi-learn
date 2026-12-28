#define _GNU_SOURCE
#include "../module/api.h"
#include "../module/vst.h"
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
void bt(int,int,int,int,int);
static intptr_t host(AEffect*e,int32_t op,int32_t i,intptr_t v,void*p,float o){(void)v;(void)p;if(op==0&&e)e->setParameter(e,i,o);return 2400;}
int main(void){ const struct ml_api*A=((const struct ml_api*(*)(void))dlsym(RTLD_DEFAULT,"ml_api"))(); void*h=dlopen("./rmx.so",RTLD_NOW); AEffect*e=((vst_entry)dlsym(h,"VSTPluginMain"))(host); e->dispatcher(e,effOpen,0,0,0,0); usleep(2500000);
 static struct ml_row R[2000]; bt(131,10,2,14,3); usleep(200000); int n=A->rows(R,2000),r=9; for(int i=0;i<n;i++)if(R[i].mpc&&R[i].type==2&&R[i].ch==2&&R[i].num==14){printf("%s / %s / %s\n",R[i].dev,R[i].plugin,R[i].param);r=A->take(R[i].id);}
 bt(131,10,2,14,127); usleep(200000); printf("lignes %d reprise %d valeur %.1f\n",n,r,e->getParameter(e,0)); return 0; }
