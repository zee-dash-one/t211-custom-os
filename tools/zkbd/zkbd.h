#ifndef ZKBD_H
#define ZKBD_H
#include <stdint.h>
#include "zgest.h"

/* Tipos comuns do teclado (plano, Tarefa 3). zrect fica aqui; zui.h inclui este arquivo. */

typedef struct { int x, y, w, h; } zrect;

/* Teto de repeticao: tecla de repeticao (← → ↑ ↓ ⌫) segura ha mais que isso para de emitir ZS_*
   (continua mostrando como pressionada ate o soltar). E a rede de seguranca para o caso
   "o kernel acha que o dedo esta na tela e nao esta": a batida viva nao pode repetir para sempre. */
#define ZK_REPEAT_MAX_MS 10000L

enum { ZM_SHIFT = 1, ZM_CTRL = 2, ZM_ALT = 4 };
/* ZS_OK = tecla OK (o terminal trata como Enter); ZS_OPEN_* = botoes do painel central.
   ZS_OPEN_NUMPAD = # segurado / arrastado / fn+toque; ZS_DELWORD = ^W; ZS_DELLINE = ^U (popup do ⌫). */
enum { ZS_NONE, ZS_ENTER, ZS_BKSP, ZS_DEL, ZS_TAB, ZS_ESC, ZS_UP, ZS_DOWN, ZS_LEFT, ZS_RIGHT,
       ZS_HOME, ZS_END, ZS_PGUP, ZS_PGDN, ZS_OK, ZS_OPEN_CLIP, ZS_OPEN_MACROS,
       ZS_OPEN_NUMPAD, ZS_DELWORD, ZS_DELLINE };

/* Saida de uma tecla. cp = caractere (ou o primeiro caractere de str); special != 0 = tecla de funcao.
   str (UTF-8, terminada em NUL) so e preenchida pelas celulas do popup: quando str[0] != 0 o texto
   certo e str inteiro (pode ter 2 caracteres, ex. dʒ); quem digita tem de usar str, nao cp. */
typedef struct { uint32_t cp; int special; unsigned mods; char str[8]; } zkey;

/* estilos de tecla (cores do Global Constraints, tokens do mockup) */
enum { ZKS_PRINCIPAL, ZKS_COMANDO, ZKS_DESTAQUE_VERM, ZKS_DESTAQUE_ROXO, ZKS_ACENTO, ZKS_CENTRO };

/* tecla do layout gerado (layout_gen.h): id ASCII estavel, label ja em maiusculas quando o mockup usa CSS uppercase */
typedef struct { char id[12]; char label[12]; int layer; zrect r; int style; } zkeydef;

/* camada: 0 ABC, 1 123, 2 #+= */
typedef struct {
    int layer;
    unsigned mods_armed, mods_locked;   /* ZM_* */
    int fn;                             /* 0 desligado, 1 armado, 2 travado */
    int caps;
    int pressed_key;                    /* indice em ZK_KEYS ou -1 */
    int popup_open, popup_hl;           /* popup de variantes aberto e celula sob o dedo */
} zkbd_view;

/* Icones vetoriais (fora das fontes): "mic", "clip", "bolt", "battery", "temp". s = lado em px, cx/cy = centro. */
void zkbd_icon(const char *name, int cx, int cy, int s, uint32_t rgb, double alpha);

/* Layout gerado (definido em layout_gen.h, incluido SO por zkbd_draw.c). */
extern const zrect ZK_DRAWER;
extern const zrect ZK_GRIP;     /* alca (handle) da gaveta */
extern const zkeydef ZK_KEYS[];
extern const int ZK_NKEYS;

/* Desenha so as teclas da camada que cruzam dirty (dirty = gaveta inteira na primeira vez). Termina com zui_flush(dirty recortado). */
void zkbd_draw(zrect dirty, const zkbd_view *v);

/* ---- estado do teclado (Tarefa 4) ---- */

/* Popup de variantes (Tarefa 5): 3 linhas (especiais, acentos, foneticos) ou as acoes de ⌫ e setas.
   r = painel (sem a sombra); cada celula tem rect, texto e a saida que devolve. */
