#ifndef ZSYS_H
#define ZSYS_H

/* Coleta do sistema (CPU, RAM, disco, bateria, rede) e limiares de alerta. A raiz e "" no aparelho e uma pasta
 * falsa nos testes. Sem dado vira -1 (ou ZS_SEM_DADO). Nunca trava: tudo que falha ou e absurdo fica sem dado. */

enum { ZI_CPU, ZI_RAM, ZI_DISCO, ZI_BATERIA, ZI_TEMP, ZI_N };
/* ZN_ (nao ZS_): ZS_ ja e do zkbd.h */
typedef enum { ZN_OK, ZN_ATENCAO, ZN_PERIGO, ZN_SEM_DADO } zsys_nivel;

typedef struct zsys {
    int cpu;                     /* % ocupada desde a leitura anterior; -1 sem dado (1a leitura) */
    int ram;                     /* % usada = total-livre-buffers-cache; -1 */
    int disco;                   /* % usada de / ; -1 */
    int disco_dados;             /* % usada de /mnt/android-data; -1 */
    int bateria;                 /* capacidade 0..100; -1 */
    int carregando;              /* 1 so com status Charging ou Full (o chargectl para a carga com o cabo ligado) */
    int na_tomada;               /* 1 com o carregador ligado (ac online), para a tela; 0 sem ou sem dado */
    int temp_bat;                /* decimos de grau C, 0..1000; -1 */
    int rede_ok;                 /* 1 se wlan0 foi lida */
    unsigned long long rx, tx;   /* bytes de wlan0 desde o boot */
    int cpu_base;                /* 1 se ha leitura anterior de /proc/stat */
    unsigned long long cpu_total, cpu_ocioso;
} zsys;

/* limiares: atencao e perigo por item (ZI_*), em % (temp. em graus C). Para bateria o valor MENOR e pior. */
typedef struct zlimiar {
    int atencao[ZI_N];
    int perigo[ZI_N];
} zlimiar;

/* le tudo de uma vez; preencha z a partir de uma struct zerada na 1a vez. Devolve sempre 0. */
int zsys_le(zsys *z, const char *raiz);
zsys_nivel zsys_avalia(const zsys *z, const zlimiar *l, int item);
/* % de disco: usado / (usado + disponivel), com usado = blocos - livres; -1 sem dado */
int zsys_pct_disco(unsigned long long blocos, unsigned long long livres, unsigned long long disponiveis);
/* diferenca de contador de rede; se o contador voltou (reinicio do driver), conta do zero */
unsigned long long zsys_rede_delta(unsigned long long antes, unsigned long long agora);
/* carrega /etc/zwatcher.conf (chave=valor). Sem arquivo ou valor invalido: padrao da chave; par invertido: padrao do par. */
void zlimiar_carrega(zlimiar *l, const char *conf);

#endif
