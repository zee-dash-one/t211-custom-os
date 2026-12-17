/* zhw — testes de hardware do Z-Watcher: vibra | botoes | tela
 * usa a calibracao do touch (/etc/touch.conf). Sai por SAIR (toque) ou inatividade.
 * botoes: faz EVIOCGRAB em todos os teclados -> o Power fica desarmado durante o teste. */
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
#define SHARE "/usr/share/ztest/"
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

static int t_vibra(void){
  loadbg("hw_vibra.raw"); double x,y; int code;
  for(;;){ int e=wait_ev(90,&x,&y,&code); if(!e) return 0; if(e!=1) continue;
    if(is_sair(x,y)) return 0;
    for(int i=0;i<3;i++) if(in(x,y,72+i*300,200,280,150)){
      tile(72+i*300,200,280,150,182,164,236,0);
      if(i==0){vib(100);usleep(150000);} else if(i==1){vib(600);usleep(650000);}
      else for(int k=0;k<3;k++){vib(150);usleep(330000);}
      printf("vibrou %s\n",i==0?"curto":i==1?"longo":"pulsos"); fflush(stdout);
      loadbg("hw_vibra.raw"); } }
}
static int t_botoes(void){
  /* POWER, VOL+, VOL-, HOME, MENU, VOLTAR */
  static const int keys[6][3]={{KEY_POWER,0,0},{KEY_VOLUMEUP,0,0},{KEY_VOLUMEDOWN,0,0},{KEY_HOME,KEY_HOMEPAGE,0},{KEY_MENU,139,0},{KEY_BACK,0,0}};
  int done[6]={0}; loadbg("hw_botoes.raw"); double x,y; int code;
  for(;;){ int e=wait_ev(90,&x,&y,&code); if(!e) break;
    if(e==1 && is_sair(x,y)) break;
    if(e==2){ int hit=-1; for(int i=0;i<6;i++) for(int j=0;j<3;j++) if(keys[i][j] && keys[i][j]==code) hit=i;
      if(hit<0){ printf("tecla nao mapeada code=%d\n",code); fflush(stdout); continue; }
      done[hit]=1; tile(72+(hit%3)*300,170+(hit/3)*130,280,110,117,196,183,1); } }
  int n=0; for(int i=0;i<6;i++) n+=done[i];
  printf("botoes ok %d/6:",n); for(int i=0;i<6;i++) printf(" %d",done[i]); printf("\n"); return 0;
}
static int t_tela(void){
  loadbg("hw_tela.raw"); double x,y; int code;
  for(int step=0;step<8;step++){
    int e; do e=wait_ev(90,&x,&y,&code); while(e==2); if(!e) return 0;
    switch(step){
      case 0: fill(255,0,0); break; case 1: fill(0,255,0); break; case 2: fill(0,0,255); break;
      case 3: fill(255,255,255); break; case 4: fill(0,0,0); break;
      case 5: for(int yy=0;yy<SH;yy++){unsigned char*p=fb+yy*stride; for(int xx=0;xx<SW;xx++){int v=xx*255/(SW-1); p[xx*4]=p[xx*4+1]=p[xx*4+2]=v;}} break;
      case 6: for(int yy=0;yy<SH;yy++){unsigned char*p=fb+yy*stride; for(int xx=0;xx<SW;xx++){int v=(((xx/40)^(yy/40))&1)?255:0; p[xx*4]=p[xx*4+1]=p[xx*4+2]=v;}} break;
      default: break;
    }
    printf("tela passo %d\n",step+1); fflush(stdout);
  }
  return 0;
}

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
#define PROX "/sys/class/sensors/proximity_sensor/"
#define GRIP "/sys/class/sensors/grip_sensor/"
static int t_sens(void){
  g44=loada8("glyph44.a8",14*30*52); g22=loada8("glyph22.a8",14*15*26);
  char en[64]; for(int i=3;i<=7;i++){ snprintf(en,sizeof en,"/sys/devices/virtual/input/input%d/enable",i); wr(en,"1"); }
  wr(GRIP "onoff","1");
  int sf[3]; const char*sd[3]={"/dev/input/event3","/dev/input/event4","/dev/input/event6"};
  for(int i=0;i<3;i++) sf[i]=open(sd[i],O_RDONLY);
  loadbg("hw_sens.raw");
  long acc[3]={0,0,16384},mag[3]={0},lux=-1,prox=-1,pthr=rdint(PROX "prox_thresh"),grip=-1,gbase=-1; int dirty=1;
  long mmin[2]={1L<<30,1L<<30},mmax[2]={-(1L<<30),-(1L<<30)};   /* calibracao hard-iron (min/max ao girar) */
  struct timespec t0; clock_gettime(CLOCK_MONOTONIC,&t0); double lastpoll=0,lastdraw=0,lasttouch=0;
  for(;;){
    fd_set s; FD_ZERO(&s); int mx=0;
    for(int i=0;i<NFD;i++) if(fds[i]>=0){FD_SET(fds[i],&s); if(fds[i]>mx)mx=fds[i];}
    for(int i=0;i<3;i++) if(sf[i]>=0){FD_SET(sf[i],&s); if(sf[i]>mx)mx=sf[i];}
    struct timeval tv={0,50000}; select(mx+1,&s,0,0,&tv);
    struct timespec tn; clock_gettime(CLOCK_MONOTONIC,&tn); double now=(tn.tv_sec-t0.tv_sec)+(tn.tv_nsec-t0.tv_nsec)/1e9;
    struct input_event ev;
    for(int i=0;i<3;i++) if(sf[i]>=0 && FD_ISSET(sf[i],&s)) while(read(sf[i],&ev,sizeof ev)==sizeof ev){
      if(i==0 && ev.type==EV_ABS && ev.code<3){acc[ev.code]=ev.value;dirty=1;}
      if(i==1 && ev.type==EV_ABS && ev.code<3){mag[ev.code]=ev.value;dirty=1;}
      if(i==2 && ev.type==EV_REL){lux=ev.value;dirty=1;}
      fd_set q; FD_ZERO(&q); FD_SET(sf[i],&q); struct timeval z={0,0}; if(select(sf[i]+1,&q,0,0,&z)<=0) break; }
    for(int i=1;i<NFD;i++) if(fds[i]>=0 && FD_ISSET(fds[i],&s)) read(fds[i],&ev,sizeof ev);   /* teclas: descarta */
    if(fds[0]>=0 && FD_ISSET(fds[0],&s) && read(fds[0],&ev,sizeof ev)==sizeof ev && ev.type==EV_ABS){
      lasttouch=now;
      if(ev.code==ABS_MT_TRACKING_ID){ if(ev.value>=0) tdown=1; else if(tdown){ tdown=0;
          double sx=A[0]*trx+A[1]*try_+A[2], sy=B[0]*trx+B[1]*try_+B[2]; if(is_sair(sx,sy)) break; } }
      else if(ev.code==ABS_MT_POSITION_X && tdown) trx=ev.value; else if(ev.code==ABS_MT_POSITION_Y && tdown) try_=ev.value; }
    if(now-lasttouch>300) { printf("sensores: inativo, saindo\n"); break; }
    if(now-lastpoll>0.2){ lastpoll=now; long p=rdint(PROX "raw_data"), g=rdint(GRIP "raw_data");
      if(p!=prox){prox=p;dirty=1;lasttouch=now;} if(g!=grip){grip=g; if(gbase<0)gbase=g; dirty=1;} }
    if(!dirty || now-lastdraw<0.07) continue;
    lastdraw=now; dirty=0; char t[32];
    /* acelerometro: valores + bolha */
    restore(56,180,120,128);
    for(int k=0;k<3;k++){ snprintf(t,sizeof t,"%.2f",acc[k]/16384.0); drawstr(170-strw(t,0),185+k*45,t,0,232,230,240); }
    restore(312,150,164,164);
    { double gx=acc[1]/16384.0, gy=acc[0]/16384.0, dx=-gx*156, dy=-gy*156,   /* bolha: sobe pro lado alto */ d=hypot(dx,dy); if(d>70){dx*=70/d;dy*=70/d;}
      int lvl = d<8; disc(394+dx,232+dy,9, lvl?117:182, lvl?196:164, lvl?183:236); }
    /* bussola */
    for(int k=0;k<2;k++){ if(mag[k]<mmin[k])mmin[k]=mag[k]; if(mag[k]>mmax[k])mmax[k]=mag[k]; }
    int cal = (mmax[0]-mmin[0])>150 && (mmax[1]-mmin[1])>150;          /* ja girou o bastante */
    double mx_=mag[0]-(cal?(mmax[0]+mmin[0])/2.0:0), my_=mag[1]-(cal?(mmax[1]+mmin[1])/2.0:0);
    double hd=atan2(my_,mx_)*180/M_PI; if(hd<0)hd+=360;
    restore(536,186,240,60); snprintf(t,sizeof t,"%.0fd",hd); drawstr(544,190,t,1,232,230,240);
    restore(808,150,164,164);
    { double a=(hd-90)*M_PI/180; line(890,232,890+62*cos(a),232+62*sin(a),2.2,182,164,236); disc(890,232,5,232,230,240); }
    /* luz */
    restore(36,396,180,58); if(lux>=0){ snprintf(t,sizeof t,"%ld",lux); drawstr(196-strw(t,1),400,t,1,232,230,240); }
    restore(44,480,272,6); bar(44,480,272,6,lux>0?log10(lux+1)/3.0:0,182,164,236);
    /* proximidade */
    { int near = prox>=0 && ((pthr>0 && prox>=pthr) || (pthr<=0 && prox>0));
      restore(368,392,292,70); disc(392,428,14, near?117:48, near?196:49, near?183:64);
      if(prox>=0){ snprintf(t,sizeof t,"%ld",prox); drawstr(424,402,t,1,232,230,240); } }
    /* grip */
    { long dlt=grip-gbase; if(dlt<0)dlt=-dlt; int on = grip>=0 && gbase>=0 && dlt > (gbase/7>30?gbase/7:30);
      restore(696,392,300,70); disc(720,428,14, on?117:48, on?196:49, on?183:64);
      if(grip>=0){ snprintf(t,sizeof t,"%ld",grip); drawstr(752,402,t,1,232,230,240); } }
  }
  printf("sensores: acc=%ld,%ld,%ld mag=%ld,%ld,%ld lux=%ld prox=%ld(thr %ld) grip=%ld(base %ld)\n",acc[0],acc[1],acc[2],mag[0],mag[1],mag[2],lux,prox,pthr,grip,gbase);
  for(int i=3;i<=7;i++){ snprintf(en,sizeof en,"/sys/devices/virtual/input/input%d/enable",i); wr(en,"0"); }
  for(int i=0;i<3;i++) if(sf[i]>=0) close(sf[i]);
  return 0;
}

