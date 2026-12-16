/* splash - tela de abertura Z-Watcher no framebuffer.
 * Desenha o fundo (splash_base.raw, 1024x600 BGRX) e anima 3 pontinhos
 * em sequencia (.  .. ...) ate aparecer /run/splash.stop. Leve, sem libs.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <linux/fb.h>

#define SW 1024
#define SH 600
#define BASE "/usr/share/splash/splash_base.raw"
#define STOP "/run/splash.stop"

int main(void) {
    int DOTS_Y = 548, DOTR = 11, DOT_GAP = 46;
    unsigned char DR = 170, DG = 110, DB = 235;   /* roxo (R,G,B) */

    int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0) return 0;
    struct fb_var_screeninfo vi;
    struct fb_fix_screeninfo fi;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &vi) || ioctl(fd, FBIOGET_FSCREENINFO, &fi)) {
        close(fd); return 0;
    }
    int stride = fi.line_length;
    long maplen = (long)stride * vi.yres_virtual;
    unsigned char *fb = mmap(0, maplen, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { close(fd); return 0; }
    int ro = vi.red.offset / 8, go = vi.green.offset / 8, bo = vi.blue.offset / 8;

    /* carrega e desenha o fundo (BGRX) */
    unsigned char *base = malloc((long)SW * SH * 4);
    if (base) {
        int bfd = open(BASE, O_RDONLY);
        if (bfd >= 0) {
            long need = (long)SW * SH * 4, got = 0, r;
            while (got < need && (r = read(bfd, base + got, need - got)) > 0) got += r;
            close(bfd);
            if (got == need) {
                for (int y = 0; y < SH; y++) {
                    unsigned char *d = fb + (long)y * stride;
                    unsigned char *s = base + (long)y * SW * 4;
                    for (int x = 0; x < SW; x++) {
                        d[x*4+bo] = s[x*4];      /* B */
                        d[x*4+go] = s[x*4+1];    /* G */
                        d[x*4+ro] = s[x*4+2];    /* R */
                    }
                }
            }
        }
        free(base);
    }

    int dx[3] = { SW/2 - DOT_GAP, SW/2, SW/2 + DOT_GAP };
    struct timespec ts = { 0, 350L * 1000000L };
    int n = 1;
    struct stat st;
    while (stat(STOP, &st) != 0) {
        /* limpa a faixa dos pontos (preto) */
        int x0 = dx[0]-DOTR-2, x1 = dx[2]+DOTR+2, y0 = DOTS_Y-DOTR-2, y1 = DOTS_Y+DOTR+2;
        for (int y = y0; y <= y1; y++) {
            unsigned char *d = fb + (long)y * stride;
            for (int x = x0; x <= x1; x++) { d[x*4]=0; d[x*4+1]=0; d[x*4+2]=0; d[x*4+3]=0; }
        }
        /* desenha n pontos */
        for (int i = 0; i < n; i++) {
            int cx = dx[i];
            for (int y = DOTS_Y-DOTR; y <= DOTS_Y+DOTR; y++) {
                unsigned char *d = fb + (long)y * stride;
                for (int x = cx-DOTR; x <= cx+DOTR; x++) {
                    int a = x-cx, b = y-DOTS_Y;
                    if (a*a + b*b <= DOTR*DOTR) { d[x*4+ro]=DR; d[x*4+go]=DG; d[x*4+bo]=DB; }
                }
            }
        }
        nanosleep(&ts, 0);
        if (++n > 3) n = 1;
    }
    munmap(fb, maplen);
    close(fd);
    return 0;
}
