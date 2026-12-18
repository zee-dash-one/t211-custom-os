#ifndef ZNUM_H
#define ZNUM_H
#include <stddef.h>
#include "zkbd.h"
#include "znumst.h"

/* Painel numerico flutuante (fn + #, Tarefa 9): NUM e CALC sobre o terminal, destino = o terminal.
   Estado puro em znumst.[ch]; aqui so desenho, toque e popups. Toque fora do painel e ignorado. */

enum { ZNUM_NONE, ZNUM_REDRAW, ZNUM_SEND, ZNUM_CLOSE };
#define ZNUM_OUT ZN_OUT_MAX   /* buffer do texto enviado (zterm.c): nunca truncado */

/* conf = arquivo de configuracao (numfmt=); lido ao abrir pela primeira vez, regravado pelo chip ISO/PT-BR */
void znum_open(const char *conf);
int znum_is_open(void);
void znum_close(void);
/* area do painel mais o popup aberto (0 quando fechado) */
zrect znum_bounds(void);
/* desenha o painel (se aberto) e manda o quadro para a tela */
void znum_draw(void);
/* toque com o painel aberto. ZNUM_SEND: out tem o texto a mandar ao terminal (painel fechou) */
int znum_touch(const ztouch *ev, char *out, size_t outn);
#endif
