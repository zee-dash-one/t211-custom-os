#include <stdio.h>
#include <string.h>
#include <linux/input.h>
#include "../zkbd.h"
#include "../zinput.h"
#include "../zvar.h"

static int n_ok;
#define CHECK(e) do { if (!(e)) { fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #e); return 1; } n_ok++; } while (0)

/* saida acumulada das chamadas a zkbd_touch */
static zkey got[96];
static int ng;
static int total;          /* todas as teclas emitidas, sem o limite do buffer */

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
    total += n;
    for (i = 0; i < n && ng < 96; i++)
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

/* segura a tecla por dur ms (um tique de tempo no meio e o soltar) */
static void hold(zkbd_state *s, const char *id, int layer, long *t, long dur)
{
    int x, y, i = find(id, layer);
    cen(i, &x, &y);
    feed(s, 1, x, y, *t);
    feed(s, -1, 0, 0, *t + dur);
    feed(s, 0, x, y, *t + dur + 50);
    *t += dur + 250;
}

static int count_special(int sp)
{
    int i, c = 0;
    for (i = 0; i < ng; i++) if (got[i].special == sp) c++;
    return c;
}

/* ---- entrada pura (zinput) ---- */
static int feed_raw(zin_state *z, int type, int code, int value, long ms, ztouch *out)
{
    return zin_feed(z, type, code, value, ms, out);
}

/* tique de tempo so sai com o relogio vencido e sem toque na fila (bug: sem isso um slot ja solto
   no kernel soltava um toque ainda nao lido, quando o zterm estava ocupado) */
static int test_tick_due(void)
{
    CHECK(zin_tick_due(100, 200, 0) == 0);      /* antes do prazo */
    CHECK(zin_tick_due(200, 200, 0) == 1);      /* no prazo, sem toque na fila */
    CHECK(zin_tick_due(900, 200, 1) == 0);      /* atrasado, mas ha toque na fila: le primeiro */
    return 0;
}

