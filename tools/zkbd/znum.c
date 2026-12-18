/* Painel numerico flutuante (Tarefa 9): desenho e toque. Medidas do mockup (.numpad, .npL, .npR, .calcv). */
#include <stdio.h>
#include <string.h>
#include "zfont.h"
#include "zcalc.h"
#include "zgest.h"
#include "zkbd.h"
#include "zui.h"
#include "zvar.h"
#include "zvib.h"
#include "znum.h"
#include "znumst.h"

#define PAN_X 520                 /* right:16 com 488 px de largura */
#define PAN_W 488
#define PAN_BOTTOM 392            /* bottom:208 do mockup (acima da gaveta de 400) */
#define IN_X 535                  /* borda 1 + padding 14 */
#define IN_W 458
#define LX 535                    /* grade da esquerda: 3 x 52, espaco 5 */
#define RX 713                    /* grade da direita: 5 x 52 (LX + 166 + 12) */
#define KW 52
#define KH 38
#define STEP_X 57
#define STEP_Y 43
#define VIB_MS 15
#define PX_KEY 17
#define ELLIPSIS_TXT "\xe2\x80\xa6"
#define PX_SMALL 12
#define MAXB 40
#define MAXP 30

#define C_SURF 0x181a26u
#define C_DEEP 0x0b0c12u
#define C_K1 0x151620u
#define C_K2 0x0d0e15u
#define C_ACC 0xb6a4ecu
#define C_MUT 0x3c3458u
#define C_LINE 0xb7aedcu
#define C_TXT 0xe8e6f0u
#define C_TXT2 0xb0adbfu
#define C_TXT3 0x858196u
#define C_VERM 0xd93526u
#define C_VTXT 0xff9b92u
#define C_TERM 0x55f0a0u
#define C_FAIL 0xd93526u

enum { A_INS, A_BACK, A_CLEAR, A_SIGN, A_INV, A_SQ, A_ANS, A_FN, A_EQ, A_SEND, A_CLOSE, A_MODE, A_CHIP, A_NONE };
enum { PK_NONE, PK_PAD, PK_SEND };

typedef struct { zrect r; char lab[12]; int act; int style; } nbtn;   /* style: 0 normal, 1 op, 2 fn, 3 bk, 4 send, 5 seg, 6 chip */
typedef struct { zrect r; char txt[24]; char pv[ZN_OUT_MAX]; int val; } ncell;

static znum z;
static int inited, open_;
static const char *conf_path = "/etc/zterm/zterm.conf";
static nbtn btn[MAXB];
static int nbtn_n;
static zrect pan;                  /* painel (sem popup) */
static int vlen;                   /* altura da caixa do visor */
static int fn_armed;
static char warn[48];              /* aviso na tela (ex.: nao gravou o formato) */
static int pop_kind, pop_n, pop_hl = -1;
static zrect pop_r;
static ncell pop[MAXP];
static int tch;                    /* 0 nada; 1 dedo num botao; 2 dedo no popup; 3 engole ate soltar; 4 popup por arrasto */
static nbtn tbt;                   /* botao sob o dedo (copia: a lista se refaz com o modo) */
static zgstate zg;

/* ---- layout ---- */

static void add(zrect r, const char *lab, int act, int style)
{
    nbtn *b;
    if (nbtn_n >= MAXB)
        return;
    b = &btn[nbtn_n++];
    b->r = r;
    snprintf(b->lab, sizeof b->lab, "%s", lab);
    b->act = act;
    b->style = style;
}

static int calc_mode(void) { return z.mode == ZN_CALC; }

static int top_y(void) { return PAN_BOTTOM - (z.mode == ZN_CALC ? 295 : 271); }

