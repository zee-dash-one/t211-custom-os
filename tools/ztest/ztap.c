/* ztap — injeta toque calibrado ou tecla (teste remoto das telas).
 *   ztap X Y        toque em coordenadas de tela (usa /etc/touch.conf invertido)
 *   ztap key CODE   aperta e solta uma tecla no event8 (ex.: 172 = Home)
 *   ztap key0 CODE  aperta e solta uma tecla no event0 (ex.: 158 = Voltar, que vem pelo toque)
 *   ztap key1 CODE MS  segura uma tecla no event1 (Power = 116) por MS ms e solta, no mesmo processo
 *   ztap hold X Y MS          dedo em (X,Y) por MS ms, sem eventos no meio, solta
 *   ztap drag X0 Y0 X1 Y1 MS  dedo de (X0,Y0) a (X1,Y1) em MS ms (passos de ~20 ms), solta
 * So chega a quem NAO estiver com grab no dispositivo. */
#include "zfb.h"
static void em(int fd,int t,int c,int v){ struct input_event e; memset(&e,0,sizeof e); e.type=t; e.code=c; e.value=v; if(write(fd,&e,sizeof e)){} }
static int fd0;
static void raw_of(double sx,double sy,int*rx,int*ry){
  double det=A[0]*B[1]-A[1]*B[0];
  *rx=(int)(((sx-A[2])*B[1]-A[1]*(sy-B[2]))/det+0.5); *ry=(int)((A[0]*(sy-B[2])-(sx-A[2])*B[0])/det+0.5); }
static void pos(int rx,int ry){ em(fd0,EV_ABS,ABS_MT_POSITION_X,rx); em(fd0,EV_ABS,ABS_MT_POSITION_Y,ry); em(fd0,EV_SYN,0,0); }
int main(int c,char**v){
  if((c==3 && !strcmp(v[1],"key0")) || (c==4 && !strcmp(v[1],"key1"))){
    int one=!strcmp(v[1],"key1"); int fd=open(one?"/dev/input/event1":"/dev/input/event0",O_WRONLY);
    if(fd<0){perror(one?"event1":"event0");return 1;}
    int k=atoi(v[2]), ms=one?atoi(v[3]):50; if(ms<0||ms>10000) ms=50;
    em(fd,EV_KEY,k,1); em(fd,EV_SYN,0,0); usleep(ms*1000); em(fd,EV_KEY,k,0); em(fd,EV_SYN,0,0); return 0; }
  if(c==3 && !strcmp(v[1],"key")){ int fd=open("/dev/input/event8",O_WRONLY); if(fd<0){perror("event8");return 1;}
    int k=atoi(v[2]); em(fd,EV_KEY,k,1); em(fd,EV_SYN,0,0); usleep(50000); em(fd,EV_KEY,k,0); em(fd,EV_SYN,0,0); return 0; }
  if((c==5 && !strcmp(v[1],"hold")) || (c==7 && !strcmp(v[1],"drag"))){
    int hold=!strcmp(v[1],"hold"); int ms=atoi(v[c-1]);
    if(loadcal()){ fprintf(stderr,"sem calibracao\n"); return 2; }
    double x0=atof(v[2]), y0=atof(v[3]), x1=hold?x0:atof(v[4]), y1=hold?y0:atof(v[5]);
    int rx,ry; raw_of(x0,y0,&rx,&ry);
    fd0=open("/dev/input/event0",O_WRONLY); if(fd0<0){perror("event0");return 1;}
    em(fd0,EV_ABS,ABS_MT_SLOT,0); em(fd0,EV_ABS,ABS_MT_TRACKING_ID,77); pos(rx,ry);
    if(hold){ usleep(ms*1000); }
    else { int n=ms/20; if(n<1)n=1; for(int i=1;i<=n;i++){ raw_of(x0+(x1-x0)*i/n,y0+(y1-y0)*i/n,&rx,&ry); pos(rx,ry); usleep(20000); } }
    em(fd0,EV_ABS,ABS_MT_TRACKING_ID,-1); em(fd0,EV_SYN,0,0);
    return 0; }
  if(c!=3||loadcal()){ fprintf(stderr,"uso: ztap X Y | ztap key CODE | ztap key0 CODE | ztap key1 CODE MS | ztap hold X Y MS | ztap drag X0 Y0 X1 Y1 MS\n"); return 2; }
  double sx=atof(v[1]), sy=atof(v[2]);
  double det=A[0]*B[1]-A[1]*B[0];
  double rx=((sx-A[2])*B[1]-A[1]*(sy-B[2]))/det, ry=(A[0]*(sy-B[2])-(sx-A[2])*B[0])/det;
  int fd=open("/dev/input/event0",O_WRONLY); if(fd<0){perror("event0");return 1;}
  em(fd,EV_ABS,ABS_MT_SLOT,0); em(fd,EV_ABS,ABS_MT_TRACKING_ID,77);
  em(fd,EV_ABS,ABS_MT_POSITION_X,(int)(rx+0.5)); em(fd,EV_ABS,ABS_MT_POSITION_Y,(int)(ry+0.5)); em(fd,EV_SYN,0,0);
  usleep(60000); em(fd,EV_ABS,ABS_MT_TRACKING_ID,-1); em(fd,EV_SYN,0,0);
  printf("toque (%.0f,%.0f) -> cru (%.0f,%.0f)\n",sx,sy,rx,ry); return 0; }
