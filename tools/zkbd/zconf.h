#ifndef ZCONF_H
#define ZCONF_H

/* zterm.conf: chave=valor, linhas com // ou # sao comentario. Leitura e gravacao usam o mesmo limite:
   a linha inteira (com \n) tem de caber em ZCONF_LINE bytes. */
#define ZCONF_LINE 512

/* linha 'chave=valor' (line e alterada no lugar): key e val apontam para dentro dela, sem espacos nas pontas.
   0 = comentario, linha vazia ou sem '='. */
int zconf_line(char *line, char **key, char **val);

/* grava key=val em path (tmp + rename, mesmo modo). Todas as linhas com a chave sao trocadas (a leitura vale a ultima); sem nenhuma,
   acrescenta no fim. Demais linhas e comentarios ficam. key e val: so [A-Za-z0-9_] (literais).
   0 ok; -1 erro de leitura/gravacao, linha grande ou valor invalido (arquivo nao mexido). ENOENT = arquivo novo. */
int zconf_set(const char *path, const char *key, const char *val);

#endif
