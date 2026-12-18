/* zgate — vigia do painel: toque no botao TERMINAL (canto superior direito, a esquerda do CONFIG,
 * desenhado pelo fbtext [cornerl]; zonas pela mesma formula de fbtext.c, com SCALE de /etc/panel.conf),
 * toque no CONFIG ou tecla Home (Config).
 * TERMINAL roda /usr/bin/zterm-run em sessao propria, com stdio em /dev/null, e ESPERA: enquanto o
 * terminal estiver aberto o zgate nao reage a toque nem a Home (sem disparo duplo nem Config por cima).
 * Nao faz grab: se um teste estiver com o toque (EVIOCGRAB), o zgate nao recebe nada. */
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include "zfb.h"

/* zonas dos botoes do painel: mesma conta de fbtext.c (GW 8, bw = caracteres*GW*escala + 32, margem 16):
 * CONFIG = [c0, xres); TERMINAL = [t0, t1) com 16 px de folga antes do CONFIG. */
static void panel_zones(int xres, int scale, int *t0, int *t1, int *c0)
{
    int cfg_w = 6 * 8 * scale + 32;     /* CONFIG: 6 caracteres */
    int term_w = 8 * 8 * scale + 32;    /* TERMINAL: 8 caracteres */
    *c0 = xres - cfg_w - 16;
    *t1 = *c0 - 16;
    *t0 = *t1 - term_w;
}

/* SCALE=N de /etc/panel.conf (o mesmo que S90panel passa a fbtext); padrao 2; fora de 1..4 = 2 */
static int panel_scale(void)
{
    char l[64];
    int sc = 2;
    FILE *f = fopen("/etc/panel.conf", "r");
    if (!f) return sc;
    while (fgets(l, sizeof l, f))
        if (!strncmp(l, "SCALE=", 6)) sc = atoi(l + 6);
    fclose(f);
    return (sc >= 1 && sc <= 4) ? sc : 2;
}

/* largura da tela: a do fb0 (fbtext usa a mesma); sem fb, 1024 (T211) */
static int panel_xres(void)
{
    struct fb_var_screeninfo vi;
    int fd = open("/dev/fb0", O_RDONLY);
    int xr = 1024;
    if (fd >= 0) {
        if (ioctl(fd, FBIOGET_VSCREENINFO, &vi) == 0 && vi.xres > 0) xr = (int)vi.xres;
        close(fd);
    }
    return xr;
}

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
  int t0, t1, c0;
  panel_zones(panel_xres(), panel_scale(), &t0, &t1, &c0);   /* muda SCALE: reiniciar o zgate junto com o painel */
  if(loadcal()){ fprintf(stderr,"zgate: sem /etc/touch.conf\n"); return 4; }
  input_open(0x9,0);
  for(;;){ double x,y; int code; int e=wait_ev(3600,&x,&y,&code);
    int term = e==1 && x>=t0 && x<t1 && y<100;
    int cfg  = (e==1 && x>=c0 && y<100) || (e==2 && (code==KEY_HOMEPAGE||code==KEY_HOME));
    if(!term && !cfg) continue;
    input_close();
    if(term) run_detached("/usr/bin/zterm-run");
    else     if(system("/usr/bin/zcfg-run")!=0){}
    input_open(0x9,0);           /* reabrir descarta o que se acumulou durante o terminal/Config */
  }
}
