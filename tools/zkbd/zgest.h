#ifndef ZGEST_H
#define ZGEST_H

typedef enum { ZG_TAP, ZG_LONG, ZG_SWIPE_UP, ZG_REPEAT, ZG_UP_EVENT } zgtype;

/* down: 1 = dedo na tela (inclui parado: serve de batida de vida), 0 = soltou,
   -1 = so tempo (tick, nao conta como evento para a vigia). ms: relogio monotonico. */
typedef struct { int down, x, y; long ms; } ztouch;

typedef struct { zgtype t; int x, y; } zgest;

/* Estado em pilha, sem alocacao. */
typedef struct {
    int long_ms, swipe_px, cancel_px, rep_first, rep_next;
    int rep_key, pressed, rep_on, longdone, swiped, cancelled;
    long t0, last_input, next_rep;
    int x0, y0, lx, ly;
} zgstate;

void zg_init(zgstate *s, int long_ms, int swipe_px, int cancel_px, int rep_first, int rep_next);
/* Chamar antes da descida: a tecla repete (<- -> ^ v bksp) e ja dispara TAP na descida. */
void zg_set_repeat(zgstate *s, int on);
/* max >= 2. Devolve o numero de gestos gravados em out (<= max). */
int zg_feed(zgstate *s, const ztouch *ev, zgest *out, int max);
#endif
