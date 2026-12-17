/* Aparelho: desenha os glifos (stdin: um caractere por linha) em paginas de 140 celulas.
   Uso: dev_glyphs PAGINA < glifos.txt. Desenha, copia para o fb e sai (sem laco). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../zfont.h"
#include "../zui.h"

#define MAXG 1024
#define COLS 10
#define ROWS 14
#define PER (COLS * ROWS)

static char lista[MAXG][64];
static const char *const FONTES[] = {
    "/usr/share/fonts/ztw/DejaVuSans.ttf",
    "/usr/share/fonts/ztw/FreeSans.ttf",
    "/usr/share/fonts/ztw/DejaVuMathTeXGyre.ttf",
};

int main(int argc, char **argv) {
    char buf[64], head[96];
    int pagina = argc > 1 ? atoi(argv[1]) : 0, ng = 0, nf;
    static const uint32_t BG = 0x101119, CARD = 0x151620, TXT = 0xe8e6f0, SUB = 0xb0adbf, ACC = 0xb6a4ec;

    while (ng < MAXG && fgets(buf, sizeof buf, stdin)) {
        buf[strcspn(buf, "\r\n")] = 0;
        if (!buf[0]) continue;
        snprintf(lista[ng], sizeof lista[0], "%s", buf);
        ng++;
    }
    nf = zfont_init(FONTES, 3);
    if (nf == 0) fprintf(stderr, "dev_glyphs: nenhuma fonte abriu (so tofu)\n");
    zui_open();
    zui_fill((zrect){0, 0, 1024, 600}, BG);
    snprintf(head, sizeof head, "zkbd glifos - pagina %d/%d - fontes %d", pagina + 1, (ng + PER - 1) / PER, nf);
    zui_text(18, 10, 6, ACC, head);

    for (int k = 0; k < PER; k++) {
        int i = pagina * PER + k, col = k % COLS, row = k / COLS;
        int x = 10 + col * 102, y = 34 + row * 38;
        uint32_t cp = 0;
        char lab[16];
        if (i >= ng) break;
        zutf8_next(lista[i], &cp);
        zui_rrect((zrect){x, y, 96, 34}, 6, CARD, 1.0);
        zui_text(26, x + 8, y + 3, TXT, lista[i]);
        snprintf(lab, sizeof lab, "U+%04X", (unsigned)cp);
        zui_text(11, x + 50, y + 12, SUB, lab);
    }

    /* linha ruim de proposito: bytes invalidos, U+FFFF e U+E000 (sem fonte) */
    zui_rrect((zrect){10, 570, 1004, 26}, 6, CARD, 1.0);
    zui_text(16, 18, 574, TXT, "ruins: \xff\xfe \xc0\x80 \xed\xa0\x80 \xef\xbf\xbf U+E000:\xee\x80\x80 fim");
    zui_flush((zrect){0, 0, 1024, 600});
    return 0;
}
