#ifndef ZHOME_H
#define ZHOME_H
#include <stddef.h>
#include "zsys.h"

/* Tela Dispositivo (tela inicial do zwatcher), desenhada no quadro do zui (1024x600). Fonte do desenho:
 * docs/design/dashboard-mock, tela Dispositivo. Cada cartao tem a sua regiao: o redesenho repinta so o cartao
 * cujo conteudo mudou e copia so a sua regiao para o fb. A fonte (zfont_init) e o quadro (zui_open*) sao do
 * chamador. Os dados que nao vem de zsys (BT, Wi-Fi, hora, tailnet, tempo ligado) entram por zhome_extra_set. */

typedef enum { ZH_NADA, ZH_TERMINAL, ZH_CONFIG } zhome_alvo;

/* Dados extras. Sem dado: -1 (padrao ate o zwatcher chamar zhome_extra_set). */
typedef struct zhome_extra {
    int tailnet;          /* 1 conectado, 0 off, -1 sem dado. O IP nunca entra aqui. */
    int bt;               /* 1 ligado, 0 desligado, -1 sem dado */
    int wifi;             /* barras 0..4, -1 sem dado */
    long long ligado_s;   /* segundos desde que ligou, -1 sem dado */
    int hora_ok;          /* 0: relogio nao confiavel, mostra --:-- e data --. */
    int hora, minuto;     /* 0..23, 0..59 */
    int dia_semana;       /* 0 domingo .. 6 sabado */
    int dia, mes;         /* dia 1..31, mes 1..12 */
} zhome_extra;

void zhome_extra_set(const zhome_extra *e);
/* Tela trancada (tela sempre ligada): on=1 desenha o cadeado e "BLOQUEADO" (faixa do subtitulo, engrenagem e aba
 * TERMINAL). Os alvos de toque nao mudam. Vale no proximo zhome_desenha(tudo=1). */
void zhome_trancado(int on);
/* Desenha a tela. tudo=1 repinta o quadro inteiro e copia a tela toda para o fb; tudo=0 repinta so os
 * cartoes que mudaram. O zwatcher DEVE chamar tudo=1 ao voltar de qualquer outra tela (terminal, Config,
 * tela de PIN, tela apagada): o fb guarda o que o outro programa desenhou por cima. */
void zhome_desenha(const zsys *z, const zlimiar *l, int tudo);
/* Que alvo esta em (x,y): TERMINAL (aba), CONFIG (engrenagem, 44x44), ou nada. Abas apagadas nao respondem. */
zhome_alvo zhome_toque(int x, int y);

/* Formatos (puros). Devolvem o tamanho escrito, ou -1 se nao coube ou dado sem valor. */
int zhome_fmt_bytes(char *dst, size_t n, unsigned long long b);
int zhome_fmt_ligado(char *dst, size_t n, long long s);
int zhome_fmt_rede(char *dst, size_t n, unsigned long long rx, unsigned long long tx);
int zhome_fmt_temp(char *dst, size_t n, int decimos_c);   /* "NN °C" truncado, ou "--" */
/* "NN%" ou "--" (sem dado). */
int zhome_fmt_pct(char *dst, size_t n, int v);

#endif