#define ZK_POP_MAX 30          /* 3 linhas x 10 celulas */
typedef struct {
    zrect r;
    char txt[24];              /* rotulo mostrado (UTF-8) */
    int row;                   /* 0 especiais, 1 acentos, 2 foneticos (ou 0 nas acoes) */
    zkey k;                    /* o que a celula devolve ao ser escolhida */
} zkpcell;

typedef struct {
    int open;                  /* 1 = popup aberto */
    int key;                   /* indice em ZK_KEYS de quem abriu */
    zrect r;                   /* painel */
    int n;                     /* celulas */
    int rows;                  /* linhas usadas */
    int hl;                    /* celula sob o dedo, -1 = nenhuma */
    zkpcell c[ZK_POP_MAX];
} zkbd_popup;

typedef struct zkbd_state {
    int layer;
    unsigned mods_armed;               /* ZM_* de um toque (uma tecla) */
    unsigned mods_locked;              /* ZM_CTRL/ZM_ALT travados (so)  */
    int fn;                            /* 0 off, 1 armada, 2 travada */
    int caps;                          /* Caps Lock */
    int held;                          /* 1 = dedo na tela */
    int press;                         /* indice em ZK_KEYS sob o dedo, -1 = nenhum */
    zkey rep;                          /* saida repetida enquanto a tecla de repeticao estiver presa */
    long shift_tap_ms;                 /* ultimo toque em ⇧ (para o duplo toque) */
    long rep_t0;                       /* inicio da repeticao presa (para o teto ZK_REPEAT_MAX_MS) */
    int rep_armed;                     /* tecla de repeticao presa, primeira acao ainda nao emitida */
    long rep_down;                     /* descida da tecla de repeticao (para o tempo de repouso) */
    zgstate zg;
    zkbd_popup pop;
    int swallow;                       /* toque que fechou o popup: engole ate soltar */
    int popups;                        /* 0 = sem toque longo, swipe-up nem popup (PIN) */
} zkbd_state;

void zkbd_init(zkbd_state *s);
/* Alimenta um evento de toque (ztouch: down 1/0/-1). Grava as teclas em out (ate max). Devolve quantas. */
int zkbd_touch(zkbd_state *s, const ztouch *ev, zkey *out, int max);
/* 0 desliga toque longo e swipe-up (PIN); 1 = normal. Chamar depois de zkbd_init. */
void zkbd_set_popups(zkbd_state *s, int on);
void zkbd_set_layer(zkbd_state *s, int layer);   /* 0 ABC, 1 123, 2 #+= (tela do PIN) */
int zkbd_layer(const zkbd_state *s);                /* 0 ABC, 1 123, 2 #+= */
unsigned zkbd_mods_armed(const zkbd_state *s);       /* ZM_* armados ou travados */
int zkbd_fn_state(const zkbd_state *s);             /* 0 off, 1 armada, 2 travada */
void zkbd_view_of(const zkbd_state *s, zkbd_view *v);

/* 1 se a tecla (id do layout) tem popup ou acao no segurar/arrastar (ponto de "tem variantes"). */
int zkbd_has_popup(const char *id);
/* Igual, na camada (1 = 123: variantes pad: primeiro; # abre variantes e nao o teclado numerico). */
int zkbd_has_popup_l(const char *id, int layer);
/* Posiciona um painel w x h acima de anchor (centro, clamp 8 px nas laterais, topo >= 4). */
void zkbd_popup_place(zrect anchor, int w, int h, zrect *out);
/* Retangulo a repintar quando o popup muda (painel + sombra). 1 = aberto (r preenchido), 0 = fechado. */
int zkbd_popup_rect(const zkbd_state *s, zrect *r);
/* Desenha o popup se estiver aberto (zkbd_draw.c). */
void zkbd_popup_draw(const zkbd_state *s);
/* So a parte do popup dentro de area; area tem de ter sido repintada por baixo (sombra e borda misturam). */
void zkbd_popup_draw_in(const zkbd_state *s, zrect area);
/* So o destaque mudou (de old para s->pop.hl): repinta as duas celulas, sem tocar sombra nem borda. */
void zkbd_popup_draw_hl(const zkbd_state *s, int old);

#endif
