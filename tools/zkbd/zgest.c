#include <string.h>
#include "zgest.h"

#define ZG_WD_MS 1000L

static void emit(zgest *out, int *n, int max, zgtype t, int x, int y)
{
    if (*n >= max)
        return;
    out[*n].t = t;
    out[*n].x = x;
    out[*n].y = y;
    (*n)++;
}

void zg_init(zgstate *s, int long_ms, int swipe_px, int cancel_px, int rep_first, int rep_next)
{
    memset(s, 0, sizeof *s);
    s->long_ms = long_ms;
    s->swipe_px = swipe_px;
    s->cancel_px = cancel_px;
    s->rep_first = rep_first;
    s->rep_next = rep_next;
}

void zg_set_repeat(zgstate *s, int on)
{
    s->rep_key = on ? 1 : 0;
}

int zg_feed(zgstate *s, const ztouch *ev, zgest *out, int max)
{
    int n = 0, dx, dy;
    long ms;

    if (!s || !ev || !out || max < 2)
        return 0;
    ms = ev->ms;

    /* vigia: sem batida do dedo por 1 s numa tecla com repeticao = soltar perdido;
       fecha o toque e o proximo down vira um toque novo */
    if (s->pressed && s->rep_on && ms - s->last_input > ZG_WD_MS) {
        s->pressed = 0;
        s->rep_on = 0;
        emit(out, &n, max, ZG_UP_EVENT, s->lx, s->ly);
    }

    if (s->pressed) {
        /* max-1: sempre sobra um lugar para o soltar */
        while (s->rep_on && n < max - 1 && ms >= s->next_rep) {
            emit(out, &n, max, ZG_REPEAT, s->lx, s->ly);
            s->next_rep += s->rep_next;
        }
        if (!s->rep_key && !s->longdone && !s->swiped && !s->cancelled
            && ms - s->t0 >= s->long_ms) {
            s->longdone = 1;
            emit(out, &n, max, ZG_LONG, s->lx, s->ly);
        }
    }

    if (ev->down < 0)
        return n;

    if (ev->down) {
        if (!s->pressed) {
            s->pressed = 1;
            s->rep_on = s->rep_key;
            s->longdone = s->swiped = s->cancelled = 0;
            s->t0 = s->last_input = ms;
            s->next_rep = ms + s->rep_first;
            s->x0 = s->lx = ev->x;
            s->y0 = s->ly = ev->y;
            if (s->rep_key)
                emit(out, &n, max, ZG_TAP, ev->x, ev->y);
            return n;
        }
        s->last_input = ms;
        s->lx = ev->x;
        s->ly = ev->y;
        dx = ev->x - s->x0;
        dy = ev->y - s->y0;
        if (dx * dx + dy * dy > s->cancel_px * s->cancel_px)
            s->cancelled = 1;
        if (!s->swiped && !s->longdone && s->y0 - ev->y >= s->swipe_px) {
            s->swiped = 1;
            emit(out, &n, max, ZG_SWIPE_UP, ev->x, ev->y);
        }
        return n;
    }

    if (s->pressed) {
        s->lx = ev->x;
        s->ly = ev->y;
        if (!s->rep_key && !s->longdone && !s->swiped && !s->cancelled)
            emit(out, &n, max, ZG_TAP, s->x0, s->y0);
        emit(out, &n, max, ZG_UP_EVENT, ev->x, ev->y);
        s->pressed = 0;
        s->rep_on = 0;
    }
    return n;
}
