/* zpingate: tela do PIN fora do terminal. Nucleo puro (zpg_*) alimentado por eventos: init, toque (filtrado),
 * tecla, tique e sinal externo. So le o PIN e o bloqueio por zpg_pin_ops (zpin no aparelho, falso nos testes);
 * nunca loga nem desenha o PIN. zpingate_run() e o E/S fino: zinput + zui, o chamador abre os dois.
 * Resultado (zpg_st.res): ZPG_OK = PIN certo, criado ou trocado; os demais saem sem PIN. */
#ifndef ZPINGATE_H
#define ZPINGATE_H
#include "zkbd.h"

typedef enum { ZPG_DESBLOQUEAR = 0, ZPG_CRIAR, ZPG_TROCAR } zpg_modo;

/* ZG_* do zpin.h (zterm): mesmos numeros para 0..4 */
enum {
    ZPG_OK = 0, ZPG_CANCEL = 1, ZPG_OCIOSO = 2, ZPG_GRAVAR = 3, ZPG_SEMESCRITA = 4,
    ZPG_IO = 5,            /* falha de toque: fecha, loga */
    ZPG_INTERROMPIDO = 6,  /* sinal externo (fd pronto: Power, ocioso do zwatcher) */
    ZPG_FECHA = 7          /* erro: PIN apagado/corrompido com exige_pin: nunca cria */
};
enum { ZPG_SINAL_OCIOSO = 1, ZPG_SINAL_LIMITE, ZPG_SINAL_EXTERNO, ZPG_SINAL_IO };

typedef struct {
    zpg_modo modo;
    int exige_pin;          /* desbloquear: PIN apagado/corrompido = ZPG_FECHA, nunca criar */
    int esc_sai;            /* ESC sai com ZPG_CANCEL. No desbloquear o padrao e ignorar (nada atras do bloqueio) */
    int ignora_ate_soltar;  /* toque ja na tela ao abrir: ignorado ate o soltar */
    const char *alerta;     /* titulo de alerta sobre a tela de desbloqueio (NULL = nenhum) */
    int ocioso_s;           /* 0 = sem prazo; senao ZPG_OCIOSO apos tantos s sem toque */
    int limite_s;           /* 0 = sem prazo; senao ZPG_CANCEL apos tantos s */
    int ext_fd;             /* -1 = nenhum; fd pronto = ZPG_INTERROMPIDO */
    const char *dir;        /* NULL = /etc/zterm (so o teste muda) */
    const char *log;        /* NULL = /var/log/zterm.log */
} zpingate_cfg;

/* E/S do PIN injetada no nucleo. check/set/state/lock_left/fails seguem zpin.h (zpin_check: 0 ok, 1/2/3 estado,
   -1 errado, -2 sem escrita). */
typedef struct {
    int (*check)(void *ctx, const char *pin);
    int (*set)(void *ctx, const char *pin);
    int (*state)(void *ctx);
    int (*lock_left)(void *ctx);
    int (*fails)(void *ctx);
    void *ctx;
} zpg_pin_ops;

#define ZPG_PIN_MAX 12
typedef struct {
    zpg_modo modo;
    int exige_pin, esc_sai;
    const char *alerta;
    const zpg_pin_ops *ops;
    int tela;                   /* ZPG_T_* abaixo */
    int confirm;                /* criacao: 1 = repetir o PIN */
    char buf[ZPG_PIN_MAX + 1];  /* o que foi digitado (nunca desenhado) */
    int len;
    char first[ZPG_PIN_MAX + 1];
    int first_len;
    char msg[120];
    int left, fails;            /* bloqueio restante (s) e erros seguidos, ultimos valores lidos */
    int ignora;                 /* toque de antes da tela: ignora ate soltar */
    int res, fim;
    /* ultimo que se viu na tela: zpg_mudou compara */
    int v_tela, v_confirm, v_len, v_left, v_fails, v_ok;
    char v_msg[120];
} zpg_st;

enum { ZPG_T_PEDIR, ZPG_T_CRIAR, ZPG_T_BLOQUEADO };

/* o que desenhar (texto pronto; o chamador so pinta) */
typedef struct {
    const char *titulo;         /* "Digite o PIN", "Crie um PIN", "Repita o PIN", "Terminal bloqueado" */
    const char *alerta;         /* NULL fora do desbloqueio */
    int pontos;                 /* digitos (so pontos) */
    int bloqueado;              /* 1 = linha de bloqueio em lock[] */
    char linha[48];             /* "Bloqueado: aguarde N s" ou "Erros: N de 5" */
    const char *msg;            /* recado da tela ("" se nenhum) */
} zpg_view;

/* ---- nucleo puro ---- */
void zpg_init(zpg_st *s, const zpingate_cfg *c, const zpg_pin_ops *ops);
int zpg_filtra_toque(zpg_st *s, int down);   /* 1 = toque nao vai ao teclado (ignorado) */
void zpg_tecla(zpg_st *s, const zkey *k);
void zpg_tique(zpg_st *s);                    /* conta o bloqueio: fim quando zera (volta a pedir) */
void zpg_sinal(zpg_st *s, int sinal);         /* ZPG_SINAL_*: encerra com o resultado correspondente */
int zpg_fim(const zpg_st *s);
void zpg_ver(const zpg_st *s, zpg_view *v);
/* 1 = a tela visivel mudou desde a ultima vez que retornou 1 (guarda o novo). teclado_mudou: a view do teclado mudou */
int zpg_mudou(zpg_st *s, int teclado_mudou);
/* texto do motivo de um erro (ZPG_IO, GRAVAR, SEMESCRITA, FECHA); NULL para os demais */
const char *zpg_motivo(int res);

/* PIN real (zpin.h) para o nucleo */
extern const zpg_pin_ops zpg_ops_zpin;

/* teclado do PIN: camada 123, sem popup nem arrasto (zterm e zpingate_run usam este) */
void zpg_teclado_pin(zkbd_state *s);

/* ---- E/S: tela e toque do aparelho (o chamador abre zinput e zui) ---- */
int zpingate_run(const zpingate_cfg *cfg);

#endif
