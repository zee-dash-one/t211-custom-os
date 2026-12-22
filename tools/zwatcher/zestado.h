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
 * Prazo da espera: 2000 ms sem confirmacao. Ao estourar, o TICK emite ZW_MATA_TERMINAL ou ZW_MATA_CONFIG (SIGKILL)
 * e considera o filho saido; segue para o destino. Nunca ha mais de um prazo sem saida. Um TERM_OCULTO que chega
 * depois do prazo e ignorado (o terminal ja foi morto; o proximo Terminal abre um novo).
 *
 * Contrato do ZV_TERM_OCULTO: o zterm responde exatamente um 'o' a CADA 'O' (ZW_OCULTA_TERMINAL), mesmo ja oculto.
 * Ex.: Voltar pelo terminal: ele se oculta e manda 'v' (ZV_VOLTAR); a maquina ja nao pede ocultar de novo, mas o
 * 'o' do pedido anterior ainda pode chegar. A maquina aceita 'o' so com pedido pendente; fora disso e ignorado.
 *
 * Executor (zwatcher): apos ZW_MATA_*, faz waitpid do filho ANTES de desenhar, e descarta eventos atrasados do filho
 * morto (ZV_CFG_SAIU, ZV_TERM_SAIDA, ZV_TERM_OCULTO). Um novo Config/Terminal so sobe depois do waitpid.
 *
 * Ordem da tela: DESENHA_* sempre antes de ZW_ACENDE, porque o fb guarda o ultimo quadro. Apagada nao desenha
 * (exceto o quadro que o alerta prepara antes de acender). Em CONFIG o ocioso nao roda: a Config sai sozinha.
 *
 * Toque em curso: qualquer troca de estado com o dedo baixo liga "ignora" ate ZV_TOQUE_SOBE. Enquanto ignora
 * estiver ligado, ZV_BOTAO_* nao faz nada. ze_toque_ignorado() diz ao teclado do PIN para descartar.
 * Ao entregar o toque a tela de PIN, o executor manda ZV_TOQUE_SOBE (o dedo passa a ser do teclado do PIN).
 *
 * Tela sempre ligada (tela_ligada=1, uso como monitor): o ocioso nunca apaga. Depois de tela_min minutos
 * (0 = 5) sem atividade, INICIO, TERMINAL (oculta antes, mesma espera) e BLOQUEADO vao a TRANCADO: a tela
 * Dispositivo com cadeado, medidores atualizando. Em TRANCADO, TERMINAL ou CONFIG levam a tela de PIN com o
 * destino guardado (ze_pede); PIN certo leva ao destino; ZV_PIN_DESISTE (ESC) ou 30 s parado voltam a
 * TRANCADO. Power curto apaga como sempre. Alerta grave com a tela acesa so vibra.
 * Invariante: depois de entrar em TRANCADO, APAGADO ou BLOQUEADO (fora da troca de PIN), terminal e Config so
 * abrem depois de um ZV_PIN_OK. */

#include "zsys.h"   /* ZI_* (item do alerta) e ZN_* (nivel) */

typedef long long ze_ms;

/* BLOQUEADO: tela de PIN (acesa). INICIO: tela Dispositivo. TERMINAL/CONFIG: filhos na tela.
 * APAGADO: tela apagada, nada desenhado; o proximo Power acende em BLOQUEADO.
 * TRANCADO: tela Dispositivo com cadeado (so com tela_ligada=1); TERMINAL e CONFIG pedem o PIN. */
typedef enum { ZE_BLOQUEADO, ZE_INICIO, ZE_TERMINAL, ZE_CONFIG, ZE_APAGADO, ZE_TRANCADO } ze_estado;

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
    ZV_TERM_ATIVIDADE,  /* toque aceito no terminal (Ruling 8: SO toque; saida do shell nao e atividade). So com o terminal na tela. */
    ZV_TERM_SAIDA,      /* shell saiu sozinho (exit). NAO e atividade. */
    ZV_CFG_SAIU,        /* Config saiu sozinha, ou foi morta (confirmacao). */
    ZV_CFG_TROCA_PIN,   /* Config pediu troca de PIN: mata a Config e vai a tela de PIN em modo troca. */
    ZV_TERM_OCULTO,     /* terminal parou de desenhar e soltou o toque (confirmacao; so com pedido pendente). */
    ZV_TROCA_CANCELADA, /* usuario cancelou a troca de PIN: so vale em modo troca com a tela acesa -> INICIO. */
    ZV_PIN_DESISTE      /* ESC na tela de PIN pedida da tela trancada: so vale com ze_pede -> TRANCADO. */
} ze_tipo;

