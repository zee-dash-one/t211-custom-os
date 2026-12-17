#ifndef ZVAR_H
#define ZVAR_H

/* Glifos de uma tecla: especiais, acentos e foneticos (ate 10 cada, 7 bytes UTF-8). */
typedef struct { char sp[10][8], ac[10][8], ipa[10][8]; int nsp, nac, nipa; } zvarrow;

/* Le o arquivo (formato em data/variants.conf). 0 ok; -1 nao abriu (tabela anterior fica). */
int zvar_load(const char *path);
/* Chave = um caractere UTF-8. 1 achou, 0 nao. */
int zvar_lookup(const char *key_utf8, zvarrow *out);
#endif
