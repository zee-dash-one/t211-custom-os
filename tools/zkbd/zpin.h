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
void zpin_sha256(const unsigned char *data, size_t n, unsigned char out[32]);

#endif
