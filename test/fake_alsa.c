// Faux sequenceur : clients fixes, evenements par bt().
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
typedef struct { unsigned char b[28]; } ev;
static int pp[2]; static ev Q[4096], E; static volatile int qn, qk;
static const struct { int c, p, type, pid; const char *cn, *pn; unsigned cap; } P[] = {
 {0,0,2,0,"System","Timer",33},{16,1,2,0,"MPC LIVE III","MPC LIVE III Private",99},{129,19,1,-1,"MPC 3","SMC-Mixer Bluetooth",66},
 {131,0,1,7,"SMC-Mixer Bluetooth","SMC-Mixer Bluetooth",99},{132,0,1,7,"Abracadabja16","Abracadabja16 Bluetooth",99},{135,0,1,-1,"StepRunner-8","MIDI Out",33},{136,0,1,9,"Autre","out",33},{24,0,2,0,"nanoKONTROL2","nanoKONTROL2 MIDI 1",99} };
enum { NP = 8 }; int connected[64], nconn; int caps_in;
typedef struct { int c, p; } info;
static int W(int c){for(int k=0;k<NP;k++)if(P[k].c==c)return k;return 0;}
int snd_seq_open(void**s,const char*n,int a,int b){(void)n;(void)a;(void)b;*s=(void*)3;return pipe(pp);}
int snd_seq_set_client_name(void*s,const char*n){(void)s;(void)n;return 0;}
int snd_seq_create_simple_port(void*s,const char*n,unsigned a,unsigned b){(void)s;(void)n;(void)b;caps_in=a;return 0;}
int snd_seq_client_id(void*s){(void)s;return 130;}
int snd_seq_poll_descriptors(void*s,struct pollfd*p,unsigned n,short e){(void)s;(void)n;p->fd=pp[0];p->events=e;return 1;}
int snd_seq_event_input(void*s,ev**e){(void)s;if(qk>=qn)return -11;char c;if(read(pp[0],&c,1)<1)return -11;E=Q[qk++];*e=&E;return 28;}
int snd_seq_connect_from(void*s,int a,int c,int p){(void)s;(void)a;(void)p;for(int i=0;i<nconn;i++)if(connected[i]==c)return -16;connected[nconn++]=c;return 0;}
int snd_seq_client_info_malloc(void**i){*i=calloc(1,sizeof(info));return 0;} void snd_seq_client_info_free(void*i){free(i);}
void snd_seq_client_info_set_client(info*i,int c){i->c=c;} int snd_seq_client_info_get_client(info*i){return i->c;}
const char*snd_seq_client_info_get_name(info*i){return P[W(i->c)].cn;} int snd_seq_client_info_get_type(info*i){return P[W(i->c)].type;}
int snd_seq_client_info_get_pid(info*i){int p=P[W(i->c)].pid;return p<0?getpid():p;} int snd_seq_client_info_get_card(info*i){(void)i;return -1;}
int snd_seq_query_next_client(void*s,info*i){(void)s;int b=999;for(int k=0;k<NP;k++)if(P[k].c>i->c&&P[k].c<b)b=P[k].c;if(b==999)return -2;i->c=b;return 0;}
int snd_seq_port_info_malloc(void**i){return snd_seq_client_info_malloc(i);} void snd_seq_port_info_free(void*i){free(i);}
void snd_seq_port_info_set_client(info*i,int c){i->c=c;} void snd_seq_port_info_set_port(info*i,int p){i->p=p;} int snd_seq_port_info_get_port(info*i){return i->p;}
const char*snd_seq_port_info_get_name(info*i){return P[W(i->c)].pn;} unsigned snd_seq_port_info_get_capability(info*i){return P[W(i->c)].cap;}
int snd_seq_query_next_port(void*s,info*i){(void)s;int k=W(i->c);if(i->p>=P[k].p)return -2;i->p=P[k].p;return 0;}
void bt(int c,int type,int ch,int num,int val){ev x;memset(&x,0,28);x.b[0]=type;x.b[12]=c;x.b[16]=ch-1;if(type>=10){memcpy(x.b+20,&num,4);memcpy(x.b+24,&val,4);}else{x.b[17]=num;x.b[18]=val;}Q[qn]=x;__sync_synchronize();qn++;if(write(pp[1],"e",1)<0)abort();}
