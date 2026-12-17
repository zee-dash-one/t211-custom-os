/* Logica do teclado (Tarefa 4): camadas, ⇧/Ctrl/Alt/fn, repeticao. Sem tela: so devolve zkey. */
#include <stdlib.h>
#include <string.h>
#include "zkbd.h"

#define DOUBLE_TAP_MS 300L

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

static void emit_char(zkbd_state *s, zout *o, uint32_t cp)
{
    int eat = 0;

    if (s->caps ^ ((s->mods_armed & ZM_SHIFT) != 0))
        cp = upper(cp);
    if (s->fn && s->popup)
        eat = s->popup(s->popup_ctx, cp) != 0;
    if (!eat) {
        zkey k = {cp, 0, mods_now(s)};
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

static void tap(zkbd_state *s, zout *o, int idx, long ms)
{
    const char *id = ZK_KEYS[idx].id;
    unsigned bit;

    if (is_rep(id)) {                     /* repete: a saida fica gravada e sai de novo no REPEAT */
        s->rep.special = rep_special(s, id);
        s->rep.cp = 0;
        s->rep.mods = mods_now(s);
        s->rep_t0 = ms;
        push(o, s->rep);
        consume(s);
    } else if (streq(id, "shift")) {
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
        zkey k = {0, sp, mods_now(s)};
        push(o, k);
        consume(s);
    } else if (is_char(id)) {
        emit_char(s, o, (uint32_t)strtoul(id + 2, NULL, 16));
    }
    /* smile, mic, panel, seg, pill: sem tecla (so visual, ou contenedor) */
}

static void hold(zkbd_state *s, int idx)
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
    }
    /* toque longo em tecla de caractere: engolido (a Tarefa 5 abre as variantes) */
}

void zkbd_init(zkbd_state *s)
{
    memset(s, 0, sizeof *s);
    s->press = -1;
    s->shift_tap_ms = -1000000L;
    zg_init(&s->zg, 400, 14, 12, 400, 70);
}

void zkbd_set_popup_hook(zkbd_state *s, zkbd_popup_fn fn, void *ctx)
{
    s->popup = fn;
    s->popup_ctx = ctx;
}

int zkbd_touch(zkbd_state *s, const ztouch *ev, zkey *out, int max)
{
    zgest g[8];
    zout o = {out, 0, max};
    int i, n;

    if (!s || !ev || !out || max < 1)
        return 0;
    if (ev->down == 1 && !s->held) {      /* dedo novo: a tecla e decidida na descida */
        s->held = 1;
        s->press = hit(s, ev->x, ev->y);
        zg_set_repeat(&s->zg, s->press >= 0 && is_rep(ZK_KEYS[s->press].id));
    }
    n = zg_feed(&s->zg, ev, g, 8);
    for (i = 0; i < n; i++) {
        switch (g[i].t) {
        case ZG_TAP:
            if (s->press >= 0) tap(s, &o, s->press, ev->ms);
            break;
        case ZG_LONG:
            if (s->press >= 0) hold(s, s->press);
            break;
        case ZG_REPEAT:
            if (s->press >= 0 && s->rep.special && ev->ms - s->rep_t0 <= ZK_REPEAT_MAX_MS)
                push(&o, s->rep);
            break;
        case ZG_UP_EVENT:
            s->held = 0;
            s->press = -1;
            s->rep.special = 0;
            break;
        case ZG_SWIPE_UP:
            break;
        }
    }
    return o.n;
}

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
    v->pressed_key = s->press;
}
