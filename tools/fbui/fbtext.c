/* fbtext - desenha um arquivo de texto no framebuffer (status panel).
 * Le o formato do fb em runtime (ioctl), empacota cores pelos offsets.
 * Fonte 8x16 do kernel, escalavel. Markup simples por linha:
 *   [big]      linha em escala maior (titulo)
 *   [white|gray|green|amber|red|cyan|blue]  cor da linha
 *   [rule]     desenha uma linha divisoria fina (ignora o texto)
 * Uso: fbtext <arquivo> [escala_base]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <linux/fb.h>
#include "font8x16.h"

#define GW 8
#define GH 16

static struct fb_var_screeninfo vi;
static struct fb_fix_screeninfo fi;
static unsigned char *fb;

static unsigned int pack(unsigned r, unsigned g, unsigned b) {
    return ((r >> (8 - vi.red.length))   << vi.red.offset)
         | ((g >> (8 - vi.green.length)) << vi.green.offset)
         | ((b >> (8 - vi.blue.length))  << vi.blue.offset);
}
static void putpx(int x, int y, unsigned int c) {
    if (x < 0 || y < 0 || x >= (int)vi.xres || y >= (int)vi.yres) return;
    unsigned long off = (unsigned long)(y + vi.yoffset) * fi.line_length
                      + (unsigned long)(x + vi.xoffset) * (vi.bits_per_pixel / 8);
    if (vi.bits_per_pixel == 32) *(unsigned int *)(fb + off) = c;
    else if (vi.bits_per_pixel == 16) *(unsigned short *)(fb + off) = (unsigned short)c;
}
static void fillrect(int x, int y, int w, int h, unsigned int c) {
    int i, j;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) putpx(x + i, y + j, c);
}
static void glyph(int x, int y, int ch, int s, unsigned int c) {
    const unsigned char *g = &fontdata_8x16[(ch & 0xff) * GH];
    int row, col;
    for (row = 0; row < GH; row++) {
        unsigned char bits = g[row];
        for (col = 0; col < GW; col++)
            if (bits & (0x80 >> col)) fillrect(x + col * s, y + row * s, s, s, c);
    }
}
static int text(int x, int y, const char *str, int s, unsigned int c) {
    int cx = x;
    for (; *str; str++) { glyph(cx, y, (unsigned char)*str, s, c); cx += GW * s; }
    return cx;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "uso: %s <arquivo> [escala]\n", argv[0]); return 2; }
    int base = (argc >= 3) ? atoi(argv[2]) : 3;
    if (base < 1) base = 1;

    int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0) { perror("open fb0"); return 1; }
    if (ioctl(fd, FBIOGET_VSCREENINFO, &vi) < 0) { perror("vscreeninfo"); return 1; }
    if (ioctl(fd, FBIOGET_FSCREENINFO, &fi) < 0) { perror("fscreeninfo"); return 1; }
    size_t len = fi.smem_len ? fi.smem_len : (size_t)fi.line_length * vi.yres_virtual;
    fb = mmap(0, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { perror("mmap"); return 1; }

    unsigned int bg     = pack(18, 20, 28);
    unsigned int accent = pack(90, 200, 220);
    unsigned int fg     = pack(228, 230, 236);
    fillrect(0, 0, vi.xres, vi.yres, bg);

    FILE *f = fopen(argv[1], "r");
    if (!f) { perror("open file"); return 1; }

    int margin = 10 * base, y = 8 * base;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        char *p = line;
        size_t n = strlen(p);
        while (n && (p[n-1] == '\n' || p[n-1] == '\r')) p[--n] = 0;
        int s = base;
        unsigned int c = fg;
        int rule = 0, corner = 0;   /* corner 1 = canto direito; 2 = a esquerda do CONFIG */
        /* tokens [..] no inicio */
        while (*p == '[') {
            char *e = strchr(p, ']');
            if (!e) break;
            *e = 0;
            char *tok = p + 1;
            if      (!strcmp(tok, "big"))   s = base + base / 2;
            else if (!strcmp(tok, "white")) c = fg;
            else if (!strcmp(tok, "gray"))  c = pack(150, 155, 165);
            else if (!strcmp(tok, "green")) c = pack(70, 200, 120);
            else if (!strcmp(tok, "amber")) c = pack(240, 185, 70);
            else if (!strcmp(tok, "red"))   c = pack(235, 95, 95);
            else if (!strcmp(tok, "cyan"))  c = accent;
            else if (!strcmp(tok, "blue"))  c = pack(95, 150, 235);
            else if (!strcmp(tok, "rule"))  rule = 1;
            else if (!strcmp(tok, "corner")) corner = 1;
            else if (!strcmp(tok, "cornerl")) corner = 2;
            p = e + 1;
        }
        if (corner) {
            /* botoes fixos no canto superior direito (nao ocupam linha). O zgate le os toques:
             * CONFIG x >= xres-160, TERMINAL (esquerda do CONFIG, 16 px de folga) x em [xres-320, xres-160). */
            int tw = (int)strlen(p) * GW * base, bw = tw + 32, bh = GH * base + 20;
            int bx = vi.xres - bw - 16, by = 16;
            if (corner == 2) bx = vi.xres - (6 * GW * base + 32) - 16 - 16 - bw;   /* 6 = largura de CONFIG */
            unsigned int lav = pack(182, 164, 236);
            fillrect(bx, by, bw, bh, pack(40, 36, 62));
            fillrect(bx, by, bw, 2, lav); fillrect(bx, by + bh - 2, bw, 2, lav);
            fillrect(bx, by, 2, bh, lav); fillrect(bx + bw - 2, by, 2, bh, lav);
            text(bx + 16, by + 10, p, base, pack(232, 230, 240));
            continue;
        }
        int lh = GH * s + s + s;
        if (rule) {
            fillrect(margin, y + GH * base / 2, vi.xres - 2 * margin, (base > 1 ? 2 : 1), pack(60, 65, 80));
            y += GH * base;
            continue;
        }
        text(margin, y, p, s, c);
        y += lh;
        if (y > (int)vi.yres) break;
    }
    fclose(f);
    msync(fb, len, MS_SYNC);
    return 0;
}
