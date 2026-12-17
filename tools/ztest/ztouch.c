/* ztouch — teste de touch do Z-Watcher (1a fatia do motor de UI no framebuffer)
 * 1) calibra pelos 4 alvos: ajuste afim raw(x,y) -> tela(x,y) (resolve troca/inversao de eixos)
 *    e grava /etc/touch.conf
 * 2) modo desenho multitoque (ate 5 dedos), botoes LIMPAR / SAIR
 * uso: ztouch [calib|draw]   (padrao: calibra e depois desenha)
 * sai sozinho apos inatividade (calib 180s, desenho 90s). */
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

#define SW 1024
#define SH 600
#define SHARE "/usr/share/ztest/"
#define CONF  "/etc/touch.conf"

static unsigned char *fb, *bg; static int stride;
static void px(int x,int y,int r,int g,int b){ if(x<0||y<0||x>=SW||y>=SH)return; unsigned char*p=fb+y*stride+x*4; p[0]=b;p[1]=g;p[2]=r;p[3]=0; }
/* disco com borda suavizada (AA simples por distancia) */
static void disc(double cx,double cy,double rad,int r,int g,int b){
  for(int y=(int)(cy-rad-1);y<=(int)(cy+rad+1);y++) for(int x=(int)(cx-rad-1);x<=(int)(cx+rad+1);x++){
    if(x<0||y<0||x>=SW||y>=SH)continue;
    double d=sqrt((x-cx)*(x-cx)+(y-cy)*(y-cy)); double a=rad+0.5-d; if(a<=0)continue; if(a>1)a=1;
    unsigned char*p=fb+y*stride+x*4; p[0]=p[0]+(b-p[0])*a; p[1]=p[1]+(g-p[1])*a; p[2]=p[2]+(r-p[2])*a; }
}
static void ring(double cx,double cy,double rad,double w,int r,int g,int b){
  for(int y=(int)(cy-rad-2);y<=(int)(cy+rad+2);y++) for(int x=(int)(cx-rad-2);x<=(int)(cx+rad+2);x++){
    if(x<0||y<0||x>=SW||y>=SH)continue;
    double d=fabs(sqrt((x-cx)*(x-cx)+(y-cy)*(y-cy))-rad); double a=w/2+0.5-d; if(a<=0)continue; if(a>1)a=1;
    unsigned char*p=fb+y*stride+x*4; p[0]=p[0]+(b-p[0])*a; p[1]=p[1]+(g-p[1])*a; p[2]=p[2]+(r-p[2])*a; }
}
static void line(double x0,double y0,double x1,double y1,double w,int r,int g,int b){
  double dx=x1-x0,dy=y1-y0; int n=(int)(sqrt(dx*dx+dy*dy)/1.5)+1;
  for(int i=0;i<=n;i++) disc(x0+dx*i/n,y0+dy*i/n,w,r,g,b);
}
static int loadbg(const char*name){
  char path[128]; snprintf(path,sizeof path,SHARE "%s",name);
  FILE*f=fopen(path,"rb"); if(!f){perror(path);return -1;}
  size_t n=fread(bg,1,SW*SH*4,f); fclose(f); if(n!=SW*SH*4)return -1;
  for(int y=0;y<SH;y++) memcpy(fb+y*stride,bg+y*SW*4,SW*4);
  return 0;
}