static int test_zinput(void)
{
    zin_state z;
    ztouch e[2];
    double a[3] = {2, 0, 10}, b[3] = {0, 3, 5};
    double id[3] = {1, 0, 0}, idb[3] = {0, 1, 0};
    int k;

    /* 2 dedos: dedo 1 (slot 0) em raw (100,50) -> tela (210,155); dedo 2 (slot 1) so gera nada */
    zin_init(&z, a, b);
    feed_raw(&z, EV_ABS, ABS_MT_SLOT, 0, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_TRACKING_ID, 77, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_X, 100, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_Y, 50, 0, e);
    k = feed_raw(&z, EV_SYN, SYN_REPORT, 0, 10, e);
    CHECK(k == 1 && e[0].down == 1 && e[0].x == 210 && e[0].y == 155 && e[0].ms == 10);
    feed_raw(&z, EV_ABS, ABS_MT_SLOT, 1, 20, e);
    feed_raw(&z, EV_ABS, ABS_MT_TRACKING_ID, 78, 20, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_X, 300, 20, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_Y, 300, 20, e);
    CHECK(feed_raw(&z, EV_SYN, SYN_REPORT, 0, 20, e) == 0);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_X, 500, 30, e);
    CHECK(feed_raw(&z, EV_SYN, SYN_REPORT, 0, 30, e) == 0);
    feed_raw(&z, EV_ABS, ABS_MT_TRACKING_ID, -1, 40, e);
    CHECK(feed_raw(&z, EV_SYN, SYN_REPORT, 0, 40, e) == 0);
    feed_raw(&z, EV_ABS, ABS_MT_SLOT, 0, 50, e);
    feed_raw(&z, EV_ABS, ABS_MT_TRACKING_ID, -1, 50, e);
    k = feed_raw(&z, EV_SYN, SYN_REPORT, 0, 50, e);
    CHECK(k == 1 && e[0].down == 0 && e[0].x == 210 && e[0].y == 155 && e[0].ms == 50);
    CHECK(zin_tick(&z, 100, 0, e) == 0 && e[0].down == -1);

    /* clamp: raw fora da tela sai em 0..1023 / 0..599 */
    zin_init(&z, id, idb);
    feed_raw(&z, EV_ABS, ABS_MT_SLOT, 0, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_TRACKING_ID, 5, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_X, -50, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_Y, 700, 0, e);
    feed_raw(&z, EV_SYN, SYN_REPORT, 0, 1, e);
    CHECK(e[0].x == 0 && e[0].y == 599);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_X, 5000, 2, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_Y, 2000, 2, e);
    k = feed_raw(&z, EV_SYN, SYN_REPORT, 0, 2, e);
    CHECK(k == 1 && e[0].down == 1 && e[0].x == 1023 && e[0].y == 599);

    /* tique com alive=1 mantem o dedo parado bem alem de 1 s (batida viva, sem soltar) */
    zin_init(&z, id, idb);
    feed_raw(&z, EV_ABS, ABS_MT_SLOT, 0, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_TRACKING_ID, 9, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_X, 300, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_Y, 300, 0, e);
    feed_raw(&z, EV_SYN, SYN_REPORT, 0, 0, e);
    { long m; for (m = 100; m <= 1500; m += 100) { CHECK(zin_tick(&z, m, 1, e) == 0 && e[0].down == 1); } }
    /* alive=0 (o kernel soltou sem avisar): solta na posicao da ultima tela */
    CHECK(zin_tick(&z, 1600, 0, e) == 0 && e[0].down == 0 && e[0].x == 300 && e[0].y == 300);
    CHECK(zin_tick(&z, 1700, 0, e) == 0 && e[0].down == -1);

    /* id novo no slot rastreado: soltar o antigo e tocar de novo (dois eventos) */
    zin_init(&z, id, idb);
    feed_raw(&z, EV_ABS, ABS_MT_SLOT, 0, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_TRACKING_ID, 1, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_X, 100, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_Y, 100, 0, e);
    feed_raw(&z, EV_SYN, SYN_REPORT, 0, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_TRACKING_ID, 2, 5, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_X, 400, 5, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_Y, 400, 5, e);
    k = feed_raw(&z, EV_SYN, SYN_REPORT, 0, 5, e);
    CHECK(k == 2 && e[0].down == 0 && e[0].x == 100 && e[0].y == 100);
    CHECK(e[1].down == 1 && e[1].x == 400 && e[1].y == 400);

    /* EVIOCGMTSLOTS falha: nao e "dedo sumiu". Mantem o toque; 5 falhas seguidas = erro do aparelho */
    zin_init(&z, id, idb);
    feed_raw(&z, EV_ABS, ABS_MT_SLOT, 0, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_TRACKING_ID, 3, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_X, 50, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_Y, 50, 0, e);
    feed_raw(&z, EV_SYN, SYN_REPORT, 0, 0, e);
    { int i; for (i = 1; i <= 4; i++) { CHECK(zin_tick(&z, i * 100, -1, e) == 0 && e[0].down == 1); } }
    CHECK(zin_tick(&z, 500, -1, e) == -1 && e[0].down == 1);
    CHECK(zin_tick(&z, 600, 1, e) == 0 && e[0].down == 1);      /* volta a ler: zera a contagem */
    CHECK(zin_tick(&z, 700, -1, e) == 0 && e[0].down == 1);

    /* SYN_DROPPED com slot morto: o kernel perdeu o soltar; a reconciliacao solta */
    zin_init(&z, id, idb);
    feed_raw(&z, EV_ABS, ABS_MT_SLOT, 0, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_TRACKING_ID, 4, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_X, 60, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_Y, 70, 0, e);
    feed_raw(&z, EV_SYN, SYN_REPORT, 0, 0, e);
    CHECK(feed_raw(&z, EV_SYN, 3 /* SYN_DROPPED */, 0, 10, e) == 0 && z.need_sync == 1);
    CHECK(zin_tick(&z, 20, 0, e) == 0 && e[0].down == 0 && e[0].x == 60 && e[0].y == 70);
    return 0;
}

