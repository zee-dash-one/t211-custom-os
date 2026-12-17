/* zgate — vigia do painel: toque no botao TERMINAL (canto superior direito, a esquerda do CONFIG,
 * x em [704, 864) — desenhado pelo fbtext [cornerl]), toque no CONFIG (x >= 864) ou tecla Home (Config).
 * TERMINAL roda /usr/bin/zterm-run em sessao propria, com stdio em /dev/null, e ESPERA: enquanto o
 * terminal estiver aberto o zgate nao reage a toque nem a Home (sem disparo duplo nem Config por cima).
 * Nao faz grab: se um teste estiver com o toque (EVIOCGRAB), o zgate nao recebe nada. */
#include <errno.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#include "zfb.h"

static void run_detached(const char *path)
{
    pid_t p = fork();
    int st;
    if (p < 0) return;
    if (p == 0) {
        int fd = open("/dev/null", O_RDWR);
        setsid();
        if (fd >= 0) {
            dup2(fd, 0); dup2(fd, 1); dup2(fd, 2);
            if (fd > 2) close(fd);
        }
        execl(path, path, (char *)NULL);
        _exit(127);
    }
    while (waitpid(p, &st, 0) < 0 && errno == EINTR) ;
}

int main(void){
  if(loadcal()){ fprintf(stderr,"zgate: sem /etc/touch.conf\n"); return 4; }
  input_open(0x9,0);
  for(;;){ double x,y; int code; int e=wait_ev(3600,&x,&y,&code);
    int term = e==1 && x>=704 && x<864 && y<100;
    int cfg  = (e==1 && x>=864 && y<100) || (e==2 && (code==KEY_HOMEPAGE||code==KEY_HOME));
    if(!term && !cfg) continue;
    input_close();
    if(term) run_detached("/usr/bin/zterm-run");
    else     if(system("/usr/bin/zcfg-run")!=0){}
    input_open(0x9,0);           /* reabrir descarta o que se acumulou durante o terminal/Config */
  }
}
