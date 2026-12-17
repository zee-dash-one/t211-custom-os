#ifndef ZUI_H
#define ZUI_H
#include <stdint.h>

#ifndef ZRECT_DEFINED
#define ZRECT_DEFINED
typedef struct { int x, y, w, h; } zrect;   /* mesma definicao do plano (zkbd.h, Task 3) */
#endif

/* Quadro em memoria (0x00RRGGBB) espelhado no /dev/fb0 (1024x600, stride da fb).
   Coordenadas em pixels, origem no canto superior esquerdo.
   zui_text: y e o TOPO da linha; a linha de base fica em y + zfont_ascent(px). */

void zui_open(void);                      /* abre /dev/fb0 e o quadro (so no aparelho) */
void zui_open_mem(int w, int h);          /* so quadro em memoria (testes no servidor) */
void zui_open_fake(int w, int h, unsigned char *fakefb, int stride); /* teste: fb falsa */
void zui_close(void);                     /* libera o quadro (testes com ASan) */
uint32_t zui_get(int x, int y);           /* le um pixel do quadro (testes) */
void zui_fill(zrect r, uint32_t rgb);
void zui_rrect(zrect r, int radius, uint32_t rgb, double alpha); /* borda suave (antialias) */
void zui_text(int px, int x, int y, uint32_t rgb, const char *utf8);
void zui_flush(zrect r);                  /* copia so o retangulo para o fb (no-op sem fb) */

#endif
