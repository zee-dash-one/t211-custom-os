#ifndef ZINPUT_H
#define ZINPUT_H
#include "zgest.h"

/* Toque do aparelho (protocolo B, multitoque) -> ztouch calibrado. So 1 dedo: o primeiro a
   encostar. Os demais slots sao ignorados sem erro. Parte pura (zin_*) testavel no servidor;
   a parte de aparelho (zinput_*) le /dev/input/event0 e /etc/touch.conf. */

typedef struct {
    double a[3], b[3];          /* calibracao: x = a0*rx + a1*ry + a2, y = b0*rx + b1*ry + b2 */
    int cur;                    /* slot atual */
    int tracked;                /* slot do dedo rastreado, -1 = nenhum */
    int id[10];                 /* ABS_MT_TRACKING_ID por slot, -1 = livre */
    int rx[10], ry[10];         /* ultima posicao crua por slot (repete se o kernel nao mandar de novo) */
    int changed, ended;         /* mudou desde o SYN; dedo rastreado soltou */
} zin_state;

void zin_init(zin_state *s, const double a[3], const double b[3]);
/* Um evento cru (type/code/value do input_event). Devolve 1 se out foi preenchido (toque ou soltar, no SYN). */
int zin_feed(zin_state *s, int type, int code, int value, long ms, ztouch *out);
/* Tique de tempo. alive = o kernel ainda diz que o slot rastreado tem dedo (EVIOCGMTSLOTS).
   Com dedo vivo: batida down=1; soltou sem evento (alive=0): down=0; sem dedo: down=-1. */
void zin_tick(zin_state *s, long ms, int alive, ztouch *out);

/* Aparelho. grab=1 usa EVIOCGRAB. Devolve 0, ou -1 sem o dispositivo ou sem calibracao. */
int zinput_open(int grab);
void zinput_close(void);
/* Espera ate ~100 ms. Sempre devolve um ztouch (tique ou evento). */
void zinput_next(ztouch *out);
long zinput_now_ms(void);

#endif
