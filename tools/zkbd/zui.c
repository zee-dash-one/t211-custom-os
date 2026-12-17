#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>
#include "zui.h"
#include "zfont.h"

static uint32_t *canvas;
static int CW, CH;
static unsigned char *fbmem;
static int fbstride;

static void fb_init(int w, int h) {
    CW = w; CH = h;
    free(canvas);
    canvas = calloc((size_t)w * h, sizeof *canvas);
    if (!canvas) { perror("zui: quadro"); exit(1); }
}

void zui_open_mem(int w, int h) { fb_init(w, h); fbmem = NULL; }

/* Teste: fb falsa (fakefb, stride dado) no lugar do /dev/fb0. */
void zui_open_fake(int w, int h, unsigned char *fakefb, int stride) {
    fb_init(w, h);
    fbmem = fakefb;
    fbstride = stride;
}

void zui_close(void) {
    free(canvas);
    canvas = NULL;
    CW = CH = 0;
    fbmem = NULL;
}

void zui_open(void) {
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo fx;
    int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0) { perror("zui: /dev/fb0"); exit(1); }
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) < 0 || ioctl(fd, FBIOGET_FSCREENINFO, &fx) < 0) { perror("zui: ioctl"); exit(1); }
    if (v.yoffset) { v.yoffset = 0; ioctl(fd, FBIOPAN_DISPLAY, &v); }   /* como zfb.h: pagina visivel = 0 */
    fbstride = fx.line_length;
    fbmem = mmap(NULL, fx.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fbmem == MAP_FAILED) { perror("zui: mmap"); exit(1); }
    fb_init(v.xres, v.yres);
}

uint32_t zui_get(int x, int y) {
    if (x < 0 || y < 0 || x >= CW || y >= CH) return 0;
    return canvas[y * CW + x];
}

static void clip(zrect *r) {
    int x1 = r->x + r->w, y1 = r->y + r->h;
    if (r->x < 0) r->x = 0;
    if (r->y < 0) r->y = 0;
    if (x1 > CW) x1 = CW;
    if (y1 > CH) y1 = CH;
    r->w = x1 - r->x;
    r->h = y1 - r->y;
    if (r->w < 0) r->w = 0;
    if (r->h < 0) r->h = 0;
}

/* mistura rgb sobre o pixel com alfa 0..1 */
static void put(int x, int y, uint32_t rgb, double a) {
    uint32_t *p, d;
    int ai, o[3], s[3], t[3];
    if (x < 0 || y < 0 || x >= CW || y >= CH || a <= 0) return;
    if (a > 1) a = 1;
    ai = (int)(a * 255 + 0.5);
    p = &canvas[y * CW + x];
    d = *p;
    s[0] = (rgb >> 16) & 255; s[1] = (rgb >> 8) & 255; s[2] = rgb & 255;
    t[0] = (d >> 16) & 255; t[1] = (d >> 8) & 255; t[2] = d & 255;
    for (int i = 0; i < 3; i++) o[i] = (s[i] * ai + t[i] * (255 - ai) + 127) / 255;
    *p = ((uint32_t)o[0] << 16) | ((uint32_t)o[1] << 8) | (uint32_t)o[2];
}

void zui_fill(zrect r, uint32_t rgb) {
    clip(&r);
    for (int y = r.y; y < r.y + r.h; y++)
        for (int x = r.x; x < r.x + r.w; x++) canvas[y * CW + x] = rgb;
}

void zui_rrect(zrect r, int radius, uint32_t rgb, double alpha) {
    double hx = r.w / 2.0, hy = r.h / 2.0, cx = r.x + hx, cy = r.y + hy;
    double rr = radius;
    if (rr > hx) rr = hx;
    if (rr > hy) rr = hy;
    for (int y = r.y - 1; y <= r.y + r.h; y++)
        for (int x = r.x - 1; x <= r.x + r.w; x++) {
            double qx = fabs(x + 0.5 - cx) - (hx - rr);
            double qy = fabs(y + 0.5 - cy) - (hy - rr);
            double mx = qx > 0 ? qx : 0, my = qy > 0 ? qy : 0;
            double mn = qx > qy ? qx : qy;
            double d = hypot(mx, my) + (mn < 0 ? mn : 0) - rr;   /* SDF de caixa arredondada */
            double cov = 0.5 - d;
            if (cov > 1) cov = 1;
            if (cov > 0) put(x, y, rgb, cov * alpha);
        }
}

static void tofu(int x0, int base, int adv, int px, uint32_t rgb) {
    int l = x0 + 1, rt = x0 + adv - 2, top = base - px * 7 / 10;
    if (rt <= l) return;
    for (int x = l; x <= rt; x++) { put(x, top, rgb, 1); put(x, base, rgb, 1); }
    for (int y = top; y <= base; y++) { put(l, y, rgb, 1); put(rt, y, rgb, 1); }
}

void zui_text(int px, int x, int y, uint32_t rgb, const char *s) {
    int base = y + zfont_ascent(px), pen = x, k;
    uint32_t cp;
    zfglyph g;
    while ((k = zutf8_next(s, &cp)) > 0) {
        if (zfont_get(cp, px, &g)) {
            for (int j = 0; j < g.h; j++)
                for (int i = 0; i < g.w; i++) {
                    unsigned char a = g.bmp[j * g.w + i];
                    if (a) put(pen + g.xo + i, base + g.yo + j, rgb, a / 255.0);
                }
        } else {
            tofu(pen, base, g.adv, px, rgb);
        }
        pen += g.adv;
        s += k;
    }
}

void zui_flush(zrect r) {
    if (!fbmem) return;
    clip(&r);
    for (int y = r.y; y < r.y + r.h; y++)
        memcpy(fbmem + (size_t)y * fbstride + r.x * 4, canvas + y * CW + r.x, (size_t)r.w * 4);
}
