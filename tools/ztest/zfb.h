/* zfb.h — base comum das telas do Z-Watcher (zhw, zcfg, zgate): framebuffer,
 * desenho com antialias, toque calibrado, teclas e texto (digitos e mono). */
#ifndef ZFB_H
#define ZFB_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <time.h>

#define SW 1024
#define SH 600
#ifndef SHARE
#define SHARE "/usr/share/ztest/"
#endif
#define VIB "/sys/class/timed_output/vibrator/enable"

static unsigned char *fb,*bg; static int stride;
static void blend(int x,int y,int r,int g,int b,double a){
  if(x<0||y<0||x>=SW||y>=SH||a<=0)return; if(a>1)a=1;
  unsigned char*p=fb+y*stride+x*4; p[0]+= (b-p[0])*a; p[1]+=(g-p[1])*a; p[2]+=(r-p[2])*a; }
static void disc(double cx,double cy,double rad,int r,int g,int b){
  for(int y=(int)(cy-rad-1);y<=(int)(cy+rad+1);y++) for(int x=(int)(cx-rad-1);x<=(int)(cx+rad+1);x++)
    blend(x,y,r,g,b,rad+0.5-hypot(x-cx,y-cy)); }
static void line(double x0,double y0,double x1,double y1,double w,int r,int g,int b){
  double dx=x1-x0,dy=y1-y0; int n=(int)(hypot(dx,dy)/1.2)+1; for(int i=0;i<=n;i++) disc(x0+dx*i/n,y0+dy*i/n,w,r,g,b); }
static void fill(int r,int g,int b){ for(int y=0;y<SH;y++){unsigned char*p=fb+y*stride; for(int x=0;x<SW;x++){p[x*4]=b;p[x*4+1]=g;p[x*4+2]=r;p[x*4+3]=0;}} }
static int loadbg(const char*name){
  char path[128]; snprintf(path,sizeof path,SHARE "%s",name); FILE*f=fopen(path,"rb"); if(!f){perror(path);return -1;}
  size_t n=fread(bg,1,SW*SH*4,f); fclose(f); if(n!=SW*SH*4)return -1;
  for(int y=0;y<SH;y++) memcpy(fb+y*stride,bg+y*SW*4,SW*4); return 0; }
/* bloco chanfrado (c=14) com veu colorido + borda; ok=1 poe o selo de check */
static void tile(int x0,int y0,int w,int h,int r,int g,int b,int ok){
  const int c=14;
  for(int y=y0;y<y0+h;y++) for(int x=x0;x<x0+w;x++){
    int dx=x-x0,dy=y-y0,ex=x0+w-1-x,ey=y0+h-1-y;
    int m=dx<dy?dx:dy; if(ex<m)m=ex; if(ey<m)m=ey;               /* distancia a borda reta */
    int cd[4]={dx+dy,ex+dy,ex+ey,dx+ey}; int k=cd[0]; for(int i=1;i<4;i++) if(cd[i]<k)k=cd[i];
    double dc=(k-c)/1.41421;                                         /* distancia ao corte do canto */
    if(dc< -0.5) continue;
    double edge=m<dc?m:dc;
    blend(x,y,r,g,b, edge<3 ? 0.95 : 0.16);
  }
  if(ok){ double cx=x0+w-26,cy=y0+24; disc(cx,cy,12,r,g,b);
    line(cx-6,cy,cx-2,cy+5,1.6,11,12,18); line(cx-2,cy+5,cx+6,cy-5,1.6,11,12,18); }
}

/* ---- entrada ---- */
static double A[3],B[3];
static int loadcal(void){ FILE*f=fopen("/etc/touch.conf","r"); if(!f)return -1; char l[160]; int n=0;
  while(fgets(l,sizeof l,f)){ if(l[0]=='A')n+=sscanf(l+1,"%lf %lf %lf",&A[0],&A[1],&A[2]); else if(l[0]=='B')n+=sscanf(l+1,"%lf %lf %lf",&B[0],&B[1],&B[2]); }
  fclose(f); return n==6?0:-1; }
