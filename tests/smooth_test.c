/* SPDX-License-Identifier: GPL-3.0-only */
/* (Coracle; from Korakle 0.6.1) clicks: what a player does while it plays (argv s), and every knob swept on a held chord (argv k [engine]):
 * a click is a jump of the 3rd difference far over the 6 ms before and after it */
#include <stddef.h>
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"
static int32_t o[2*CTL]; static float L[44100*70], R[44100*70]; static uint32_t N;
static void run1(void){static uint32_t left;uint32_t i;mix_block(o,CTL);for(i=0;i<CTL&&N<44100u*70u;i++)L[N]=o[2*i],R[N++]=o[2*i+1];left+=CTL;if(left>=1411){left-=1411;fm1_ms+=32;host_ticks+=32000;}}
static void run(uint32_t ms){uint32_t b;for(b=0;b<ms*441u/10u/CTL;b++)run1();}
static void boot(uint32_t s){uint32_t k,i;
 memset(eng_mem,0,sizeof eng_mem);memset(trk,0,sizeof trk);memset(&song,0,sizeof song);memset(gen_rt,0,sizeof gen_rt);memset(&motion,0,sizeof motion);memset(motion_active,0,sizeof motion_active);memset(grr,0,sizeof grr);
 fm1_ms+=1000;ui_power_on();song.g[G_DMODE]=(int16_t)(s%3);song.g[G_RTYPE]=(int16_t)(s%4);for(k=0;k<NTRK;k++){static const uint8_t E[]={0,4,18,8,7,2};set_engine_of(&trk[k],E[k]);apply_preset_to(&trk[k],s+k);trk[k].engine=trk[k].eng_req;grd_default(grd[k],k);trk[k].p[P_REV]=40;trk[k].p[P_DLY]=40;trk[k].p[P_LEVEL]=70;
  for(i=0;i<NSTEP;i++){trk[k].step[i]=trk[k].step[0];trk[k].step[i].time=(i+k)%4?ST_REST:ST_NOTE;trk[k].step[i].n=1;trk[k].step[i].vel=100;trk[k].step[i].hit=0;trk[k].step[i].note[0]=(uint8_t)(48+12*(k>1)+(i*7+k*5)%12);}trk[k].p[P_SLEN]=16;}
 song.master_q12=2048;N=0;run(900);N=0;}
static uint32_t at[64];
static uint32_t count(float *w,uint32_t from,double *worst){uint32_t c=0,last=0,i,j;*worst=0;for(i=from>1000?from:1000;i+1000<N;i++){double d=fabs(w[i]-3*w[i-1]+3*w[i-2]-w[i-3]);if(d<60||i-last<400)continue;double e=1,f=1;for(j=8;j<270;j++){double q=fabs(w[i-j]-3*w[i-j-1]+3*w[i-j-2]-w[i-j-3]);if(q>e)e=q;q=fabs(w[i+j]-3*w[i+j-1]+3*w[i+j-2]-w[i+j-3]);if(q>f)f=q;}if(d>5*e&&d>5*f){if(c<64)at[c]=i;c++;last=i;if(d>*worst)*worst=d;}}return c;}
static uint32_t r1=1; static uint32_t rn(uint32_t n){r1=r1*1664525u+1013904223u;return (r1>>8)%n;}
static const char *SC[]={"as it is","GATE RND +100","SEQUENCE MODE turned","another sound","another engine","BPM swept","STOP, PLAY","MUTE","keys over it","CARTESIUS, x8"};
static void act(uint32_t q){uint32_t k=rn(NTRK);track_t*t=&trk[k];static const uint8_t G[]={GEN_OFF,GEN_CART,GEN_MARBLES},E[]={0,2,4};
 switch(q){case 2:t->p[P_GEN]=G[rn(3)];gen_adopt(t);break;case 3:apply_preset_to(t,rn(ENGINES[t->eng_req]->npresets));t->p[P_LEVEL]=70;break;case 4:set_engine_of(t,E[rn(3)]);apply_preset_to(t,rn(4));t->p[P_LEVEL]=70;break;
 case 5:song.g[G_BPM]=(int16_t)(60+rn(80));break;case 6:transport_req=song.playing?2:1;break;case 7:t->p[P_MUTE]^=1;break;case 8:trk_note_on(t,48+rn(30),100);break;}}
int main(int ac,char**av){uint32_t i,q,n;double w,w2;
 if(av[1][0]=='s'){for(q=0;q<sizeof SC/sizeof*SC;q++){uint32_t c=0,pal;double top=0;for(pal=1;pal<5;pal++){boot(pal);for(i=0;i<NTRK;i++){if(q==1)grd[i][GV_GRND]=100;if(q==9)trk[i].p[P_GEN]=GEN_CART,grd[i][GV_RAT]=8,grd[i][GV_GATE+1]=100;}transport_req=1;for(n=0;n<40;n++){run(500);act(q);}uint32_t a=count(L,0,&w);c+=a;if(w>top)top=w;}
   printf("%-24s %u clicks in 80 s, worst %.0f\n",SC[q],c,top);fflush(stdout);}return 0;}
 {static const uint8_t E[]={0,2,4,7,8,9};uint32_t e;for(e=0;e<NENGINES;e++){if(ac>2&&atoi(av[2])!=(int)e)continue;const engine_t*en=ENGINES[e];if(drum_engine(e)||en->oneshot||!en->npresets||!eng_ok(e))continue;
  for(uint32_t id=0;id<P_COUNT+(e?0:G_COUNT);id++){int g=id>=P_COUNT;uint32_t x=g?id-P_COUNT:id;const param_desc_t*d;if(!g&&(x>=P_G0&&x<=P_G23))continue;
   boot(1);song.playing=0;transport_req=0;set_engine_of(&trk[1],e);apply_preset_to(&trk[1],0);run(200);trk[1].p[P_ATK]=0;trk[1].p[P_SUS]=127;d=g?&GP[x]:param_desc_of(e,x);if(!d||d->max<=d->min||!d->label||d->label[0]=='-')continue;
   if(g&&(x==G_SLOT||x==G_LOAD||x==G_SAVE))continue;
   trk[1].p[P_DLY]=trk[1].p[P_REV]=60;trk_note_on(&trk[1],48,100);trk_note_on(&trk[1],55,100);run(1200);int16_t*v=g?&song.g[x]:&trk[1].p[x];int v0=*v;uint32_t from=N;
   for(n=0;n<60;n++){int span=d->max-d->min;int st=span>20?span/20:1;static int dir;if(!n)dir=v0>(d->max+d->min)/2?-1:1;int nv=*v+dir*st;if(nv>d->max||nv<d->min){dir=-dir;nv=clamp(nv,d->min,d->max);}if(!getenv("STILL"))*v=(int16_t)nv;run(30);}
   uint32_t c=count(L,from,&w),c2=count(R,from,&w2);if(c2>c)c=c2,w=w2;if(c)printf("%-9s %s %-9s #%u: %u clicks in 60 steps, worst %.0f\n",en->name,g?"GLOBAL":"      ",d->label,x,c,w>w2?w:w2);fflush(stdout);}}}
 return 0;}
