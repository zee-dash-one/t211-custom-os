/* Testes do popup de variantes, fn, arrasto e vibracao (Tarefa 5). Uso: test_popup VARIANTS.conf TMP_VIB0.conf */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <linux/input.h>
#include "../zkbd.h"
#include "../zvar.h"
#include "../zvib.h"
#include "../zui.h"

static int n_ok;
#define CHECK(e) do { if (!(e)) { fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #e); return 1; } n_ok++; } while (0)

static zkey out[64];
static int nout;
static long T;

static int vibs, vib_ms;
static void vib_stub(int ms) { vibs++; vib_ms = ms; }

static int find(const char *id, int layer)
{
    int i;
    for (i = 0; i < ZK_NKEYS; i++)
        if (ZK_KEYS[i].layer == layer && !strcmp(ZK_KEYS[i].id, id))
            return i;
    return -1;
}
static int cxk(int i) { return ZK_KEYS[i].r.x + ZK_KEYS[i].r.w / 2; }
static int cyk(int i) { return ZK_KEYS[i].r.y + ZK_KEYS[i].r.h / 2; }

/* alimenta um evento; acumula as saidas em out */
static void ev(zkbd_state *s, int down, int x, int y, long ms)
{
    ztouch t;
    zkey buf[8];
    int n, i;

    t.down = down; t.x = x; t.y = y; t.ms = ms;
    n = zkbd_touch(s, &t, buf, 8);
    for (i = 0; i < n && nout < 64; i++)
        out[nout++] = buf[i];
}

/* toque curto (descida e soltura) num ponto, avanca o relogio */
static void tap_xy(zkbd_state *s, int x, int y)
{
    ev(s, 1, x, y, T);
    ev(s, 0, x, y, T + 60);
    T += 200;
}

/* segura e espera o popup (400 ms) sem soltar */
static void hold_xy(zkbd_state *s, int x, int y)
{
    long t;
    ev(s, 1, x, y, T);
    for (t = 50; t <= 450; t += 50)
        ev(s, 1, x, y, T + t);
    T += 500;
}

static int cell_of(const zkbd_state *s, const char *txt)
{
    int i;
    for (i = 0; i < s->pop.n; i++)
        if (!strcmp(s->pop.c[i].txt, txt))
            return i;
    return -1;
}

static void row_join(const zkbd_state *s, int row, char *buf, size_t cap)
{
    int i;
    buf[0] = 0;
    for (i = 0; i < s->pop.n; i++)
        if (s->pop.c[i].row == row) {
            if (buf[0]) strncat(buf, " ", cap - strlen(buf) - 1);
            strncat(buf, s->pop.c[i].txt, cap - strlen(buf) - 1);
        }
}

static int inside_screen(zrect r)
{
    return r.x >= 0 && r.y >= 0 && r.x + r.w <= 1024 && r.y + r.h <= 600;
}

static int test_popup_e(void)
{
    zkbd_state s;
    char b[128];
    int e = find("c_65", 0);
    zrect r;

    zkbd_init(&s); nout = 0; T = 1000; vibs = 0;
    zvib_set_sink(vib_stub);
    zvib_enable(1);
    hold_xy(&s, cxk(e), cyk(e));
    CHECK(s.pop.open == 1 && s.pop.key == e);
    CHECK(s.pop.rows == 3);
    row_join(&s, 0, b, sizeof b); CHECK(!strcmp(b, "ⓔ ℯ ∊ € &"));
    row_join(&s, 1, b, sizeof b); CHECK(!strcmp(b, "é è ê ë ē ė ę ě ẹ"));
    row_join(&s, 2, b, sizeof b); CHECK(!strcmp(b, "ɛ ə ɜ"));
    CHECK(zkbd_popup_rect(&s, &r) == 1 && r.w > 0 && r.h > 0);
    CHECK(nout == 0);                                   /* a letra nao e digitada ao abrir */
    ev(&s, 0, cxk(e), cyk(e), T);                       /* soltar fora das celulas: fica aberto */
    CHECK(s.pop.open == 1 && nout == 0);
    return 0;
}