/* real: zin_tick alive=1 segurando a seta, zin_tick alive=0 solta, sem mais repeticao */
static int test_zkbd_real_path(void)
{
    zkbd_state s;
    zin_state z;
    ztouch e[2];
    double id[3] = {1, 0, 0}, idb[3] = {0, 1, 0};
    int x, y, cnt, i, lefts_before;
    long m;

    zkbd_init(&s); ng = 0;
    zin_init(&z, id, idb);
    cen(find("left", 0), &x, &y);
    feed_raw(&z, EV_ABS, ABS_MT_SLOT, 0, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_TRACKING_ID, 6, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_X, x, 0, e);
    feed_raw(&z, EV_ABS, ABS_MT_POSITION_Y, y, 0, e);
    CHECK(feed_raw(&z, EV_SYN, SYN_REPORT, 0, 1000, e) == 1);
    feed(&s, e[0].down, e[0].x, e[0].y, 1000);
    for (m = 1100; m <= 1800; m += 100) {
        zin_tick(&z, m, 1, e);
        feed(&s, e[0].down, e[0].x, e[0].y, m);
    }
    cnt = count_special(ZS_LEFT);
    CHECK(cnt >= 4);                 /* toque inicial + repeticoes (400, 470, ...) */
    zin_tick(&z, 1900, 0, e);        /* kernel soltou sem avisar */
    feed(&s, e[0].down, e[0].x, e[0].y, 1900);
    lefts_before = count_special(ZS_LEFT);
    for (i = 0; i < 3; i++) { m = 2000 + i * 100; zin_tick(&z, m, 0, e); feed(&s, e[0].down, e[0].x, e[0].y, m); }
    CHECK(count_special(ZS_LEFT) == lefts_before);
    return 0;
}

