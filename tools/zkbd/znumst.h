#ifndef ZNUMST_H
#define ZNUMST_H
#include <stddef.h>
#include "zcalc.h"
#include "zconf.h"

/* Estado puro do painel numerico (Tarefa 9): modo NUM/CALC (buffers separados), digitacao, avaliacao,
   opcoes do Enviar e formato guardado em zterm.conf (numfmt=iso|ptbr). Sem tela e sem toque: testado no servidor. */

enum { ZN_NUM = 0, ZN_CALC = 1 };
/* opcoes do popup do Enviar (ordem da spec): resultado, expressao = resultado (so se a conta nao for um numero), numero puro */
enum { ZN_OPT_RES, ZN_OPT_EXPR, ZN_OPT_RAW };
#define ZN_EXPR_MAX 256      /* caracteres da expressao; acima disso = erro "expressão longa" (nada e cortado em silencio) */
#define ZN_BIG 1e15         /* |resultado| >= 1e15 = erro "muito grande" (ruling 31) */
#define ZN_TINY 5e-11       /* resultado nao zero menor que isso = erro "muito pequeno" (ruling 31) */
#define ZN_ERR_MAX 40
#define ZN_OUT_MAX 512       /* buffer de envio/previa: cabe expressao + resultado */
#define ZN_CONF_LINE ZCONF_LINE /* linha do zterm.conf (com \n): >= 512 bytes = ignorada na leitura e recusada na gravacao */

typedef struct {
    char raw[ZN_EXPR_MAX + 1];
    int nraw;
    int evald;               /* 1 = res valido (depois de =) */
    double res;
    int err;                 /* 1 = erro; mensagem em errmsg */
    char errmsg[ZN_ERR_MAX];
} znbuf;

typedef struct {
    int mode;                /* ZN_NUM / ZN_CALC: o estado ativo fica nos campos abaixo */
    int fmt;                 /* ZF_ISO / ZF_PTBR (so exibicao e envio do CALC) */
    char raw[ZN_EXPR_MAX + 1];
    int nraw;
    int evald;
    double res;
    int err;
    char errmsg[ZN_ERR_MAX];
    znbuf by[2];             /* estado guardado do modo que nao esta ativo (NUM e CALC nao se misturam) */
    int has_ans;
    double ans;              /* "Ans" = ultimo resultado valido */
} znum;

void znum_init(znum *z, int fmt);
void znum_set_mode(znum *z, int mode);
/* digita texto (tecla). "π" vira o literal de pi. CALC: append, ou comeca do resultado se ja avaliada.
   Devolve 0 se nao coube (erro "expressão longa"). */
int znum_ins(znum *z, const char *t);
void znum_back(znum *z);                  /* apaga um caractere (UTF-8 inteiro) */
void znum_clear(znum *z);                 /* C */
void znum_sign(znum *z);                  /* ± : troca o sinal do ultimo numero (CALC) */
void znum_inv(znum *z);                   /* 1/x */
void znum_sq(znum *z);                    /* x² */
void znum_ans(znum *z);                   /* Ans */
/* = : avalia a expressao. 0 ok; -1 erro (z->err, z->errmsg) ou vazio */
int znum_eval(znum *z);
/* resultado parcial enquanto se digita (zcalc sem erro). 1 se coube, 0 nao. */
int znum_partial(const znum *z, double *v);
/* 1 se a expressao e so um numero (o popup omite "expressão = resultado") */
int znum_is_pure(const znum *z);
/* quantas opcoes o popup do Enviar mostra (CALC: 2 ou 3; NUM: 0 = sem popup) */
int znum_nopts(const znum *z);
/* opcao (ZN_OPT_*): texto a enviar e a previa. 0 ok; -1 nada (conta nao avaliada, NUM, ou nao coube em n). */
int znum_opt_text(const znum *z, int opt, char *out, size_t n);
/* opcao i da lista do popup (0..nopts-1) convertida em ZN_OPT_*. */
int znum_opt_kind(const znum *z, int i);
/* Enviar do toque simples: CALC = resultado no formato ativo (avalia se preciso); NUM = digitado cru.
   -1 = nada a enviar (erro, vazio, ou nao coube em n) */
int znum_send_text(znum *z, char *out, size_t n);
/* texto da expressao (ou do visor) com milhar/virgula no PT-BR (so CALC). sym=1: × e ÷ na tela. 0 ok, -1 nao coube */
int znum_show(const znum *z, int sym, char *out, size_t n);
/* numero em decimal sem expoente no formato (ISO ou PT-BR), <= 10 casas. -1 se muito grande, muito pequeno ou nao coube */
int znum_fmt(double v, int fmt, char *out, size_t n);
void znum_fmt_toggle(znum *z);

/* ajuste de texto (R33): tw mede o texto em px (zfont_text_w no programa; no teste tambem).
   znum_fit_px: maior px entre maxpx e minpx em que s cabe em maxw; -1 se nem no minpx cabe.
   znum_clip: s no px dado, cortado com reticencias (tail=0 mantem o inicio; tail=1 mantem o fim).
   Devolve 0 se coube inteiro, 1 se cortou, -1 se nao coube nem a reticencia. */
int znum_fit_px(const char *s, int maxw, int maxpx, int minpx, int (*tw)(int px, const char *s));
int znum_clip(const char *s, int px, int maxw, int tail, int (*tw)(int px, const char *s), char *out, size_t n);

/* numfmt de zterm.conf. Valor exato "ptbr" = PT-BR; qualquer outra coisa (ausente, desconhecido, com comentario) = ISO. */
int znum_fmt_parse(const char *v);
int znum_conf_fmt(const char *path);
/* regrava numfmt em path (tmp + rename, mesmo modo); demais linhas e comentarios ficam.
   0 ok; -1 erro de leitura/gravacao (arquivo nao mexido). So ENOENT conta como arquivo ausente. */
int znum_conf_save(const char *path, int fmt);
#endif