/* Acoes na ordem em que o zwatcher as executa. */
typedef enum {
    ZW_OCULTA_TERMINAL,   /* terminal para de desenhar e solta o toque; ele continua vivo. Resposta: ZV_TERM_OCULTO. */
    ZW_MATA_TERMINAL,     /* SIGKILL no terminal (prazo estourado). Nao ha resposta: a maquina considera saido. */
    ZW_MATA_CONFIG,       /* mata a Config (SIGKILL no prazo). Resposta: ZV_CFG_SAIU. */
    ZW_APAGA,             /* apaga o painel (backlight). Nada e desenhado depois disso. */
    ZW_DESENHA_INICIO,    /* desenha a tela Dispositivo. Sempre antes de ACENDE. */
    ZW_DESENHA_BLOQUEIO,  /* desenha a tela de PIN com o titulo do alerta ativo (ze_alerta_titulo). Antes de ACENDE. */
    ZW_DESENHA_TRANCADO,  /* desenha a tela Dispositivo trancada (cadeado, sem nada sensivel). */
    ZW_ACENDE,            /* acende o painel, depois do desenho que ele mostra. */
    ZW_VIBRA,             /* vibra: alerta grave (uma vez por alerta). */
    ZW_ABRE_TERMINAL,     /* terminal morto: sobe e mostra. */
    ZW_MOSTRA_TERMINAL,   /* terminal vivo: volta a desenhar do ponto em que estava. */
    ZW_ABRE_CONFIG,       /* sobe a Config e mostra. */
    ZW_DESLIGA            /* desliga o aparelho (Power por 2000 ms). */
} ze_acao;

#define ZE_MAX_ACOES 8
typedef struct { int n; ze_acao a[ZE_MAX_ACOES]; } ze_acoes;

typedef struct zestado {
    ze_estado estado;
    int tela_min;           /* minutos sem atividade ate apagar; 0 = nunca (com tela_ligada: 0 = 5) */
    int tela_ligada;        /* 1 = o ocioso tranca (TRANCADO) em vez de apagar */
    int pede;               /* tela de PIN pedida da TRANCADO: ZE_TERMINAL ou ZE_CONFIG; -1 = nenhum */
    ze_estado destino;      /* para onde vai quando o filho confirmar (so com espera) */
    int espera;             /* 1 = esperando o filho sair da tela */
    ze_ms espera_ms;        /* instante do pedido (prazo de 2000 ms) */
    unsigned pend;          /* bit por ZI_: alerta guardado na espera, ainda perigo; some ao voltar a OK/ATENCAO */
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

/* Inicia em BLOQUEADO, com tela_ligada=0. tela_min fora de 0..120 vira 5. Acao: DESENHA_BLOQUEIO. */
ze_acoes ze_init(zestado *e, int tela_min, ze_ms ms);

/* Relida a configuracao (ao sair da Config): tela_min fora de 0..120 vira 5; tela_ligada diferente de 1 vira 0.
 * Nao troca de tela nem emite acao; vale a partir do proximo evento. */
void ze_ajusta(zestado *e, int tela_min, int tela_ligada);

/* Prazo do ocioso no estado atual, em ms (0 = nunca). A tela de PIN usa o mesmo prazo (ocioso_s). */
ze_ms ze_prazo_ocioso(const zestado *e);

/* Um evento de usuario, filho ou relogio. */
ze_acoes ze_evento(zestado *e, ze_tipo t, ze_ms ms);

/* Alerta de um item (so ZI_BATERIA, ZI_TEMP e ZI_DISCO acendem a tela; CPU e RAM nao).
 * Em perigo com a tela apagada: DESENHA_BLOQUEIO (com o titulo), ACENDE, VIBRA; vai a BLOQUEADO.
 * Com a tela acesa: nao troca de tela; VIBRA uma vez e conta como visto (latch).
 * Durante a espera: guarda; ao fim dela, se apagou, apresenta (acende + VIBRA); se foi a INICIO, so VIBRA.
 * Latch: so ZN_OK ou ZN_ATENCAO liberam o item; ZN_SEM_DADO nao libera. */
ze_acoes ze_alerta(zestado *e, int item, zsys_nivel nivel, ze_ms ms);

ze_estado ze_atual(const zestado *e);
int ze_toque_ignorado(const zestado *e);
int ze_alerta_titulo(const zestado *e);   /* ZI_* do alerta ativo mais recente, ou -1 (some quando resolvido) */
int ze_troca(const zestado *e);
int ze_pede(const zestado *e);            /* ZE_TERMINAL ou ZE_CONFIG pedido da tela trancada, ou -1 */

#endif