#define NFD 4
static int fds[NFD]; static const char*dev[NFD]={"/dev/input/event0","/dev/input/event1","/dev/input/event2","/dev/input/event8"};
static int tid=-1,trx,try_,tdown=0;
/* espera um evento util. retorna: 1=toque solto (em *sx,*sy) | 2=tecla pressionada (*code) | 0=timeout */
static int wait_ev(int secs,double*sx,double*sy,int*code){
  for(;;){
    fd_set s; FD_ZERO(&s); int mx=0; for(int i=0;i<NFD;i++) if(fds[i]>=0){FD_SET(fds[i],&s); if(fds[i]>mx)mx=fds[i];}
    struct timeval tv={secs,0}; if(select(mx+1,&s,0,0,&tv)<=0) return 0;
    for(int i=0;i<NFD;i++){ if(fds[i]<0||!FD_ISSET(fds[i],&s)) continue;
      struct input_event ev; if(read(fds[i],&ev,sizeof ev)!=sizeof ev) continue;
      if(ev.type==EV_KEY && ev.code!=BTN_TOUCH && ev.code!=BTN_TOOL_FINGER){
        printf("tecla dev=%s code=%d val=%d\n",dev[i],ev.code,ev.value); fflush(stdout);
        if(ev.value==1){ *code=ev.code; return 2; } continue; }
      if(i==0 && ev.type==EV_ABS){
        if(ev.code==ABS_MT_TRACKING_ID){ if(ev.value>=0){tid=ev.value;tdown=1;} else if(tdown){ tdown=0;
            *sx=A[0]*trx+A[1]*try_+A[2]; *sy=B[0]*trx+B[1]*try_+B[2]; return 1; } }
        else if(ev.code==ABS_MT_POSITION_X && tdown) trx=ev.value;
        else if(ev.code==ABS_MT_POSITION_Y && tdown) try_=ev.value;
      }
    }
  }
}
static int in(double x,double y,int x0,int y0,int w,int h){ return x>=x0&&x<x0+w&&y>=y0&&y<y0+h; }
static int is_sair(double x,double y){ return in(x,y,808,524,200,60); }
static void vib(int ms){ FILE*f=fopen(VIB,"w"); if(f){fprintf(f,"%d",ms);fclose(f);} }
/* ---- texto: atlas de digitos (Space Grotesk, alfa 8 bits) ---- */
static const char CS[]="0123456789-.d ";            /* d = grau */
static unsigned char *g44,*g22;
static unsigned char* loada8(const char*name,int sz){ char p[128]; snprintf(p,sizeof p,SHARE "%s",name);
  FILE*f=fopen(p,"rb"); if(!f){perror(p);return 0;} unsigned char*b=malloc(sz); if(fread(b,1,sz,f)!=(size_t)sz){fclose(f);return 0;} fclose(f); return b; }
static int strw(const char*s,int big){ return (int)strlen(s)*(big?30:15); }
static void drawstr(int x,int y,const char*s,int big,int r,int g,int b){
  int cw=big?30:15,ch=big?52:26; unsigned char*at=big?g44:g22; if(!at)return;
  for(;*s;s++,x+=cw){ const char*q=strchr(CS,*s); if(!q)continue; int gi=q-CS; unsigned char*gl=at+gi*cw*ch;
    for(int yy=0;yy<ch;yy++) for(int xx=0;xx<cw;xx++){ int a=gl[yy*cw+xx]; if(a) blend(x+xx,y+yy,r,g,b,a/255.0); } }
}
static void restore(int x0,int y0,int w,int h){ for(int y=y0;y<y0+h;y++){ if(y<0||y>=SH)continue; int xs=x0<0?0:x0, xe=x0+w>SW?SW:x0+w; if(xe>xs) memcpy(fb+y*stride+xs*4,bg+(y*SW+xs)*4,(xe-xs)*4);} }
static void bar(int x0,int y0,int w,int h,double f,int r,int g,int b){ if(f<0)f=0; if(f>1)f=1; int n=(int)(w*f);
  for(int y=y0;y<y0+h;y++) for(int x=x0;x<x0+n;x++) blend(x,y,r,g,b,1); }
