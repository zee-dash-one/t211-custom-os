/* Testes de unidade (x86): decodificador UTF-8, cadeia de fontes, largura, robustez do zui. */
#include <stdio.h>
#include <string.h>
#include "../zfont.h"
#include "../zui.h"

static int falhas = 0;
#define CHECA(c, msg) do { if (!(c)) { printf("FALHA: %s (%s:%d)\n", msg, __FILE__, __LINE__); falhas++; } } while (0)

static void check_decode(const char *s, const uint32_t *esperado, int n, const char *nome) {
    int pos = 0, i = 0;
    uint32_t cp;
    int k;
    while ((k = zutf8_next(s + pos, &cp)) > 0) {
        if (i >= n || cp != esperado[i]) {
            printf("FALHA: %s: caractere %d = U+%04X\n", nome, i, (unsigned)cp);
            falhas++;
            return;
        }
        pos += k;
        i++;
    }
    CHECA(i == n, nome);
}

int main(void) {
    const uint32_t FFFD = 0xFFFD;
    uint32_t ok_ascii[] = {'a'}, ok_euro[] = {0x20AC}, ok_4b[] = {0x1F4CB};
    uint32_t ff_fe[] = {FFFD, FFFD};
    uint32_t overl2[] = {FFFD, FFFD};        /* C0 80 */
    uint32_t overl3[] = {FFFD, FFFD, FFFD};  /* E0 80 80 */
    uint32_t surr[] = {FFFD, FFFD, FFFD};    /* ED A0 80 */
    uint32_t big[] = {FFFD, FFFD, FFFD, FFFD}; /* F4 90 80 80 */
    uint32_t trunc[] = {FFFD, FFFD};         /* E2 82 e fim */
    uint32_t ffff[] = {0xFFFF};
    uint32_t mix[] = {'o', FFFD, 'k', 0x20AC};

    check_decode("a", ok_ascii, 1, "ascii");
    check_decode("\xe2\x82\xac", ok_euro, 1, "euro");
    check_decode("\xf0\x9f\x93\x8b", ok_4b, 1, "4 bytes");
    check_decode("\xff\xfe", ff_fe, 2, "ff fe");
    check_decode("\xc0\x80", overl2, 2, "overlong 2");
    check_decode("\xe0\x80\x80", overl3, 3, "overlong 3");
    check_decode("\xed\xa0\x80", surr, 3, "surrogate");
    check_decode("\xf4\x90\x80\x80", big, 4, "acima de 10FFFF");
    check_decode("\xe2\x82", trunc, 2, "truncado no fim");
    check_decode("\xef\xbf\xbf", ffff, 1, "U+FFFF");
    check_decode("o\xff" "k\xe2\x82\xac", mix, 4, "misto");

    /* fontes do servidor: cadeia do plano (DejaVu, FreeSans, MathTeX) */
    static const char *const cadeia[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuMathTeXGyre.ttf",
    };
    CHECA(zfont_init(cadeia, 3) == 3, "carregar as 3 fontes");
    CHECA(zfont_line_h(16) > zfont_ascent(16) && zfont_line_h(16) < 2 * 16, "altura de linha entre ascent e 2 em");
    CHECA(zfont_line_h(32) > zfont_line_h(16), "altura de linha cresce com o tamanho");
    CHECA(zfont_has('a'), "has a");
    CHECA(zfont_has(0x2460), "has circulado a (FreeSans)");
    CHECA(zfont_has(0x20BF), "has bitcoin (FreeSans)");
    CHECA(zfont_has(0x210A), "has script g (MathTeX)");
    CHECA(!zfont_has(0xE000), "PUA sem fonte");
    CHECA(!zfont_has(0xFFFF), "FFFF sem fonte");

    CHECA(zfont_text_w(20, "a") > 0, "largura de a");
    CHECA(zfont_text_w(20, "ab") > zfont_text_w(20, "a"), "largura cresce ab > a");
    CHECA(zfont_text_w(20, "abc") > zfont_text_w(20, "ab"), "largura cresce abc > ab");
    CHECA(zfont_text_w(20, "\xef\xbf\xbf") > 0, "tofu de U+FFFF tem largura");
    CHECA(zfont_text_w(20, "\xff\xfe") > 0, "bytes invalidos tem largura");
    CHECA(zfont_ascent(20) > 0, "ascent");

    /* sem fonte nenhuma: tudo vira tofu, nada aborta */
    CHECA(zfont_init(cadeia, 0) == 0, "cadeia vazia");
    CHECA(zfont_text_w(20, "abc") > 0, "tofu sem fonte");
    CHECA(zfont_init(cadeia, 3) == 3, "recarregar fontes");

    /* zui em memoria: texto ruim e fora da tela nao derrubam */
    zui_open_mem(300, 80);
    zui_fill((zrect){0, 0, 300, 80}, 0x101119);
    zui_text(20, 4, 4, 0xe8e6f0, "\xff\xfe \xc0\x80 \xed\xa0\x80 \xef\xbf\xbf ok \xe2\x82");
    zui_text(20, -50, -50, 0xe8e6f0, "fora da tela");
    zui_text(20, 290, 70, 0xe8e6f0, "borda direita");
    zui_rrect((zrect){10, 40, 80, 30}, 8, 0x3c3458, 0.5);
    CHECA(zui_get(0, 0) == 0x101119, "fundo preenchido");
    CHECA(zui_get(40, 55) != 0x101119, "retangulo arredondado pintou");
    CHECA(zui_get(10, 40) == 0x101119, "canto arredondado nao pinta o canto");
    zui_close();

    /* flush real: fb falsa com stride 4096 e guardas em volta; so o retangulo (recortado) pode mudar */
    {
        enum { FW = 1024, FH = 600, STR = 4096, G = 64 };
        static unsigned char mem[G + STR * FH + G];
        unsigned char *fb = mem + G;
        static const zrect casos[] = {
            {-5, -5, 1000, 1000}, {1020, 590, 50, 50}, {0, 0, 0, 0}, {500, 300, -3, -3},
            {-100, 700, 50, 50}, {300, 100, 40, 20},
        };
        int nc = (int)(sizeof casos / sizeof casos[0]);
        for (int c = 0; c < nc; c++) {
            zrect r = casos[c];
            int x0 = r.x < 0 ? 0 : r.x, y0 = r.y < 0 ? 0 : r.y;
            int x1 = r.x + r.w > FW ? FW : r.x + r.w, y1 = r.y + r.h > FH ? FH : r.y + r.h;
            int dentro = x1 > x0 && y1 > y0;
            memset(mem, 0x55, sizeof mem);
            zui_open_fake(FW, FH, fb, STR);
            zui_fill((zrect){0, 0, FW, FH}, 0x00C0FFEE);
            zui_fill((zrect){0, 0, 0, 0}, 0x0);   /* vazio nao mexe */
            zui_flush(r);
            int bad = 0;
            for (int i = 0; i < G; i++) if (mem[i] != 0x55 || mem[G + STR * FH + i] != 0x55) bad++;
            for (int y = 0; y < FH; y++)
                for (int x = 0; x < FW; x++) {
                    unsigned char *p = fb + y * STR + x * 4;
                    int in = dentro && x >= x0 && x < x1 && y >= y0 && y < y1;
                    if (in) {
                        if (p[0] != 0xEE || p[1] != 0xFF || p[2] != 0xC0) bad++;
                    } else if (p[0] != 0x55 || p[1] != 0x55 || p[2] != 0x55 || p[3] != 0x55) bad++;
                }
            /* a faixa de padding (x >= 1024 dentro de cada linha) tambem nao pode mudar */
            for (int y = 0; y < FH; y++)
                for (int x = FW * 4; x < STR; x++) if (fb[y * STR + x] != 0x55) bad++;
            if (bad) { printf("FALHA: flush (%d,%d,%d,%d): %d bytes errados\n", r.x, r.y, r.w, r.h, bad); falhas++; }
            zui_close();
        }
    }

    /* cache de glifos: ~3000 pares (glifo, tamanho) distintos; repetir da o mesmo resultado
       mesmo com esvaziamentos, e o cache fica limitado */
    {
        enum { N = 3000 };
        static unsigned long sig[N][3];
        int n = 0, maxc = 0, diff = 0;
        for (uint32_t cp = 0x21; cp < 0x2400 && n < N; cp++)
            for (int px = 8; px < 40 && n < N; px++) {
                zfglyph g;
                unsigned long soma = 0;
                zfont_get(cp, px, &g);
                if (g.bmp) for (int k = 0; k < g.w * g.h; k++) soma = soma * 31 + g.bmp[k];
                sig[n][0] = soma; sig[n][1] = (unsigned long)(g.adv * 1000 + g.w * 10 + g.h); sig[n][2] = cp;
                n++;
                if (zfont_cache_count() > 3072) maxc = zfont_cache_count();
            }
        CHECA(n == N, "pares suficientes");
        CHECA(maxc == 0, "cache nunca passa de 3072");
        n = 0;
        for (uint32_t cp = 0x21; cp < 0x2400 && n < N; cp++)
            for (int px = 8; px < 40 && n < N; px++) {
                zfglyph g;
                unsigned long soma = 0;
                zfont_get(cp, px, &g);
                if (g.bmp) for (int k = 0; k < g.w * g.h; k++) soma = soma * 31 + g.bmp[k];
                if (soma != sig[n][0] || (unsigned long)(g.adv * 1000 + g.w * 10 + g.h) != sig[n][1]) diff++;
                n++;
            }
        CHECA(diff == 0, "segunda passada igual a primeira (cache nao corrompe)");
        CHECA(zfont_cache_count() <= 3072, "memoria limitada");
    }
    zfont_close();

    if (falhas) { printf("test_zfont: %d falha(s)\n", falhas); return 1; }
    printf("test_zfont: ok\n");
    return 0;
}