static void layout(void)
{
    static const char *lnum[] = {"(", ")", "%", "$", "#", "°", "±", "≈", "≠", "fn", "^", "√"};
    static const char *lcal[] = {"(", ")", "%", "√", "^", "±", "π", "Ans", "C", "fn", "x²", "1/x"};
    static const char *rows[4][4] = {{"7", "8", "9", "/"}, {"4", "5", "6", "*"}, {"1", "2", "3", "-"}, {"0", ",", ".", "+"}};
    int top = top_y(), gy, i, c, r;
    zrect rr;
    int calc = z.mode == ZN_CALC;
    const char **L = calc ? lcal : lnum;

    nbtn_n = 0;
    pan = (zrect){PAN_X, top, PAN_W, PAN_BOTTOM - top};
    vlen = calc ? 60 : 36;
    /* cabecalho: NUM | CALC, chip (so CALC), destino, ✕ */
    add((zrect){IN_X, top + 13, 60, 26}, "NUM", A_MODE, 5);
    add((zrect){IN_X + 62, top + 13, 60, 26}, "CALC", A_MODE, 5);
    if (calc)
        add((zrect){IN_X + 130, top + 15, 112, 22}, "", A_CHIP, 6);
    add((zrect){969, top + 13, 24, 24}, "✕", A_CLOSE, 0);
    gy = top + 47 + vlen + 8;
    for (i = 0; i < 12; i++) {
        int act = A_INS, style = 0;
        const char *lab = L[i];
        c = i % 3;
        r = i / 3;
        if (!strcmp(lab, "fn")) { act = A_FN; style = 2; }
        else if (calc && !strcmp(lab, "C")) act = A_CLEAR;
        else if (calc && !strcmp(lab, "Ans")) act = A_ANS;
        else if (calc && !strcmp(lab, "π")) act = A_INS;
        else if (calc && !strcmp(lab, "±")) act = A_SIGN;
        else if (calc && !strcmp(lab, "x²")) act = A_SQ;
        else if (calc && !strcmp(lab, "1/x")) act = A_INV;
        add((zrect){LX + c * STEP_X, gy + r * STEP_Y, KW, KH}, lab, act, style);
    }
    for (r = 0; r < 4; r++)
        for (c = 0; c < 4; c++) {
            const char *lab = rows[r][c];
            add((zrect){RX + c * STEP_X, gy + r * STEP_Y, KW, KH}, lab, A_INS, (!strcmp(lab, "/") || !strcmp(lab, "*") || !strcmp(lab, "-") || !strcmp(lab, "+")) ? 1 : 0);
        }
    add((zrect){RX + 4 * STEP_X, gy, KW, KH}, "⌫", A_BACK, 3);
    add((zrect){RX + 4 * STEP_X, gy + STEP_Y, KW, KH}, "=", A_EQ, 1);
    rr = (zrect){RX + 4 * STEP_X, gy + 2 * STEP_Y, KW, 2 * KH + 5};
    add(rr, calc ? "Enviar" : "Send", A_SEND, 4);
}

zrect znum_bounds(void)
{
    if (!open_)
        return (zrect){0, 0, 0, 0};
    layout();
    if (!pop_n)
        return pan;
    {
        zrect u = pan;
        int x2 = pop_r.x + pop_r.w, y2 = pop_r.y + pop_r.h;
        if (pop_r.x < u.x) u.x = pop_r.x;
        if (pop_r.y < u.y) u.y = pop_r.y;
        if (x2 < u.x + u.w) x2 = u.x + u.w;
        if (y2 < u.y + u.h) y2 = u.y + u.h;
        u.w = x2 - u.x;
        u.h = y2 - u.y;
        return u;
    }
}

/* ---- variantes (pad:) e popup ---- */

static int pad_has(const char *lab)
{
    char key[24];
    zvarrow zr;
    snprintf(key, sizeof key, "pad:%s", lab);
    return zvar_lookup(key, &zr);
}

static int text_w(int px, const char *s) { return zfont_text_w(px, s); }



static void pop_add_cell(int *n, int row, const char *t, int val, int *x, int *y, int *rowmax)
{
    int w;
    if (*n >= MAXP)
        return;
    w = text_w(PX_KEY, t) + 16;
    if (w < KW)
        w = KW;
    if (*x + w > 400 && *x > 0) {          /* quebra de linha dentro do popup (largura do painel) */
        *x = 0;
        *y += KH + 4;
    }
    pop[*n].r = (zrect){*x, *y, w, KH};
    snprintf(pop[*n].txt, sizeof pop[*n].txt, "%s", t);
    pop[*n].val = val;
    (*n)++;
    *x += w + 4;
    if (*x > *rowmax)
        *rowmax = *x;
    (void)row;
}

