// La page web : un faux MPC pilote par web.py : faux ecran DRM, faux tactile, vrai module, vrai learn.
#define _GNU_SOURCE
#include "../module/api.h"
#include "../module/vst.h"
#include <dlfcn.h>
#include <fcntl.h>
#include <linux/input.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
void bt(int,int,int,int,int);
int action(int),macro(int); extern int recus,dernier,sans_couche,refus_commun; extern volatile int eteint; static int coupe; extern volatile uint32_t band_fb; extern uint64_t band[11]; extern int drm_fd, refus; extern volatile uint32_t plan_fb; extern volatile int commits, saisi, facade_n; extern unsigned char facade[64];
long snd_rawmidi_read(void*,void*,size_t);
struct at { uint32_t f, n; uint64_t o, c, p, v, r, u; };
static uint64_t img = 50; static volatile int dessine = 1; static int bad, doigt, P=65;   // P : numero de notre image (66 si Open MPC a pris le premier)
#define CK(c) do{int k=!!(c);if(!k)bad++;printf("%s %s\n",k?"ok   ":"ECHEC",#c);}while(0)
static void ms(int x){usleep(x*1000);}
static void un(void){uint32_t o[2]={34,40},c[2]={1,2},p[3]={100,100,101};uint64_t v[3]={++img,0,0};struct at a={0,coupe?2:1,(uintptr_t)o,(uintptr_t)c,(uintptr_t)p,(uintptr_t)v,0,0};ioctl(drm_fd,_IOWR('d',0xBC,struct at),&a);if(v[0]!=img||v[1]||v[2])bad++,puts("ECHEC valeur changee");}   // coupe : la MPC eteint les autres couches a chaque image
static void*mpc(void*u){(void)u;for(;;){if(dessine)un();ms(16);}return 0;}
static void ev(int t,int c,int v){struct input_event e;memset(&e,0,sizeof e);e.type=t;e.code=c;e.value=v;if(write(doigt,&e,sizeof e)<0)bad++;}
static void pt(int x,int y){ev(EV_ABS,ABS_MT_POSITION_X,y);ev(EV_ABS,ABS_MT_POSITION_Y,1279-x);}
static void tap(int x,int y){pt(x,y);ev(EV_ABS,ABS_MT_TRACKING_ID,1);ev(EV_SYN,0,0);ms(60);ev(EV_ABS,ABS_MT_TRACKING_ID,-1);ev(EV_SYN,0,0);ms(200);}
static void glisse(int x,int y,int dy){pt(x,y);ev(EV_ABS,ABS_MT_TRACKING_ID,1);ev(EV_SYN,0,0);for(int i=1;i<6;i++){pt(x,y+dy*i/5);ev(EV_SYN,0,0);ms(10);}ev(EV_ABS,ABS_MT_TRACKING_ID,-1);ev(EV_SYN,0,0);ms(250);}
static void demander(void){char b[200];snprintf(b,sizeof b,"%s/ouvrir",getenv("ML_PAGE"));close(open(b,O_CREAT|O_WRONLY,0644));ms(350);}
static void photo(const char*n){ms(120);void*m=mmap(0,800*1280*4,PROT_READ,MAP_SHARED,drm_fd,0);FILE*f=fopen(n,"w");fwrite(m,4,800*1280,f);fclose(f);munmap(m,800*1280*4);}
static intptr_t host(AEffect*e,int32_t op,int32_t i,intptr_t v,void*p,float o){(void)v;(void)p;if(op==0&&e)e->setParameter(e,i,o);return 2400;}
static AEffect*mk(const char*f){void*h=dlopen(f,RTLD_NOW);AEffect*e=((vst_entry)dlsym(h,"VSTPluginMain"))(host);e->dispatcher(e,effOpen,0,0,0,0);return e;}
static long lire(unsigned char*b){long r=snd_rawmidi_read((void*)1,b,64);return r;}
#define ENVOI(...) do{unsigned char q[]={__VA_ARGS__};memcpy(facade,q,sizeof q);facade_n=sizeof q;}while(0)
static void bphoto(const char*n){ms(120);char*m=mmap(0,4*800*1280*4,PROT_READ,MAP_SHARED,drm_fd,0);FILE*f=fopen(n,"w");fwrite(m+(band_fb-65)*800*1280*4,4,40*480,f);fclose(f);munmap(m,4*800*1280*4);}
int main(void){setvbuf(stdout,0,_IONBF,0);
 if(getenv("FBP"))P=atoi(getenv("FBP"));
 coupe=getenv("COUPE")!=0;refus_commun=getenv("REFUS")!=0;
 sans_couche=getenv("SANS_COUCHE")!=0;
 const char*in=getenv("ML_INPUT");char p[200];snprintf(p,sizeof p,"%s/event0",in);mkfifo(p,0600);doigt=open(p,O_RDWR|O_NONBLOCK);
 drm_fd=memfd_create("drm",0);pthread_t t;pthread_create(&t,0,mpc,0);unsigned char b[64];
 AEffect*ga=mk("./gaia.so"),*dr=mk("./drone.so");mk("./tr.so");ms(3000);
 char l[200],n[80];int x,y,z,w;float v;AEffect*fx[2]={ga,dr};puts("PRET");
 while(fgets(l,sizeof l,stdin)){
  if(sscanf(l,"cc %d %d %d",&x,&y,&z)==3)bt(131,10,x,y,z);
  else if(sscanf(l,"p %d %d %f",&x,&y,&v)==3)fx[x]->setParameter(fx[x],y,v);
  else if(sscanf(l,"lire %d %d",&x,&y)==2){printf("%.3f\n",fx[x]->getParameter(fx[x],y));continue;}
  else if(sscanf(l,"tap %d %d",&x,&y)==2)tap(x,y);
  else if(!strncmp(l,"demander",8))demander();
  else if(sscanf(l,"photo %79s",n)==1)photo(n);
  else if(!strncmp(l,"fin",3))break;
  (void)w;puts("ok");}
 fflush(stdout);_exit(0);}
