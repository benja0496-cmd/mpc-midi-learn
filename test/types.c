#define _GNU_SOURCE
#include "../module/api.h"
#include "../module/vst.h"
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
void bt(int,int,int,int,int);
static int bad; static const struct ml_api*A; static struct ml_row R[2000];
static intptr_t host(AEffect*e,int32_t op,int32_t i,intptr_t v,void*p,float o){(void)v;(void)p;if(op==0&&e)e->setParameter(e,i,o);return 2400;}
#define MS(x) usleep((x)*1000)
#define CK(c) do{int ok=(c);if(!ok)bad++;printf("%s %s\n",ok?"ok   ":"ECHEC",#c);}while(0)
static struct ml_row*L(int num){int n=A->rows(R,2000);for(int i=0;i<n;i++)if(!R[i].mpc&&R[i].num==num&&R[i].ch==9)return R+i;return 0;}
static AEffect*D;
static void envoi(int num,const int*v,int n,int ms){for(int i=0;i<n;i++){bt(131,10,9,num,v[i]);MS(ms);}}
#define E(num,ms,...) do{int v[]={__VA_ARGS__};envoi(num,v,sizeof v/sizeof*v,ms);}while(0)
static void relie(int p){MS(450);D->setParameter(D,p,.5f);MS(350);}
int main(int c,char**v){(void)v; A=((const struct ml_api*(*)(void))dlsym(RTLD_DEFAULT,"ml_api"))(); void*h=dlopen("./crans.so",RTLD_NOW); D=((vst_entry)dlsym(h,"VSTPluginMain"))(host); D->dispatcher(D,effOpen,0,0,0,0); MS(2500);
 if(c>1){CK(L(1)->genre==MK_ENC2&&L(1)->mode==ML_RELATIF);CK(L(5)->genre==MK_BOUTON&&L(5)->mode==ML_BASCULE);D->setParameter(D,1,.5f);bt(131,10,9,1,1);MS(150);CK(fabsf(D->getParameter(D,1)-.5f-1/127.f)<.001f);puts(bad?"ECHECS":"RELECTURE TYPES OK");return bad;}
 A->learn(1);
 E(1,60,1,1,1,1,1); relie(1); CK(L(1)&&L(1)->genre==MK_ENC2&&L(1)->mode==ML_RELATIF&&L(1)->autom); float a=D->getParameter(D,1); E(1,40,1,1,1,127,127,2); MS(100); CK(fabsf(D->getParameter(D,1)-a-3/127.f)<.002f);
 E(2,60,1,1,1,1); E(2,60,65,65,65); relie(2); CK(L(2)->genre==MK_ENCS&&L(2)->mode==ML_RELATIF); a=D->getParameter(D,2); E(2,40,65,65,66,1); MS(100); CK(fabsf(D->getParameter(D,2)-a+3/127.f)<.002f);
 E(3,60,65,65,65,65); relie(3); CK(L(3)->genre==MK_ENC64&&L(3)->mode==ML_RELATIF); a=D->getParameter(D,3); E(3,40,65,65,63,63,63,62); MS(100); CK(fabsf(D->getParameter(D,3)-a+3/127.f)<.002f);
 E(6,60,65,65,65,65); E(6,60,1,1,1); relie(3); CK(L(6)->genre==MK_ENCS);
 for(int i=20;i<90;i+=3){bt(131,10,9,4,i);MS(15);} relie(4); CK(L(4)->genre==MK_POT&&L(4)->mode==ML_DIRECT); E(4,40,63,64,65,64,63); MS(80); CK(L(4)->genre==MK_POT); for(int i=0;i<20;i++){bt(131,10,9,4,i);MS(10);} MS(80); CK(L(4)->genre==MK_POT&&fabsf(D->getParameter(D,4)-19/127.f)<.001f);
 E(5,120,127,0); relie(5); CK(L(5)->genre==MK_BOUTON&&L(5)->mode==ML_BASCULE); D->setParameter(D,5,0); E(5,120,127,0); CK(D->getParameter(D,5)==1.f); E(5,120,127,0); CK(D->getParameter(D,5)==0.f);
 E(7,600,127,0,127); relie(6); CK(L(7)->genre==MK_BOUTON&&L(7)->mode==ML_DIRECT); E(7,600,0); CK(D->getParameter(D,6)==0.f); E(7,600,127); CK(D->getParameter(D,6)==1.f);   // il garde son etat lui-meme
 E(8,60,1,1,1,1,1); relie(0); D->setParameter(D,0,0); MS(100); for(int i=0;i<30;i++){bt(131,10,9,8,1);MS(5);} MS(100); CK(D->getParameter(D,0)>.3f&&D->getParameter(D,0)<.35f); for(int i=0;i<110;i++){bt(131,10,9,8,1);MS(3);} MS(100); CK(D->getParameter(D,0)==1.f);   // parametre a 4 crans
 bt(131,10,9,10,1); relie(2); D->setParameter(D,2,.5f); MS(100); CK(L(10)->mode==ML_DIRECT); E(10,60,1); CK(D->getParameter(D,2)==.5f); E(10,60,1,1,1); CK(L(10)->mode==ML_RELATIF&&D->getParameter(D,2)>=.5f&&D->getParameter(D,2)<.54f);   // jamais de saut a 0
 uint32_t id=L(1)->id; A->mode(id); CK(!L(1)->autom&&L(1)->mode==ML_DIRECT); A->mode(id);A->mode(id);A->mode(id);A->mode(id); CK(L(1)->autom&&L(1)->mode==ML_RELATIF);
 MS(600); puts(bad?"ECHECS":"TYPES OK"); return bad; }