static int test_zkbd_cases(void)
{
    zkbd_state s;
    zkbd_view v;
    long t;
    int i;

    /* ctrl segurado 400 ms = trava; continua no proximo; toque em ctrl destrava */
    zkbd_init(&s); ng = 0; t = 1000;
    hold(&s, "ctrl", 0, &t, 400);
    CHECK(zkbd_mods_armed(&s) == ZM_CTRL);
    tap_ch(&s, "c_63", &t);
    CHECK(ng == 1 && got[0].cp == 'c' && got[0].mods == ZM_CTRL && zkbd_mods_armed(&s) == ZM_CTRL);
    tap(&s, "ctrl", 0, &t);
    CHECK(zkbd_mods_armed(&s) == 0);
    ng = 0; tap_ch(&s, "c_63", &t);
    CHECK(ng == 1 && got[0].mods == 0);

    /* alt toque = arma uma tecla; alt segurado = trava */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "alt", &t); tap_ch(&s, "c_78", &t);
    CHECK(ng == 1 && got[0].cp == 'x' && got[0].mods == ZM_ALT && zkbd_mods_armed(&s) == 0);
    zkbd_init(&s); ng = 0; t = 1000;
    hold(&s, "alt", 0, &t, 400);
    ng = 0; tap_ch(&s, "c_78", &t); tap_ch(&s, "c_79", &t);
    CHECK(ng == 2 && got[0].mods == ZM_ALT && got[1].mods == ZM_ALT);

    /* fn segurado 400 ms = trava; vale para varias teclas; toque destrava */
    zkbd_init(&s); ng = 0; t = 1000;
    hold(&s, "fn", 0, &t, 400);
    CHECK(zkbd_fn_state(&s) == 2);
    ng = 0; tap_ch(&s, "c_78", &t);          /* fn travada + toque em tecla com variantes: abre o popup (como o mock) */
    CHECK(zkbd_fn_state(&s) == 2 && s.pop.open == 1 && ng == 0);
    feed(&s, 1, 900, 100, t); feed(&s, 0, 900, 100, t + 60); t += 200;   /* toque fora fecha sem digitar; a trava continua */
    CHECK(zkbd_fn_state(&s) == 2 && s.pop.open == 0 && ng == 0);
    tap_ch(&s, "fn", &t);
    CHECK(zkbd_fn_state(&s) == 0);

    /* abas trocam a camada */
    zkbd_init(&s); t = 1000;
    tap_ch(&s, "seg_sym", &t); CHECK(zkbd_layer(&s) == 2);
    tap_ch(&s, "seg_abc", &t); CHECK(zkbd_layer(&s) == 0);
    tap_ch(&s, "seg_123", &t); CHECK(zkbd_layer(&s) == 1);

    /* botoes do painel central */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "hist", &t); tap_ch(&s, "macros", &t);
    CHECK(ng == 2 && got[0].special == ZS_OPEN_CLIP && got[1].special == ZS_OPEN_MACROS);

    /* ☺ e 🎤 nao geram evento */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "smile", &t); tap_ch(&s, "mic", &t);
    CHECK(ng == 0);

    /* toque longo em caractere e engolido: nada sai no soltar */
    zkbd_init(&s); ng = 0; t = 1000;
    hold(&s, "c_61", 0, &t, 400);
    CHECK(ng == 0);

    /* repeticao de ⌫ ↑ → ↓ (nao so ←): toque + 2 repeticoes, todas do mesmo ZS_ */
    {
        const char *ids[4] = {"bksp", "up", "right", "down"};
        int sps[4] = {ZS_BKSP, ZS_UP, ZS_RIGHT, ZS_DOWN};
        for (i = 0; i < 4; i++) {
            int x, y, k;
            zkbd_init(&s); ng = 0; t = 1000;
            cen(find(ids[i], 0), &x, &y);
            feed(&s, 1, x, y, t);
            feed(&s, -1, 0, 0, t + 400);
            feed(&s, -1, 0, 0, t + 470);
            feed(&s, 0, x, y, t + 500);
            CHECK(ng == 3);
            for (k = 0; k < ng; k++) CHECK(got[k].special == sps[i]);
        }
    }

    /* ⇧ + ç = Ç */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "shift", &t); tap_ch(&s, "c_e7", &t);
    CHECK(ng == 1 && got[0].cp == 0xC7);

    /* repeticao com teto: 10 s segurando ⌫ (← aqui) = para de emitir; o toque seguinte funciona */
    zkbd_init(&s); ng = 0; t = 1000;
    {
        int x, y, snap = 0;
        cen(find("left", 0), &x, &y);
        total = 0;
        feed(&s, 1, x, y, t);
        for (i = 100; i <= 12000; i += 100) {
            feed(&s, 1, x, y, t + i);             /* batida viva do kernel */
            if (i == 11000) snap = total;
        }
        CHECK(snap >= 4);
        CHECK(total == snap);                     /* nao cresce depois de 10 s */
        zkbd_view_of(&s, &v);
        CHECK(v.pressed_key == find("left", 0));  /* segue mostrando como pressionada */
        feed(&s, 0, x, y, t + 12100);
        zkbd_view_of(&s, &v);
        CHECK(v.pressed_key == -1);
        ng = 0; tap_ch(&s, "c_71", &t);
        CHECK(ng == 1 && got[0].cp == 'q');
    }

    /* ── testes da Tarefa 4 (originais) ── */
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "c_71", &t);
    CHECK(ng == 1 && got[0].cp == 'q' && got[0].special == 0);
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "shift", &t); tap_ch(&s, "c_71", &t);
    CHECK(ng == 1 && got[0].cp == 'Q');
    ng = 0; tap_ch(&s, "c_71", &t);
    CHECK(ng == 1 && got[0].cp == 'q');
    zkbd_init(&s); ng = 0; t = 1000;
    hold(&s, "shift", 0, &t, 400);
    zkbd_view_of(&s, &v);
    CHECK(v.caps == 1 && ng == 0);
    ng = 0; tap_ch(&s, "c_71", &t);
    CHECK(ng == 1 && got[0].cp == 'Q');
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "shift", &t);
    t -= 150;
    tap_ch(&s, "shift", &t);
    zkbd_view_of(&s, &v);
    CHECK(v.caps == 1 && v.mods_armed == 0);
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "ctrl", &t); tap_ch(&s, "c_63", &t);
    CHECK(ng == 1 && got[0].cp == 'c' && got[0].mods == ZM_CTRL);
    CHECK(zkbd_mods_armed(&s) == 0);
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "fn", &t);
    CHECK(zkbd_fn_state(&s) == 1);
    tap_ch(&s, "c_65", &t);                 /* fn + toque em tecla com variantes: abre o popup (test_popup.c) */
    CHECK(ng == 0 && s.pop.open == 1 && zkbd_fn_state(&s) == 1);
    tap_ch(&s, "c_61", &t);                 /* toque fora do popup fecha sem digitar e desarma fn */
    CHECK(ng == 0 && s.pop.open == 0 && zkbd_fn_state(&s) == 0);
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
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "fn", &t); tap_ch(&s, "shift", &t);
    zkbd_view_of(&s, &v);
    CHECK(v.caps == 1);
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "fn", &t); tap_ch(&s, "ctrl", &t);
    tap(&s, "seg_123", 0, &t);
    CHECK(zkbd_layer(&s) == 1 && zkbd_fn_state(&s) == 1 && zkbd_mods_armed(&s) == ZM_CTRL);
    ng = 0; tap(&s, "space", 1, &t);       /* o 1 tem variantes: com fn armada abriria o popup; espaco digita */
    CHECK(ng == 1 && got[0].cp == ' ' && got[0].mods == ZM_CTRL);
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "c_e7", &t); tap_ch(&s, "space", &t);
    CHECK(ng == 2 && got[0].cp == 0xE7 && got[1].cp == 0x20);
    zkbd_init(&s); ng = 0; t = 1000;
    tap_ch(&s, "enter", &t); tap_ch(&s, "ok", &t);
    CHECK(ng == 2 && got[0].special == ZS_ENTER && got[1].special == ZS_OK);
    zkbd_init(&s); t = 1000;
    {
        int x, y;
        cen(find("c_71", 0), &x, &y);
        feed(&s, 1, x, y, t);
        zkbd_view_of(&s, &v);
        CHECK(v.pressed_key == find("c_71", 0));
        feed(&s, 0, x, y, t + 50);
        zkbd_view_of(&s, &v);
        CHECK(v.pressed_key == -1);
    }
    return 0;
}

