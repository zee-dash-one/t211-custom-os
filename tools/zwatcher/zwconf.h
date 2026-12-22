#ifndef ZWCONF_H
#define ZWCONF_H

/* Chaves da tela em /etc/zwatcher.conf (chave=valor, a ultima linha vale). Usado pelo zwatcher e pela Config
 * (zcfg), com a mesma regra. So depende do zconf. */

/* tela_min: inteiro 0..120 so com digitos (1 a 3); ausente ou invalido = 5 */
int zw_tela_min(const char *conf);
/* tela_ligada: so "1" liga; ausente ou outro valor = 0 */
int zw_tela_ligada(const char *conf);
/* grava tela_ligada=1|0 (tmp + rename; linhas e comentarios ficam). 0 ok; -1 nao gravou (nada mexido) */
int zw_grava_tela_ligada(const char *conf, int ligada);

#endif