static int test_shift_accents(void)
{
    zkbd_state s;
    int sh = find("shift", 0), a = find("c_61", 0);
    int c;

    zkbd_init(&s); nout = 0; T = 1000;
    tap_xy(&s, cxk(sh), cyk(sh));
    CHECK(s.mods_armed == ZM_SHIFT);
    hold_xy(&s, cxk(find("c_65", 0)), cyk(find("c_65", 0)));
    {
        char b[128];
        row_join(&s, 1, b, sizeof b);
        CHECK(!strcmp(b, "É È Ê Ë Ē Ė Ę Ě Ẹ"));
    }
    c = cell_of(&s, "É");
    CHECK(c >= 0);
    ev(&s, 1, cxk(find("c_65", 0)), cyk(find("c_65", 0)) - 120, T);   /* desliza sobre a celula */
    ev(&s, 0, s.pop.c[c].r.x + 2, s.pop.c[c].r.y + 2, T + 10);         /* solta sobre ela */
    CHECK(nout == 1 && out[0].cp == 0xC9 && s.pop.open == 0);
    CHECK(s.mods_armed == 0);                                          /* ⇧ consumido */
    (void)a;
    return 0;
}

static int test_choose_a_tilde(void)
{
    zkbd_state s;
    int a = find("c_61", 0), c;

    zkbd_init(&s); nout = 0; T = 1000;
    hold_xy(&s, cxk(a), cyk(a));
    c = cell_of(&s, "ã");
    CHECK(c >= 0);
    ev(&s, 1, s.pop.c[c].r.x + 2, s.pop.c[c].r.y + 2, T);
    ev(&s, 0, s.pop.c[c].r.x + 2, s.pop.c[c].r.y + 2, T + 10);
    CHECK(nout == 1 && out[0].cp == 0xE3 && !strcmp(out[0].str, "ã"));
    CHECK(s.pop.open == 0);
    return 0;
}

static void swipe_xy(zkbd_state *s, int x, int y0, int px)
{
    ev(s, 1, x, y0, T);
    ev(s, 1, x, y0 - px, T + 30);
    T += 100;
}

static int test_swipe(void)
{
    zkbd_state s;
    int e = find("c_65", 0), bk = find("bksp", 0);
    int x = cxk(e), y = cyk(e);

    zkbd_init(&s); nout = 0; T = 1000;
    ev(&s, 1, x, y, T);
    ev(&s, 1, x, y - 13, T + 30);
    CHECK(s.pop.open == 0);                             /* 13 px nao abre */
    ev(&s, 1, x, y - 14, T + 60);
    CHECK(s.pop.open == 1);                             /* 14 px abre */
    ev(&s, 0, x, y - 14, T + 70);
    T += 200;

    zkbd_init(&s); nout = 0; T = 1000;
    swipe_xy(&s, cxk(bk), cyk(bk), 14);
    CHECK(s.pop.open == 1 && s.pop.n == 3);
    CHECK(s.pop.rows == 1 && s.pop.r.h == 44 + 2 * 8);   /* uma linha: painel de 60 px (aparelho: 12 px antes) */
    {
        char b[128];
        row_join(&s, 0, b, sizeof b);
        CHECK(!strcmp(b, "Del palavra ^W linha ^U"));
    }
    CHECK(nout == 0);                                   /* swipe em ⌫ nao digita nada antes da escolha */
    nout = 0;
    for (long t = 100; t < 1600; t += 50)               /* o popup para a repeticao */
        ev(&s, 1, cxk(bk), cyk(bk) - 14, T + t);
    CHECK(nout == 0);
    ev(&s, 0, cxk(bk), cyk(bk) - 14, T + 1700);
    return 0;
}

static int test_bksp_cells(void)
{
    const char *want[3] = {"Del", "palavra ^W", "linha ^U"};
    const int sp[3] = {ZS_DEL, ZS_DELWORD, ZS_DELLINE};
    int i;

    for (i = 0; i < 3; i++) {
        zkbd_state s;
        int bk = find("bksp", 0), c;

        zkbd_init(&s); nout = 0; T = 1000;
        swipe_xy(&s, cxk(bk), cyk(bk), 14);
        c = cell_of(&s, want[i]);
        CHECK(c >= 0);
        ev(&s, 1, s.pop.c[c].r.x + 2, s.pop.c[c].r.y + 2, T);
        ev(&s, 0, s.pop.c[c].r.x + 2, s.pop.c[c].r.y + 2, T + 10);
        CHECK(nout == 1 && out[0].special == sp[i]);      /* so a acao escolhida sai, uma vez */
    }
    return 0;
}

