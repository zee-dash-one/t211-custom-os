/* ztrava: trava do terminal por inatividade (Ruling 38). Parte pura (testada no host): leitura de
 * travar_min no zterm.conf, prazo vencido e decisao sobre o estado do PIN na hora de travar/destravar.
 * O zterm faz o resto (fechar paineis, gate do PIN com o shell vivo). */
#ifndef ZTRAVA_H
#define ZTRAVA_H

#define ZTRAVA_PADRAO 5           /* minutos sem toque ate travar */
#define ZTRAVA_MAX 120            /* maior valor aceito; 0 desliga */

/* valor da chave travar_min: so digitos, 0..ZTRAVA_MAX; qualquer outra coisa (vazio, sinal, espaco,
   comentario na linha, >120, estouro) = ZTRAVA_PADRAO */
int ztrava_min_de(const char *val);
/* le travar_min de path (a ultima linha vale); arquivo ou chave ausente = ZTRAVA_PADRAO */
int ztrava_conf_load(const char *path);
/* 1 = travar agora: min > 0 e passaram min minutos desde ultima (relogio monotonico em ms, 64 bits).
   Relogio andando para tras (nao deveria) trava: a duvida fecha. */
int ztrava_vence(long long agora, long long ultima, int min);
/* evento do zinput_wait que conta como atividade: so toque real (zr == 0 e down != -1); tique e pty nao */
int ztrava_atividade(int zr, int down);
/* estado do PIN (zpin_state/zpin_check) com o shell vivo: 0 (ok) e 3 (bloqueado) seguem no gate;
   1 (sem PIN), 2 (corrompido) e qualquer outro = fecha o terminal (nunca cria PIN novo com shell vivo) */
enum { ZT_SEGUE = 0, ZT_FECHA = 1 };
int ztrava_estado(int pin_state);
/* CLOCK_MONOTONIC em ms (64 bits: nao volta com dias de uptime, como o long de 32 bits do ARM) */
long long ztrava_agora_ms(void);

#endif
