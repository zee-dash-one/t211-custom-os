/* Logica do teclado (Tarefas 4 e 5): camadas, ⇧/Ctrl/Alt/fn, repeticao, popup de variantes. Sem tela: so devolve zkey. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zkbd.h"
#include "zvar.h"
#include "zvib.h"

#define DOUBLE_TAP_MS 300L
#define ZK_SCREEN_W 1024
#define ZK_SCREEN_H 600
#define POP_EDGE 8              /* margem do painel nas laterais e no topo da tela */
#define POP_PAD 8               /* folga interna do painel (mock: padding 8) */
#define POP_CELL_H 44
#define POP_CELL_MIN_W 44
#define POP_GAP 4
#define POP_SHADOW 18           /* sombra fora do painel (mock: 0 0 18px) */
#define VIB_MS 15               /* pulso por toque de tecla */
#define ZG_LONG_MS 400
#define ZG_SWIPE_PX 14
#define ZG_CANCEL_PX 12
#define ZG_REP_FIRST_MS 400
#define ZG_REP_NEXT_MS 70
/* ⌫ e setas: a 1a acao sai com o dedo parado 120 ms (ou na soltura, se for toque rapido). Assim um
   arrasto pra cima antes disso abre o popup sem ter digitado nada. Trade-off: arrasto depois dos 120 ms
   ainda abre o popup, mas a 1a acao ja saiu (o usuario so deixou o dedo parado). */
#define ZK_REP_DWELL_MS 120

typedef struct { zkey *out; int n, max; } zout;

static int streq(const char *a, const char *b) { return strcmp(a, b) == 0; }
static int is_char(const char *id) { return strncmp(id, "c_", 2) == 0; }
static int is_rep(const char *id)
{
    return streq(id, "bksp") || streq(id, "left") || streq(id, "right") || streq(id, "up") || streq(id, "down");
}
static int is_container(const char *id)
{
    return streq(id, "pill") || streq(id, "panel") || streq(id, "seg");
}

static int hit(const zkbd_state *s, int x, int y)
{
    int i;
    for (i = 0; i < ZK_NKEYS; i++) {
        const zkeydef *k = &ZK_KEYS[i];
        if (k->layer != s->layer || is_container(k->id))
            continue;
        if (x >= k->r.x && x < k->r.x + k->r.w && y >= k->r.y && y < k->r.y + k->r.h)
            return i;
    }
    return -1;
}

static void push(zout *o, zkey k)
{
    if (o->n < o->max)
        o->out[o->n++] = k;
}

static unsigned mods_now(const zkbd_state *s) { return s->mods_armed | s->mods_locked; }

/* Depois de uma tecla de verdade: one-shots gastos (⇧ Ctrl Alt e fn armada) e duplo toque zerado. */
static void consume(zkbd_state *s)
{
    s->mods_armed = 0;
    if (s->fn == 1)
        s->fn = 0;
    s->shift_tap_ms = -1000000L;
}

static uint32_t upper(uint32_t cp)
{
    if (cp >= 'a' && cp <= 'z')
        return cp - 32;
    if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7)     /* latin-1: á..þ -> Á..Þ (ç -> Ç) */
        return cp - 0x20;
    return cp;
}

/* maiuscula de um caractere latino (latin-1, latin estendido A/B, latin adicional); o resto fica igual */
static uint32_t upper_cp(uint32_t cp)
{
    if (cp == 0x131) return 'I';                                  /* ı */
    if (cp == 0xFF) return 0x178;                                 /* ÿ */
    if (cp >= 0x100 && cp <= 0x137 && (cp & 1)) return cp - 1;
    if (cp >= 0x139 && cp <= 0x148 && !(cp & 1)) return cp - 1;
    if (cp >= 0x14A && cp <= 0x177 && (cp & 1)) return cp - 1;
    if (cp >= 0x179 && cp <= 0x17E && !(cp & 1)) return cp - 1;
    if (cp >= 0x1CE && cp <= 0x1DC && !(cp & 1)) return cp - 1;
    if (cp >= 0x1DE && cp <= 0x1EF && (cp & 1)) return cp - 1;
    if (cp >= 0x1E00 && cp <= 0x1EFF && (cp & 1)) return cp - 1;
    return upper(cp);
}

