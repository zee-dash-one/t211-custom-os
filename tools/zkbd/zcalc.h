#ifndef ZCALC_H
#define ZCALC_H
#include <stddef.h>

enum { ZF_ISO = 0, ZF_PTBR = 1 };

/* Avalia expr em sintaxe crua (ponto decimal, sem milhar; nao aceita "1.234" como mil).
   ans = valor de "ans". Retorna 0 ok; != 0 = erro, com a mensagem em portugues em err
   (truncada se errsz for pequeno). */
int zcalc_eval(const char *expr, double ans, double *out, char *err, size_t errsz);

/* Ate 10 casas, sem zeros sobrando. PT-BR: milhar '.', decimal ','. */
void zcalc_format(double v, int fmt, char *out, size_t n);

/* Agrupa a digitacao crua: PT-BR "1234" -> "1.234"; ISO copia sem mudar. */
void zcalc_group_typing(const char *raw, int fmt, char *out, size_t n);
#endif
