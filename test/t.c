#define _GNU_SOURCE
#include "../module/api.h"
#include "../module/vst.h"
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
void bt(int,int,int,int,int); extern int connected[],nconn,caps_in;
static int bad, autos; static AEffect*last;
static intptr_t host(AEffect*e,int32_t op,int32_t i,intptr_t v,void*p,float o){(void)v;(void)p;if(op==audioMasterAutomate){autos++;last=e;e->setParameter(e,i,o);}return 2400;}
#define MS(x) usleep((x)*1000)
#define CK(c) do{int ok=(c);if(!ok)bad++;printf("%s %s\n",ok?"ok   ":"ECHEC",#c);}while(0)
static AEffect*mk(const char*f){void*h=dlopen(f,RTLD_NOW);if(!h){puts(dlerror());return 0;}vst_entry m=(vst_entry)dlsym(h,"VSTPluginMain");AEffect*e=m(host);e->dispatcher(e,effOpen,0,0,0,0);return e;}
static struct ml_row R[2000]; static const struct ml_api*A;
static struct ml_row*cherche(const char*pl,const char*pa,int mpc){int n=A->rows(R,2000);for(int i=0;i<n;i++)if(!strcmp(R[i].plugin,pl)&&!strcmp(R[i].param,pa)&&R[i].mpc==mpc)return R+i;return 0;}
static int nb(int mpc){int n=A->rows(R,2000),k=0;for(int i=0;i<n;i++)k+=R[i].mpc==mpc;return k;}
static float g(AEffect*e,int i){return e->getParameter(e,i);}
static void touche(AEffect*e,int i,float v){MS(450);e->setParameter(e,i,v);MS(160);}
int main(int c,char**v){ (void)v;
 const struct ml_api*(*api)(void)=(const struct ml_api*(*)(void))dlsym(RTLD_DEFAULT,"ml_api"); CK(api&&api()); if(!api||!(A=api()))return 1;
 AEffect*ga=mk("./gaia.so"),*dr=mk("./drone.so"); MS(2600);
 struct ml_dev d[8]; int nd=A->devs(d,8); for(int i=0;i<nd;i++)printf("  %s\n",d[i].name); CK(nd==3&&!strcmp(d[0].name,"nanoKONTROL2")&&!strcmp(d[1].name,"SMC-Mixer"));
 int fac=0;for(int i=0;i<nconn;i++)if(connected[i]==16||connected[i]==129||connected[i]==135||connected[i]==136||!connected[i])fac=1; CK(!fac); CK(caps_in==(2|128));
 if(c>1){ CK(nb(0)==3); CK(cherche("DroneXXL","Cutoff",0)); bt(131,10,2,80,0); MS(150); CK(g(ga,0)==0); bt(131,10,2,80,127); MS(150); CK(g(ga,0)==1.f); printf(bad?"ECHECS\n":"RELECTURE OK\n"); return bad; }
 CK(nb(1)==125); printf("  mpc %d\n",nb(1)); char t[128]; A->project(t,128); printf("  %s\n",t);
 // LEARN : bouton d'abord, puis le parametre ; le dernier touche gagne ; puis le bouton suivant
 struct ml_row m; CK(A->moved(&m)==0); A->learn(1); touche(ga,1,.3f); MS(200); CK(nb(0)==0);          // rien sans bouton
 bt(131,10,2,80,64); MS(150); int s1=A->moved(&m); CK(s1&&m.num==80&&m.id==0); touche(ga,1,.3f); MS(250); CK(nb(0)==1&&cherche("GaiaXXL","Resonance",0));
 touche(ga,0,.3f); MS(250); CK(nb(0)==1&&cherche("GaiaXXL","Cutoff",0)); bt(131,10,2,80,70); MS(150); CK(A->moved(&m)!=s1||m.id); CK(nb(0)==1&&g(ga,0)>.54f&&g(ga,0)<.56f&&A->value(cherche("GaiaXXL","Cutoff",0)->id)==55);
 // le bouton suivant ; un learn de la MPC bouge un autre parametre en meme temps ; un autre potentiometre tremble
 bt(24,10,1,7,50); MS(400); ga->setParameter(ga,2,.9f); bt(131,10,2,81,10); ga->setParameter(ga,2,.8f); MS(350); CK(nb(0)==1);
 for(int i=0;i<6;i++){bt(24,10,1,7,50+(i&1));MS(30);} A->moved(&m); CK(m.num==81);
 touche(dr,1,.7f); MS(250); CK(nb(0)==2&&cherche("DroneXXL","Drive",0)&&cherche("DroneXXL","Drive",0)->num==81);
 // un preset se charge : rien
 bt(131,10,2,90,10); MS(450); for(int i=0;i<6;i++)dr->setParameter(dr,i,.1f); MS(400); CK(nb(0)==2);
 // le meme bouton sur Drone : les deux fiches
 bt(131,10,2,80,20); MS(100); touche(dr,0,.7f); MS(250); CK(nb(0)==3); bt(131,10,2,80,127); MS(200); CK(g(ga,0)==1.f&&g(dr,0)==1.f);
 // encodeur sans fin : trois crans egaux ; signe de vie regulier : une seule fois
 bt(132,10,5,3,1); MS(60); bt(131,10,2,80,60); MS(20); bt(131,10,2,80,127); MS(100); bt(132,10,5,3,1); MS(50); bt(132,10,5,3,1); MS(50); bt(132,10,5,3,1); MS(100); A->moved(&m); CK(m.num==3&&m.ch==5);
 A->learn(0); bt(132,10,2,80,0); MS(150); CK(g(ga,0)==1.f);   // meme CC, autre controleur : rien
 // modes
 uint32_t id=cherche("DroneXXL","Drive",0)->id; A->mode(id); A->mode(id); bt(131,10,2,81,127); MS(150); CK(g(dr,1)==0.f);
 A->mode(id); bt(131,10,2,81,0); bt(131,10,2,81,127); MS(150); CK(g(dr,1)==1.f); bt(131,10,2,81,0); MS(150); CK(g(dr,1)==1.f); bt(131,10,2,81,127); MS(150); CK(g(dr,1)==0.f);
 A->mode(id); bt(131,10,2,81,0); MS(50); dr->setParameter(dr,1,0); for(int i=0;i<10;i++)bt(131,10,2,81,2); MS(200); CK(g(dr,1)>.15f&&g(dr,1)<.16f); for(int i=0;i<5;i++)bt(131,10,2,81,127); MS(150); CK(g(dr,1)<.13f);
 // plugin retire puis recharge
 ga->dispatcher(ga,effClose,0,0,0,0); bt(131,10,2,80,33); MS(200); CK(!cherche("GaiaXXL","Cutoff",0)->live); CK(cherche("DroneXXL","Cutoff",0)->live); ga=mk("./gaia.so"); MS(1400); CK(cherche("GaiaXXL","Cutoff",0)->live); bt(131,10,2,80,0); MS(150); bt(131,10,2,80,127); MS(150); CK(g(ga,0)==1.f);
 // deux copies : la derniere affichee
 AEffect*g2=mk("./gaia.so"); MS(1400); char b[64]; g2->dispatcher(g2,effGetParamDisplay,0,0,b,0); MS(5); bt(131,10,2,80,20); MS(150); CK(g(g2,0)<.2f&&g(ga,0)==1.f); ga->dispatcher(ga,effGetParamDisplay,0,0,b,0); bt(131,10,2,80,40); MS(150); CK(g(ga,0)<.4f&&g(g2,0)<.2f);
 g2->dispatcher(g2,effClose,0,0,0,0);
 // learn MPC attribue au controleur, puis repris
 struct ml_row*r=cherche("6 Jura","VCF Cutoff",1); CK(r&&!strcmp(r->dev,"SMC-Mixer")); r=cherche("3 TR-MPC","S2 Decay",1); CK(r&&!r->dev[0]); CK(A->take(r->id)==-1);
 bt(24,10,13,1,50); MS(150); r=cherche("3 TR-MPC","S2 Decay",1); CK(!strcmp(r->dev,"nanoKONTROL2")); AEffect*tr=mk("./tr.so"); MS(1400); CK(A->take(r->id)==0); CK(cherche("TR-MPC","S2 Decay",0)); bt(24,10,13,1,127); MS(150); CK(g(tr,1)==1.f);
 A->del(cherche("TR-MPC","S2 Decay",0)->id); CK(!cherche("TR-MPC","S2 Decay",0)); MS(500);
 for(int i=0;i<2000;i++)bt(131,10,2,80,i&127); MS(600); CK(g(ga,0)==(float)(1999&127)/127.f);
 printf(bad?"ECHECS %d\n":"TOUT OK\n",bad); return bad; }
