#include <stdio.h>
#include <string.h>
#include "zgest.h"

static int n_ok;

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #e); return 1; } n_ok++; } while (0)

typedef struct { int tap, lng, swipe, rep, up; } cnt;

static int feed(zgstate *s, int down, int x, int y, long ms, int max, cnt *c)
{
    zgest out[16];
    ztouch e;
    int n, i;
    e.down = down; e.x = x; e.y = y; e.ms = ms;
    n = zg_feed(s, &e, out, max);
    for (i = 0; i < n; i++) {
        switch (out[i].t) {
        case ZG_TAP: c->tap++; break;
        case ZG_LONG: c->lng++; break;
        case ZG_SWIPE_UP: c->swipe++; break;
        case ZG_REPEAT: c->rep++; break;
        case ZG_UP_EVENT: c->up++; break;
        }
    }
    return n;
}

static int run(void)
{
    zgstate s;
    cnt c;
    int ms;

    /* toque curto */
    zg_init(&s, 400, 14, 12, 400, 70);
    memset(&c, 0, sizeof c);
    CHECK(feed(&s, 1, 100, 100, 0, 16, &c) == 0);
    CHECK(feed(&s, 0, 100, 100, 100, 16, &c) == 2);
    CHECK(c.tap == 1 && c.up == 1 && c.lng == 0);

    /* segurar 400 ms -> LONG (nao antes) */
    zg_init(&s, 400, 14, 12, 400, 70);
    memset(&c, 0, sizeof c);
    feed(&s, 1, 100, 100, 0, 16, &c);
    CHECK(feed(&s, -1, 0, 0, 399, 16, &c) == 0 && c.lng == 0);
    CHECK(feed(&s, -1, 0, 0, 400, 16, &c) == 1 && c.lng == 1);
    feed(&s, 0, 100, 100, 500, 16, &c);
    CHECK(c.tap == 0 && c.up == 1 && c.lng == 1);

    /* mover 13 px antes de 400 ms cancela o longo */
    zg_init(&s, 400, 14, 12, 400, 70);
    memset(&c, 0, sizeof c);
    feed(&s, 1, 100, 100, 0, 16, &c);
    feed(&s, 1, 113, 100, 50, 16, &c);
    feed(&s, -1, 0, 0, 400, 16, &c);
    CHECK(c.lng == 0);
    feed(&s, 0, 113, 100, 410, 16, &c);
    CHECK(c.tap == 0 && c.up == 1);

    /* 12 px ainda nao cancela (limite e > 12) */
    zg_init(&s, 400, 14, 12, 400, 70);
    memset(&c, 0, sizeof c);
    feed(&s, 1, 100, 100, 0, 16, &c);
    feed(&s, 1, 112, 100, 50, 16, &c);
    feed(&s, -1, 0, 0, 400, 16, &c);
    CHECK(c.lng == 1);

    /* arrasto pra cima: 13 px nao, 14 px sim; depois o longo nao dispara */
    zg_init(&s, 400, 14, 12, 400, 70);
    memset(&c, 0, sizeof c);
    feed(&s, 1, 100, 100, 0, 16, &c);
    feed(&s, 1, 100, 87, 50, 16, &c);
    CHECK(c.swipe == 0);
    feed(&s, 1, 100, 86, 60, 16, &c);
    CHECK(c.swipe == 1);
    feed(&s, -1, 0, 0, 500, 16, &c);
    CHECK(c.lng == 0);

    /* tecla com repeticao: TAP na descida, REPEAT em 400 e depois a cada 70 ms */
    zg_init(&s, 400, 14, 12, 400, 70);
    zg_set_repeat(&s, 1);
    memset(&c, 0, sizeof c);
    feed(&s, 1, 100, 100, 0, 16, &c);
    CHECK(c.tap == 1);
    for (ms = 100; ms <= 800; ms += 100) {
        if (ms == 400) CHECK(c.rep == 0);
        feed(&s, 1, 100, 100, ms, 16, &c);
    }
    CHECK(c.rep == 6);
    feed(&s, 0, 100, 100, 810, 16, &c);
    CHECK(c.tap == 1 && c.up == 1);

    /* intervalo exato: 400 -> 1, 469 -> 0, 470 -> 1 */
    zg_init(&s, 400, 14, 12, 400, 70);
    zg_set_repeat(&s, 1);
    memset(&c, 0, sizeof c);
    feed(&s, 1, 100, 100, 0, 16, &c);
    feed(&s, 1, 100, 100, 100, 16, &c);
    feed(&s, 1, 100, 100, 200, 16, &c);
    feed(&s, 1, 100, 100, 300, 16, &c);
    CHECK(feed(&s, 1, 100, 100, 399, 16, &c) == 0);
    CHECK(feed(&s, 1, 100, 100, 400, 16, &c) == 1);
    CHECK(feed(&s, 1, 100, 100, 469, 16, &c) == 0);
    CHECK(feed(&s, 1, 100, 100, 470, 16, &c) == 1);

    /* vigia: repeticao comeca (400, 470) e para; o soltar perdido fecha o toque */
    zg_init(&s, 400, 14, 12, 400, 70);
    zg_set_repeat(&s, 1);
    memset(&c, 0, sizeof c);
    feed(&s, 1, 100, 100, 0, 16, &c);
    feed(&s, 1, 100, 100, 100, 16, &c);
    feed(&s, 1, 100, 100, 200, 16, &c);
    feed(&s, 1, 100, 100, 300, 16, &c);
    feed(&s, 1, 100, 100, 400, 16, &c);
    feed(&s, 1, 100, 100, 500, 16, &c);
    CHECK(c.rep == 2);
    CHECK(feed(&s, -1, 0, 0, 1600, 16, &c) == 1 && c.up == 1);
    CHECK(c.rep == 2);
    feed(&s, 0, 100, 100, 1700, 16, &c);
    CHECK(c.up == 1 && c.tap == 1);

    /* depois da vigia, novo toque em outro lugar: TAP limpo, sem swipe nem longo */
    zg_set_repeat(&s, 0);
    feed(&s, 1, 300, 300, 2000, 16, &c);
    CHECK(feed(&s, -1, 0, 0, 2100, 16, &c) == 0 && c.lng == 0);
    feed(&s, 0, 300, 300, 2150, 16, &c);
    CHECK(c.tap == 2 && c.swipe == 0 && c.lng == 0 && c.up == 2);

    /* max limita a saida; o resto sai na proxima chamada */
    zg_init(&s, 400, 14, 12, 400, 70);
    zg_set_repeat(&s, 1);
    memset(&c, 0, sizeof c);
    feed(&s, 1, 100, 100, 0, 16, &c);
    CHECK(feed(&s, -1, 0, 0, 800, 2, &c) == 1);
    CHECK(feed(&s, -1, 0, 0, 800, 2, &c) == 1);
    CHECK(c.rep == 2);

    return 0;
}

int main(void)
{
    if (run() != 0) return 1;
    printf("test_zgest: %d checagens ok\n", n_ok);
    return 0;
}
