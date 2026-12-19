/* Teste de host do zui: (1) zui_rrect rapido = referencia antiga (SDF com hypot em todo pixel), bit a bit,
 * com recorte e fundo aleatorio; (2) zui_rrect_fura nao toca os furos e e igual fora deles; (3) lote de
 * flush (zui_lote_*): nada vai a fb antes do fim; no fim, uma copia so cobre tudo o que foi pedido. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zui.h"

static int fails_n = 0, checks_n = 0;
#define CHECK(c) do { checks_n++; if (!(c)) { fails_n++; fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define W 160
#define H 120
static uint32_t ref[W * H];
static zrect rclip;

static unsigned rnd_s = 12345;
static unsigned rnd(void) { rnd_s = rnd_s * 1103515245u + 12345u; return (rnd_s >> 8) & 0xffffff; }

/* referencia: o put e o zui_rrect de antes da otimizacao (copia literal) */
static void ref_put(int x, int y, uint32_t rgb, double a)
{
    uint32_t *p, d;
    int ai, o[3], s[3], t[3];
    if (x < rclip.x || y < rclip.y || x >= rclip.x + rclip.w || y >= rclip.y + rclip.h || a <= 0) return;
    if (a > 1) a = 1;
    ai = (int)(a * 255 + 0.5);
    p = &ref[y * W + x];
    d = *p;
    s[0] = (rgb >> 16) & 255; s[1] = (rgb >> 8) & 255; s[2] = rgb & 255;
    t[0] = (d >> 16) & 255; t[1] = (d >> 8) & 255; t[2] = d & 255;
    for (int i = 0; i < 3; i++) o[i] = (s[i] * ai + t[i] * (255 - ai) + 127) / 255;
    *p = ((uint32_t)o[0] << 16) | ((uint32_t)o[1] << 8) | (uint32_t)o[2];
}

static void ref_rrect(zrect r, int radius, uint32_t rgb, double alpha, const zrect *furo, int nf)
{
    double hx = r.w / 2.0, hy = r.h / 2.0, cx = r.x + hx, cy = r.y + hy;
    double rr = radius;
    if (r.w <= 0 || r.h <= 0 || alpha <= 0) return;
    if (rr < 0) rr = 0;
    if (rr > hx) rr = hx;
    if (rr > hy) rr = hy;
    int x0 = r.x - 1 < 0 ? 0 : r.x - 1, y0 = r.y - 1 < 0 ? 0 : r.y - 1;
    int x1 = r.x + r.w + 1 > W ? W : r.x + r.w + 1, y1 = r.y + r.h + 1 > H ? H : r.y + r.h + 1;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            int no_furo = 0;
            for (int k = 0; k < nf; k++)
                if (x >= furo[k].x && x < furo[k].x + furo[k].w && y >= furo[k].y && y < furo[k].y + furo[k].h) no_furo = 1;
            if (no_furo) continue;
            double qx = fabs(x + 0.5 - cx) - (hx - rr);
            double qy = fabs(y + 0.5 - cy) - (hy - rr);
            double mx = qx > 0 ? qx : 0, my = qy > 0 ? qy : 0;
            double mn = qx > qy ? qx : qy;
            double d = hypot(mx, my) + (mn < 0 ? mn : 0) - rr;
            double cov = 0.5 - d;
            if (cov > 1) cov = 1;
            if (cov > 0) ref_put(x, y, rgb, cov * alpha);
        }
}

static void fundo(void)
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint32_t c = rnd();
            ref[y * W + x] = c;
            zui_clip_reset();
            zui_fill((zrect){x, y, 1, 1}, c);
        }
}

static int iguais(void)
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (zui_get(x, y) != ref[y * W + x]) return 0;
    return 1;
}

static void test_rrect_igual(void)
{
    static const double alfas[] = {1, 0.999, 0.998, 0.30, 0.05, 0.45, 0.16, 0.7};
    int ok = 1;
    for (int it = 0; it < 600; it++) {
        zrect r = {(int)(rnd() % (W + 40)) - 20, (int)(rnd() % (H + 40)) - 20, (int)(rnd() % 90), (int)(rnd() % 70)};
        int rad = (int)(rnd() % 30) - 2;
        double a = alfas[rnd() % 8];
        uint32_t c = rnd();
        fundo();
        if (it % 3 == 0) {
            rclip = (zrect){(int)(rnd() % W), (int)(rnd() % H), (int)(rnd() % W), (int)(rnd() % H)};
            if (rclip.x + rclip.w > W) rclip.w = W - rclip.x;
            if (rclip.y + rclip.h > H) rclip.h = H - rclip.y;
        } else {
            rclip = (zrect){0, 0, W, H};
        }
        zui_clip(rclip);
        zui_rrect(r, rad, c, a);
        zui_clip_reset();
        ref_rrect(r, rad, c, a, NULL, 0);
        if (!iguais()) { ok = 0; fprintf(stderr, "rrect diferente: it %d r=%d,%d,%d,%d rad %d a %.3f\n", it, r.x, r.y, r.w, r.h, rad, a); break; }
    }
    CHECK(ok);
}