static int test_arrows(void)
{
    zkbd_state s;
    int d = find("down", 0);

    zkbd_init(&s); nout = 0; T = 1000;
    {
        /* ←, →, ↑, ↓: swipe nao emite nada; escolher a celula emite so a acao (Home/End/PgUp/PgDn) */
        const char *cel[4] = {"Home", "End", "PgUp", "PgDn"};
        const int sp[4] = {ZS_HOME, ZS_END, ZS_PGUP, ZS_PGDN};
        const char *ids[4] = {"left", "right", "up", "down"};
        int k;
        for (k = 0; k < 4; k++) {
            int key = find(ids[k], 0), c;
            zkbd_init(&s); nout = 0; T = 1000;
            swipe_xy(&s, cxk(key), cyk(key), 14);
            CHECK(s.pop.open == 1 && s.pop.n == 1 && nout == 0);
            c = cell_of(&s, cel[k]);
            CHECK(c >= 0 && s.pop.c[c].k.special == sp[k]);
            ev(&s, 1, s.pop.c[c].r.x + 2, s.pop.c[c].r.y + 2, T);
            ev(&s, 0, s.pop.c[c].r.x + 2, s.pop.c[c].r.y + 2, T + 10);
            CHECK(nout == 1 && out[0].special == sp[k]);
        }
    }
    (void)d;
    return 0;
}

static int test_numpad(void)
{
    zkbd_state s;
    int h = find("c_23", 0);

    zkbd_init(&s); nout = 0; T = 1000;
    hold_xy(&s, cxk(h), cyk(h));
    CHECK(s.pop.open == 0 && nout == 1 && out[0].special == ZS_OPEN_NUMPAD);
    ev(&s, 0, cxk(h), cyk(h), T);
    zkbd_init(&s); nout = 0; T = 1000;
    swipe_xy(&s, cxk(h), cyk(h), 14);
    CHECK(s.pop.open == 0 && nout == 1 && out[0].special == ZS_OPEN_NUMPAD);
    return 0;
}

/* painel e todas as celulas dentro de x 8..1016, y >= 4 (1024x600, margem 8) */
static int painel_ok(const zkbd_state *s)
{
    int i;
    if (s->pop.r.x < 8 || s->pop.r.x + s->pop.r.w > 1024 - 8 || s->pop.r.y < 4 || s->pop.r.y + s->pop.r.h > 600)
        return 0;
    for (i = 0; i < s->pop.n; i++) {
        const zrect *c = &s->pop.c[i].r;
        if (c->x < s->pop.r.x || c->x + c->w > s->pop.r.x + s->pop.r.w || c->y < s->pop.r.y || c->y + c->h > s->pop.r.y + s->pop.r.h)
            return 0;
    }
    return 1;
}

static int test_edges(void)
{
    const char *ids[] = {"c_71", "c_70", "c_e7"};
    zkbd_state s;
    zrect r;
    int i;

    for (i = 0; i < 3; i++) {
        int k = find(ids[i], 0);
        zkbd_init(&s); nout = 0; T = 1000;
        hold_xy(&s, cxk(k), cyk(k));
        CHECK(s.pop.open == 1);
        CHECK(painel_ok(&s));
        CHECK(zkbd_popup_rect(&s, &r) == 1 && inside_screen(r));
        ev(&s, 0, cxk(k), cyk(k), T);
    }
    {
        int a = find("c_61", 0), bk = find("bksp", 0);
        zkbd_init(&s); nout = 0; T = 1000;
        hold_xy(&s, cxk(a), cyk(a));                     /* 8 acentos: a borda esquerda corta */
        CHECK(s.pop.open == 1 && s.pop.r.x == 8 && painel_ok(&s));
        ev(&s, 0, cxk(a), cyk(a), T);
        zkbd_init(&s); nout = 0; T = 1000;
        swipe_xy(&s, cxk(bk), cyk(bk), 14);              /* ⌫ a direita: encosta na borda 1016 */
        CHECK(s.pop.open == 1 && s.pop.r.x + s.pop.r.w == 1024 - 8 && painel_ok(&s));
    }
    {
        zrect a = {0, 0, 4, 4}, anc = {0, 0, 4, 4}, p;
        zkbd_popup_place(a, 300, 156, &p);
        CHECK(p.x == 8 && p.y == 4);                    /* canto: clamp esquerda e topo */
        zkbd_popup_place((zrect){1000, 590, 20, 8}, 300, 156, &p);
        CHECK(p.x + p.w <= 1024 - 8 && p.x >= 8 && p.y >= 4);
        zkbd_popup_place(ZK_KEYS[find("enter", 0)].r, 444, 156, &p);
        CHECK(p.x >= 8 && p.x + 444 <= 1024 - 8 && p.y >= 4);
        (void)anc;
    }
    return 0;
}

