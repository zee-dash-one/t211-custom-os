/* Desenho do teclado: gaveta do layout_gen.h com as cores do mockup (sem bordas). */
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "zkbd.h"
#include "zui.h"
#include "zfont.h"
#include "layout_gen.h"

/* tokens do mockup (Global Constraints) */
#define C_BG    0x101119u   /* fundo da gaveta */
#define C_K1    0x151620u   /* tecla principal */
#define C_K2    0x0d0e15u   /* tecla de comando */
#define C_ACC   0xb6a4ecu   /* accent */
#define C_MUT   0x3c3458u   /* accent suave */
#define C_VERM  0xd93526u   /* vermelho (fundo de ⌫ com alfa .16) */
#define C_VTXT  0xff9b92u   /* texto de ⌫ */
#define C_TXT   0xe8e6f0u
#define C_TXT2  0xb0adbfu
#define C_TXT3  0x858196u
#define C_SURF  0x181a26u   /* painel central */
#define C_DEEP  0x0b0c12u   /* bg-deep: segmentos e botoes do centro */
#define C_LINE  0xb7aedcu   /* line-strong (alfa .30) */

static uint32_t mixc(uint32_t c, uint32_t under, double o) {     /* c com opacidade o sobre under */
    uint32_t out = 0;
    for (int sh = 16; sh >= 0; sh -= 8) {
        double a = (c >> sh) & 255, b = (under >> sh) & 255;
        int v = (int)(a * o + b * (1 - o) + 0.5);
        out |= (uint32_t)v << sh;
    }
    return out;
}

static uint32_t bright(uint32_t c) {                           /* brightness(1.5) do :active */
    uint32_t out = 0;
    for (int sh = 16; sh >= 0; sh -= 8) {
        int v = (int)(((c >> sh) & 255) * 1.5 + 0.5);
        out |= (uint32_t)(v > 255 ? 255 : v) << sh;
    }
    return out;
}

static int streq(const char *a, const char *b) { return strcmp(a, b) == 0; }

static int is_vector_icon(const char *lab, const char **nome) {
    if (streq(lab, "\360\237\216\244")) { *nome = "mic"; return 1; }        /* 🎤 */
    if (streq(lab, "\360\237\223\213")) { *nome = "clip"; return 1; }       /* 📋 */
    if (streq(lab, "\342\232\241")) { *nome = "bolt"; return 1; }           /* ⚡ */
    return 0;
}

/* raio do canto: teclas 9, painel 12, botoes e segmentos 20/17, pilula 2 */
static int raio_de(const zkeydef *k) {
    if (streq(k->id, "panel")) return 12;
    if (streq(k->id, "pill")) return 2;
    if (streq(k->id, "seg")) return 20;
    if (!strncmp(k->id, "seg_", 4)) return 17;
    if (k->style == ZKS_CENTRO) return 20;
    return 9;
}

static int tamanho_do_texto(const zkeydef *k) {
    if (streq(k->id, "esc") || streq(k->id, "tab") || streq(k->id, "enter") ||
        streq(k->id, "fn") || streq(k->id, "ctrl") || streq(k->id, "alt")) return 12;
    if (streq(k->id, "space") || streq(k->id, "ok") || !strncmp(k->id, "seg_", 4)) return 13;
    if (k->style == ZKS_CENTRO) return 15;
    return 17;
}

/* cores de fundo e de texto, antes do estado (armado, travado, pressionado, esmaecido) */
static void cores(const zkeydef *k, uint32_t *f, uint32_t *t, double *alfa) {
    *alfa = 1;
    switch (k->style) {
    case ZKS_COMANDO:        *f = C_K2; *t = C_TXT2; break;
    case ZKS_DESTAQUE_VERM:  *f = C_VERM; *t = C_VTXT; *alfa = 0.16; break;
    case ZKS_DESTAQUE_ROXO:  *f = C_ACC; *t = C_DEEP; break;
    case ZKS_ACENTO:         *f = C_MUT; *t = C_ACC; break;
    case ZKS_CENTRO:         *f = C_DEEP; *t = C_ACC; break;
    default:                 *f = C_K1; *t = C_TXT; break;
    }
    if (streq(k->id, "panel")) { *f = C_SURF; *t = C_TXT; }
    if (streq(k->id, "seg")) { *f = C_DEEP; }
    if (streq(k->id, "pill")) { *f = C_LINE; *alfa = 0.30; }
}

