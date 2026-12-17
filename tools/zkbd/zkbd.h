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
/* ZS_OK = tecla OK (o terminal trata como Enter); ZS_OPEN_* = botoes do painel central. */
enum { ZS_NONE, ZS_ENTER, ZS_BKSP, ZS_DEL, ZS_TAB, ZS_ESC, ZS_UP, ZS_DOWN, ZS_LEFT, ZS_RIGHT,
       ZS_HOME, ZS_END, ZS_PGUP, ZS_PGDN, ZS_OK, ZS_OPEN_CLIP, ZS_OPEN_MACROS };

typedef struct { uint32_t cp; int special; unsigned mods; } zkey;   /* cp = caractere; special != 0 = tecla de funcao (ZS_*) */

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

/* Gancho do popup de variantes (Tarefa 5). Chamado com fn armada/travada ao teclar um caractere.
   Devolve 1 = o popup consumiu a tecla (nao digita); 0 = digita normalmente. Sem gancho = digita. */
typedef int (*zkbd_popup_fn)(void *ctx, uint32_t cp);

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
    zgstate zg;
    zkbd_popup_fn popup;
    void *popup_ctx;
} zkbd_state;

void zkbd_init(zkbd_state *s);
void zkbd_set_popup_hook(zkbd_state *s, zkbd_popup_fn fn, void *ctx);
/* Alimenta um evento de toque (ztouch: down 1/0/-1). Grava as teclas em out (ate max). Devolve quantas. */
int zkbd_touch(zkbd_state *s, const ztouch *ev, zkey *out, int max);
int zkbd_layer(const zkbd_state *s);                /* 0 ABC, 1 123, 2 #+= */
unsigned zkbd_mods_armed(const zkbd_state *s);       /* ZM_* armados ou travados */
int zkbd_fn_state(const zkbd_state *s);             /* 0 off, 1 armada, 2 travada */
void zkbd_view_of(const zkbd_state *s, zkbd_view *v);

#endif
