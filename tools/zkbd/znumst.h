#ifndef ZNUMST_H
#define ZNUMST_H
#include <stddef.h>
#include "zcalc.h"

/* Estado puro do painel numerico (Tarefa 9): modo NUM/CALC, digitacao, avaliacao, opcoes do Enviar
   e formato guardado em zterm.conf (numfmt=iso|ptbr). Sem tela e sem toque: testado no servidor. */

enum { ZN_NUM = 0, ZN_CALC = 1 };
/* opcoes do popup do Enviar (ordem da spec): resultado, expressao = resultado (so se a conta nao for um numero), numero puro */
enum { ZN_OPT_RES, ZN_OPT_EXPR, ZN_OPT_RAW };
#define ZN_EXPR_MAX 256      /* caracteres da expressao; acima disso = erro "expressão longa" (nada e cortado em silencio) */
#define ZN_ERR_MAX 40

typedef struct {
    int mode;                /* ZN_NUM / ZN_CALC */
    int fmt;                 /* ZF_ISO / ZF_PTBR (so exibicao e envio do CALC) */
    char raw[ZN_EXPR_MAX + 1];
    int nraw;
    int evald;               /* 1 = res valido (depois de =) */
    double res;
    int err;                 /* 1 = erro; mensagem em errmsg */
    char errmsg[ZN_ERR_MAX];
    int has_ans;
    double ans;              /* "Ans" = ultimo resultado valido */
} znum;

void znum_init(znum *z, int fmt);
void znum_set_mode(znum *z, int mode);
/* digita texto (tecla): NUM = append; CALC = append, ou comeca do resultado se a conta ja foi avaliada.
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
/* opcao i (ZN_OPT_*): texto a enviar e a previa. 0 ok; -1 nada (conta nao avaliada ou NUM). */
int znum_opt_text(const znum *z, int opt, char *out, size_t n);
/* opcao i da lista do popup (0..nopts-1) convertida em ZN_OPT_*. */
int znum_opt_kind(const znum *z, int i);
/* Enviar do toque simples: CALC = resultado no formato ativo (avalia se preciso); NUM = digitado cru. -1 = nada a enviar (erro/vazio) */
int znum_send_text(znum *z, char *out, size_t n);
void znum_fmt_toggle(znum *z);

/* numfmt de zterm.conf. Valor exato "ptbr" = PT-BR; qualquer outra coisa (ausente, desconhecido, com comentario) = ISO. */
int znum_fmt_parse(const char *v);
int znum_conf_fmt(const char *path);
/* regrava numfmt em path (tmp + rename, mesmo modo); demais linhas e comentarios ficam. 0 ok, -1 erro (arquivo nao mexido). */
int znum_conf_save(const char *path, int fmt);
#endif