/* tela do PIN (camada 123, zkbd_set_popups 0): segurar ou deslizar ↑ nao abre popup e o digito sai na soltura */
static int test_pin_sem_popup(void)
{
    zkbd_state s;
    long t = 0;
    int x, y, i;

    zkbd_init(&s); ng = 0; total = 0;
    zkbd_set_layer(&s, 1);
    zkbd_set_popups(&s, 0);
    hold(&s, "c_31", 1, &t, 700);             /* segura 1: sem popup, sai ao soltar */
    CHECK(!s.pop.open);
    CHECK(total == 1 && got[0].cp == '1');
    tap(&s, "c_32", 1, &t);                   /* toque seguinte nao e engolido */
    CHECK(total == 2 && got[1].cp == '2');
    i = find("c_33", 1);
    cen(i, &x, &y);
    feed(&s, 1, x, y, t);                     /* desliza para cima: sem popup */
    feed(&s, 1, x, y - 40, t + 60);
    feed(&s, 0, x, y - 40, t + 100);
    CHECK(!s.pop.open);
    CHECK(total == 2);
    t += 300;
    tap(&s, "c_34", 1, &t);
    CHECK(total == 3 && got[2].cp == '4');
    tap(&s, "fn", 1, &t);                     /* fn armada + digito: ainda sem popup */
    tap(&s, "c_31", 1, &t);
    CHECK(!s.pop.open && total == 4 && got[3].cp == '1');
    hold(&s, "c_35", 1, &t, 700);             /* segurar depois de varios toques */
    CHECK(!s.pop.open && total == 5 && got[4].cp == '5');
    return 0;
}

