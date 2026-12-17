#include <stdio.h>
#include <string.h>
#include <linux/input.h>
#include "../zkbd.h"
#include "../zinput.h"

static int n_ok;
#define CHECK(e) do { if (!(e)) { fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #e); return 1; } n_ok++; } while (0)

/* saida acumulada das chamadas a zkbd_touch */
static zkey got[64];
static int ng;

static int find(const char *id, int layer)
{
    int i;
    for (i = 0; i < ZK_NKEYS; i++)
        if (ZK_KEYS[i].layer == layer && !strcmp(ZK_KEYS[i].id, id))
            return i;
    return -1;
}

static void feed(zkbd_state *s, int down, int x, int y, long ms)
{
    ztouch ev;
    zkey buf[8];
    int n, i;

    ev.down = down; ev.x = x; ev.y = y; ev.ms = ms;
    n = zkbd_touch(s, &ev, buf, 8);
    for (i = 0; i < n && ng < 64; i++)
        got[ng++] = buf[i];
}

static void cen(int idx, int *x, int *y)
{
    *x = ZK_KEYS[idx].r.x + ZK_KEYS[idx].r.w / 2;
    *y = ZK_KEYS[idx].r.y + ZK_KEYS[idx].r.h / 2;
}

/* toque curto (60 ms) na tecla; *t avanca 200 ms */
static void tap(zkbd_state *s, const char *id, int layer, long *t)
{
    int x, y, i = find(id, layer);
    cen(i, &x, &y);
    feed(s, 1, x, y, *t);
    feed(s, 0, x, y, *t + 60);
    *t += 200;
}

static void tap_ch(zkbd_state *s, const char *id, long *t) { tap(s, id, 0, t); }

static int count_special(int sp)
{
    int i, c = 0;
    for (i = 0; i < ng; i++) if (got[i].special == sp) c++;
    return c;
}

/* ---- popup (gancho) ---- */
static int popup_calls, popup_cp;
static int popup_hook(void *ctx, uint32_t cp)
{
    (void)ctx;
    popup_calls++;
    popup_cp = (int)cp;
    return 0;
}

/* ---- entrada de dois dedos: so o rastreado chega ---- */
static int raw(zin_state *z, int type, int code, int value, long ms, ztouch *out, int *nout)
{
    if (zin_feed(z, type, code, value, ms, out)) { (*nout)++; return 1; }
    return 0;
}

static int test_zinput(void)
{
    zin_state z;
    ztouch e;
    double a[3] = {2, 0, 10}, b[3] = {0, 3, 5};
    int nout = 0;

    zin_init(&z, a, b);
    /* dedo 1 (slot 0) encosta em (100,50); dedo 2 (slot 1) encosta em (300,300) */
    raw(&z, EV_ABS, ABS_MT_SLOT, 0, 0, &e, &nout);
    raw(&z, EV_ABS, ABS_MT_TRACKING_ID, 77, 0, &e, &nout);
    raw(&z, EV_ABS, ABS_MT_POSITION_X, 100, 0, &e, &nout);
    raw(&z, EV_ABS, ABS_MT_POSITION_Y, 50, 0, &e, &nout);
    CHECK(raw(&z, EV_SYN, SYN_REPORT, 0, 10, &e, &nout));
    CHECK(e.down == 1 && e.x == 210 && e.y == 155 && e.ms == 10);
    raw(&z, EV_ABS, ABS_MT_SLOT, 1, 20, &e, &nout);
    raw(&z, EV_ABS, ABS_MT_TRACKING_ID, 78, 20, &e, &nout);
    raw(&z, EV_ABS, ABS_MT_POSITION_X, 300, 20, &e, &nout);
    raw(&z, EV_ABS, ABS_MT_POSITION_Y, 300, 20, &e, &nout);
    CHECK(!raw(&z, EV_SYN, SYN_REPORT, 0, 20, &e, &nout));           /* dedo 2 nao gera evento */
    raw(&z, EV_ABS, ABS_MT_POSITION_X, 500, 30, &e, &nout);
    CHECK(!raw(&z, EV_SYN, SYN_REPORT, 0, 30, &e, &nout));
    raw(&z, EV_ABS, ABS_MT_TRACKING_ID, -1, 40, &e, &nout);           /* dedo 2 solta */
    CHECK(!raw(&z, EV_SYN, SYN_REPORT, 0, 40, &e, &nout));
    raw(&z, EV_ABS, ABS_MT_SLOT, 0, 50, &e, &nout);
    raw(&z, EV_ABS, ABS_MT_TRACKING_ID, -1, 50, &e, &nout);           /* dedo 1 solta: unico soltar */
    CHECK(raw(&z, EV_SYN, SYN_REPORT, 0, 50, &e, &nout));
    CHECK(e.down == 0 && e.x == 210 && e.ms == 50);
    /* tique sem dedo, e tique com dedo parado vivo no kernel */
    zin_tick(&z, 100, 0, &e);
    CHECK(e.down == -1);
    return 0;
}

