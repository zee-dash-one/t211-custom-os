#ifndef KEYMAP_H
#define KEYMAP_H
#include <stddef.h>
#include "zkbd.h"

/* Traduz uma tecla do teclado (zkey) para os bytes que o terminal (xterm) espera no pty.
   Grava em out (sem NUL). Devolve o numero de bytes; 0 = nada a enviar (ZS_NONE, paineis,
   codepoint invalido) ou buffer pequeno demais (nunca escreve alem de n). */
size_t keymap_bytes(const zkey *k, char *out, size_t n);

#endif