#define CHECA_Z(e) do { if (!(e)) { fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #e); return 1; } n_ok++; } while (0)
/* ids de rastreio semeados ao abrir (EVIOCGMTSLOTS): o driver com 5 slots deixa 5..9 sem preencher; esses
   nao podem virar dedo (id 0 seria um toque falso) */
static int test_seed_ids(void)
{
    zin_state z;
    int vals[5] = {-1, 7, -1, -1, -1};
    int i;
    double a[3] = {1, 0, 0}, b[3] = {0, 1, 0};
    zin_init(&z, a, b);
    zin_seed_ids(&z, vals, 5);
    CHECK(z.id[1] == 7 && z.id[0] == -1);
    for (i = 5; i < 10; i++) CHECK(z.id[i] == -1);   /* slots que o driver nao tem: livres */
    zin_seed_ids(&z, vals, 0);
    for (i = 0; i < 10; i++) CHECK(z.id[i] == -1);
    return 0;
}

/* producao: buffer preparado, kernel escreve so 5 slots (driver BT532), resto fica como preparado */
static int test_seed_producao(void)
{
    zin_state z;
    int v[11], kern[5] = {-1, 7, -1, -1, -1};
    int i;
    double a[3] = {1, 0, 0}, b[3] = {0, 1, 0};
    zin_init(&z, a, b);
    zin_mt_prepara(v, ABS_MT_TRACKING_ID);
    memcpy(v + 1, kern, sizeof kern);
    zin_seed_ids(&z, v + 1, 10);
    CHECA_Z(z.id[1] == 7 && z.id[0] == -1);
    for (i = 5; i < 10; i++) CHECA_Z(z.id[i] == -1);   /* 5..9: fora do driver, nao sao dedo */
    return 0;
}

/* dedo ja posto ao abrir (id semeado): mover e soltar nao gera toque; um toque novo passa */
static int test_dedo_posto_nao_digita(void)
{
    zin_state z;
    ztouch o[2];
    int vals[1] = {5}, k;
    double a[3] = {1, 0, 0}, b[3] = {0, 1, 0};
    zin_init(&z, a, b);
    zin_seed_ids(&z, vals, 1);
    k = zin_feed(&z, EV_ABS, ABS_MT_POSITION_X, 100, 10, o);
    CHECK(k == 0);
    k = zin_feed(&z, EV_ABS, ABS_MT_POSITION_Y, 120, 10, o);
    CHECK(k == 0);
    k = zin_feed(&z, EV_SYN, SYN_REPORT, 0, 10, o);
    CHECK(k == 0);                       /* o dedo antigo se mexe: nenhum toque */
    k = zin_feed(&z, EV_ABS, ABS_MT_TRACKING_ID, -1, 20, o);
    k = zin_feed(&z, EV_SYN, SYN_REPORT, 0, 20, o);
    CHECK(k == 0);                       /* soltou: nenhum toque */
    k = zin_feed(&z, EV_ABS, ABS_MT_TRACKING_ID, 9, 30, o);
    k = zin_feed(&z, EV_SYN, SYN_REPORT, 0, 30, o);
    CHECK(k == 1 && o[0].down == 1);     /* toque novo passa */
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2 || zvar_load(argv[1]) != 0) {     /* variantes: popup de fn + toque (test_zkbd_cases) */
        fprintf(stderr, "uso: test_zkbd VARIANTS.conf\n");
        return 2;
    }
    if (test_tick_due()) return 1;
    if (test_zinput()) return 1;
    if (test_zkbd_real_path()) return 1;
    if (test_zkbd_cases()) return 1;
    if (test_pin_sem_popup()) return 1;
    if (test_seed_ids()) return 1;
    if (test_seed_producao()) return 1;
    if (test_dedo_posto_nao_digita()) return 1;
    printf("test_zkbd: %d checagens ok\n", n_ok);
    return 0;
}