static int test_fn_hash(void)
{
    zkbd_state s;
    int fn = find("fn", 0), h = find("c_23", 0);

    zkbd_init(&s); nout = 0; T = 1000;
    tap_xy(&s, cxk(fn), cyk(fn));
    tap_xy(&s, cxk(h), cyk(h));
    CHECK(nout == 1 && out[0].special == ZS_OPEN_NUMPAD && s.pop.open == 0);
    CHECK(zkbd_fn_state(&s) == 0);
    return 0;
}

static int test_fn_tap(void)
{
    zkbd_state s;
    int fn = find("fn", 0), e = find("c_65", 0);

    zkbd_init(&s); nout = 0; T = 1000;
    tap_xy(&s, cxk(fn), cyk(fn));
    CHECK(zkbd_fn_state(&s) == 1);
    tap_xy(&s, cxk(e), cyk(e));
    CHECK(s.pop.open == 1 && zkbd_fn_state(&s) == 1 && nout == 0);
    tap_xy(&s, 900, 100);                               /* fora: fecha sem digitar */
    CHECK(s.pop.open == 0 && nout == 0 && zkbd_fn_state(&s) == 0);
    return 0;
}

static int test_two_char(void)
{
    zkbd_state s;
    int d = find("c_64", 0), c;

    zkbd_init(&s); nout = 0; T = 1000;
    hold_xy(&s, cxk(d), cyk(d));
    c = cell_of(&s, "dʒ");
    CHECK(c >= 0);
    ev(&s, 1, s.pop.c[c].r.x + 2, s.pop.c[c].r.y + 2, T);
    ev(&s, 0, s.pop.c[c].r.x + 2, s.pop.c[c].r.y + 2, T + 10);
    CHECK(nout == 1 && out[0].cp == 'd' && !strcmp(out[0].str, "dʒ"));
    return 0;
}

static int test_later_tap(void)
{
    zkbd_state s;
    int e = find("c_65", 0), c;

    zkbd_init(&s); nout = 0; T = 1000;
    hold_xy(&s, cxk(e), cyk(e));
    ev(&s, 0, cxk(e), cyk(e), T);                       /* solta fora: fica aberto */
    CHECK(s.pop.open == 1 && nout == 0);
    T += 100;
    c = cell_of(&s, "é");
    CHECK(c >= 0);
    tap_xy(&s, s.pop.c[c].r.x + 2, s.pop.c[c].r.y + 2);
    CHECK(s.pop.open == 0 && nout == 1 && out[0].cp == 0xE9);
    {
        zkbd_view v;
        zkbd_view_of(&s, &v);
        CHECK(v.pressed_key == -1);                     /* escolheu: a tecla de origem nao fica pressionada */
    }

    zkbd_init(&s); nout = 0; T = 1000;
    hold_xy(&s, cxk(e), cyk(e));
    ev(&s, 0, cxk(e), cyk(e), T);
    tap_xy(&s, 900, 100);                               /* fora das celulas: fecha sem digitar */
    CHECK(s.pop.open == 0 && nout == 0);
    {
        zkbd_view v;
        zkbd_view_of(&s, &v);
        CHECK(v.pressed_key == -1);                     /* fechou por fora: idem */
    }
    return 0;
}

static int rect_de(const char *id, int layer, zrect *r)
{
    int i = find(id, layer);
    if (i < 0) return 0;
    *r = ZK_KEYS[i].r;
    return 1;
}

/* pontinho de "tem variantes" (mock .hasv): centro em (x+w-7, y+6), cor --text3; sem ele nas teclas sem popup */
static int test_draw(void)
{
    zkbd_state s;
    zkbd_view v;
    zrect r;
    int i;
    const char *com[] = {"c_65", "bksp", "left", "c_23", "c_61"};
    const char *sem[] = {"esc", "tab"};
    const uint32_t c_txt3 = 0x858196u;

    zkbd_init(&s);
    zkbd_view_of(&s, &v);
    zui_open_mem(1024, 600);
    zkbd_draw(ZK_DRAWER, &v);
    for (i = 0; i < 5; i++) {
        CHECK(rect_de(com[i], 0, &r));
        CHECK(zui_get(r.x + r.w - 7, r.y + 6) == c_txt3);
    }
    for (i = 0; i < 2; i++) {
        CHECK(rect_de(sem[i], 0, &r));
        CHECK(zui_get(r.x + r.w - 7, r.y + 6) != c_txt3);
    }

    /* 🎤 esmaecido uma vez so: fundo = tecla de comando (#0d0e15, estilo do layout) com alfa .45 (115/255)
       sobre o fundo da gaveta. Dupla opacidade daria outra cor. */
    CHECK(rect_de("mic", 0, &r));
    {
        const uint32_t k1 = 0x0d0e15u, bg = 0x101119u;
        uint32_t got = zui_get(r.x + r.w / 2, r.y + 4), want = 0;
        int sh, ai = (int)(0.45 * 255 + 0.5);
        for (sh = 16; sh >= 0; sh -= 8) {
            int sc = (k1 >> sh) & 255, dc = (bg >> sh) & 255;
            int o = (sc * ai + dc * (255 - ai) + 127) / 255;
            want |= (uint32_t)o << sh;
        }
        CHECK(got == want);
    }
    zui_close();
    return 0;
}