static void sob_de(const zkeydef *k, uint32_t *u) {                 /* fundo que fica sob a tecla */
    if (streq(k->id, "panel") || streq(k->id, "pill")) { *u = C_BG; return; }
    if (k->style == ZKS_CENTRO && strncmp(k->id, "seg_", 4)) { *u = C_SURF; return; }
    if (!strncmp(k->id, "seg_", 4)) { *u = C_DEEP; return; }
    *u = C_BG;
}

static void desenha_tecla(const zkeydef *k, int idx, const zkbd_view *v) {
    uint32_t u, f, t;
    double alfa;
    int cx = k->r.x + k->r.w / 2, cy = k->r.y + k->r.h / 2;
    sob_de(k, &u);                 /* so para a opacidade: o desenho fica sobre o que ja esta no quadro */
    cores(k, &f, &t, &alfa);

    /* segmentos do centro: a aba ligada usa accent suave; a apagada so tem o texto */
    if (!strncmp(k->id, "seg_", 4)) {
        int on = (streq(k->id, "seg_abc") && v->layer == 0) || (streq(k->id, "seg_123") && v->layer == 1) ||
                 (streq(k->id, "seg_sym") && v->layer == 2);
        f = on ? C_MUT : 0; alfa = on ? 1 : 0;
        t = on ? C_ACC : C_TXT3;
    }
    /* armado: accent suave (fn) ou accent (modificadores); travado: accent com ponto embaixo */
    int locked = 0, armed = 0;
    unsigned bit = 0;
    if (streq(k->id, "shift")) bit = ZM_SHIFT;
    else if (streq(k->id, "ctrl")) bit = ZM_CTRL;
    else if (streq(k->id, "alt")) bit = ZM_ALT;
    if (bit) { armed = !!(v->mods_armed & bit); locked = !!(v->mods_locked & bit); }
    if (streq(k->id, "shift") && v->caps) locked = 1;
    if (streq(k->id, "fn")) { armed = v->fn == 1; locked = v->fn == 2; }
    if (streq(k->id, "fn") && armed) { f = C_MUT; t = C_ACC; }
    else if (armed || locked) { f = C_ACC; t = C_DEEP; }
    int pressed = idx == v->pressed_key;
    if (pressed) { if (alfa < 1) alfa *= 1.5; if (alfa > 1) alfa = 1; f = bright(f); t = bright(t); }
    /* 🎤 e ⇧ fora da camada ABC aparecem esmaecidos (opacidade .45 do mockup): uma vez so.
       Fundo: alfa 0.45 (o retangulo ja se mistura com o que esta no quadro); texto: cor misturada. */
    if (streq(k->id, "mic") || (streq(k->id, "shift") && v->layer != 0)) {
        t = mixc(t, u, 0.45);
        alfa = alfa * 0.45;
    }
    if (streq(k->id, "panel")) {                                        /* borda de 1 px (line-strong .30) */
        zui_rrect(k->r, 12, C_LINE, 0.30);
        zui_rrect((zrect){k->r.x + 1, k->r.y + 1, k->r.w - 2, k->r.h - 2}, 11, C_SURF, 1);
    } else if (f != 0 || alfa > 0) {
        zui_rrect(k->r, raio_de(k), f, alfa);
    }
    if (locked && !streq(k->id, "pill") && !streq(k->id, "panel")) zui_disc(cx, k->r.y + k->r.h - 5, 2, t, 1);
    /* ponto de "tem variantes": canto superior direito, 4 px, --text3 (mock: .hasv) */
    if (zkbd_has_popup_l(k->id, v->layer))
        zui_disc(k->r.x + k->r.w - 7, k->r.y + 6, 2, C_TXT3, 1);

    /* rotulo: vetor para os icones fora das fontes, texto para o resto */
    const char *nome;
    if (is_vector_icon(k->label, &nome)) {
        /* botoes do centro: icone em cima e legenda embaixo (como no mockup) */
        int com_legenda = streq(k->id, "hist") || streq(k->id, "macros");
        zkbd_icon(nome, cx, com_legenda ? cy - 5 : cy, 16, t, 1);
        if (com_legenda) {
            const char *leg = streq(k->id, "hist") ? "hist\303\263rico" : "macros";
            int w = zfont_text_w(9, leg);
            zui_text(9, cx - w / 2, cy + 3, C_TXT3, leg);
        }
    } else if (k->label[0]) {
        int px = tamanho_do_texto(k);
        char buf[16];
        strcpy(buf, k->label);
        if ((v->caps || (v->mods_armed & ZM_SHIFT)) && k->label[0] >= 'a' && k->label[0] <= 'z' && !k->label[1]) {
            buf[0] = (char)(k->label[0] - 32);
        }
        int w = zfont_text_w(px, buf);
        int top = cy - px / 2;   /* centro vertical aproximado do em */
        zui_text(px, cx - w / 2, top, t, buf);
    }
}