static void test_rrect_furo(void)
{
    int ok = 1;
    for (int it = 0; it < 300; it++) {
        zrect r = {(int)(rnd() % W) - 20, (int)(rnd() % H) - 20, 20 + (int)(rnd() % 100), 20 + (int)(rnd() % 80)};
        zrect f[2] = {{r.x + 2, r.y + 12, r.w - 4, r.h - 24}, {r.x + 12, r.y + 2, r.w - 24, r.h - 4}};
        int nf = (int)(rnd() % 3);
        if (it % 5 == 0) f[0] = (zrect){(int)(rnd() % W), (int)(rnd() % H), (int)(rnd() % 50), (int)(rnd() % 50)};
        uint32_t c = rnd();
        fundo();
        rclip = (zrect){0, 0, W, H};
        zui_rrect_fura(r, 15, c, 0.05, f, nf);
        ref_rrect(r, 15, c, 0.05, f, nf);
        if (!iguais()) { ok = 0; fprintf(stderr, "furo diferente: it %d\n", it); break; }
    }
    CHECK(ok);
}

static unsigned char fb[W * H * 4];
static int fb_igual_quadro(zrect r)
{
    for (int y = r.y; y < r.y + r.h; y++)
        for (int x = r.x; x < r.x + r.w; x++) {
            uint32_t v;
            memcpy(&v, fb + (y * W + x) * 4, 4);
            if (v != zui_get(x, y)) return 0;
        }
    return 1;
}
static int fb_todo(uint32_t c, zrect fora)   /* todo pixel fora de 'fora' ainda vale c */
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint32_t v;
            if (x >= fora.x && x < fora.x + fora.w && y >= fora.y && y < fora.y + fora.h) continue;
            memcpy(&v, fb + (y * W + x) * 4, 4);
            if (v != c) return 0;
        }
    return 1;
}

static void test_lote(void)
{
    zui_close();
    memset(fb, 0x11, sizeof fb);
    zui_open_fake(W, H, fb, W * 4);
    zui_fill((zrect){0, 0, W, H}, 0x223344);
    zui_lote_inicio();
    zui_flush((zrect){10, 10, 20, 5});
    zui_lote_inicio();                          /* aninhado: o fim de dentro nao copia */
    zui_flush((zrect){100, 80, 30, 30});
    zui_lote_fim();
    CHECK(fb_todo(0x11111111u, (zrect){0, 0, 0, 0}));   /* nada copiado ainda */
    zui_flush((zrect){-5, 50, 10, 10});         /* fora do quadro: recortado */
    zui_lote_fim();
    CHECK(fb_igual_quadro((zrect){10, 10, 20, 5}));
    CHECK(fb_igual_quadro((zrect){100, 80, 30, 30}));
    CHECK(fb_igual_quadro((zrect){0, 50, 5, 10}));
    /* fora da uniao (x 0..130, y 10..110) nada foi copiado */
    CHECK(fb_todo(0x11111111u, (zrect){0, 10, 130, 100}));
    /* fora do lote: copia na hora */
    memset(fb, 0x11, sizeof fb);
    zui_flush((zrect){0, 0, 4, 4});
    CHECK(fb_igual_quadro((zrect){0, 0, 4, 4}));
    CHECK(fb_todo(0x11111111u, (zrect){0, 0, 4, 4}));
    /* lote vazio: nada copiado */
    memset(fb, 0x11, sizeof fb);
    zui_lote_inicio();
    zui_lote_fim();
    CHECK(fb_todo(0x11111111u, (zrect){0, 0, 0, 0}));
    /* fim sem inicio nao quebra nem deixa o lote preso */
    zui_lote_fim();
    zui_flush((zrect){0, 0, 4, 4});
    CHECK(fb_igual_quadro((zrect){0, 0, 4, 4}));
    zui_close();
    zui_open_mem(W, H);
}

/* zui_mudo (zterm oculto): nenhum caminho ao fb (flush simples, lote e fim de lote) copia com mudo ligado */
static void test_mudo(void)
{
    static unsigned char fbt[W * H * 4];
    zrect r = {10, 10, 40, 30};
    memset(fbt, 0, sizeof fbt);
    zui_open_fake(W, H, fbt, W * 4);
    zui_mudo(1);
    zui_fill(r, 0xff0000u);
    zui_flush(r);
    zui_lote_inicio();
    zui_flush(r);
    zui_lote_fim();
    CHECK(fbt[(12 * W + 12) * 4] == 0 && fbt[(12 * W + 12) * 4 + 2] == 0);   /* o fb continua zero */
    zui_mudo(0);
    zui_flush(r);
    CHECK(fbt[(12 * W + 12) * 4 + 2] == 0xff);                               /* com mudo desligado, copia */
    zui_mudo(0);
    zui_open_mem(W, H);
}

int main(void)
{
    zui_open_mem(W, H);
    test_mudo();
    test_rrect_igual();
    test_rrect_furo();
    test_lote();
    zui_close();
    if (fails_n) { fprintf(stderr, "test_zui: %d de %d falharam\n", fails_n, checks_n); return 1; }
    printf("test_zui: %d checagens ok\n", checks_n);
    return 0;
}
