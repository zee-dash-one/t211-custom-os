#ifndef ZESTADO_H
#define ZESTADO_H

/* Maquina de estados da tela do zwatcher (Tela Dispositivo). Funcao PURA: sem E/S. O tempo entra por parametro
 * (ms monotonico, long long: o long do ARM tem 32 bits e estoura em ~24 dias). Cada chamada devolve uma lista
 * ordenada de acoes; o zwatcher executa na ordem recebida.
 *
 * Regra de ordem: sair de TERMINAL ou CONFIG emite so a acao de ocultar/matar o filho. O desenho da tela nova
 * e a troca de estado so saem quando o filho confirma (ZV_TERM_OCULTO ou ZV_CFG_SAIU). Enquanto espera, Power e
 * ocioso so mudam o destino (ZE_APAGADO); os outros eventos sao ignorados. ZV_TERM_SAIDA durante a espera de
 * ZV_TERM_OCULTO conta como confirmacao (o terminal ja nao desenha).
 *
 * Toque em curso: qualquer troca de estado com o dedo baixo liga "ignora" ate ZV_TOQUE_SOBE. Enquanto ignora
 * estiver ligado, ZV_BOTAO_* nao faz nada. ze_toque_ignorado() diz ao teclado do PIN para descartar. */

#include "zsys.h"   /* ZI_* (item do alerta) e ZN_* (nivel) */

typedef long long ze_ms;

/* BLOQUEADO: tela de PIN (acesa). INICIO: tela Dispositivo. TERMINAL/CONFIG: filhos na tela.
 * APAGADO: tela apagada, nada desenhado; o proximo Power acende em BLOQUEADO. */
typedef enum { ZE_BLOQUEADO, ZE_INICIO, ZE_TERMINAL, ZE_CONFIG, ZE_APAGADO } ze_estado;

typedef enum {
    ZV_PIN_OK,          /* PIN certo na tela de PIN (o zwatcher confere com zpin). So vale em BLOQUEADO. */
    ZV_TOQUE_DESCE,     /* dedo encostou. Atividade (ignorado se ignora ou espera ou apagado). Mandar antes de ZV_BOTAO_*. */
    ZV_TOQUE_SOBE,      /* dedo saiu: limpa o dedo e o ignora. */
    ZV_BOTAO_TERMINAL,  /* toque no TERMINAL da tela inicial. Sem toque ignorado, so em INICIO. */
    ZV_BOTAO_CONFIG,    /* toque na engrenagem, so em INICIO. */
    ZV_VOLTAR,          /* tecla Voltar (KEY_BACK). Leva a INICIO em TERMINAL/CONFIG; nos outros, nada. */
    ZV_POWER_APERTA,    /* event1 valor 1. Repeticao com o botao ja apertado nao muda nada. */
    ZV_POWER_SOLTA,     /* event1 valor 0. Sem aperto visto (boot com o botao apertado) e ignorado. */
    ZV_TICK,            /* relogio periodico: desligar de 2000 ms enquanto apertado, e ocioso. */
    ZV_TERM_ATIVIDADE,  /* tecla ou saida de dado do terminal. Atividade so com o terminal na tela. */
    ZV_TERM_SAIDA,      /* shell saiu sozinho (exit). NAO e atividade. */
    ZV_CFG_SAIU,        /* Config saiu sozinha, ou foi morta (confirmacao). */
    ZV_CFG_TROCA_PIN,   /* Config pediu troca de PIN: mata a Config e vai a tela de PIN em modo troca. */
    ZV_TERM_OCULTO      /* terminal parou de desenhar e soltou o toque (confirmacao). */
} ze_tipo;

/* Acoes na ordem em que o zwatcher as executa. */
typedef enum {
    ZW_OCULTA_TERMINAL,   /* terminal para de desenhar e solta o toque; ele continua vivo. Resposta: ZV_TERM_OCULTO. */
    ZW_MATA_CONFIG,       /* mata a Config. Resposta: ZV_CFG_SAIU. */
    ZW_APAGA,             /* apaga o painel (backlight). Nada e desenhado depois disso. */
    ZW_ACENDE,            /* acende o painel. Sempre antes do desenho. */
    ZW_VIBRA,             /* vibra (alerta grave). */
    ZW_DESENHA_INICIO,    /* desenha a tela Dispositivo. */
    ZW_DESENHA_BLOQUEIO,  /* desenha a tela de PIN. Com alerta ativo, mostra o titulo (ze_alerta_titulo). */
    ZW_ABRE_TERMINAL,     /* terminal morto: sobe e mostra. */
    ZW_MOSTRA_TERMINAL,   /* terminal vivo: volta a desenhar do ponto em que estava. */
    ZW_ABRE_CONFIG,       /* sobe a Config e mostra. */
    ZW_DESLIGA            /* desliga o aparelho (Power por 2000 ms). */
} ze_acao;

typedef struct { int n; ze_acao a[4]; } ze_acoes;

typedef struct zestado {
    ze_estado estado;
    int tela_min;           /* minutos sem atividade ate apagar; 0 = nunca */
    ze_estado destino;      /* para onde vai quando o filho confirmar (so com espera) */
    int espera;             /* 1 = esperando o filho sair da tela */
    int terminal_vivo;      /* 1 depois do primeiro ABRE; 0 depois de ZV_TERM_SAIDA */
    int config_viva;
    int troca;              /* 1 = tela de PIN veio de uma troca pedida pela Config */
    int dedo, ignora;       /* toque em curso e se ele e ignorado ate soltar */
    int apertado, desligou; /* Power: apertado agora, e se o desligar de 2000 ms ja saiu */
    ze_ms power_ms;         /* instante do aperto */
    ze_ms ultimo;           /* ultima atividade (toque, Voltar, terminal na tela, PIN, acender) */
    unsigned latch;         /* bit por ZI_*: alerta de perigo ja visto; some ao nao ser perigo */
    int alerta;             /* ZI_* do alerta que acendeu a tela, ou -1 */
} zestado;

/* Inicia em BLOQUEADO. tela_min fora de 0..120 vira 5. Acao: DESENHA_BLOQUEIO. */
ze_acoes ze_init(zestado *e, int tela_min, ze_ms ms);

/* Um evento de usuario, filho ou relogio. */
ze_acoes ze_evento(zestado *e, ze_tipo t, ze_ms ms);

/* Alerta de um item (so ZI_BATERIA, ZI_TEMP e ZI_DISCO acendem a tela; CPU e RAM nao).
 * Em perigo com a tela apagada: ACENDE, DESENHA_BLOQUEIO (com o titulo), VIBRA, e vai a BLOQUEADO.
 * Com a tela acesa: so arma o latch (nao troca de tela). Nivel diferente de ZN_PERIGO libera o latch. */
ze_acoes ze_alerta(zestado *e, int item, zsys_nivel nivel, ze_ms ms);

ze_estado ze_atual(const zestado *e);
int ze_toque_ignorado(const zestado *e);
int ze_alerta_titulo(const zestado *e);   /* ZI_* ou -1 */
int ze_troca(const zestado *e);

#endif
