#ifndef ZMACROS_H
#define ZMACROS_H
#include <stddef.h>
#include "zgest.h"

/* Painel de macros (Tarefa 10). Logica pura, testada no host: arquivo de configuracao (/etc/zterm/macros),
   lista de seguranca, paginas, toque e confirmacao. O desenho fica em zterm.c (mac_draw). */

#define ZMAC_PER_PAGE 15
#define ZMAC_PAGES 3
#define ZMAC_MAX (ZMAC_PER_PAGE * ZMAC_PAGES)
#define ZMAC_NAME_MAX 24          /* bytes do nome (linha longa demais e ignorada, nao cortada) */
#define ZMAC_CMD_MAX 120          /* bytes do comando */
#define ZMAC_LINE_MAX 240         /* bytes da linha inteira: acima disso a linha e ignorada */
#define ZMAC_FILE_MAX 16384       /* arquivo acima disso: so as linhas inteiras do comeco entram */
#define ZMAC_CONFIRM_MS 600       /* o Confirmar so vale depois disso (duplo toque nao confirma) */
#define ZMAC_LOST_MS 1000         /* sem evento por tanto tempo com o dedo 'preso' = a soltura se perdeu */

typedef struct { char name[ZMAC_NAME_MAX + 1]; char cmd[ZMAC_CMD_MAX + 1]; int danger; } zmac;

enum { ZMAC_LOAD_OK, ZMAC_LOAD_MISSING, ZMAC_LOAD_EMPTY, ZMAC_LOAD_BAD };

typedef struct {
    int status;                   /* ZMAC_LOAD_* da ultima leitura */
    int n;                        /* entradas validas */
    int ignored;                  /* linhas ignoradas (malformadas, longas, excedentes) */
    zmac m[ZMAC_MAX];
    int page;                     /* pagina atual, 0..pages-1 */
    int press;                    /* alvo sob o dedo (ZMAC_HIT_*), -1 nenhum */
    int confirm;                  /* macro pendente de confirmacao, -1 nenhuma */
    long confirm_ms;              /* quando a confirmacao abriu */
    int held;                     /* 1 = um toque em curso (movimento do mesmo dedo nao troca o alvo) */
    long last_ms;                 /* ultimo evento de dedo (1 ou 0) */
} zmac_panel;

/* alvos do toque: 0..14 = macro do slot; abaixo = botoes da coluna da esquerda */
enum { ZMAC_HIT_NONE = -1, ZMAC_HIT_KBD = 100, ZMAC_HIT_OK = 101, ZMAC_HIT_PAGE = 102, ZMAC_HIT_CANCEL = 103 };

enum { ZMA_NONE, ZMA_REDRAW, ZMA_CLOSE, ZMA_RUN };
typedef struct { int act; char cmd[ZMAC_CMD_MAX + 1]; } zmac_act;

/* 1 se o comando pede confirmacao pela lista de seguranca (palavra inteira; rm -r/-rf/-fr/--recursive) */
int zmac_danger(const char *cmd);
/* Faz uma linha (sem \n) e devolve 0 ok, 1 vazia/comentario (sem aviso), -1 malformada. */
int zmac_parse_line(const char *ln, size_t n, zmac *out);
/* Le o arquivo (sem crash: ausente/ilegivel/vazio viram status). Recarrega o painel inteiro. */
void zmac_load(const char *path, zmac_panel *p);
/* Paginas: 1 quando nao ha macro. */
int zmac_pages(const zmac_panel *p);
/* Geometria (coordenadas do quadro): retangulo do slot 0..14 da pagina atual; botoes da coluna da esquerda. */
void zmac_slot_rect(int slot, int *x, int *y, int *w, int *h);
void zmac_button_rect(int btn, int *x, int *y, int *w, int *h);   /* btn 0 teclado/cancelar, 1 confirmar, 2 pagina */
/* Alvo sob (x,y) com o estado atual: slot, ZMAC_HIT_* ou ZMAC_HIT_NONE. */
int zmac_hit(const zmac_panel *p, int x, int y);
/* Toque do painel: preenche o.act. down -1 (so tempo) e ignorado. Alvo = o da DESCIDA; a macro dispara se a
   soltura cair no mesmo alvo. Macro sem perigo sai ZMA_RUN; com perigo abre a confirmacao. */
void zmac_touch(zmac_panel *p, const ztouch *ev, zmac_act *o);
/* Fecha a confirmacao e solta o toque (gaveta escondida, troca de painel). */
void zmac_reset(zmac_panel *p);
/* Decisao de envio (I1): so com o shell em primeiro plano (tcgetpgrp == pid do shell) e sem tela cheia.
   Fora disso nada e enviado (cat/sleep/vim recebiam o comando como teclas). 1 = pode enviar. */
int zmac_can_send(int fg_pgrp, int shell_pid, int alt_screen);
/* Bytes do envio: Ctrl-E Ctrl-U (limpa o que ja estava digitado) + comando + \r. Devolve o tamanho
   (0 se nao coube em max). Tudo ou nada. */
size_t zmac_send_bytes(const char *cmd, char *out, size_t max);

#endif
