/* zvermodelo: parte pura do zver (sem terminal, sem arquivo). Largura UTF-8, quebra de linha
 * por colunas, cores SGR 256 a partir dos spans do zhl, busca de bytes e barra de estado. */
#ifndef ZVERMODELO_H
#define ZVERMODELO_H

#include <stddef.h>
#include "zhl.h"

/* Buffer de saida que cresce (malloc). falhou fica 1 se alguma escrita nao coube na memoria. */
typedef struct {
    char *p;
    size_t n, cap;
    int falhou;
} zvm_buf;

void zvm_buf_add(zvm_buf *b, const void *s, size_t n);
void zvm_buf_str(zvm_buf *b, const char *s);
void zvm_buf_libera(zvm_buf *b);

/* Forma exibida do caractere que comeca em s[i] (i < n): ate 4 bytes em out, quantos em *nout,
 * colunas em *cols. Devolve quantos bytes da entrada foram consumidos (>= 1). Tab vira 4
 * espacos; controles viram ^X (DEL: ^?); UTF-8 invalido vira '?'. */
size_t zvm_char(const unsigned char *s, size_t n, size_t i, char out[4], size_t *nout, size_t *cols);

/* Fim (exclusivo) da linha visual que comeca em ini e cabe em largura colunas. Sempre leva pelo
 * menos um caractere. *colunas recebe a largura usada. Se ini >= n, devolve n. */
size_t zvm_quebra(const unsigned char *s, size_t n, size_t ini, size_t largura, size_t *colunas);

/* Indice SGR 256 da classe, ou -1 para texto sem cor. */
int zvm_cor(zhl_classe c);

/* Escreve s[ini,fim) com cores. sp[0,nsp) ordenados e sem sobreposicao; *cur e o cursor que
 * avanca entre chamadas da mesma linha (comece em 0). Fecha a cor no fim do trecho. */
void zvm_pinta(zvm_buf *b, const unsigned char *s, size_t n, size_t ini, size_t fim,
               const zhl_span *sp, size_t nsp, size_t *cur);

#define ZVM_NAO ((size_t)-1)

/* Primeiro offset >= de onde a agulha ocorre em s[0,n), ou ZVM_NAO. */
size_t zvm_busca(const unsigned char *s, size_t n, size_t de, const char *agulha, size_t m);

/* Barra de estado "arquivo  linha X/Y  lingua", cortada em colunas (sem cortar UTF-8).
 * Devolve as colunas escritas. */
size_t zvm_barra(zvm_buf *b, const char *arq, size_t x, size_t y, const char *lingua, size_t colunas);

const char *zvm_nome_lingua(zhl_lang l);
size_t zvm_digitos(size_t v);

#endif