static long rdint(const char*path){ char s[64]={0}; FILE*f=fopen(path,"r"); if(!f)return -1; if(!fgets(s,sizeof s,f)){fclose(f);return -1;} fclose(f);
  char*p=s; while(*p && !(*p=='-'||(*p>='0'&&*p<='9'))) p++; return *p?strtol(p,0,10):-1; }
static void wr(const char*path,const char*v){ FILE*f=fopen(path,"w"); if(f){fputs(v,f);fclose(f);} }

/* ---- fonte mono (IBM Plex Mono 22px, celula 14x30, alfa 8 bits): ASCII 32-126 + acentos ---- */
static const char *MONO_X[]={"á","â","ã","à","ç","é","ê","í","ó","ô","õ","ú","Á","É","Í","Ó","Ú","Ç","°"};
static unsigned char *gm;
#define MW 14
#define MH 30
/* devolve o indice do glifo e avanca *s (UTF-8 basico) */
static int mono_idx(const char **s){ unsigned char c=(unsigned char)**s;
  if(c<0x80){ (*s)++; return (c>=32&&c<127)?c-32:-1; }
  for(int i=0;i<19;i++){ size_t n=strlen(MONO_X[i]); if(!strncmp(*s,MONO_X[i],n)){ *s+=n; return 95+i; } }
  (*s)++; while((**s&0xC0)==0x80)(*s)++; return -1; }
static int monow(const char*s){ int n=0; while(*s){ mono_idx(&s); n++; } return n*MW; }
static void drawmono(int x,int y,const char*s,int r,int g,int b){ if(!gm)return;
  while(*s){ int gi=mono_idx(&s); if(gi>=0){ unsigned char*gl=gm+gi*MW*MH;
      for(int yy=0;yy<MH;yy++) for(int xx=0;xx<MW;xx++){ int a=gl[yy*MW+xx]; if(a) blend(x+xx,y+yy,r,g,b,a/255.0);} }
    x+=MW; } }

/* ---- fb e entrada ---- */
#ifdef ZFB_HOST
/* render no host (revisao de tela): fb em memoria, stride 4096 */
static int fb_open(void){ stride=SW*4; fb=calloc(1,(size_t)stride*SH); bg=malloc(SW*SH*4); return fb&&bg?0:-1; }
#else
static int fb_open(void){ int ffd=open("/dev/fb0",O_RDWR); if(ffd<0){perror("fb0");return -1;}
  struct fb_var_screeninfo v; struct fb_fix_screeninfo fx;
  ioctl(ffd,FBIOGET_VSCREENINFO,&v); ioctl(ffd,FBIOGET_FSCREENINFO,&fx); stride=fx.line_length;
  if(v.yoffset){ v.yoffset=0; ioctl(ffd,FBIOPAN_DISPLAY,&v); }
  fb=mmap(0,fx.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,ffd,0); if(fb==MAP_FAILED){perror("mmap");return -1;}
  bg=malloc(SW*SH*4); return 0; }
#endif
/* posicao atual do slot 0 (EVIOCGMTSLOTS): o kernel so reenvia X/Y que mudaram; sem isto um zgate
 * recem-aberto usa (0,0) e o primeiro toque repetido cai fora da zona. */
static void seed_touch(int fd){ int k,v[11];
  for(k=0;k<2;k++){ memset(v,0,sizeof v); v[0]=k?ABS_MT_POSITION_Y:ABS_MT_POSITION_X;
    if(ioctl(fd,EVIOCGMTSLOTS(sizeof v),v)<0) return;
    if(k) try_=v[1]; else trx=v[1]; } }
/* mask: quais de dev[] abrir (bit i). grab=1 -> EVIOCGRAB */
static void input_open(int mask,int grab){ tdown=0;
  for(int i=0;i<NFD;i++){ fds[i]=-1; if(!(mask&(1<<i))) continue;
    fds[i]=open(dev[i],O_RDONLY|O_NONBLOCK); if(fds[i]>=0 && grab) ioctl(fds[i],EVIOCGRAB,1); }
  if(fds[0]>=0) seed_touch(fds[0]); }
static void input_close(void){ for(int i=0;i<NFD;i++) if(fds[i]>=0){ ioctl(fds[i],EVIOCGRAB,0); close(fds[i]); fds[i]=-1; } }
#endif
