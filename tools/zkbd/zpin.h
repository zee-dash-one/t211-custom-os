/* zpin: PIN do terminal. Arquivo <dir>/pin (0600, hash salgado iterado, SHA-256 proprio) e
 * <dir>/pin.lock (contador de erros e bloqueio de 30 s, persistidos). Nunca loga nem imprime o PIN.
 * Estados de zpin_state(): 0 ok (PIN valido presente, sem bloqueio), 1 sem PIN (criar),
 * 2 arquivo ruim (forca criar), 3 bloqueado. zpin_check(): 0 ok, 1/2/3 como o estado, -1 PIN errado,
 * -2 nao consegue gravar o contador (diretorio sem escrita): nada abre. */
#ifndef ZPIN_H
#define ZPIN_H
#include <stddef.h>

int zpin_init(const char *dir);                 /* NULL = /etc/zterm; so o teste mexe no diretorio */
void zpin_hooks(long long (*clock_ms)(void), const char *(*boot_id)(void)); /* NULL = padrao (testes) */
int zpin_set(const char *pin);                  /* 0 ok; PIN de 4 a 12 digitos */
int zpin_check(const char *pin);
int zpin_state(void);
void zpin_test_faults(int write_fail, int clear_fail); /* SO TESTES: falha simulada ao gravar/zerar o contador */
int zpin_fails(void);                        /* erros seguidos persistidos (0..5) */
int zpin_lock_left(void);                       /* segundos restantes do bloqueio (0 se nao bloqueado) */
/* modo troca (ruling 36, zterm --trocar-pin): fase ZT_VERIFICA = confere o PIN atual; ZT_NOVO = grava o novo.
   zpin_troca_passo: ZT_NOVO quando o atual confere; ZT_SAI_OK so quando o novo foi gravado; senao ZT_SEGUE. */
enum { ZT_VERIFICA = 0, ZT_NOVO = 1 };
enum { ZT_SEGUE = 0, ZT_SAI_OK = 2 };       /* retorno: ZT_NOVO (= passa a fase do novo), ZT_SEGUE ou ZT_SAI_OK */
int zpin_troca_passo(int fase, int ok);
void zpin_sha256(const unsigned char *data, size_t n, unsigned char out[32]);

#endif
