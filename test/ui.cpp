// Joue un utilisateur devant l'ecran, avec le vrai module ; ecrit l'etat des parametres pour rendu.py.
#include "../plugin/src/ids.h"
#include "../module/api.h"
#include "../module/vst.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <dlfcn.h>
#include <string>
#include <unistd.h>
extern "C" void bt(int,int,int,int,int);
static int bad; static AEffect* U;
static intptr_t host(AEffect*e,int32_t op,int32_t i,intptr_t,void*,float o){ if(op==audioMasterAutomate&&e)e->setParameter(e,i,o); return 2400; }
static AEffect* mk(const char*f){void*h=dlopen(f,RTLD_NOW);if(!h){puts(dlerror());_exit(1);}auto m=(vst_entry)dlsym(h,"VSTPluginMain");AEffect*e=m(host);e->dispatcher(e,effOpen,0,0,0,0);return e;}
static void ms(int x){usleep(x*1000);}
static std::string T(int i){char b[256]={0};U->dispatcher(U,effGetParamDisplay,P_TEXT+i,0,b,0);return b;}
static int V(int p,int n){return (int)lroundf(U->getParameter(U,p)*(n-1));}
static void tap(int a,bool deux=true){U->setParameter(U,P_ACTION,(float)a/NACT);if(deux){ms(60);U->setParameter(U,P_ACTION,(float)a/NACT);}ms(330);}
static void photo(const char*n){ms(150);FILE*f=fopen(n,"w");for(int i=0;i<U->numParams;i++){char b[256]={0};U->dispatcher(U,effGetParamDisplay,i,0,b,0);fprintf(f,"%.6f\t%s\n",U->getParameter(U,i),b);}fclose(f);}
#define CK(c) do{bool k=(c);if(!k)bad++;printf("%s %s\n",k?"ok   ":"ECHEC",#c);}while(0)
static std::string L(int r,int c){return T(T_ROW+r*NCOL+c);}
int main(int c,char**v){
 U=mk(v[1]);
 if(c>2){ms(1500);CK(V(P_STATUT,NETAT)==0);photo("absent.txt");U->dispatcher(U,effClose,0,0,0,0);puts(bad?"ECHECS":"SANS MODULE OK");return bad;}
 AEffect*ga=mk("./gaia.so"),*dr=mk("./drone.so"),*tr=mk("./tr.so"); (void)tr; ms(3000);
 CK(V(P_STATUT,NETAT)==1); CK(T(T_ALLN)=="125"); CK(T(T_NAME)=="nanoKONTROL2"&&T(T_NAME+3)=="Non attribués"); CK(V(P_ALL,2)==1); photo("1.txt"); CK(T(T_MPC)=="MPC"&&L(0,5)==" ");
 // identifier : bouger des commandes attribue les learns MPC
 for(int n=0;n<82;n++)bt(131,10,2,n,1); for(int n=0;n<28;n++)bt(24,10,13,n,1); for(int n=100;n<110;n++)bt(132,10,12,n,1); for(int n=29;n<110;n++)bt(132,10,16,n,1); ms(900);
 tap(A_TAB+2); CK(V(P_TAB,NTAB)==2); CK(L(0,0)!=L(1,0)&&L(0,4)==L(1,4)); photo("2.txt");
 tap(A_ROW+1); CK(V(P_SEL,NROW+1)==1&&V(P_KIND,3)==2); photo("3.txt"); printf("  %s\n",T(T_INFO1).c_str());
 tap(A_DEV+1); CK(V(P_ALL,2)==0); CK(T(T_COUNT+1)==T(T_TABN)); photo("4.txt");
 // sans LEARN : le bouton bouge est choisi, dans la liste
 tap(A_ALL); bt(131,10,2,81,1); ms(100); bt(131,10,2,81,60); ms(400); int n=V(P_SEL,NROW+1); CK(n<NROW&&L(n,1)=="CC 81"&&L(n,4)=="VCF Cutoff"); photo("5.txt");
 bt(24,10,13,1,90); ms(400); n=V(P_SEL,NROW+1); CK(n<NROW&&L(n,4)=="S2 Decay"&&L(n,0)=="nanoKONTROL2");
 bt(131,10,2,120,90); ms(400); n=V(P_SEL,NROW+1); CK(n<NROW&&L(n,1)=="CC 120"&&L(n,3)=="libre"&&T(T_ALLN)=="125"&&V(P_KIND,3)==0); printf("  %s\n",T(T_INFO1).c_str());
 // LEARN : ce bouton reste choisi
 tap(A_LEARN); CK(V(P_LEARN,2)==1); n=V(P_SEL,NROW+1); CK(n<NROW&&L(n,3)=="à relier…"); printf("  %s | %s\n",T(T_INFO1).c_str(),T(T_INFO2).c_str()); photo("6.txt"); ms(300);
 ga->setParameter(ga,1,.4f); ms(500); n=V(P_SEL,NROW+1); CK(n<NROW&&L(n,4)=="Resonance"); ga->setParameter(ga,0,.4f); ms(500); n=V(P_SEL,NROW+1); CK(n<NROW&&L(n,4)=="Cutoff"&&L(n,3)=="GaiaXXL"&&L(n,5)=="Direct"); printf("  %s | %s\n",T(T_INFO1).c_str(),T(T_INFO2).c_str());
 bt(131,10,2,121,50); ms(400); n=V(P_SEL,NROW+1); CK(n<NROW&&L(n,1)=="CC 121"); ms(300); dr->setParameter(dr,0,.4f); ms(500); tap(A_LEARN); CK(V(P_LEARN,2)==0);
 n=V(P_SEL,NROW+1); CK(n<NROW&&L(n,3)=="DroneXXL"&&L(n,6)==" "); CK(V(P_KIND,3)==1); bt(131,10,2,121,96); ms(400); printf("  %s\n",T(T_INFO1).c_str()); CK(T(T_INFO1).find("76 %")!=std::string::npos);
 for(int i=0;i<5;i++){bt(132,10,7,40,1);ms(50);} tap(A_LEARN); CK(T(T_INFO1).find("(encodeur)")!=std::string::npos); ms(300); dr->setParameter(dr,1,.4f); ms(500); tap(A_LEARN); n=V(P_SEL,NROW+1); CK(n<NROW&&L(n,5)=="Relatif"); bt(132,10,7,40,1); ms(300); printf("  %s\n",T(T_INFO1).c_str()); photo("8.txt"); tap(A_DEL); bt(131,10,2,121,20); ms(400);
 tap(A_MODE); tap(A_MODE); n=V(P_SEL,NROW+1); CK(L(n,5)=="Inversé"); tap(A_DEL); ms(200); CK(T(T_ALLN)=="126");
 // fenetre des doublons : deux boutons sur le meme parametre, on en supprime un
 tap(A_ALL); for(int k=0;k<2;k++){bt(131,10,2,110+k,5);ms(60);bt(131,10,2,110+k,60);ms(200);tap(A_LEARN);ms(300);dr->setParameter(dr,3,.2f+k*.1f);ms(500);tap(A_LEARN);}
 tap(A_ALL); tap(A_TAB+0); bt(131,10,2,110,90); ms(400); n=V(P_SEL,NROW+1); CK(n<NROW&&L(n,6)=="2 commandes"); tap(A_DUP+n); CK(V(P_WIN,2)==1);
 {auto W=[](int r,int c){return T(T_WROW+r*NWCOL+c);}; printf("  %s | %s\n",T(T_WTITLE).c_str(),T(T_WINFO).c_str()); CK(W(0,1)=="CC 110"&&W(1,1)=="CC 111"&&W(2,1)==" "&&V(P_WB,4)==1&&V(P_WSEL,NWIN+1)==0);
 bt(131,10,2,111,90); ms(400); CK(V(P_WSEL,NWIN+1)==1); std::string av=T(T_ALLN); tap(A_WDEL+1); CK(V(P_WB+1,4)==2&&T(T_ALLN)==av); photo("9.txt"); ms(4200); CK(V(P_WB+1,4)==1); tap(A_WDEL+1); tap(A_WDEL+1); ms(200); CK(std::stoi(T(T_ALLN))==std::stoi(av)-1&&W(1,1)==" "&&W(0,1)=="CC 110"); printf("  %s | %s\n",T(T_WTITLE).c_str(),T(T_WINFO).c_str());
 tap(A_CLOSE); CK(V(P_WIN,2)==0); tap(A_TAB+1); n=0; tap(A_DUP+n); CK(V(P_WIN,2)==1&&V(P_WB,4)==3); tap(A_WDEL); CK(V(P_WB,4)==3); photo("10.txt"); printf("  %s | %s\n",T(T_WTITLE).c_str(),T(T_WINFO).c_str()); tap(A_CLOSE);}
 // langue
 CK(T(T_NAME+3)=="Non attribués"&&V(P_LANG,2)==0); tap(A_LANG); CK(V(P_LANG,2)==1&&T(T_NAME+3)=="Unassigned"); photo("en.txt"); tap(A_LANG); CK(V(P_LANG,2)==0);
 // reprendre
 tap(A_DEV+0); tap(A_TAB+0); bool vu=false; for(int p=0;p<6&&!vu;p++){for(int r=0;r<NROW;r++)if(L(r,4)=="S2 Decay"){tap(A_ROW+r);vu=true;break;} if(!vu)tap(A_NEXT);} CK(vu); tap(A_TAKE); ms(200);
 tap(A_TAB+1); { bool a=false,b=false; for(int p=0;p<4;p++){for(int r=0;r<NROW;r++){a|=L(r,6)=="aussi MPC";b|=L(r,6)=="repris";} if(!(a&&b))tap(A_NEXT);} CK(a&&b);} photo("7.txt");
 ga->dispatcher(ga,effClose,0,0,0,0); ms(500); tap(A_ALL); tap(A_TAB+3); CK(L(0,4)=="Vide"); tap(A_TAB+0);
 void*ch=0; intptr_t k=U->dispatcher(U,effGetChunk,0,0,&ch,0); std::string s((char*)ch,k); U->dispatcher(U,effSetChunk,0,k,(void*)s.data(),0); ms(900); CK(V(P_STATUT,NETAT)==1&&T(T_ALLN)!="0");
 U->dispatcher(U,effClose,0,0,0,0); puts(bad?"ECHECS":"ECRAN OK"); return bad; }
