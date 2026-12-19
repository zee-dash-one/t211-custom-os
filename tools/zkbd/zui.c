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
static zrect clipr;            /* recorte de desenho (zui_clip); fora dele put() nao escreve */
static unsigned char *fbmem;
static int fbstride;
static int lote_n, lote_tem, lx0, ly0, lx1, ly1;   /* lote de flush (zui_lote_*) */

static void fb_init(int w, int h) {
    CW = w; CH = h;
    clipr = (zrect){0, 0, w, h};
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
    lote_n = 0;
    lote_tem = 0;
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

void zui_clip(zrect r) {
    int x1 = r.x + r.w, y1 = r.y + r.h;
    if (r.x < 0) r.x = 0;
    if (r.y < 0) r.y = 0;
    if (x1 > CW) x1 = CW;
    if (y1 > CH) y1 = CH;
    clipr = (zrect){r.x, r.y, x1 - r.x, y1 - r.y};
    if (clipr.w < 0) clipr.w = 0;
    if (clipr.h < 0) clipr.h = 0;
}

void zui_clip_reset(void) { clipr = (zrect){0, 0, CW, CH}; }

/* mistura rgb sobre o pixel com alfa 0..1 (so dentro do recorte) */
static void put(int x, int y, uint32_t rgb, double a) {
    uint32_t *p, d;
    int ai, o[3], s[3], t[3];
    if (x < clipr.x || y < clipr.y || x >= clipr.x + clipr.w || y >= clipr.y + clipr.h || a <= 0) return;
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
    int x0 = r.x > clipr.x ? r.x : clipr.x, y0 = r.y > clipr.y ? r.y : clipr.y;
    int x1 = r.x + r.w < clipr.x + clipr.w ? r.x + r.w : clipr.x + clipr.w;
    int y1 = r.y + r.h < clipr.y + clipr.h ? r.y + r.h : clipr.y + clipr.h;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) canvas[y * CW + x] = rgb;
}

/* caixa arredondada (SDF com antialias). Mesmo resultado, bit a bit, da formula d = hypot(max(qx,0),max(qy,0))
   + min(max(qx,qy),0) - r em todo pixel: hypot so nos cantos (qx>0 e qy>0); fora deles hypot(q,0) = q exato.
   Laco so dentro do recorte; cobertura cheia grava a cor direto (o put daria o mesmo valor). Pixels dentro de
   algum furo nao sao tocados (o chamador garante que algo opaco vai cobri-los depois). */
static void rrect_core(zrect r, int radius, uint32_t rgb, double alpha, const zrect *furo, int nf) {
    double hx = r.w / 2.0, hy = r.h / 2.0, cx = r.x + hx, cy = r.y + hy;
    double rr = radius;
    if (r.w <= 0 || r.h <= 0 || alpha <= 0) return;
    if (rr < 0) rr = 0;
    if (rr > hx) rr = hx;
    if (rr > hy) rr = hy;
    int x0 = r.x - 1, y0 = r.y - 1, x1 = r.x + r.w + 1, y1 = r.y + r.h + 1;
    if (x0 < clipr.x) x0 = clipr.x;
    if (y0 < clipr.y) y0 = clipr.y;
    if (x1 > clipr.x + clipr.w) x1 = clipr.x + clipr.w;
    if (y1 > clipr.y + clipr.h) y1 = clipr.y + clipr.h;
    for (int y = y0; y < y1; y++) {
        double qy = fabs(y + 0.5 - cy) - (hy - rr);
        int fx0[4], fx1[4], nfr = 0;
        for (int k = 0; k < nf && nfr < 4; k++)
            if (y >= furo[k].y && y < furo[k].y + furo[k].h && furo[k].w > 0) {
                fx0[nfr] = furo[k].x; fx1[nfr] = furo[k].x + furo[k].w; nfr++;
            }
        uint32_t *row = canvas + y * CW;
        for (int x = x0; x < x1; x++) {
            int k;
            for (k = 0; k < nfr; k++)
                if (x >= fx0[k] && x < fx1[k]) break;
            if (k < nfr) { x = fx1[k] - 1; continue; }     /* pula o resto do furo nesta linha */
            double qx = fabs(x + 0.5 - cx) - (hx - rr), d;
            if (qx > 0 && qy > 0) d = hypot(qx, qy) - rr;
            else if (qx > 0) d = qx - rr;
            else if (qy > 0) d = qy - rr;
            else d = (qx > qy ? qx : qy) - rr;
            double cov = 0.5 - d;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            double a = cov * alpha;
            if (a > 1) a = 1;
            if ((int)(a * 255 + 0.5) >= 255) row[x] = rgb;
            else put(x, y, rgb, a);
        }
    }
}

void zui_rrect(zrect r, int radius, uint32_t rgb, double alpha) { rrect_core(r, radius, rgb, alpha, NULL, 0); }

void zui_pixel(int x, int y, uint32_t rgb, double alpha) { put(x, y, rgb, alpha); }

void zui_rrect_fura(zrect r, int radius, uint32_t rgb, double alpha, const zrect *furos, int n) {
    if (n > 4) n = 4;
    rrect_core(r, radius, rgb, alpha, furos, n < 0 ? 0 : n);
}