int main(int argc,char**argv){
  if(argc<2){ fprintf(stderr,"uso: zhw vibra|botoes|tela\n"); return 2; }
  if(loadcal()){ fprintf(stderr,"sem /etc/touch.conf — rode ztest-touch antes\n"); return 4; }
  int ffd=open("/dev/fb0",O_RDWR); if(ffd<0){perror("fb0");return 1;}
  struct fb_var_screeninfo v; struct fb_fix_screeninfo fx;
  ioctl(ffd,FBIOGET_VSCREENINFO,&v); ioctl(ffd,FBIOGET_FSCREENINFO,&fx); stride=fx.line_length;
  if(v.yoffset){ v.yoffset=0; ioctl(ffd,FBIOPAN_DISPLAY,&v); }
  fb=mmap(0,fx.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,ffd,0); if(fb==MAP_FAILED){perror("mmap");return 1;}
  bg=malloc(SW*SH*4);
  for(int i=0;i<NFD;i++){ fds[i]=open(dev[i],O_RDONLY); if(fds[i]>=0) ioctl(fds[i],EVIOCGRAB,1); }
  int rc=0;
  if(!strcmp(argv[1],"vibra")) rc=t_vibra();
  else if(!strcmp(argv[1],"botoes")) rc=t_botoes();
  else if(!strcmp(argv[1],"tela")) rc=t_tela();
  else if(!strcmp(argv[1],"sensores")) rc=t_sens();
  else rc=2;
  for(int i=0;i<NFD;i++) if(fds[i]>=0){ ioctl(fds[i],EVIOCGRAB,0); close(fds[i]); }
  memset(fb,0,stride*SH);
  return rc;
}
