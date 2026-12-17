/* ztap — injeta toque calibrado ou tecla (teste remoto das telas).
 *   ztap X Y        toque em coordenadas de tela (usa /etc/touch.conf invertido)
 *   ztap key CODE   aperta e solta uma tecla no event8 (ex.: 172 = Home)
 * So chega a quem NAO estiver com grab no dispositivo. */
#include "zfb.h"
static void em(int fd,int t,int c,int v){ struct input_event e; memset(&e,0,sizeof e); e.type=t; e.code=c; e.value=v; if(write(fd,&e,sizeof e)){} }
int main(int c,char**v){
  if(c==3 && !strcmp(v[1],"key")){ int fd=open("/dev/input/event8",O_WRONLY); if(fd<0){perror("event8");return 1;}
    int k=atoi(v[2]); em(fd,EV_KEY,k,1); em(fd,EV_SYN,0,0); usleep(50000); em(fd,EV_KEY,k,0); em(fd,EV_SYN,0,0); return 0; }
  if(c!=3||loadcal()){ fprintf(stderr,"uso: ztap X Y | ztap key CODE\n"); return 2; }
  double sx=atof(v[1]), sy=atof(v[2]);
  double det=A[0]*B[1]-A[1]*B[0];
  double rx=((sx-A[2])*B[1]-A[1]*(sy-B[2]))/det, ry=(A[0]*(sy-B[2])-(sx-A[2])*B[0])/det;
  int fd=open("/dev/input/event0",O_WRONLY); if(fd<0){perror("event0");return 1;}
  em(fd,EV_ABS,ABS_MT_SLOT,0); em(fd,EV_ABS,ABS_MT_TRACKING_ID,77);
  em(fd,EV_ABS,ABS_MT_POSITION_X,(int)(rx+0.5)); em(fd,EV_ABS,ABS_MT_POSITION_Y,(int)(ry+0.5)); em(fd,EV_SYN,0,0);
  usleep(60000); em(fd,EV_ABS,ABS_MT_TRACKING_ID,-1); em(fd,EV_SYN,0,0);
  printf("toque (%.0f,%.0f) -> cru (%.0f,%.0f)\n",sx,sy,rx,ry); return 0; }