/* distancia do ponto ao segmento */
static double seg_dist(double px, double py, double ax, double ay, double bx, double by) {
    double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, t = 0;
    if (l2 > 0) t = ((px - ax) * dx + (py - ay) * dy) / l2;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return hypot(px - (ax + t * dx), py - (ay + t * dy));
}

static void bbox_clip(double x0, double y0, double x1, double y1, int *bx0, int *by0, int *bx1, int *by1) {
    *bx0 = (int)floor(x0) - 1; *by0 = (int)floor(y0) - 1;
    *bx1 = (int)ceil(x1) + 1;  *by1 = (int)ceil(y1) + 1;
    if (*bx0 < 0) *bx0 = 0;
    if (*by0 < 0) *by0 = 0;
    if (*bx1 > CW) *bx1 = CW;
    if (*by1 > CH) *by1 = CH;
}

void zui_line(double x0, double y0, double x1, double y1, double th, uint32_t rgb, double alpha) {
    int bx0, by0, bx1, by1;
    if (th <= 0 || alpha <= 0) return;
    bbox_clip(fmin(x0, x1) - th, fmin(y0, y1) - th, fmax(x0, x1) + th, fmax(y0, y1) + th, &bx0, &by0, &bx1, &by1);
    for (int y = by0; y < by1; y++)
        for (int x = bx0; x < bx1; x++) {
            double d = seg_dist(x + 0.5, y + 0.5, x0, y0, x1, y1);
            double cov = th / 2 - d + 0.5;
            if (cov > 1) cov = 1;
            if (cov > 0) put(x, y, rgb, cov * alpha);
        }
}

void zui_disc(double cx, double cy, double r, uint32_t rgb, double alpha) {
    int bx0, by0, bx1, by1;
    if (r <= 0 || alpha <= 0) return;
    bbox_clip(cx - r, cy - r, cx + r, cy + r, &bx0, &by0, &bx1, &by1);
    for (int y = by0; y < by1; y++)
        for (int x = bx0; x < bx1; x++) {
            double d = hypot(x + 0.5 - cx, y + 0.5 - cy);
            double cov = r - d + 0.5;
            if (cov > 1) cov = 1;
            if (cov > 0) put(x, y, rgb, cov * alpha);
        }
}

/* poligono por amostragem 4x4 (even-odd): bordas suaves nos icones pequenos */
void zui_poly(const double *xy, int n, uint32_t rgb, double alpha) {
    double mnx = 1e9, mny = 1e9, mxx = -1e9, mxy = -1e9;
    int bx0, by0, bx1, by1;
    if (n < 3 || alpha <= 0) return;
    for (int i = 0; i < n; i++) {
        if (xy[2 * i] < mnx) mnx = xy[2 * i];
        if (xy[2 * i] > mxx) mxx = xy[2 * i];
        if (xy[2 * i + 1] < mny) mny = xy[2 * i + 1];
        if (xy[2 * i + 1] > mxy) mxy = xy[2 * i + 1];
    }
    bbox_clip(mnx, mny, mxx, mxy, &bx0, &by0, &bx1, &by1);
    for (int y = by0; y < by1; y++)
        for (int x = bx0; x < bx1; x++) {
            int hit = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++) {
                    double px = x + (sx + 0.5) / 4, py = y + (sy + 0.5) / 4;
                    int in = 0;
                    for (int i = 0, j = n - 1; i < n; j = i++) {
                        double yi = xy[2 * i + 1], yj = xy[2 * j + 1];
                        if ((yi > py) != (yj > py) &&
                            px < (xy[2 * j] - xy[2 * i]) * (py - yi) / (yj - yi) + xy[2 * i])
                            in = !in;
                    }
                    hit += in;
                }
            if (hit) put(x, y, rgb, alpha * hit / 16.0);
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

/* lote: zui_flush so acumula a uniao; o fim do lote de fora copia tudo de uma vez (um quadro so na tela) */

void zui_lote_inicio(void) {
    if (lote_n++ == 0) lote_tem = 0;
}

static int mudo;                 /* zui_mudo: 1 = nada chega ao fb (zterm oculto). Todo caminho ao fb passa por copia() */

static void copia(zrect r) {
    if (!fbmem || mudo || r.w <= 0 || r.h <= 0) return;
    for (int y = r.y; y < r.y + r.h; y++)
        memcpy(fbmem + (size_t)y * fbstride + r.x * 4, canvas + y * CW + r.x, (size_t)r.w * 4);
}

void zui_lote_fim(void) {
    if (lote_n <= 0) { lote_n = 0; return; }
    if (--lote_n == 0 && lote_tem) {
        lote_tem = 0;
        copia((zrect){lx0, ly0, lx1 - lx0, ly1 - ly0});
    }
}

void zui_mudo(int on) { mudo = on ? 1 : 0; }

void zui_flush(zrect r) {
    clip(&r);
    if (r.w <= 0 || r.h <= 0) return;
    if (lote_n > 0) {
        if (!lote_tem) { lx0 = r.x; ly0 = r.y; lx1 = r.x + r.w; ly1 = r.y + r.h; lote_tem = 1; }
        else {
            if (r.x < lx0) lx0 = r.x;
            if (r.y < ly0) ly0 = r.y;
            if (r.x + r.w > lx1) lx1 = r.x + r.w;
            if (r.y + r.h > ly1) ly1 = r.y + r.h;
        }
        return;
    }
    copia(r);
}