static void open_pad(const nbtn *b)
{
    zvarrow zr;
    char key[24];
    int i, n = 0, x = 0, y = 0, wmax = 0, hh = 0;
    snprintf(key, sizeof key, "pad:%s", b->lab);
    if (!zvar_lookup(key, &zr))
        return;
    for (i = 0; i < zr.nsp; i++) pop_add_cell(&n, 0, zr.sp[i], i, &x, &y, &wmax);
    if (zr.nsp) { x = 0; y += KH + 4; }
    for (i = 0; i < zr.nac; i++) pop_add_cell(&n, 1, zr.ac[i], 100 + i, &x, &y, &wmax);
    if (zr.nac) { x = 0; y += KH + 4; }
    for (i = 0; i < zr.nipa; i++) pop_add_cell(&n, 2, zr.ipa[i], 200 + i, &x, &y, &wmax);
    hh = y + KH;
    if (n == 0)
        return;
    /* celulas montadas a partir de (0,0): o popup fica acima da tecla e as celulas sao deslocadas */
    zkbd_popup_place(b->r, wmax + 12, hh + 16, &pop_r);
    for (i = 0; i < n; i++) {
        pop[i].r.x += pop_r.x + 8;
        pop[i].r.y += pop_r.y + 8;
    }
    pop_n = n;
    pop_kind = PK_PAD;
    pop_hl = -1;
}

static void open_send(const nbtn *b)
{
    static const char *lab[3] = {"resultado", "expressão = resultado", "número puro"};
    int i, n, w = 260, h;
    char pv[ZN_OUT_MAX];
    n = znum_nopts(&z);
    if (n == 0)
        return;
    h = n * 44 + (n - 1) * 4 + 16;
    zkbd_popup_place(b->r, w, h, &pop_r);
    for (i = 0; i < n; i++) {
        int kind = znum_opt_kind(&z, i);
        pop[i].r = (zrect){pop_r.x + 8, pop_r.y + 8 + i * 48, w - 16, 44};
        snprintf(pop[i].txt, sizeof pop[i].txt, "%s", lab[kind == ZN_OPT_RES ? 0 : kind == ZN_OPT_EXPR ? 1 : 2]);
        znum_opt_text(&z, kind, pv, sizeof pv);
        snprintf(pop[i].pv, sizeof pop[i].pv, "%s", pv);
        pop[i].val = kind;
    }
    pop_n = n;
    pop_kind = PK_SEND;
    pop_hl = -1;
}

static void pop_close(void)
{
    pop_n = 0;
    pop_kind = PK_NONE;
    pop_hl = -1;
}