/* toque rapido em ⌫ emite uma vez so (na soltura); ⌫ segurado repete e vibra uma vez so */
static int test_rep_tap_and_hold(void)
{
    zkbd_state s;
    int bk = find("bksp", 0);
    int i;
    long t;

    zvib_set_sink(vib_stub);
    zvib_enable(1);
    zkbd_init(&s); nout = 0; T = 1000; vibs = 0;
    tap_xy(&s, cxk(bk), cyk(bk));
    CHECK(nout == 1 && out[0].special == ZS_BKSP && vibs == 1);

    zkbd_init(&s); nout = 0; T = 1000; vibs = 0;
    ev(&s, 1, cxk(bk), cyk(bk), T);
    CHECK(nout == 0);                                   /* antes de 120 ms nada saiu */
    for (t = 50; t <= 1500; t += 50)
        ev(&s, 1, cxk(bk), cyk(bk), T + t);
    i = nout;
    CHECK(i >= 10 && out[0].special == ZS_BKSP && out[i - 1].special == ZS_BKSP);
    CHECK(vibs == 1);                                   /* repeticao nao vibra */
    ev(&s, 0, cxk(bk), cyk(bk), T + 1550);
    CHECK(nout <= i + 1);                               /* soltar: no maximo a repeticao que ja vencia (zgest) */
    return 0;
}

/* arrasto antes de 120 ms: popup sem nada emitido; depois de 120 ms de repouso a 1a acao ja saiu (trade-off) */
static int test_rep_dwell(void)
{
    zkbd_state s;
    int bk = find("bksp", 0);

    zkbd_init(&s); nout = 0; T = 1000;
    ev(&s, 1, cxk(bk), cyk(bk), T);
    ev(&s, 1, cxk(bk), cyk(bk) - 14, T + 60);
    CHECK(s.pop.open == 1 && nout == 0);
    ev(&s, 0, cxk(bk), cyk(bk) - 14, T + 70);

    zkbd_init(&s); nout = 0; T = 1000;
    ev(&s, 1, cxk(bk), cyk(bk), T);
    ev(&s, 1, cxk(bk), cyk(bk), T + 130);
    CHECK(nout == 1 && out[0].special == ZS_BKSP);      /* repousou 120 ms: saiu a 1a acao */
    ev(&s, 1, cxk(bk), cyk(bk) - 14, T + 150);
    CHECK(s.pop.open == 1 && nout == 1);                 /* o arrasto ainda abre o popup */
    return 0;
}

/* grava conf, carrega e devolve o valor usado; o efeito e conferido contando pulsos (sem zvib_enable) */
static int carrega(const char *path, const char *conteudo, int *ligado)
{
    FILE *f = fopen(path, "w");
    zkbd_state s;
    int r;

    if (!f)
        return -1;
    fputs(conteudo, f);
    fclose(f);
    r = zvib_conf_load(path);
    zkbd_init(&s); nout = 0; T = 1000; vibs = 0;
    tap_xy(&s, cxk(find("c_61", 0)), cyk(find("c_61", 0)));
    *ligado = vibs;
    return r;
}