void zkbd_draw(zrect dirty, const zkbd_view *v) {
    if (!v) return;
    zrect d = dirty;
    int x1 = d.x + d.w, y1 = d.y + d.h;
    if (d.x < ZK_DRAWER.x) d.x = ZK_DRAWER.x;
    if (d.y < ZK_DRAWER.y) d.y = ZK_DRAWER.y;
    if (x1 > ZK_DRAWER.x + ZK_DRAWER.w) x1 = ZK_DRAWER.x + ZK_DRAWER.w;
    if (y1 > ZK_DRAWER.y + ZK_DRAWER.h) y1 = ZK_DRAWER.y + ZK_DRAWER.h;
    d.w = x1 - d.x;
    d.h = y1 - d.y;
    if (d.w <= 0 || d.h <= 0) return;

    /* recorte = d: nada fora da area repintada muda no quadro, nem os vizinhos das bordas */
    zui_clip(d);
    zui_fill(d, C_BG);
    for (int i = 0; i < ZK_NKEYS; i++) {       /* ordem do DOM: contentores antes dos filhos */
        const zkeydef *k = &ZK_KEYS[i];
        if (k->layer != v->layer) continue;
        if (k->r.x + k->r.w <= d.x || d.x + d.w <= k->r.x || k->r.y + k->r.h <= d.y || d.y + d.h <= k->r.y) continue;
        desenha_tecla(k, i, v);
    }
    zui_clip_reset();
    zui_flush(d);
}

/* icones vetoriais (desenho simples; s = lado de referencia em px) */
void zkbd_icon(const char *name, int cx, int cy, int s, uint32_t rgb, double alpha) {
    double h = s / 2.0;
    if (streq(name, "mic")) {
        zui_rrect((zrect){cx - s / 4, cy - s / 2, s / 2, s * 3 / 4}, s / 4, rgb, alpha);      /* capsula */
        double px0 = cx - s * 0.38, py0 = cy - s * 0.05;               /* arco em U (metade de baixo) */
        for (int i = 1; i <= 8; i++) {
            double a = 3.14159265358979 * i / 8;
            double x = cx - cos(a) * (s * 0.38), y = cy + sin(a) * (s * 0.38) - s * 0.05;
            zui_line(px0, py0, x, y, 1.6, rgb, alpha);
            px0 = x; py0 = y;
        }
        zui_line(cx, cy + s * 0.33, cx, cy + s * 0.5, 1.6, rgb, alpha);
        zui_line(cx - s * 0.22, cy + s * 0.5, cx + s * 0.22, cy + s * 0.5, 1.6, rgb, alpha);
        return;
    }
    if (streq(name, "clip")) {
        zui_rrect((zrect){cx - s * 3 / 10, cy - s * 4 / 10, s * 6 / 10, s * 8 / 10}, 2, rgb, alpha);
        zui_rrect((zrect){cx - s * 2 / 10, cy - s * 3 / 10, s * 4 / 10, s * 7 / 10}, 1, C_DEEP, alpha);
        zui_rrect((zrect){cx - s / 8, cy - s * 5 / 10, s / 4, s / 5}, 1, rgb, alpha);
        return;
    }
    if (streq(name, "bolt")) {
        double p[] = {cx + 3 * h / 8, cy - h, cx - 5 * h / 8, cy + 0.1 * h, cx, cy + 0.1 * h,
                      cx - 3 * h / 8, cy + h, cx + 5 * h / 8, cy - 0.1 * h, cx, cy - 0.1 * h};
        zui_poly(p, 6, rgb, alpha);
        return;
    }
    if (streq(name, "battery")) {
        zui_rrect((zrect){cx - s * 4 / 10, cy - s * 2 / 10, s * 8 / 10, s * 4 / 10}, 2, rgb, alpha);
        zui_rrect((zrect){cx + s * 4 / 10, cy - s / 10, s / 10, s / 5}, 1, rgb, alpha);
        return;
    }
    if (streq(name, "temp")) {
        zui_line(cx, cy - s * 4 / 10, cx, cy + s * 2 / 10, 2, rgb, alpha);
        zui_disc(cx, cy + s * 3 / 10, s * 1 / 5, rgb, alpha);
        return;
    }
}