/* --- toque (multitouch tipo B) --- */
#define NS 5
static int tfd; static int slot=0;
static struct { int id,x,y,nx,ny,down; } S[NS];
static double A[3],B[3]; static int have_cal=0;
static void map(int rx,int ry,double*sx,double*sy){ *sx=A[0]*rx+A[1]*ry+A[2]; *sy=B[0]*rx+B[1]*ry+B[2]; }
/* le eventos ate SYN_REPORT ou timeout; retorna 1 se houve frame, 0 timeout */
static int frame(int secs){
  for(;;){
    fd_set s; FD_ZERO(&s); FD_SET(tfd,&s); struct timeval tv={secs,0};
    if(select(tfd+1,&s,0,0,&tv)<=0) return 0;
    struct input_event ev; if(read(tfd,&ev,sizeof ev)!=sizeof ev) continue;
    if(ev.type==EV_ABS){
      if(ev.code==ABS_MT_SLOT){ slot=ev.value; if(slot<0||slot>=NS) slot=0; }
      else if(ev.code==ABS_MT_TRACKING_ID){ S[slot].id=ev.value; if(ev.value<0) S[slot].down=0; }
      else if(ev.code==ABS_MT_POSITION_X) S[slot].nx=ev.value;
      else if(ev.code==ABS_MT_POSITION_Y) S[slot].ny=ev.value;
    } else if(ev.type==EV_SYN && ev.code==SYN_REPORT) return 1;
  }
}

/* resolve 3x3 (Gauss) */
static int solve3(double M[3][3],double v[3],double o[3]){
  double a[3][4]; for(int i=0;i<3;i++){for(int j=0;j<3;j++)a[i][j]=M[i][j]; a[i][3]=v[i];}
  for(int c=0;c<3;c++){ int p=c; for(int r=c+1;r<3;r++) if(fabs(a[r][c])>fabs(a[p][c])) p=r;
    if(fabs(a[p][c])<1e-9) return -1;
    for(int k=0;k<4;k++){double t=a[c][k];a[c][k]=a[p][k];a[p][k]=t;}
    for(int r=0;r<3;r++) if(r!=c){ double f=a[r][c]/a[c][c]; for(int k=c;k<4;k++) a[r][k]-=f*a[c][k]; } }
  for(int i=0;i<3;i++) o[i]=a[i][3]/a[i][i]; return 0;
}

static int calibrate(void){
  const double T[4][2]={{90,140},{934,140},{934,480},{90,480}};
  int RX[4],RY[4];
  for(int i=0;i<4;i++){
    loadbg("touch_calib.raw");
    for(int k=0;k<4;k++) disc(472+k*26,560,6,k<i?117:48,k<i?196:49,k<i?183:64); /* progresso */
    for(int k=0;k<i;k++) disc(T[k][0],T[k][1],7,117,196,183);                   /* ja feitos */
    ring(T[i][0],T[i][1],34,3,182,164,236); ring(T[i][0],T[i][1],18,2,182,164,236);
    line(T[i][0]-48,T[i][1],T[i][0]+48,T[i][1],1,182,164,236); line(T[i][0],T[i][1]-48,T[i][0],T[i][1]+48,1,182,164,236);
    disc(T[i][0],T[i][1],4,232,230,240);
    int got=0,lx=0,ly=0;
    for(;;){
      if(!frame(180)){ fprintf(stderr,"calib: tempo esgotado\n"); return -1; }
      if(S[0].id>=0 && S[0].id!=-1){ S[0].down=1; lx=S[0].nx; ly=S[0].ny; got=1; }
      if(got && S[0].id<0){ break; }   /* soltou: vale a ultima posicao */
    }
    RX[i]=lx; RY[i]=ly; printf("alvo %d (%.0f,%.0f) <- raw (%d,%d)\n",i+1,T[i][0],T[i][1],lx,ly); fflush(stdout);
    usleep(250000);
  }
  /* minimos quadrados: s = a*rx + b*ry + c */
  double M[3][3]={{0}},vx[3]={0},vy[3]={0};
  for(int i=0;i<4;i++){ double r[3]={RX[i],RY[i],1};
    for(int a=0;a<3;a++){ for(int b=0;b<3;b++) M[a][b]+=r[a]*r[b]; vx[a]+=r[a]*T[i][0]; vy[a]+=r[a]*T[i][1]; } }
  if(solve3(M,vx,A)||solve3(M,vy,B)){ fprintf(stderr,"calib: pontos degenerados\n"); return -1; }
  double worst=0; for(int i=0;i<4;i++){ double sx,sy; map(RX[i],RY[i],&sx,&sy);
    double e=hypot(sx-T[i][0],sy-T[i][1]); if(e>worst)worst=e; }
  printf("A= %.6f %.6f %.3f\nB= %.6f %.6f %.3f\nerro_max_px= %.1f\n",A[0],A[1],A[2],B[0],B[1],B[2],worst);
  FILE*f=fopen(CONF,"w"); if(f){ fprintf(f,"# ztouch: tela = A.(rx,ry,1) , B.(rx,ry,1)\nA %.6f %.6f %.3f\nB %.6f %.6f %.3f\n",A[0],A[1],A[2],B[0],B[1],B[2]); fclose(f); }
  have_cal=1; return 0;
}
static int loadcal(void){
  FILE*f=fopen(CONF,"r"); if(!f) return -1; char l[160]; int n=0;
  while(fgets(l,sizeof l,f)){ if(l[0]=='A') n+=sscanf(l+1,"%lf %lf %lf",&A[0],&A[1],&A[2]); else if(l[0]=='B') n+=sscanf(l+1,"%lf %lf %lf",&B[0],&B[1],&B[2]); }
  fclose(f); have_cal=(n==6); return have_cal?0:-1;
}

