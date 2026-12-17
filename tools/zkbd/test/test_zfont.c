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
    zui_flush((zrect){0, 0, 300, 80});
    zui_flush((zrect){-5, -5, 1000, 1000});
    CHECA(zui_get(0, 0) == 0x101119, "fundo preenchido");
    CHECA(zui_get(40, 55) != 0x101119, "retangulo arredondado pintou");
    CHECA(zui_get(10, 40) == 0x101119, "canto arredondado nao pinta o canto");

    if (falhas) { printf("test_zfont: %d falha(s)\n", falhas); return 1; }
    printf("test_zfont: ok\n");
    return 0;
}