static int in_r(zrect r, int x, int y)
{
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static int cell_at(int x, int y)
{
    int i;
    for (i = 0; i < pop_n; i++)
        if (in_r(pop[i].r, x, y))
            return i;
    return -1;
}

/* ---- desenho ---- */

static void draw_text_c(zrect r, int px, uint32_t rgb, const char *s)
{
    int tw = text_w(px, s);
    zui_text(px, r.x + (r.w - tw) / 2, r.y + (r.h - px) / 2 - 2, rgb, s);
}

static void draw_btn(const nbtn *b)
{
    uint32_t f = C_K1, t = C_TXT;
    int px = PX_KEY;
    zrect r = b->r;
    switch (b->style) {
    case 1: f = C_MUT; t = C_ACC; break;
    case 2: f = C_K2; t = C_TXT2; px = PX_SMALL; if (fn_armed) { f = C_MUT; t = C_ACC; } break;
    case 3: f = C_VERM; t = C_VTXT; break;
    case 4: f = C_ACC; t = C_DEEP; px = 14; break;
    default: break;
    }
    if (b->style == 3)
        zui_rrect(r, 9, C_VERM, 0.16);
    else
        zui_rrect(r, 9, f, 1);
    if (b->style == 6) {
        char s[40];
        snprintf(s, sizeof s, "%s", z.fmt == ZF_PTBR ? "PT-BR · 1.234,5" : "ISO · 1234.5");
        zui_rrect(r, 6, C_DEEP, 1);
        draw_text_c(r, 11, C_ACC, s);
        return;
    }
    if (b->act == A_INS && b->style == 0 && pad_has(b->lab))
        zui_disc(r.x + r.w - 7, r.y + 6, 2, C_TXT3, 1);
    if (b->style != 4)               /* o Enviar desenha o proprio rotulo (duas linhas) */
        draw_text_c(r, px, t, b->lab);
}

/* texto que nunca passa de maxw: reduz a fonte ate minpx; se ainda nao cabe, reticencias
   (tail=0 mostra o inicio; tail=1 mostra o fim). right: alinhado a direita dentro de maxw */
static void draw_fit(int x, int y, int maxw, int maxpx, int minpx, int tail, int right, int col, const char *s)
{
    char out[ZN_OUT_MAX + 8];
    int px = znum_fit_px(s, maxw, maxpx, minpx, text_w);
    if (px < 0)
        px = minpx;
    if (znum_clip(s, px, maxw, tail, text_w, out, sizeof out) < 0)
        return;
    if (right)
        x += maxw - text_w(px, out);
    zui_text(px, x, y, col, out);
}

static void draw_value_in(zrect v)
{
    char shown[ZN_OUT_MAX], s[ZN_OUT_MAX + 16];
    zui_rrect(v, 9, C_DEEP, 1);
    if (z.mode != ZN_CALC) {
        /* NUM: os ultimos digitos ficam visiveis; erro (ex.: NUM acima de 256) aparece embaixo */
        /* com erro: numero em cima e erro embaixo, sem sobrepor (menor da rodada 3) */
        draw_fit(v.x + 10, z.err ? v.y + 1 : v.y + (v.h - 18) / 2, v.w - 20, PX_KEY + 1, 14, 1, 0, C_TERM, z.raw);
        if (z.err) {
            snprintf(s, sizeof s, "erro  %s", z.errmsg);
            draw_fit(v.x + 10, v.y + v.h - 13, v.w - 20, 12, 9, 0, 1, C_FAIL, s);
        }
        return;
    }
    if (znum_show(&z, 1, shown, sizeof shown) != 0)
        snprintf(shown, sizeof shown, "%s", ELLIPSIS_TXT);
    draw_fit(v.x + 10, v.y + 6, v.w - 20, 15, 11, 1, 1, C_TXT2, shown);      /* expressao: rola, mostra o fim */
    if (z.err) {
        snprintf(s, sizeof s, "erro  %s", z.errmsg);
        draw_fit(v.x + 10, v.y + 34, v.w - 20, 12, 9, 0, 1, C_FAIL, s);
        return;
    }
    {
        double pv = 0;
        char res[128];
        if (z.evald) {
            if (znum_fmt(z.res, z.fmt, res, sizeof res) != 0) snprintf(res, sizeof res, "%s", ELLIPSIS_TXT);
        } else if (znum_partial(&z, &pv)) {
            if (znum_fmt(pv, z.fmt, res, sizeof res) != 0) res[0] = '\0';
        } else {
            res[0] = '\0';
        }
        draw_fit(v.x + 10, v.y + 28, v.w - 20, 24, 14, 0, 1, (z.evald ? C_TXT : C_TXT3), res);   /* resultado: inicio visivel */
    }
}

static void draw_value(void)
{
    zrect v = {IN_X, pan.y + 47, IN_W, vlen};
    zui_clip(v);
    draw_value_in(v);
    zui_clip_reset();
}

static void draw_pop(void)
{
    int i;
    if (!pop_n)
        return;
    zui_rrect(pop_r, 12, C_LINE, 0.30);
    zui_rrect((zrect){pop_r.x + 1, pop_r.y + 1, pop_r.w - 2, pop_r.h - 2}, 11, C_SURF, 1);
    for (i = 0; i < pop_n; i++) {
        zrect r = pop[i].r;
        int hl = i == pop_hl;
        if (pop_kind == PK_SEND) {
            zui_rrect(r, 9, hl ? C_MUT : C_K1, 1);
            zui_text(14, r.x + 10, r.y + 5, C_TXT, pop[i].txt);
            draw_fit(r.x + 10, r.y + 24, r.w - 20, 12, 9, 0, 0, C_TXT3, pop[i].pv);   /* previa: cabe na celula */
        } else {
            zui_rrect(r, 9, hl ? C_MUT : C_K1, 1);
            draw_text_c(r, PX_KEY, C_TXT, pop[i].txt);
        }
    }
}

void znum_draw(void)
{
    int i, on;
    zrect b;
    if (!open_)
        return;
    zui_clip_reset();                /* recorte deixado por outro desenho nao pode esconder o painel */
    b = znum_bounds();
    zui_rrect(pan, 12, C_LINE, 0.30);
    zui_rrect((zrect){pan.x + 1, pan.y + 1, pan.w - 2, pan.h - 2}, 11, C_SURF, 1);
    for (i = 0; i < nbtn_n; i++) {
        const nbtn *x = &btn[i];
        if (x->style == 5) {             /* NUM | CALC */
            on = z.mode == (strcmp(x->lab, "CALC") == 0 ? ZN_CALC : ZN_NUM);
            zui_rrect(x->r, 7, on ? C_MUT : C_DEEP, 1);
            draw_text_c(x->r, PX_SMALL, on ? C_ACC : C_TXT3, x->lab);
        } else if (x->act == A_CLOSE) {
            draw_text_c(x->r, 14, C_TXT3, x->lab);
        } else if (x->act == A_SEND) {   /* botao alto: ✓ em cima, Enviar/Send embaixo (52 px de largura) */
            zrect top = {x->r.x, x->r.y + 14, x->r.w, 24}, bot = {x->r.x, x->r.y + 40, x->r.w, 24};
            draw_btn(x);
            draw_text_c(top, 16, C_DEEP, "✓");
            draw_text_c(bot, 12, C_DEEP, calc_mode() ? "Enviar" : "Send");
        } else {
            draw_btn(x);
        }
    }
    draw_value();
    /* destino: sempre o terminal (texto do mockup .ndest), a esquerda do ✕ */
    if (warn[0])                     /* falha de gravacao: aviso em vermelho no lugar do destino */
        zui_text(PX_SMALL, 969 - 8 - text_w(PX_SMALL, warn), pan.y + 19, C_FAIL, warn);
    else
        zui_text(PX_SMALL, 969 - 8 - text_w(PX_SMALL, "→ Terminal"), pan.y + 19, C_TXT3, "→ Terminal");
    draw_pop();
    zui_flush(b);
}

/* ---- abrir/fechar, toque ---- */

void znum_open(const char *conf)
{
    if (conf)
        conf_path = conf;
    if (!inited) {
        znum_init(&z, znum_conf_fmt(conf_path));
        inited = 1;
    }
    open_ = 1;
    fn_armed = 0;
    tch = 0;
    pop_close();
    layout();
}

int znum_is_open(void) { return open_; }

void znum_close(void)
{
    open_ = 0;
    pop_close();
    fn_armed = 0;
    tch = 0;
    znum_clear(&z);
}

static void press_btn(int idx)
{
    zg_init(&zg, 400, 14, 12, 400, 70);
    zg_set_repeat(&zg, btn[idx].act == A_BACK);
    tbt = btn[idx];
    tch = 1;
}

/* executa a acao de um botao no toque curto. ret: ZNUM_* */
static int do_act(const nbtn *b, char *out, size_t outn)
{
    int armed = fn_armed;
    if (b->act != A_FN)
        fn_armed = 0;                /* fn desarma depois de qualquer outra tecla */
    switch (b->act) {
    case A_INS:
        if (armed && pad_has(b->lab)) {
            open_pad(b);
            return ZNUM_REDRAW;
        }
        znum_ins(&z, b->lab);
        return ZNUM_REDRAW;
    case A_BACK: znum_back(&z); return ZNUM_REDRAW;
    case A_CLEAR: znum_clear(&z); return ZNUM_REDRAW;
    case A_SIGN: znum_sign(&z); return ZNUM_REDRAW;
    case A_INV: znum_inv(&z); return ZNUM_REDRAW;
    case A_SQ: znum_sq(&z); return ZNUM_REDRAW;
    case A_ANS: znum_ans(&z); return ZNUM_REDRAW;
    case A_FN: fn_armed = !fn_armed; return ZNUM_REDRAW;
    case A_EQ:
        if (z.mode == ZN_CALC) znum_eval(&z);
        else znum_ins(&z, "=");
        return ZNUM_REDRAW;
    case A_SEND:
        if (armed) {                 /* fn + Enviar: abre o popup das opcoes */
            if (z.mode == ZN_CALC) {
                if (!z.evald)
                    znum_eval(&z);
                if (z.evald && !z.err)
                    open_send(b);
            }
            return ZNUM_REDRAW;
        }
        if (znum_send_text(&z, out, outn) == 0) {
            znum_close();
            return ZNUM_SEND;
        }
        return ZNUM_REDRAW;   /* erro ou vazio: nao envia e mostra o erro */
    case A_CLOSE:
        znum_close();
        return ZNUM_CLOSE;
    case A_MODE:
        znum_set_mode(&z, strcmp(b->lab, "CALC") == 0 ? ZN_CALC : ZN_NUM);
        pop_close();
        layout();
        return ZNUM_REDRAW;
    case A_CHIP:
        znum_fmt_toggle(&z);
        if (znum_conf_save(conf_path, z.fmt) != 0) {
            znum_fmt_toggle(&z);     /* nao gravou: o formato volta, o aviso aparece */
            snprintf(warn, sizeof warn, "nao gravou o formato");
        } else {
            warn[0] = '\0';
        }
        return ZNUM_REDRAW;
    default:
        return ZNUM_NONE;
    }
}

int znum_touch(const ztouch *ev, char *out, size_t outn)
{
    zgest g[4];
    int n, i, ret = ZNUM_NONE, ci;

    if (!open_)
        return ZNUM_NONE;
    layout();
    if (ev->down == 1 && tch == 0) {
        ci = cell_at(ev->x, ev->y);
        if (pop_n && ci >= 0) {          /* popup aberto: o toque escolhe a celula ao soltar */
            tch = 2;
            pop_hl = ci;
            return ZNUM_REDRAW;
        }
        if (pop_n) {                     /* toque fora do popup: fecha o popup e e engolido */
            pop_close();
            tch = 3;
            return ZNUM_REDRAW;
        }
        for (i = 0; i < nbtn_n; i++)
            if (in_r(btn[i].r, ev->x, ev->y)) {
                press_btn(i);
                break;
            }
        if (tch == 0) {                  /* vazio no painel ou fora dele: engole ate soltar */
            tch = 3;
            return ZNUM_NONE;
        }
        /* o toque de descida tambem alimenta o zgest (sem isso o TAP da soltura nao sai) */
    }
    if (tch == 3 || tch == 4) {          /* engole (fora do painel) ou popup do Enviar aberto por arrasto */
        if (ev->down == 0)
            tch = 0;
        return ZNUM_NONE;
    }
    if (tch == 2) {                      /* escolhe a celula do popup ao soltar */
        if (ev->down != 0)
            return ZNUM_NONE;
        tch = 0;
        ci = cell_at(ev->x, ev->y);
        if (ci >= 0 && pop_kind == PK_PAD) {
            znum_ins(&z, pop[ci].txt);
            pop_close();
            return ZNUM_REDRAW;
        }
        if (ci >= 0 && znum_opt_text(&z, pop[ci].val, out, outn) == 0) {
            znum_close();
            return ZNUM_SEND;
        }
        pop_close();
        return ZNUM_REDRAW;
    }
    if (tch != 1)                        /* soltar sem dedo ativo (ex.: o toque que abriu o painel): nada */
        return ZNUM_NONE;
    n = zg_feed(&zg, ev, g, 4);
    for (i = 0; i < n; i++) {
        const nbtn *b = &tbt;
        int r = ZNUM_NONE;
        if (g[i].t == ZG_LONG && !pop_n && b->act == A_INS && pad_has(b->lab)) {
            open_pad(b);
            zvib_pulse(VIB_MS);
            ret = ZNUM_REDRAW;
        } else if (g[i].t == ZG_LONG && !pop_n && b->act == A_SEND && z.mode == ZN_CALC) {
            if (!z.evald)
                znum_eval(&z);
            if (z.evald && !z.err) {
                open_send(b);
                ret = ZNUM_REDRAW;
            }
        } else if (g[i].t == ZG_SWIPE_UP && b->act == A_SEND && z.mode == ZN_CALC && !pop_n) {
            if (!z.evald)
                znum_eval(&z);
            if (z.evald && !z.err) {
                open_send(b);
                tch = 4;                 /* o popup abre por arrasto: soltar aqui nao escolhe */
                return ZNUM_REDRAW;
            }
        } else if (g[i].t == ZG_REPEAT && b->act == A_BACK) {
            znum_back(&z);
            ret = ZNUM_REDRAW;
        } else if (g[i].t == ZG_TAP && !pop_n) {
            zvib_pulse(VIB_MS);
            r = do_act(b, out, outn);
            if (r == ZNUM_SEND || r == ZNUM_CLOSE) {
                tch = 0;
                return r;
            }
            ret = r;
        }
    }
    if (ev->down == 0) {
        tch = 0;
        ci = pop_n ? cell_at(ev->x, ev->y) : -1;
        if (pop_n && ci >= 0 && pop_kind == PK_PAD) {
            znum_ins(&z, pop[ci].txt);
            pop_close();
            return ZNUM_REDRAW;
        }
        if (pop_n && ci >= 0 && znum_opt_text(&z, pop[ci].val, out, outn) == 0) {
            znum_close();
            return ZNUM_SEND;
        }
        ret = ZNUM_REDRAW;               /* soltou fora das celulas: o popup fica; a proxima batida escolhe ou fecha */
    }
    return ret == ZNUM_NONE ? ZNUM_REDRAW : ret;
}