static int test_vib(const char *conf0)
{
    static const struct { const char *txt; int val; } casos[] = {
        {"vibrar=0\n", 0},          /* desliga: primeiro, para ver o religar depois */
        {"vibrar=1\n", 1},
        {"vibrar=0\n", 0},
        {"vibrar=abc\n", 1},        /* lixo = padrao (ligado), nao desliga */
        {"vibrar=0\n", 0},
        {"vibrar=\n", 1},           /* vazio = padrao */
        {"vibrar=0\n", 0},
        {"vibrar= 1\n", 1},
        {"vibrar=0\n", 0},
        {"vibrar = 0  \n", 0},      /* espacos ao redor sao ignorados */
        {"vibrar=0\r\n", 0},
        {"vibrar=00\n", 1},         /* so 0 e 1 valem */
        {"// vibrar=0\n", 1},      /* comentario */
        {"# vibrar=0\n", 1},
        {"outra=0\n", 1},          /* chave que nao e a nossa */
    };
    size_t i;
    int ligado, r;

    zvib_set_sink(vib_stub);
    for (i = 0; i < sizeof casos / sizeof casos[0]; i++) {
        r = carrega(conf0, casos[i].txt, &ligado);
        if (r != casos[i].val || ligado != casos[i].val) {
            fprintf(stderr, "caso %zu [%s]: carregou %d, pulsos %d, esperado %d\n", i, casos[i].txt, r, ligado, casos[i].val);
            return 1;
        }
        n_ok += 2;
    }
    {
        zkbd_state s;
        CHECK(zvib_conf_load("/nonexistent/zterm.conf") == 1);   /* arquivo ausente = ligado (estava desligado) */
        zkbd_init(&s); nout = 0; T = 1000; vibs = 0;
        tap_xy(&s, cxk(find("c_61", 0)), cyk(find("c_61", 0)));
        CHECK(vibs == 1);
    }
    return 0;
}

/* Ruling 20: na camada 123 o popup usa as variantes pad: (teclado numerico); # abre variantes, nao o painel */
static int idx_label(int layer, const char *lab)
{
    int i;
    for (i = 0; i < ZK_NKEYS; i++)
        if (ZK_KEYS[i].layer == layer && !strcmp(ZK_KEYS[i].label, lab))
            return i;
    return -1;
}

static int test_pad_123(void)
{
    zkbd_state s;
    char b[128];
    int e = find("c_28", 1), d = idx_label(1, "$"), h = find("c_23", 1), h0 = find("c_23", 0);

    CHECK(e >= 0 && d >= 0 && h >= 0 && h0 >= 0);
    CHECK(zkbd_has_popup_l("c_28", 1) == 1);

    zkbd_init(&s); nout = 0; T = 1000; vibs = 0;
    zkbd_set_layer(&s, 1);
    hold_xy(&s, cxk(e), cyk(e));
    CHECK(s.pop.open == 1 && s.pop.key == e);
    row_join(&s, 0, b, sizeof b); CHECK(!strcmp(b, "< { [ « ⟨"));
    CHECK(nout == 0);

    zkbd_init(&s); nout = 0; T = 1000;
    zkbd_set_layer(&s, 1);
    hold_xy(&s, cxk(d), cyk(d));
    CHECK(s.pop.open == 1 && s.pop.rows == 2);
    row_join(&s, 1, b, sizeof b); CHECK(!strcmp(b, "₪ ₺ ฿ ₫ ₴ ₦ R$ CHF"));

    zkbd_init(&s); nout = 0; T = 1000;
    zkbd_set_layer(&s, 1);
    hold_xy(&s, cxk(h), cyk(h));
    CHECK(s.pop.open == 1 && s.pop.key == h);
    row_join(&s, 0, b, sizeof b); CHECK(!strcmp(b, "№ ♯"));
    CHECK(nout == 0);

    zkbd_init(&s); nout = 0; T = 1000;
    hold_xy(&s, cxk(h0), cyk(h0));
    CHECK(nout == 1 && out[0].special == ZS_OPEN_NUMPAD);
    return 0;
}

int main(int argc, char **argv)
{
    int rc = 0;
    if (argc < 3) {
        fprintf(stderr, "uso: test_popup VARIANTS.conf TMP.conf\n");
        return 2;
    }
    if (zvar_load(argv[1]) != 0) {
        fprintf(stderr, "sem variants\n");
        return 2;
    }
    rc |= test_popup_e();
    rc |= test_pad_123();
    rc |= test_shift_accents();
    rc |= test_choose_a_tilde();
    rc |= test_swipe();
    rc |= test_bksp_cells();
    rc |= test_arrows();
    rc |= test_numpad();
    rc |= test_edges();
    rc |= test_fn_tap();
    rc |= test_fn_hash();
    rc |= test_draw();
    rc |= test_two_char();
    rc |= test_later_tap();
    rc |= test_rep_tap_and_hold();
    rc |= test_rep_dwell();
    rc |= test_vib(argv[2]);
    if (rc)
        return 1;
    printf("test_popup: %d checagens ok\n", n_ok);
    return 0;
}
