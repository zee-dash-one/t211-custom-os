#ifndef ZINPUT_H
#define ZINPUT_H
#include "zgest.h"

/* Toque do aparelho (protocolo B, multitoque) -> ztouch calibrado. So 1 dedo: o primeiro a
   encostar. Os demais slots sao ignorados sem erro. Parte pura (zin_*) testavel no servidor;
   a parte de aparelho (zinput_*) le /dev/input/event0 e /etc/touch.conf. */

#define ZIN_W 1024
#define ZIN_H 600
#define ZIN_IOCTL_MAX_FAILS 5      /* falhas seguidas de EVIOCGMTSLOTS = erro do aparelho */

typedef struct {
    double a[3], b[3];          /* calibracao: x = a0*rx + a1*ry + a2, y = b0*rx + b1*ry + b2 */
    int cur;                    /* slot atual */
    int tracked;                /* slot do dedo rastreado, -1 = nenhum */
    int id[10];                 /* ABS_MT_TRACKING_ID por slot, -1 = livre */
    int rx[10], ry[10];         /* ultima posicao crua por slot */
    int lx, ly;                 /* ultima coordenada de tela emitida (o soltar usa esta) */
    int changed, ended, restart;/* mudou no SYN; dedo rastreado soltou; id novo no slot rastreado */
    int need_sync;              /* SYN_DROPPED: o chamador deve reconciliar com o kernel */
    int fails;                  /* falhas seguidas de EVIOCGMTSLOTS */
} zin_state;

void zin_init(zin_state *s, const double a[3], const double b[3]);
/* Um evento cru (type/code/value do input_event). Grava em out[0..1] e devolve quantos (0..2).
   out precisa de 2 posicoes. Id novo no slot rastreado = soltar o antigo e tocar de novo. */
int zin_feed(zin_state *s, int type, int code, int value, long ms, ztouch *out);
/* Tique de tempo e reconciliacao. alive: 1 = o kernel tem o dedo, 0 = soltou (emite soltar),
   -1 = EVIOCGMTSLOTS falhou (mantem o toque). Sempre grava 1 evento em out.
   Devolve 0, ou -1 depois de ZIN_IOCTL_MAX_FAILS falhas seguidas (erro do aparelho). */
int zin_tick(zin_state *s, long ms, int alive, ztouch *out);

/* Aparelho. grab=1 usa EVIOCGRAB. Devolve 0, ou -1 sem o dispositivo ou sem calibracao. */
int zinput_open(int grab);
/* parte pura: id de rastreio por slot; n = valores vindos do kernel, o resto -1 (driver com 5 slots) */
void zin_seed_ids(zin_state *s, const int *vals, int n);
/* preparo do buffer do EVIOCGMTSLOTS (v[0] = codigo; v[1..10]): so o que o kernel nao escreve fica com o padrao */
void zin_mt_prepara(int *v, int codigo);
/* como zinput_open; exige = 1: EVIOCGRAB falhar (outro programa segura o toque) fecha e devolve -1 */
int zinput_open2(int grab, int exige);
void zinput_close(void);
/* Espera ate ~100 ms e devolve um ztouch (tique ou evento). Devolve -1 em erro de leitura
   (dispositivo sumiu, ENODEV etc.) ou de EVIOCGMTSLOTS repetido: o chamador deve sair. */
int zinput_next(ztouch *out);
/* Igual a zinput_next, mas tambem espera o fd xfd (pty, -1 = nenhum). Devolve 0 = out preenchido, 1 = so xfd
   pronto (out intocado), -1 = erro. Os tiques de 100 ms continuam sendo entregues. */
int zinput_wait(ztouch *out, int xfd);
/* Parte pura: 1 se o tique de tempo deve sair agora (vencido e sem eventos do toque na fila). */
int zin_tick_due(long now, long next_tick, int touch_ready);
/* 1 se ha toque pronto (sem esperar). */
int zinput_pending(void);
/* KEY_BACK (158) no event0, so com zinput_voltar_on(1) (zterm --filho). Quando chega, zinput_wait devolve 0 com
   out.down = -1 e zinput_back_tomou() devolve 1 uma vez (le e limpa). Sem o modo, a tecla e ignorada como antes. */
void zinput_voltar_on(int on);
int zinput_back_tomou(void);

long zinput_now_ms(void);

#endif