/* UTF-8: decodifica um caractere de s (devolve bytes lidos, 0 no fim) e codifica cp em b (devolve bytes) */
static int dec_utf8(const char *s, uint32_t *cp)
{
    const unsigned char *u = (const unsigned char *)s;
    int n = u[0] < 0x80 ? 1 : (u[0] >> 5) == 6 ? 2 : (u[0] >> 4) == 14 ? 3 : (u[0] >> 3) == 30 ? 4 : 1;
    int i;
    if (!u[0]) { *cp = 0; return 0; }
    *cp = n == 1 ? u[0] : n == 2 ? (u[0] & 0x1Fu) : n == 3 ? (u[0] & 0x0Fu) : (u[0] & 0x07u);
    for (i = 1; i < n; i++) {
        if (!u[i]) return i;
        *cp = (*cp << 6) | (u[i] & 0x3Fu);
    }
    return n;
}

static int enc_utf8(uint32_t cp, char *b)
{
    if (cp < 0x80) { b[0] = (char)cp; return 1; }
    if (cp < 0x800) { b[0] = (char)(0xC0 | (cp >> 6)); b[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000) { b[0] = (char)(0xE0 | (cp >> 12)); b[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[2] = (char)(0x80 | (cp & 0x3F)); return 3; }
    b[0] = (char)(0xF0 | (cp >> 18)); b[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    b[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

static void emit_char(zkbd_state *s, zout *o, uint32_t cp)
{
    if (s->caps ^ ((s->mods_armed & ZM_SHIFT) != 0))
        cp = upper(cp);
    {
        zkey k = {cp, 0, mods_now(s), {0}};
        push(o, k);
    }
    consume(s);
}

static int rep_special(const zkbd_state *s, const char *id)
{
    if (streq(id, "bksp")) return s->fn ? ZS_DEL : ZS_BKSP;
    if (streq(id, "left")) return s->fn ? ZS_HOME : ZS_LEFT;
    if (streq(id, "right")) return s->fn ? ZS_END : ZS_RIGHT;
    if (streq(id, "up")) return s->fn ? ZS_PGUP : ZS_UP;
    return s->fn ? ZS_PGDN : ZS_DOWN;     /* down */
}

/* ---- repeticao (⌫ e setas): a 1a acao nao sai na descida ---- */

/* descida numa tecla de repeticao: grava a saida e arma a 1a acao (sai no repouso, na soltura ou nunca) */
static void rep_begin(zkbd_state *s, int idx, long ms)
{
    s->rep.special = rep_special(s, ZK_KEYS[idx].id);
    s->rep.cp = 0;
    s->rep.mods = mods_now(s);
    s->rep_t0 = ms;
    s->rep_down = ms;
    s->rep_armed = 1;
}

/* emite a 1a acao da tecla de repeticao, se ainda nao saiu */
static void rep_fire(zkbd_state *s, zout *o)
{
    if (!s->rep_armed)
        return;
    s->rep_armed = 0;
    push(o, s->rep);
    consume(s);
}

/* ---- popup de variantes ---- */

static void zg_reset(zkbd_state *s)
{
    zg_init(&s->zg, s->popups ? ZG_LONG_MS : (1 << 30), s->popups ? ZG_SWIPE_PX : (1 << 30), ZG_CANCEL_PX, ZG_REP_FIRST_MS, ZG_REP_NEXT_MS);
}

static void add_acao(zkbd_popup *p, int *n, const char *lab, int sp, int row)
{
    zkpcell *c;
    if (*n >= ZK_POP_MAX) return;
    c = &p->c[(*n)++];
    memset(c, 0, sizeof *c);
    strncpy(c->txt, lab, sizeof c->txt - 1);
    c->row = row;
    c->k.special = sp;
    p->rows = 1;                 /* acoes (⌫ e setas) sao uma linha so */
}

static void add_texto(zkbd_popup *p, int *n, const char *txt, int row)
{
    zkpcell *c;
    size_t len = strlen(txt);
    if (*n >= ZK_POP_MAX || len == 0 || len >= sizeof c->k.str) return;
    c = &p->c[(*n)++];
    memset(c, 0, sizeof *c);
    strncpy(c->txt, txt, sizeof c->txt - 1);
    c->row = row;
    dec_utf8(txt, &c->k.cp);
    memcpy(c->k.str, txt, len + 1);
}

/* maiusculas de um texto UTF-8 (so para a linha de acentos) */
static void upper_text(const char *in, char *out, size_t cap)
{
    size_t o = 0;
    uint32_t cp;
    char b[4];
    int i, nb;
    while (*in) {
        i = dec_utf8(in, &cp);
        if (i <= 0) break;
        nb = enc_utf8(upper_cp(cp), b);
        if (o + (size_t)nb + 1 > cap) break;
        memcpy(out + o, b, (size_t)nb);
        o += (size_t)nb;
        in += i;
    }
    out[o] = 0;
}

/* variantes de uma tecla de caractere. Na camada 123 (ruling 20) "pad:X" (teclado numerico) tem prioridade */
static int lookup_variants(int layer, const char *key, zvarrow *zr)
{
    char pk[16];
    if (layer == 1) {
        snprintf(pk, sizeof pk, "pad:%s", key);
        if (zvar_lookup(pk, zr))
            return 1;
    }
    return zvar_lookup(key, zr);
}

/* monta as celulas de quem abriu (tecla idx). 0 = a tecla nao tem popup. */
static int build_popup(zkbd_state *s, int idx)
{
    const char *id = ZK_KEYS[idx].id;
    zkbd_popup *p = &s->pop;
    int n = 0;

    p->n = 0;
    p->rows = 0;
    if (streq(id, "bksp")) {
        add_acao(p, &n, "Del", ZS_DEL, 0);
        add_acao(p, &n, "palavra ^W", ZS_DELWORD, 0);
        add_acao(p, &n, "linha ^U", ZS_DELLINE, 0);
    } else if (streq(id, "left")) {
        add_acao(p, &n, "Home", ZS_HOME, 0);
    } else if (streq(id, "right")) {
        add_acao(p, &n, "End", ZS_END, 0);
    } else if (streq(id, "up")) {
        add_acao(p, &n, "PgUp", ZS_PGUP, 0);
    } else if (streq(id, "down")) {
        add_acao(p, &n, "PgDn", ZS_PGDN, 0);
    } else if (is_char(id)) {
        uint32_t base = (uint32_t)strtoul(id + 2, NULL, 16);
        char key[8], up[64];
        zvarrow zr;
        int nb, rows = 0, i, lower = (base >= 'a' && base <= 'z') || base == 0xE7;
        int upc = lower && ((s->caps || (s->mods_armed & ZM_SHIFT)) != 0);

        if (base == '#' && s->layer != 1)
            return 0;                       /* # nao tem popup de caracteres: fica o teclado numerico */
        nb = enc_utf8(base, key);
        key[nb] = 0;
        if (!lookup_variants(s->layer, key, &zr))
            return 0;
        if (zr.nsp) {
            for (i = 0; i < zr.nsp; i++) add_texto(p, &n, zr.sp[i], rows);
            rows++;
        }
        if (zr.nac) {
            int r0 = n;
            for (i = 0; i < zr.nac; i++) {
                if (upc) {
                    upper_text(zr.ac[i], up, sizeof up);
                    add_texto(p, &n, up, rows);
                } else {
                    add_texto(p, &n, zr.ac[i], rows);
                }
            }
            if (n > r0) rows++;
        }
        if (zr.nipa) {
            for (i = 0; i < zr.nipa; i++) add_texto(p, &n, zr.ipa[i], rows);
            rows++;
        }
        p->rows = rows;
    }
    p->n = n;
    return n;
}

/* Posiciona o painel w x h acima da ancora (centro, sem sair da tela: 8 px nas laterais, topo >= 4). */
void zkbd_popup_place(zrect anchor, int w, int h, zrect *out)
{
    int x = anchor.x + anchor.w / 2 - w / 2;
    int y = anchor.y - h - POP_EDGE;
    if (x > ZK_SCREEN_W - POP_EDGE - w) x = ZK_SCREEN_W - POP_EDGE - w;
    if (x < POP_EDGE) x = POP_EDGE;
    if (y < 4) y = 4;
    out->x = x;
    out->y = y;
    out->w = w;
    out->h = h;
}

/* Calcula as posicoes das celulas e o painel (depois de build_popup). */
static void layout_popup(zkbd_state *s, int idx)
{
    zkbd_popup *p = &s->pop;
    int i, row, x, rowy, rowsw[3] = {0, 0, 0}, maxw = 0, w, h;
    int cw[ZK_POP_MAX];

    for (i = 0; i < p->n; i++) {
        int chars = 0;
        const char *t = p->c[i].txt;
        while (*t) { if ((*t & 0xC0) != 0x80) chars++; t++; }
        cw[i] = chars * 9 + 20;
        if (cw[i] < POP_CELL_MIN_W) cw[i] = POP_CELL_MIN_W;
        rowsw[p->c[i].row] += cw[i] + (rowsw[p->c[i].row] ? POP_GAP : 0);
    }
    for (row = 0; row < 3; row++)
        if (rowsw[row] > maxw) maxw = rowsw[row];
    w = maxw + 2 * POP_PAD;
    h = p->rows * POP_CELL_H + (p->rows - 1) * POP_GAP + 2 * POP_PAD;
    zkbd_popup_place(ZK_KEYS[idx].r, w, h, &p->r);
    /* linhas: compacta as linhas vazias (linha de indice row -> posicao r) */
    {
        int map[3] = {-1, -1, -1}, k = 0;
        for (row = 0; row < 3; row++)
            if (rowsw[row] > 0) map[row] = k++;
        for (i = 0; i < p->n; i++) {
            int r = map[p->c[i].row];
            if (i == 0 || p->c[i - 1].row != p->c[i].row) x = p->r.x + POP_PAD;
            rowy = p->r.y + POP_PAD + r * (POP_CELL_H + POP_GAP);
            p->c[i].r.x = x;
            p->c[i].r.y = rowy;
            p->c[i].r.w = cw[i];
            p->c[i].r.h = POP_CELL_H;
            p->c[i].row = r;
            x += cw[i] + POP_GAP;
        }
    }
}

static void zvib_press(void) { zvib_pulse(VIB_MS); }

static void open_popup(zkbd_state *s, int idx)
{
    s->pop.open = 1;
    s->pop.key = idx;
    s->pop.hl = -1;
    s->rep.special = 0;          /* a repeticao para: o popup assume o dedo */
    s->rep_armed = 0;
    zg_reset(s);
}

static void close_popup(zkbd_state *s)
{
    s->pop.open = 0;
    s->pop.hl = -1;
    s->press = -1;               /* a tecla que abriu o popup nao continua pressionada */
    if (s->fn == 1)              /* fn armada desarma ao fechar o popup */
        s->fn = 0;
    zg_reset(s);
}

/* tecla com variantes (ou #): abre o popup / o teclado numerico. 1 = tratou; 0 = nao tem nada. */
static int open_for(zkbd_state *s, zout *o, int idx)
{
    const char *id = ZK_KEYS[idx].id;
    if (!s->popups) return 0;          /* tela do PIN: nada de popup (nem por fn armada) */
    if (streq(id, "c_23") && s->layer != 1) {
        zkey k = {0, ZS_OPEN_NUMPAD, mods_now(s), {0}};
        push(o, k);
        consume(s);
        return 1;
    }
    if (!build_popup(s, idx))
        return 0;
    layout_popup(s, idx);
    open_popup(s, idx);
    return 1;
}

static int cell_at(const zkbd_popup *p, int x, int y)
{
    int i;
    for (i = 0; i < p->n; i++) {
        const zrect *r = &p->c[i].r;
        if (x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h)
            return i;
    }
    return -1;
}

static int in_panel(const zkbd_popup *p, int x, int y)
{
    return x >= p->r.x && x < p->r.x + p->r.w && y >= p->r.y && y < p->r.y + p->r.h;
}

/* escolhe a celula c: devolve a saida dela, gasta ⇧/Ctrl/Alt/fn e fecha o popup */
static void choose(zkbd_state *s, zout *o, int c)
{
    zkey k = s->pop.c[c].k;
    k.mods = mods_now(s);
    push(o, k);
    consume(s);
    close_popup(s);
}

/* toque com o popup aberto: destaque sob o dedo, soltar sobre celula escolhe; fora do painel fecha sem digitar */
static void touch_popup(zkbd_state *s, const ztouch *ev, zout *o)
{
    zkbd_popup *p = &s->pop;
    int c;

    if (ev->down < 0)
        return;
    if (ev->down == 1) {
        if (!s->held) {
            s->held = 1;
            if (!in_panel(p, ev->x, ev->y)) {
                close_popup(s);
                s->swallow = 1;
                return;
            }
            if (cell_at(p, ev->x, ev->y) >= 0)
                zvib_press();
        }
        p->hl = cell_at(p, ev->x, ev->y);
        return;
    }
    s->held = 0;                 /* soltou */
    c = cell_at(p, ev->x, ev->y);
    if (c >= 0)
        choose(s, o, c);
}

static void tap(zkbd_state *s, zout *o, int idx, long ms)
{
    const char *id = ZK_KEYS[idx].id;
    unsigned bit;

    if (streq(id, "shift")) {
        if (s->fn) {
            s->caps = !s->caps;
            if (s->fn == 1) s->fn = 0;
        } else if (ms - s->shift_tap_ms <= DOUBLE_TAP_MS) {
            s->caps = !s->caps;           /* duplo toque = Caps Lock */
            s->mods_armed &= ~(unsigned)ZM_SHIFT;
            s->shift_tap_ms = -1000000L;
        } else {
            s->mods_armed ^= ZM_SHIFT;
            s->shift_tap_ms = ms;
        }
    } else if (streq(id, "ctrl") || streq(id, "alt")) {
        bit = streq(id, "ctrl") ? ZM_CTRL : ZM_ALT;
        if (s->mods_locked & bit)
            s->mods_locked &= ~bit;
        else
            s->mods_armed ^= bit;
    } else if (streq(id, "fn")) {
        s->fn = s->fn ? 0 : 1;
    } else if (streq(id, "seg_abc")) {
        s->layer = 0;
    } else if (streq(id, "seg_123")) {
        s->layer = 1;
    } else if (streq(id, "seg_sym")) {
        s->layer = 2;
    } else if (streq(id, "space")) {
        emit_char(s, o, ' ');
    } else if (streq(id, "enter") || streq(id, "ok") || streq(id, "tab") || streq(id, "esc")
               || streq(id, "hist") || streq(id, "macros")) {
        int sp = streq(id, "enter") ? ZS_ENTER : streq(id, "ok") ? ZS_OK
               : streq(id, "tab") ? ZS_TAB : streq(id, "esc") ? ZS_ESC
               : streq(id, "hist") ? ZS_OPEN_CLIP : ZS_OPEN_MACROS;
        zkey k = {0, sp, mods_now(s), {0}};
        push(o, k);
        consume(s);
    } else if (is_char(id)) {
        if (s->fn && open_for(s, o, idx))      /* fn armada + toque em tecla com variantes: abre o popup */
            return;
        emit_char(s, o, (uint32_t)strtoul(id + 2, NULL, 16));
    }
    /* smile, mic, panel, seg, pill: sem tecla (so visual, ou contenedor) */
}

static void hold(zkbd_state *s, zout *o, int idx)
{
    const char *id = ZK_KEYS[idx].id;
    unsigned bit;

    if (streq(id, "shift")) {
        s->caps = !s->caps;
        s->shift_tap_ms = -1000000L;
    } else if (streq(id, "ctrl") || streq(id, "alt")) {
        bit = streq(id, "ctrl") ? ZM_CTRL : ZM_ALT;
        if (s->mods_locked & bit)
            s->mods_locked &= ~bit;
        else {
            s->mods_locked |= bit;
            s->mods_armed &= ~bit;
        }
    } else if (streq(id, "fn")) {
        s->fn = s->fn == 2 ? 0 : 2;
    } else if (is_char(id)) {
        open_for(s, o, idx);              /* segurar: popup de variantes (ou # = teclado numerico) */
    }
}

/* 0 = sem toque longo nem swipe-up (tela do PIN: o digito sai na soltura, sem popup escondido) */
void zkbd_set_popups(zkbd_state *s, int on)
{
    s->popups = on ? 1 : 0;
    zg_reset(s);
}

void zkbd_init(zkbd_state *s)
{
    memset(s, 0, sizeof *s);
    s->press = -1;
    s->pop.hl = -1;
    s->shift_tap_ms = -1000000L;
    s->popups = 1;
    zg_reset(s);
}

int zkbd_touch(zkbd_state *s, const ztouch *ev, zkey *out, int max)
{
    zgest g[8];
    zout o = {out, 0, max};
    int i, n;

    if (!s || !ev || !out || max < 1)
        return 0;
    if (s->pop.open) {                    /* popup aberto: o zgest fica parado ate fechar */
        touch_popup(s, ev, &o);
        return o.n;
    }
    if (s->swallow) {                     /* toque que fechou o popup: engole ate soltar */
        if (ev->down == 0) {
            s->held = 0;
            s->swallow = 0;
        }
        return 0;
    }
    if (ev->down == 1 && !s->held) {      /* dedo novo: a tecla e decidida na descida */
        s->held = 1;
        s->press = hit(s, ev->x, ev->y);
        zg_set_repeat(&s->zg, s->press >= 0 && is_rep(ZK_KEYS[s->press].id));
        if (s->press >= 0)
            zvib_press();
        if (s->press >= 0 && is_rep(ZK_KEYS[s->press].id))
            rep_begin(s, s->press, ev->ms);
    }
    if (s->rep_armed && s->press >= 0 && ev->ms - s->rep_down >= ZK_REP_DWELL_MS)
        rep_fire(s, &o);                  /* repouso: a 1a acao sai sem esperar a soltura */
    n = zg_feed(&s->zg, ev, g, 8);
    for (i = 0; i < n; i++) {
        switch (g[i].t) {
        case ZG_TAP:                      /* tecla de repeticao: o TAP da descida nao digita (rep_begin) */
            if (s->press >= 0 && !is_rep(ZK_KEYS[s->press].id)) tap(s, &o, s->press, ev->ms);
            break;
        case ZG_LONG:
            if (s->press >= 0) hold(s, &o, s->press);
            break;
        case ZG_REPEAT:
            if (s->press >= 0 && s->rep.special && !s->rep_armed && ev->ms - s->rep_t0 <= ZK_REPEAT_MAX_MS)
                push(&o, s->rep);
            break;
        case ZG_UP_EVENT:
            if (s->press >= 0 && is_rep(ZK_KEYS[s->press].id))
                rep_fire(s, &o);          /* toque rapido em ⌫/seta: a acao sai na soltura */
            s->held = 0;
            s->press = -1;
            s->rep.special = 0;
            break;
        case ZG_SWIPE_UP:
            if (s->press >= 0) open_for(s, &o, s->press);
            break;
        }
    }
    return o.n;
}

void zkbd_set_layer(zkbd_state *s, int layer) { if (layer >= 0 && layer <= 2) s->layer = layer; }
int zkbd_layer(const zkbd_state *s) { return s->layer; }
unsigned zkbd_mods_armed(const zkbd_state *s) { return s->mods_armed | s->mods_locked; }
int zkbd_fn_state(const zkbd_state *s) { return s->fn; }

void zkbd_view_of(const zkbd_state *s, zkbd_view *v)
{
    v->layer = s->layer;
    v->mods_armed = s->mods_armed;
    v->mods_locked = s->mods_locked;
    v->fn = s->fn;
    v->caps = s->caps;
    v->pressed_key = s->pop.open ? -1 : s->press;
    v->popup_open = s->pop.open;
    v->popup_hl = s->pop.open ? s->pop.hl : -1;
}

int zkbd_has_popup_l(const char *id, int layer)
{
    uint32_t base;
    char key[8];
    zvarrow zr;
    if (is_rep(id))
        return 1;
    if (!is_char(id))
        return 0;
    base = (uint32_t)strtoul(id + 2, NULL, 16);
    if (base == '#' && layer != 1)
        return 1;
    key[enc_utf8(base, key)] = 0;
    return lookup_variants(layer, key, &zr);
}

int zkbd_has_popup(const char *id)
{
    return zkbd_has_popup_l(id, 0);
}

int zkbd_popup_rect(const zkbd_state *s, zrect *r)
{
    int x0, y0, x1, y1;
    if (!s->pop.open)
        return 0;
    x0 = s->pop.r.x - POP_SHADOW;
    y0 = s->pop.r.y - POP_SHADOW;
    x1 = s->pop.r.x + s->pop.r.w + POP_SHADOW;
    y1 = s->pop.r.y + s->pop.r.h + POP_SHADOW;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > ZK_SCREEN_W) x1 = ZK_SCREEN_W;
    if (y1 > ZK_SCREEN_H) y1 = ZK_SCREEN_H;
    r->x = x0;
    r->y = y0;
    r->w = x1 - x0;
    r->h = y1 - y0;
    return 1;
}
