#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <stdint.h>
struct sockaddr_hci { sa_family_t f; unsigned short dev; unsigned short ch; };
int main(void){
  int flags[3]={0,SOCK_CLOEXEC,SOCK_CLOEXEC|SOCK_NONBLOCK};
  for(int i=0;i<3;i++){
    int s=socket(31 /*PF_BLUETOOTH*/, SOCK_RAW|flags[i], 1 /*BTPROTO_HCI*/);
    if(s<0){printf("flags%d socket: %s\n",i,strerror(errno));continue;}
    struct sockaddr_hci a={31,0xffff,1};
    if(bind(s,(void*)&a,sizeof a)<0) printf("flags%d bind control: %s\n",i,strerror(errno));
    else {
      uint8_t req[6]={1,0,0xff,0xff,0,0};   /* READ_VERSION, index NONE, len 0 */
      write(s,req,6); usleep(200000);
      uint8_t r[64]; int n=read(s,r,sizeof r);
      printf("flags%d OK, resposta %d bytes:",i,n); for(int k=0;k<n;k++) printf(" %02x",r[k]); printf("\n");
    }
    close(s);
  }
}
