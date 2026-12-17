/* Ajudante da checagem de glifos: le caracteres UTF-8 (um por linha) da entrada e imprime
   "U+XXXX 1" (a cadeia de fontes tem o glifo) ou "U+XXXX 0". Uso: glyph_has FONTE... */
#include <stdio.h>
#include <string.h>
#include "../zfont.h"

int main(int argc, char **argv) {
    char linha[256];
    if (argc < 2) { fprintf(stderr, "uso: glyph_has FONTE...\n"); return 2; }
    if (zfont_init((const char *const *)(argv + 1), argc - 1) == 0) { fprintf(stderr, "nenhuma fonte abriu\n"); return 2; }
    while (fgets(linha, sizeof linha, stdin)) {
        uint32_t cp;
        linha[strcspn(linha, "\r\n")] = 0;
        if (!linha[0]) continue;
        zutf8_next(linha, &cp);
        printf("U+%04X %d\n", (unsigned)cp, zfont_has(cp));
    }
    return 0;
}
