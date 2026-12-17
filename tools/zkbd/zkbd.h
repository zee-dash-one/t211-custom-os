#ifndef ZKBD_H
#define ZKBD_H
#include <stdint.h>

/* Tipos comuns do teclado (plano, Tarefa 3). zrect fica aqui; zui.h inclui este arquivo. */

typedef struct { int x, y, w, h; } zrect;

enum { ZM_SHIFT = 1, ZM_CTRL = 2, ZM_ALT = 4 };
enum { ZS_NONE, ZS_ENTER, ZS_BKSP, ZS_DEL, ZS_TAB, ZS_ESC, ZS_UP, ZS_DOWN, ZS_LEFT, ZS_RIGHT,
       ZS_HOME, ZS_END, ZS_PGUP, ZS_PGDN };

typedef struct { uint32_t cp; int special; unsigned mods; } zkey;   /* cp = caractere; special != 0 = tecla de funcao */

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

#endif
