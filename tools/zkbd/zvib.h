#ifndef ZVIB_H
#define ZVIB_H
/* Vibracao das teclas (15 ms por toque). O destino e um ponteiro (zvib_set_sink): o aparelho
   usa zvib_sysfs; os testes do servidor trocam por um contador. Padrao sem destino = nada. */

typedef void (*zvib_sink)(int ms);

void zvib_set_sink(zvib_sink f);      /* NULL = sem destino */
void zvib_enable(int on);             /* liga/desliga (vem de vibrar= no zterm.conf) */
void zvib_pulse(int ms);              /* chama o destino se estiver ligado */
/* Le vibrar= de path (chave=valor; linhas com // ou # sao comentario). Arquivo ausente = 1.
   Devolve o valor usado (0 ou 1) e liga/desliga conforme. */
int zvib_conf_load(const char *path);
/* Destino do aparelho: escreve ms em /sys/class/timed_output/vibrator/enable. */
void zvib_sysfs(int ms);

#endif