static void drawmode(void){
  static const int col[NS][3]={{182,164,236},{117,196,183},{124,131,224},{210,175,95},{227,127,170}};
  loadbg("touch_draw.raw");
  double last[NS][2]; int had[NS]={0};
  for(;;){
    if(!frame(90)){ printf("desenho: inativo, saindo\n"); return; }
    for(int k=0;k<NS;k++){
      if(S[k].id<0){ had[k]=0; continue; }
      double sx,sy; map(S[k].nx,S[k].ny,&sx,&sy);
      if(!had[k] && sy>=520){                       /* toque nos botoes */
        if(sx<=216){ loadbg("touch_draw.raw"); memset(had,0,sizeof had); goto next; }
        if(sx>=808){ printf("SAIR\n"); return; }
      }
      if(sy<70)sy=70; if(sy>510)sy=510; if(sx<18)sx=18; if(sx>1006)sx=1006;
      if(had[k]) line(last[k][0],last[k][1],sx,sy,3.2,col[k][0],col[k][1],col[k][2]);
      else disc(sx,sy,4,col[k][0],col[k][1],col[k][2]);
      last[k][0]=sx; last[k][1]=sy; had[k]=1;
    }
    next:;
  }
}

int main(int argc,char**argv){
  const char*mode=argc>1?argv[1]:"all";
  int ffd=open("/dev/fb0",O_RDWR); if(ffd<0){perror("fb0");return 1;}
  struct fb_var_screeninfo v; struct fb_fix_screeninfo fx;
  ioctl(ffd,FBIOGET_VSCREENINFO,&v); ioctl(ffd,FBIOGET_FSCREENINFO,&fx);
  stride=fx.line_length; if(v.yoffset){ v.yoffset=0; ioctl(ffd,FBIOPAN_DISPLAY,&v); }
  fb=mmap(0,fx.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,ffd,0); if(fb==MAP_FAILED){perror("mmap");return 1;}
  bg=malloc(SW*SH*4);
  tfd=open("/dev/input/event0",O_RDONLY); if(tfd<0){perror("event0");return 1;}
  ioctl(tfd,EVIOCGRAB,1);
  for(int k=0;k<NS;k++) S[k].id=-1;
  int rc=0;
  if(strcmp(mode,"draw")!=0){ if(calibrate()) rc=3; }
  else if(loadcal()){ fprintf(stderr,"sem %s — rode a calibracao\n",CONF); rc=4; }
  if(!rc) drawmode();
  ioctl(tfd,EVIOCGRAB,0);
  memset(fb,0,stride*SH);
  return rc;
}