static int test_zkbd(void)
{
    zkbd_state s;
    zkbd_view v;
    long t = 1000;

    /* q -> 'q' */
    zkbd_init(&s); ng = 0;
    tap_ch(&s, "c_71", &t);
    CHECK(ng == 1 && got[0].cp == 'q' && got[0].special == 0);
    /* shift + q -> 'Q', e shift desarma */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "shift", &t);
    tap_ch(&s, "c_71", &t);
    CHECK(ng == 1 && got[0].cp == 'Q');
    ng = 0;
    tap_ch(&s, "c_71", &t);
    CHECK(ng == 1 && got[0].cp == 'q');
    /* shift segurado 400 ms -> caps lock, letras seguintes em maiuscula */
    zkbd_init(&s); ng = 0; t = 1000;
    { int x, y; cen(find("shift", 0), &x, &y); feed(&s, 1, x, y, t); feed(&s, -1, 0, 0, t + 400); feed(&s, 0, x, y, t + 450); }
    zkbd_view_of(&s, &v);
    CHECK(v.caps == 1 && ng == 0);
    ng = 0; tap_ch(&s, "c_71", &t);
    CHECK(ng == 1 && got[0].cp == 'Q');
    /* duplo toque em shift -> caps */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "shift", &t);
    t -= 150;                       /* segundo toque 150 ms depois do primeiro */
    tap_ch(&s, "shift", &t);
    zkbd_view_of(&s, &v);
    CHECK(v.caps == 1 && v.mods_armed == 0);
    /* ctrl armado + c -> 'c' com ZM_CTRL, e ctrl desarma */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "ctrl", &t);
    tap_ch(&s, "c_63", &t);
    CHECK(ng == 1 && got[0].cp == 'c' && got[0].mods == ZM_CTRL);
    CHECK(zkbd_mods_armed(&s) == 0);
    /* fn armado + e -> pede popup (hook chamado), fn desarma */
    zkbd_init(&s); ng = 0; t = 1000; popup_calls = 0;
    zkbd_set_popup_hook(&s, popup_hook, NULL);
    tap_ch(&s, "fn", &t);
    CHECK(zkbd_fn_state(&s) == 1);
    tap_ch(&s, "c_65", &t);
    CHECK(popup_calls == 1 && popup_cp == 'e' && zkbd_fn_state(&s) == 0);
    /* fn + setas, bksp -> HOME/END/PGUP/PGDN/DEL */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "fn", &t); tap_ch(&s, "right", &t);
    CHECK(ng == 1 && got[0].special == ZS_END && zkbd_fn_state(&s) == 0);
    ng = 0; tap_ch(&s, "fn", &t); tap_ch(&s, "left", &t);
    CHECK(ng == 1 && got[0].special == ZS_HOME);
    ng = 0; tap_ch(&s, "fn", &t); tap_ch(&s, "up", &t);
    CHECK(ng == 1 && got[0].special == ZS_PGUP);
    ng = 0; tap_ch(&s, "fn", &t); tap_ch(&s, "down", &t);
    CHECK(ng == 1 && got[0].special == ZS_PGDN);
    ng = 0; tap_ch(&s, "fn", &t); tap_ch(&s, "bksp", &t);
    CHECK(ng == 1 && got[0].special == ZS_DEL);
    /* fn + shift -> caps */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "fn", &t); tap_ch(&s, "shift", &t);
    zkbd_view_of(&s, &v);
    CHECK(v.caps == 1);
    /* aba 123 troca a camada; fn e ctrl continuam */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "fn", &t); tap_ch(&s, "ctrl", &t);
    tap(&s, "seg_123", 0, &t);
    CHECK(zkbd_layer(&s) == 1 && zkbd_fn_state(&s) == 1 && zkbd_mods_armed(&s) == ZM_CTRL);
    ng = 0; tap(&s, "c_31", 1, &t);
    CHECK(ng == 1 && got[0].cp == '1' && got[0].mods == ZM_CTRL);
    /* seta esquerda segurada repete ZS_LEFT ate soltar; soltar nao emite mais nada */
    zkbd_init(&s); ng = 0; t = 1000;
    { int x, y; cen(find("left", 0), &x, &y);
      feed(&s, 1, x, y, t);
      feed(&s, -1, 0, 0, t + 200);
      feed(&s, -1, 0, 0, t + 400);      /* repete 1 */
      feed(&s, 1, x, y, t + 450);      /* batida */
      feed(&s, -1, 0, 0, t + 470);      /* repete 2 */
      feed(&s, 0, x, y, t + 500); }
    CHECK(count_special(ZS_LEFT) == 3);
    ng = 0; feed(&s, -1, 0, 0, 2000);
    CHECK(ng == 0);
    /* dedo preso sem evento 1 s: a repeticao para */
    zkbd_init(&s); ng = 0; t = 1000;
    { int x, y; cen(find("left", 0), &x, &y); feed(&s, 1, x, y, t); }
    { long k; for (k = 100; k <= 2000; k += 100) feed(&s, -1, 0, 0, t + k); }
    CHECK(count_special(ZS_LEFT) >= 2);
    CHECK(count_special(ZS_LEFT) < 16);
    zkbd_view_of(&s, &v);
    CHECK(v.pressed_key == -1);
    /* ç e espaco */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "c_e7", &t); tap_ch(&s, "space", &t);
    CHECK(ng == 2 && got[0].cp == 0xE7 && got[1].cp == 0x20);
    /* enter e OK */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "enter", &t); tap_ch(&s, "ok", &t);
    CHECK(ng == 2 && got[0].special == ZS_ENTER && got[1].special == ZS_OK);
    /* tecla ativa aparece na view enquanto o dedo esta sobre ela */
    zkbd_init(&s); t = 1000;
    { int x, y; cen(find("c_71", 0), &x, &y); feed(&s, 1, x, y, t); zkbd_view_of(&s, &v);
      CHECK(v.pressed_key == find("c_71", 0));
      feed(&s, 0, x, y, t + 50); zkbd_view_of(&s, &v); CHECK(v.pressed_key == -1); }
    return 0;
}

int main(void)
{
    if (test_zinput()) return 1;
    if (test_zkbd()) return 1;
    printf("test_zkbd: %d checagens ok\n", n_ok);
    return 0;
}
