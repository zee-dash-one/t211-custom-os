/* Ajudante do aparelho: desenha a gaveta do teclado numa camada e sai (o quadro fica no fb).
   Uso: zkbd_demo [0 ABC | 1 123 | 2 #+=]. O painel tem de estar parado (dev_zkbd.sh cuida disso). */
#include <stdio.h>
#include <stdlib.h>
#include "../zkbd.h"
#include "../zui.h"
#include "../zfont.h"

static const char *const FONTES[] = {
    "/usr/share/fonts/ztw/DejaVuSans.ttf",
    "/usr/share/fonts/ztw/FreeSans.ttf",
    "/usr/share/fonts/ztw/DejaVuMathTeXGyre.ttf",
};

int main(int argc, char **argv) {
    int layer = argc > 1 ? atoi(argv[1]) : 0;
    if (layer < 0 || layer > 2) {
        fprintf(stderr, "uso: zkbd_demo [0|1|2]\n");
        return 2;
    }
    zrect tela = {0, 0, 1024, 600};
    zkbd_view v = {layer, 0, 0, 0, 0, -1};
    if (zfont_init(FONTES, 3) == 0) fprintf(stderr, "zkbd_demo: nenhuma fonte abriu (so tofu)\n");
    zui_open();
    zui_fill(tela, 0x0b0c12u);                /* fundo de pagina do mockup (bg-deep) atras da gaveta */
    zui_flush(tela);
    zkbd_draw(ZK_DRAWER, &v);
    zui_close();
    return 0;
}