/* Popup de variantes (mock .vpop/.vc): painel --surface com borda --line-strong, sombra roxa, celula
   sob o dedo com --accent-muted. Desenha por cima do que ja esta no quadro; quem repinta e o chamador. */
#define C_SHADOW 0x7c6cd6u   /* rgba(124,108,214) */
#define POP_TXT 17

static zrect expande(zrect r, int m) { return (zrect){r.x - m, r.y - m, r.w + 2 * m, r.h + 2 * m}; }

static void celulas(const zkbd_popup *p) {        /* na ordem: destaque da celula e texto, celula a celula */
    for (int i = 0; i < p->n; i++) {
        const zkpcell *c = &p->c[i];
        int w = zfont_text_w(POP_TXT, c->txt);
        if (i == p->hl)
            zui_rrect(c->r, 9, C_MUT, 1);
        zui_text(POP_TXT, c->r.x + (c->r.w - w) / 2, c->r.y + c->r.h / 2 - POP_TXT / 2, C_TXT, c->txt);
    }
}

static int inter(zrect a, zrect b, zrect *o) {
    int x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
    int x1 = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w, y1 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
    if (x1 <= x0 || y1 <= y0) return 0;
    *o = (zrect){x0, y0, x1 - x0, y1 - y0};
    return 1;
}

/* Popup so dentro de area (que o chamador acabou de repintar por baixo). Sombra e borda nao passam pelos
   furos: ali o fundo opaco do painel (raio 11, 1 px para dentro) cobre tudo com cobertura cheia, entao o
   resultado e o mesmo de pintar tudo, sem 7 passadas de mistura na area inteira do painel. */
void zkbd_popup_draw_in(const zkbd_state *s, zrect area) {
    const zkbd_popup *p = &s->pop;
    zrect sh, d;
    int i;

    if (!s->pop.open || !zkbd_popup_rect(s, &sh) || !inter(sh, area, &d))
        return;
    zrect furos[2] = {{p->r.x + 2, p->r.y + 12, p->r.w - 4, p->r.h - 24}, {p->r.x + 12, p->r.y + 2, p->r.w - 24, p->r.h - 4}};
    zui_clip(d);
    for (i = 1; i <= 6; i++)                      /* sombra: anéis finos que somam ~.3 perto do painel */
        zui_rrect_fura(expande(p->r, i * 3), 12 + i * 3, C_SHADOW, 0.05, furos, 2);
    zui_rrect_fura(p->r, 12, C_LINE, 0.30, furos, 2);   /* borda de 1 px */
    zui_rrect((zrect){p->r.x + 1, p->r.y + 1, p->r.w - 2, p->r.h - 2}, 11, C_SURF, 1);
    celulas(p);
    zui_clip_reset();
    zui_flush(d);
}

void zkbd_popup_draw(const zkbd_state *s) {
    zrect sh;
    if (zkbd_popup_rect(s, &sh)) zkbd_popup_draw_in(s, sh);
}

/* So o destaque mudou (de old para s->pop.hl): repinta as duas celulas (dentro do fundo opaco do painel). */
void zkbd_popup_draw_hl(const zkbd_state *s, int old) {
    const zkbd_popup *p = &s->pop;
    int idx[2] = {old, p->hl}, k;
    if (!p->open) return;
    for (k = 0; k < 2; k++) {
        if (idx[k] < 0 || idx[k] >= p->n || (k == 1 && idx[1] == idx[0])) continue;
        zrect r = p->c[idx[k]].r;
        zui_clip(r);
        zui_fill(r, C_SURF);
        celulas(p);
        zui_clip_reset();
        zui_flush(r);
    }
}
