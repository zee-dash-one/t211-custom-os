#ifndef ZFONT_H
#define ZFONT_H
#include <stdint.h>

/* Fontes (stb_truetype) com cadeia de fallback: a 1a da lista e a preferida.
   px = altura do em em pixels. Glifo sem fonte na cadeia = quadradinho (tofu),
   nunca erro. Tudo e de uso single-thread. */

/* Carrega ate n fontes (troca as anteriores). Devolve quantas abriram; 0 = so tofu. */
int zfont_init(const char *const *paths, int n);

/* 1 se alguma fonte da cadeia tem o codepoint. */
int zfont_has(uint32_t cp);

/* Decodifica um caractere UTF-8 de s (terminada em NUL). Devolve bytes consumidos
   (0 so no fim da string). Byte invalido vira U+FFFD e consome 1 byte. */
int zutf8_next(const char *s, uint32_t *cp);

/* Largura em pixels do texto (soma dos avancos; tofu tem largura > 0). */
int zfont_text_w(int px, const char *utf8);

/* Libera fontes e cache (para testes com ASan: nada fica vivo ao sair). */
void zfont_close(void);
/* Quantos glifos (cp, px) estao no cache agora (limitado a ZF_CACHE_MAX). */
int zfont_cache_count(void);

/* Distancia do topo da linha ate a linha de base, em pixels. */
int zfont_ascent(int px);

/* Altura de linha da primeira fonte (ascent - descent + lineGap), em pixels. */
int zfont_line_h(int px);

typedef struct { const unsigned char *bmp; int w, h, xo, yo, adv; } zfglyph;

/* Preenche o glifo (alfa 0..255, w x h, deslocamento xo/yo a partir da base e do pen).
   Devolve 1 se havia glifo, 0 se e tofu (bmp NULL, adv do tofu).
   O ponteiro vale ate a proxima chamada de zfont. */
int zfont_get(uint32_t cp, int px, zfglyph *g);

#endif
