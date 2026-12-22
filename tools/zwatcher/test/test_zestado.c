/* Teste de host da maquina de estados da tela (zestado). Confere a sequencia EXATA de acoes e o estado,
 * com valores literais de tempo em ms (inclusive acima de 2^31, para o ARM). */
#include <stdio.h>
#include <stdlib.h>
#include "zestado.h"

static int falhas = 0;
#define CHECK(c) do { if (!(c)) { falhas++; fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* confere a lista inteira: mesmo tamanho e mesma ordem */
static int confere(ze_acoes r, int n, const ze_acao *esp)
{
    int i;
    if (r.n != n)
        return 0;
    for (i = 0; i < n; i++)
        if (r.a[i] != esp[i])
            return 0;
    return 1;
}

#define ACOES(x, ...) CHECK(confere((x), sizeof((ze_acao[]){__VA_ARGS__}) / sizeof(ze_acao), (ze_acao[]){__VA_ARGS__}))
#define NADA(x) CHECK(confere((x), 0, NULL))

static zestado e;

static void inicia(int tela_min)
{
    ACOES(ze_init(&e, tela_min, 0), ZW_DESENHA_BLOQUEIO);
}

/* PIN certo a partir do boot: vai a INICIO */
static void entra_inicio(void)
{
    inicia(5);
    ACOES(ze_evento(&e, ZV_PIN_OK, 0), ZW_DESENHA_INICIO);
}

/* Power curto (apaga) a partir da tela acesa e sem espera */
static void power_curto(ze_ms t)
{
    NADA(ze_evento(&e, ZV_POWER_APERTA, t));
    ze_evento(&e, ZV_POWER_SOLTA, t + 100);
}

static void toca_terminal_aberto(void)
{
    entra_inicio();
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 0), ZW_ABRE_TERMINAL);
}

/* ---------- boot e PIN ---------- */

static void teste_boot(void)
{
    inicia(5);
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
    CHECK(e.terminal_vivo == 0);
    CHECK(ze_toque_ignorado(&e) == 0);
    CHECK(ze_alerta_titulo(&e) == -1);
}

static void teste_pin_certo(void)
{
    inicia(5);
    ACOES(ze_evento(&e, ZV_PIN_OK, 1000), ZW_DESENHA_INICIO);
    CHECK(ze_atual(&e) == ZE_INICIO);
    CHECK(e.ultimo == 1000);
}

static void teste_pin_so_em_bloqueio(void)
{
    entra_inicio();
    NADA(ze_evento(&e, ZV_PIN_OK, 10));
    CHECK(ze_atual(&e) == ZE_INICIO);
}

static void teste_tela_min_invalido(void)
{
    /* 0 nunca apaga; 121, -1 e o padrao 5 */
    inicia(0);
    NADA(ze_evento(&e, ZV_TICK, 9999999999LL));
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
    inicia(121);
    NADA(ze_evento(&e, ZV_TICK, 299999));
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_APAGA);
    inicia(-1);
    NADA(ze_evento(&e, ZV_TICK, 299999));
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_APAGA);
    inicia(120);
    NADA(ze_evento(&e, ZV_TICK, 7199999));
    ACOES(ze_evento(&e, ZV_TICK, 7200000), ZW_APAGA);
}

/* ---------- Power ---------- */

static void teste_power_curto(void)
{
    entra_inicio();
    NADA(ze_evento(&e, ZV_POWER_APERTA, 1000));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 2999), ZW_APAGA);   /* 1999 ms */
    CHECK(ze_atual(&e) == ZE_APAGADO);
    NADA(ze_evento(&e, ZV_TICK, 5000));                     /* apagada nao desenha nem reapaga */
    NADA(ze_evento(&e, ZV_POWER_APERTA, 3000));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 3100), ZW_DESENHA_BLOQUEIO, ZW_ACENDE);
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
}

static void teste_power_2000_desliga_segurando(void)
{
    entra_inicio();
    NADA(ze_evento(&e, ZV_POWER_APERTA, 10000));
    NADA(ze_evento(&e, ZV_TICK, 11999));                    /* 1999 ms: nada */
    ACOES(ze_evento(&e, ZV_TICK, 12000), ZW_DESLIGA);       /* 2000 ms: desliga, ainda apertado */
    NADA(ze_evento(&e, ZV_POWER_SOLTA, 12500));             /* soltar depois nao faz nada */
    CHECK(ze_atual(&e) == ZE_INICIO);
}

static void teste_power_solta_com_2000_sem_tick(void)
{
    entra_inicio();
    NADA(ze_evento(&e, ZV_POWER_APERTA, 20000));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 22000), ZW_DESLIGA); /* 2000 exatos sem tick: desliga */
    NADA(ze_evento(&e, ZV_POWER_SOLTA, 22100));
    entra_inicio();
    NADA(ze_evento(&e, ZV_POWER_APERTA, 30000));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 31999), ZW_APAGA);   /* 1999 ms: so apaga */
}

static void teste_power_apagada_desliga(void)
{
    entra_inicio();
    power_curto(1000);
    CHECK(ze_atual(&e) == ZE_APAGADO);
    NADA(ze_evento(&e, ZV_POWER_APERTA, 40000));
    ACOES(ze_evento(&e, ZV_TICK, 42000), ZW_DESLIGA);
    NADA(ze_evento(&e, ZV_POWER_SOLTA, 42100));
}

static void teste_power_repeticao_nao_zera(void)
{
    entra_inicio();
    NADA(ze_evento(&e, ZV_POWER_APERTA, 0));
    NADA(ze_evento(&e, ZV_POWER_APERTA, 1500));             /* autorepeat do evdev */
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 2000), ZW_DESLIGA); /* ainda conta desde 0 */
}

static void teste_boot_botao_apertado(void)
{
    inicia(5);
    NADA(ze_evento(&e, ZV_POWER_SOLTA, 500));               /* soltar sem aperto visto */
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
}

/* ---------- ocioso ---------- */

static void teste_ocioso_bloqueio_e_inicio(void)
{
    inicia(5);
    NADA(ze_evento(&e, ZV_TICK, 299999));
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_APAGA);
    entra_inicio();
    NADA(ze_evento(&e, ZV_TICK, 299999));
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_APAGA);
}

static void teste_ocioso_terminal(void)
{
    toca_terminal_aberto();
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_OCULTA_TERMINAL);
    CHECK(ze_atual(&e) == ZE_TERMINAL);
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 300001), ZW_APAGA);
    CHECK(ze_atual(&e) == ZE_APAGADO);
    CHECK(e.terminal_vivo == 1);
}

static void teste_ocioso_config(void)
{
    /* CONFIG nao tem ocioso: o zcfg sai sozinho; ao voltar a INICIO o ocioso recomeca */
    entra_inicio();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 0), ZW_ABRE_CONFIG);
    NADA(ze_evento(&e, ZV_TICK, 300000));
    NADA(ze_evento(&e, ZV_TICK, 9999999999LL));
    CHECK(ze_atual(&e) == ZE_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_SAIU, 300001), ZW_DESENHA_INICIO);
    NADA(ze_evento(&e, ZV_TICK, 599999));
    ACOES(ze_evento(&e, ZV_TICK, 600001), ZW_APAGA);
}

static void teste_ocioso_apagada_nada(void)
{
    entra_inicio();
    power_curto(0);
    NADA(ze_evento(&e, ZV_TICK, 9999999999LL));
}

static void teste_saida_shell_nao_e_atividade(void)
{
    toca_terminal_aberto();                                  /* ultimo = 0 */
    ACOES(ze_evento(&e, ZV_TERM_SAIDA, 100000), ZW_DESENHA_INICIO);
    CHECK(e.terminal_vivo == 0);
    NADA(ze_evento(&e, ZV_TICK, 299999));
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_APAGA);
}

static void teste_atividade_reinicia(void)
{
    toca_terminal_aberto();                                  /* ultimo = 0 */
    NADA(ze_evento(&e, ZV_TERM_ATIVIDADE, 200000));
    NADA(ze_evento(&e, ZV_TICK, 499999));
    ACOES(ze_evento(&e, ZV_TICK, 500000), ZW_OCULTA_TERMINAL);
}

static void teste_toque_reinicia(void)
{
    entra_inicio();                                          /* ultimo = 0 */
    NADA(ze_evento(&e, ZV_TOQUE_DESCE, 200000));
    NADA(ze_evento(&e, ZV_TOQUE_SOBE, 200100));
    NADA(ze_evento(&e, ZV_TICK, 499999));
    ACOES(ze_evento(&e, ZV_TICK, 500000), ZW_APAGA);
}

static void teste_acende_reinicia_ocioso(void)
{
    entra_inicio();
    power_curto(1000);                                       /* apagou */
    NADA(ze_evento(&e, ZV_POWER_APERTA, 3000000000LL));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 3000000100LL), ZW_DESENHA_BLOQUEIO, ZW_ACENDE);
    /* acendeu acima de 2^31 ms: o ocioso conta dali, nao do ultimo toque */
    NADA(ze_evento(&e, ZV_TICK, 3000000100LL + 299999));
    ACOES(ze_evento(&e, ZV_TICK, 3000000100LL + 300000), ZW_APAGA);
}

/* ---------- Voltar ---------- */

static void teste_voltar_em_cada_tela(void)
{
    inicia(5);
    NADA(ze_evento(&e, ZV_VOLTAR, 10));                      /* bloqueio: nada */
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
    entra_inicio();
    NADA(ze_evento(&e, ZV_VOLTAR, 10));                      /* inicio: nada */
    CHECK(ze_atual(&e) == ZE_INICIO);
    power_curto(20);
    NADA(ze_evento(&e, ZV_VOLTAR, 2000));                    /* apagada: nada */
    CHECK(ze_atual(&e) == ZE_APAGADO);
}

static void teste_voltar_do_terminal_oculta_antes(void)
{
    toca_terminal_aberto();
    ACOES(ze_evento(&e, ZV_VOLTAR, 10), ZW_OCULTA_TERMINAL);  /* so oculta, nao desenha */
    CHECK(ze_atual(&e) == ZE_TERMINAL);
    CHECK(e.terminal_vivo == 1);
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 11), ZW_DESENHA_INICIO);
    CHECK(ze_atual(&e) == ZE_INICIO);
}

static void teste_voltar_da_config_mata_antes(void)
{
    entra_inicio();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 10), ZW_ABRE_CONFIG);
    ACOES(ze_evento(&e, ZV_VOLTAR, 20), ZW_MATA_CONFIG);
    CHECK(ze_atual(&e) == ZE_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_SAIU, 21), ZW_DESENHA_INICIO);
    CHECK(ze_atual(&e) == ZE_INICIO);
    CHECK(e.config_viva == 0);
}

static void teste_power_do_terminal_oculta_antes(void)
{
    toca_terminal_aberto();
    NADA(ze_evento(&e, ZV_POWER_APERTA, 100));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 200), ZW_OCULTA_TERMINAL);
    CHECK(ze_atual(&e) == ZE_TERMINAL);
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 201), ZW_APAGA);
    CHECK(ze_atual(&e) == ZE_APAGADO);
    CHECK(e.terminal_vivo == 1);
}

/* Power durante a espera do Voltar: o destino vira APAGADO; o terminal nunca volta a aparecer */
static void teste_power_durante_espera_nao_mostra_terminal(void)
{
    toca_terminal_aberto();
    ACOES(ze_evento(&e, ZV_VOLTAR, 10), ZW_OCULTA_TERMINAL);
    NADA(ze_evento(&e, ZV_POWER_APERTA, 20));
    NADA(ze_evento(&e, ZV_POWER_SOLTA, 100));
    NADA(ze_evento(&e, ZV_VOLTAR, 110));                     /* Voltar nao sobrescreve o destino APAGADO */
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 111), ZW_APAGA);
    CHECK(ze_atual(&e) == ZE_APAGADO);
}

/* tela_ligada: ocioso pede ocultar (destino TRANCADO); Power na espera escolhe APAGADO e o tick nao o desfaz */
static void teste_power_na_espera_do_ocioso_vence(void)
{
    toca_terminal_aberto();
    e.tela_ligada = 1;
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_OCULTA_TERMINAL);
    NADA(ze_evento(&e, ZV_POWER_APERTA, 300100));
    NADA(ze_evento(&e, ZV_POWER_SOLTA, 300200));
    NADA(ze_evento(&e, ZV_TICK, 300300));                    /* o ocioso nao troca o destino de volta */
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 300400), ZW_APAGA);
    CHECK(ze_atual(&e) == ZE_APAGADO);
}

/* Enquanto espera, novos eventos nao furam a ordem */
static void teste_espera_ignora_eventos(void)
{
    toca_terminal_aberto();
    ACOES(ze_evento(&e, ZV_VOLTAR, 10), ZW_OCULTA_TERMINAL);
    NADA(ze_evento(&e, ZV_TOQUE_DESCE, 11));
    NADA(ze_evento(&e, ZV_BOTAO_CONFIG, 12));
    NADA(ze_evento(&e, ZV_VOLTAR, 13));
    NADA(ze_evento(&e, ZV_PIN_OK, 14));
    NADA(ze_evento(&e, ZV_CFG_SAIU, 15));
    NADA(ze_evento(&e, ZV_TOQUE_SOBE, 16));
    CHECK(ze_atual(&e) == ZE_TERMINAL);
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 17), ZW_DESENHA_INICIO);
    CHECK(ze_atual(&e) == ZE_INICIO);
}

/* terminal que sai sozinho durante a espera conta como confirmacao */
static void teste_saida_durante_espera_confirma(void)
{
    toca_terminal_aberto();
    ACOES(ze_evento(&e, ZV_VOLTAR, 10), ZW_OCULTA_TERMINAL);
    ACOES(ze_evento(&e, ZV_TERM_SAIDA, 11), ZW_DESENHA_INICIO);
    CHECK(ze_atual(&e) == ZE_INICIO);
    CHECK(e.terminal_vivo == 0);
}

/* ---------- terminal, config e bloqueio ---------- */

static void teste_terminal_saida_sozinha(void)
{
    toca_terminal_aberto();
    ACOES(ze_evento(&e, ZV_TERM_SAIDA, 5), ZW_DESENHA_INICIO);
    CHECK(ze_atual(&e) == ZE_INICIO);
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 6), ZW_ABRE_TERMINAL);   /* morto: abre de novo */
}

static void teste_bloqueio_nao_mata_terminal(void)
{
    toca_terminal_aberto();
    NADA(ze_evento(&e, ZV_POWER_APERTA, 100));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 200), ZW_OCULTA_TERMINAL);
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 201), ZW_APAGA);
    CHECK(e.terminal_vivo == 1);                             /* bloquear nao mata */
    NADA(ze_evento(&e, ZV_POWER_APERTA, 3000));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 3100), ZW_DESENHA_BLOQUEIO, ZW_ACENDE);
    ACOES(ze_evento(&e, ZV_PIN_OK, 3200), ZW_DESENHA_INICIO);
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 3300), ZW_MOSTRA_TERMINAL);   /* reabre como estava */
}

static void teste_config_power_mata_e_acorda_em_bloqueio(void)
{
    entra_inicio();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 10), ZW_ABRE_CONFIG);
    NADA(ze_evento(&e, ZV_POWER_APERTA, 20));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 500), ZW_MATA_CONFIG);
    CHECK(ze_atual(&e) == ZE_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_SAIU, 501), ZW_APAGA);
    CHECK(e.config_viva == 0);
    NADA(ze_evento(&e, ZV_POWER_APERTA, 600));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 700), ZW_DESENHA_BLOQUEIO, ZW_ACENDE);
    ACOES(ze_evento(&e, ZV_PIN_OK, 800), ZW_DESENHA_INICIO);
}

static void teste_config_troca_pin(void)
{
    entra_inicio();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 10), ZW_ABRE_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_TROCA_PIN, 20), ZW_MATA_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_SAIU, 21), ZW_DESENHA_BLOQUEIO);
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
    CHECK(ze_troca(&e) == 1);
    ACOES(ze_evento(&e, ZV_PIN_OK, 30), ZW_DESENHA_INICIO);
    CHECK(ze_troca(&e) == 0);
}

static void teste_config_morta_pelo_ssh(void)
{
    /* terminal some via SSH com a Config aberta: nao troca de tela */
    toca_terminal_aberto();
    ACOES(ze_evento(&e, ZV_VOLTAR, 10), ZW_OCULTA_TERMINAL);
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 11), ZW_DESENHA_INICIO);
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 12), ZW_ABRE_CONFIG);
    NADA(ze_evento(&e, ZV_TERM_SAIDA, 13));
    CHECK(ze_atual(&e) == ZE_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_SAIU, 14), ZW_DESENHA_INICIO);
}

/* ---------- alerta ---------- */

static void teste_alerta_apagada_acende_com_titulo(void)
{
    entra_inicio();
    power_curto(0);                                          /* apagada */
    ACOES(ze_alerta(&e, ZI_BATERIA, ZN_PERIGO, 1000), ZW_DESENHA_BLOQUEIO, ZW_ACENDE, ZW_VIBRA);
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
    CHECK(ze_alerta_titulo(&e) == ZI_BATERIA);
}

static void teste_alerta_nao_reacende_ate_resolver(void)
{
    entra_inicio();
    power_curto(0);
    ACOES(ze_alerta(&e, ZI_TEMP, ZN_PERIGO, 1000), ZW_DESENHA_BLOQUEIO, ZW_ACENDE, ZW_VIBRA);
    ACOES(ze_evento(&e, ZV_PIN_OK, 1500), ZW_DESENHA_INICIO);   /* alerta visto: titulo fica enquanto ativo */
    CHECK(ze_alerta_titulo(&e) == ZI_TEMP);
    power_curto(2000);                                       /* apagou de novo */
    NADA(ze_alerta(&e, ZI_TEMP, ZN_PERIGO, 3000));           /* mesmo alerta: nao reacende */
    CHECK(ze_atual(&e) == ZE_APAGADO);
    NADA(ze_alerta(&e, ZI_TEMP, ZN_ATENCAO, 3100));          /* resolveu (nao e mais perigo) */
    CHECK(ze_alerta_titulo(&e) == -1);
    ACOES(ze_alerta(&e, ZI_TEMP, ZN_PERIGO, 3200), ZW_DESENHA_BLOQUEIO, ZW_ACENDE, ZW_VIBRA);
}

static void teste_alerta_sem_dado_nao_libera(void)
{
    entra_inicio();
    power_curto(0);
    ACOES(ze_alerta(&e, ZI_DISCO, ZN_PERIGO, 1000), ZW_DESENHA_BLOQUEIO, ZW_ACENDE, ZW_VIBRA);
    ACOES(ze_evento(&e, ZV_PIN_OK, 1100), ZW_DESENHA_INICIO);
    power_curto(1200);
    NADA(ze_alerta(&e, ZI_DISCO, ZN_SEM_DADO, 1300));
    NADA(ze_alerta(&e, ZI_DISCO, ZN_PERIGO, 1400));          /* SEM_DADO nao libera */
    NADA(ze_alerta(&e, ZI_DISCO, ZN_OK, 1500));              /* ZN_OK libera */
    ACOES(ze_alerta(&e, ZI_DISCO, ZN_PERIGO, 1600), ZW_DESENHA_BLOQUEIO, ZW_ACENDE, ZW_VIBRA);
}

static void teste_alerta_cpu_ram_nao_acendem(void)
{
    entra_inicio();
    power_curto(0);
    NADA(ze_alerta(&e, ZI_CPU, ZN_PERIGO, 1000));
    NADA(ze_alerta(&e, ZI_RAM, ZN_PERIGO, 1000));
    CHECK(ze_atual(&e) == ZE_APAGADO);
}

static void teste_alerta_com_tela_acesa_nao_troca(void)
{
    entra_inicio();
    ACOES(ze_alerta(&e, ZI_TEMP, ZN_PERIGO, 100), ZW_VIBRA);
    CHECK(ze_atual(&e) == ZE_INICIO);
    power_curto(200);
    NADA(ze_alerta(&e, ZI_TEMP, ZN_PERIGO, 300));            /* o latch ja foi armado com a tela acesa */
    CHECK(ze_atual(&e) == ZE_APAGADO);
}

static void teste_alerta_apaga_sem_toque(void)
{
    entra_inicio();
    power_curto(0);
    ACOES(ze_alerta(&e, ZI_BATERIA, ZN_PERIGO, 1000), ZW_DESENHA_BLOQUEIO, ZW_ACENDE, ZW_VIBRA);
    NADA(ze_evento(&e, ZV_TICK, 300999));
    ACOES(ze_evento(&e, ZV_TICK, 301000), ZW_APAGA);
}

/* ---------- toque em curso ---------- */

static void teste_toque_em_curso_ao_mudar(void)
{
    inicia(5);
    NADA(ze_evento(&e, ZV_TOQUE_DESCE, 0));
    ACOES(ze_evento(&e, ZV_PIN_OK, 10), ZW_DESENHA_INICIO);
    CHECK(ze_toque_ignorado(&e) == 1);
    NADA(ze_evento(&e, ZV_BOTAO_TERMINAL, 11));              /* o mesmo toque nao abre o terminal */
    CHECK(ze_atual(&e) == ZE_INICIO);
    NADA(ze_evento(&e, ZV_TOQUE_SOBE, 12));
    CHECK(ze_toque_ignorado(&e) == 0);
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 13), ZW_ABRE_TERMINAL);
}

static void teste_toque_em_curso_ao_apagar(void)
{
    entra_inicio();
    NADA(ze_evento(&e, ZV_TOQUE_DESCE, 0));
    NADA(ze_evento(&e, ZV_POWER_APERTA, 5));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 10), ZW_APAGA);
    CHECK(ze_toque_ignorado(&e) == 1);
    NADA(ze_evento(&e, ZV_TOQUE_SOBE, 11));
    CHECK(ze_toque_ignorado(&e) == 0);
}

/* ---------- prazo, alerta na espera, troca, ocioso com Power ---------- */

static void teste_espera_prazo_mata_terminal(void)
{
    toca_terminal_aberto();                                  /* ABRE em 0 */
    ACOES(ze_evento(&e, ZV_VOLTAR, 10), ZW_OCULTA_TERMINAL);
    NADA(ze_evento(&e, ZV_TICK, 2009));                      /* 1999 ms */
    ACOES(ze_evento(&e, ZV_TICK, 2010), ZW_MATA_TERMINAL, ZW_DESENHA_INICIO);
    CHECK(ze_atual(&e) == ZE_INICIO);
    CHECK(e.terminal_vivo == 0);
    NADA(ze_evento(&e, ZV_TERM_OCULTO, 2011));               /* atrasado: ignorado */
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 2012), ZW_ABRE_TERMINAL);
}

static void teste_espera_prazo_mata_config_no_power(void)
{
    entra_inicio();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 0), ZW_ABRE_CONFIG);
    NADA(ze_evento(&e, ZV_POWER_APERTA, 100));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 200), ZW_MATA_CONFIG);
    NADA(ze_evento(&e, ZV_TICK, 2199));
    ACOES(ze_evento(&e, ZV_TICK, 2200), ZW_MATA_CONFIG, ZW_APAGA);
    CHECK(ze_atual(&e) == ZE_APAGADO);
    CHECK(e.config_viva == 0);
}

static void teste_alerta_na_espera_vai_a_inicio(void)
{
    toca_terminal_aberto();
    ACOES(ze_evento(&e, ZV_VOLTAR, 10), ZW_OCULTA_TERMINAL);
    NADA(ze_alerta(&e, ZI_BATERIA, ZN_PERIGO, 20));          /* guardado, sem acao ainda */
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 30), ZW_DESENHA_INICIO, ZW_VIBRA);
    CHECK(ze_alerta_titulo(&e) == ZI_BATERIA);
}

static void teste_alerta_na_espera_apaga_e_apresenta(void)
{
    toca_terminal_aberto();
    NADA(ze_evento(&e, ZV_POWER_APERTA, 0));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 100), ZW_OCULTA_TERMINAL);
    NADA(ze_alerta(&e, ZI_TEMP, ZN_PERIGO, 150));
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 200), ZW_APAGA, ZW_DESENHA_BLOQUEIO, ZW_ACENDE, ZW_VIBRA);
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
    CHECK(ze_alerta_titulo(&e) == ZI_TEMP);
}

static void teste_alerta_tela_acesa_vibra_uma_vez_e_atualiza_titulo(void)
{
    entra_inicio();
    ACOES(ze_alerta(&e, ZI_DISCO, ZN_PERIGO, 100), ZW_VIBRA);
    NADA(ze_alerta(&e, ZI_DISCO, ZN_PERIGO, 110));
    ACOES(ze_alerta(&e, ZI_TEMP, ZN_PERIGO, 120), ZW_VIBRA);  /* segundo alerta: titulo novo */
    CHECK(ze_alerta_titulo(&e) == ZI_TEMP);
    CHECK(ze_atual(&e) == ZE_INICIO);
    NADA(ze_alerta(&e, ZI_TEMP, ZN_OK, 130));                /* resolveu o TEMP: fica o DISCO */
    CHECK(ze_alerta_titulo(&e) == ZI_DISCO);
    NADA(ze_alerta(&e, ZI_DISCO, ZN_OK, 140));
    CHECK(ze_alerta_titulo(&e) == -1);
}

static void teste_troca_cancelada(void)
{
    entra_inicio();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 10), ZW_ABRE_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_TROCA_PIN, 20), ZW_MATA_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_SAIU, 21), ZW_DESENHA_BLOQUEIO);
    ACOES(ze_evento(&e, ZV_TROCA_CANCELADA, 30), ZW_DESENHA_INICIO);
    CHECK(ze_troca(&e) == 0);
    NADA(ze_evento(&e, ZV_TROCA_CANCELADA, 31));             /* fora da troca: ignorado */
}

static void teste_troca_cancelada_ignorada_fora_de_troca(void)
{
    inicia(5);
    NADA(ze_evento(&e, ZV_TROCA_CANCELADA, 10));             /* bloqueio normal */
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
    entra_inicio();
    NADA(ze_evento(&e, ZV_TROCA_CANCELADA, 10));
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 20), ZW_ABRE_TERMINAL);
    NADA(ze_evento(&e, ZV_TROCA_CANCELADA, 30));
    CHECK(ze_atual(&e) == ZE_TERMINAL);
}

static void teste_apagar_zera_troca(void)
{
    entra_inicio();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 10), ZW_ABRE_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_TROCA_PIN, 20), ZW_MATA_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_SAIU, 21), ZW_DESENHA_BLOQUEIO);
    CHECK(ze_troca(&e) == 1);
    NADA(ze_evento(&e, ZV_POWER_APERTA, 40));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 50), ZW_APAGA);
    CHECK(ze_troca(&e) == 0);
    NADA(ze_evento(&e, ZV_POWER_APERTA, 60));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 70), ZW_DESENHA_BLOQUEIO, ZW_ACENDE);
    NADA(ze_evento(&e, ZV_TROCA_CANCELADA, 80));             /* ja nao e troca */
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
}

static void teste_ocioso_nao_dispara_com_power_apertado(void)
{
    entra_inicio();                                          /* ultimo 0 */
    NADA(ze_evento(&e, ZV_POWER_APERTA, 299000));
    NADA(ze_evento(&e, ZV_TICK, 300000));
    CHECK(ze_atual(&e) == ZE_INICIO);
}

static void teste_term_oculto_sem_pedido(void)
{
    toca_terminal_aberto();
    NADA(ze_evento(&e, ZV_TERM_OCULTO, 5));                  /* sem pedido: ignorado */
    CHECK(ze_atual(&e) == ZE_TERMINAL);
}

/* a troca de PIN renova o ocioso: Config aberta ha mais de tela_min nao apaga a tela de troca */
static void teste_troca_renova_ocioso(void)
{
    entra_inicio();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 0), ZW_ABRE_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_TROCA_PIN, 400000), ZW_MATA_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_SAIU, 400001), ZW_DESENHA_BLOQUEIO);
    NADA(ze_evento(&e, ZV_TICK, 700000));
    ACOES(ze_evento(&e, ZV_TICK, 700001), ZW_APAGA);
    CHECK(ze_troca(&e) == 0);
}

/* prazo estourado na troca tambem renova o ocioso */
static void teste_troca_prazo_renova_ocioso(void)
{
    entra_inicio();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 0), ZW_ABRE_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_TROCA_PIN, 400000), ZW_MATA_CONFIG);
    ACOES(ze_evento(&e, ZV_TICK, 402000), ZW_MATA_CONFIG, ZW_DESENHA_BLOQUEIO);
    NADA(ze_evento(&e, ZV_TICK, 701999));
    ACOES(ze_evento(&e, ZV_TICK, 702000), ZW_APAGA);
}

/* alerta resolvido durante a espera nao aparece depois */
static void teste_alerta_resolvido_na_espera_nao_acende(void)
{
    toca_terminal_aberto();
    ACOES(ze_evento(&e, ZV_VOLTAR, 10), ZW_OCULTA_TERMINAL);
    NADA(ze_alerta(&e, ZI_TEMP, ZN_PERIGO, 20));
    NADA(ze_alerta(&e, ZI_TEMP, ZN_OK, 30));
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 40), ZW_DESENHA_INICIO);
    CHECK(ze_alerta_titulo(&e) == -1);
}

/* ---------- tela sempre ligada (TRANCADO) ---------- */

/* INICIO com tela_ligada=1, tela_min=5, ultimo = 0 */
static void inicio_ligada(void)
{
    entra_inicio();
    ze_ajusta(&e, 5, 1);
}

/* tranca a partir de INICIO (ultimo = 0) */
static void trancado(void)
{
    inicio_ligada();
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_DESENHA_TRANCADO);
}

static void teste_ligada_inicio_tranca_sem_apagar(void)
{
    inicio_ligada();
    NADA(ze_evento(&e, ZV_TICK, 299999));
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_DESENHA_TRANCADO);
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    CHECK(ze_pede(&e) == -1);
    NADA(ze_evento(&e, ZV_TICK, 9999999999LL));              /* trancada nunca apaga sozinha */
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    CHECK(ze_prazo_ocioso(&e) == 0);
}

static void teste_ligada_tela_min_zero_usa_5(void)
{
    entra_inicio();
    ze_ajusta(&e, 0, 1);
    CHECK(ze_prazo_ocioso(&e) == 300000);
    NADA(ze_evento(&e, ZV_TICK, 299999));
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_DESENHA_TRANCADO);
    /* sem tela_ligada, 0 continua sendo nunca */
    entra_inicio();
    ze_ajusta(&e, 0, 0);
    CHECK(ze_prazo_ocioso(&e) == 0);
    NADA(ze_evento(&e, ZV_TICK, 9999999999LL));
    CHECK(ze_atual(&e) == ZE_INICIO);
}

static void teste_ajusta_valores_invalidos(void)
{
    entra_inicio();
    ze_ajusta(&e, 121, 2);                                   /* 121 -> 5; 2 -> 0 */
    CHECK(e.tela_min == 5 && e.tela_ligada == 0);
    ze_ajusta(&e, -3, -1);
    CHECK(e.tela_min == 5 && e.tela_ligada == 0);
    ze_ajusta(&e, 7, 1);
    CHECK(e.tela_min == 7 && e.tela_ligada == 1);
    CHECK(ze_prazo_ocioso(&e) == 420000);
    ACOES(ze_evento(&e, ZV_TICK, 420000), ZW_DESENHA_TRANCADO);
}

static void teste_trancado_terminal_pede_pin(void)
{
    trancado();
    NADA(ze_evento(&e, ZV_TOQUE_DESCE, 400000));
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 400000), ZW_DESENHA_BLOQUEIO);
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
    CHECK(ze_pede(&e) == ZE_TERMINAL);
    CHECK(ze_troca(&e) == 0);
    CHECK(ze_toque_ignorado(&e) == 1);                       /* o dedo do botao nao digita no PIN */
    NADA(ze_evento(&e, ZV_TOQUE_SOBE, 400100));             /* o executor entrega o toque a tela de PIN */
    ACOES(ze_evento(&e, ZV_PIN_OK, 410000), ZW_ABRE_TERMINAL);
    CHECK(ze_atual(&e) == ZE_TERMINAL);
    CHECK(ze_pede(&e) == -1);
    CHECK(e.terminal_vivo == 1);
    CHECK(e.ultimo == 410000);
}

static void teste_trancado_terminal_vivo_mostra(void)
{
    inicio_ligada();
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 0), ZW_ABRE_TERMINAL);
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_OCULTA_TERMINAL);   /* parado no terminal: oculta antes */
    CHECK(ze_atual(&e) == ZE_TERMINAL);
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 300050), ZW_DESENHA_TRANCADO);
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    CHECK(e.terminal_vivo == 1);                             /* oculto e vivo */
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 400000), ZW_DESENHA_BLOQUEIO);
    ACOES(ze_evento(&e, ZV_PIN_OK, 401000), ZW_MOSTRA_TERMINAL);
    CHECK(ze_atual(&e) == ZE_TERMINAL);
}

static void teste_trancado_terminal_prazo_mata(void)
{
    inicio_ligada();
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 0), ZW_ABRE_TERMINAL);
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_OCULTA_TERMINAL);
    NADA(ze_evento(&e, ZV_TICK, 301999));
    ACOES(ze_evento(&e, ZV_TICK, 302000), ZW_MATA_TERMINAL, ZW_DESENHA_TRANCADO);
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    CHECK(e.terminal_vivo == 0);
}

static void teste_trancado_config_pede_pin(void)
{
    trancado();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 400000), ZW_DESENHA_BLOQUEIO);
    CHECK(ze_pede(&e) == ZE_CONFIG);
    NADA(ze_evento(&e, ZV_BOTAO_TERMINAL, 400001));          /* na tela de PIN botao nao vale */
    CHECK(ze_pede(&e) == ZE_CONFIG);
    ACOES(ze_evento(&e, ZV_PIN_OK, 401000), ZW_ABRE_CONFIG);
    CHECK(ze_atual(&e) == ZE_CONFIG);
    CHECK(e.config_viva == 1);
    /* Config sem ocioso; ao voltar o relogio conta de novo e tranca */
    NADA(ze_evento(&e, ZV_TICK, 9000000));
    ACOES(ze_evento(&e, ZV_CFG_SAIU, 9000001), ZW_DESENHA_INICIO);
    NADA(ze_evento(&e, ZV_TICK, 9300000));
    ACOES(ze_evento(&e, ZV_TICK, 9300001), ZW_DESENHA_TRANCADO);
}

static void teste_trancado_desiste_volta(void)
{
    trancado();
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 400000), ZW_DESENHA_BLOQUEIO);
    ACOES(ze_evento(&e, ZV_PIN_DESISTE, 401000), ZW_DESENHA_TRANCADO);
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    CHECK(ze_pede(&e) == -1);
    NADA(ze_evento(&e, ZV_PIN_OK, 402000));                  /* PIN_OK fora da tela de PIN: nada */
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    /* desistir sem destino guardado: nada (a tela de PIN normal nao tem atras) */
    inicia(5);
    NADA(ze_evento(&e, ZV_PIN_DESISTE, 10));
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
    trancado();
    NADA(ze_evento(&e, ZV_PIN_DESISTE, 400000));
    CHECK(ze_atual(&e) == ZE_TRANCADO);
}

static void teste_trancado_pin_parado_30s(void)
{
    trancado();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 1000000), ZW_DESENHA_BLOQUEIO);
    CHECK(ze_prazo_ocioso(&e) == 30000);
    NADA(ze_evento(&e, ZV_TICK, 1029999));
    ACOES(ze_evento(&e, ZV_TICK, 1030000), ZW_DESENHA_TRANCADO);
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    CHECK(ze_pede(&e) == -1);
    /* com o Power apertado o prazo espera */
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 2000000), ZW_DESENHA_BLOQUEIO);
    NADA(ze_evento(&e, ZV_POWER_APERTA, 2029000));
    NADA(ze_evento(&e, ZV_TICK, 2030500));
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
}

static void teste_trancado_power_apaga_e_acende_pede_pin(void)
{
    trancado();
    NADA(ze_evento(&e, ZV_POWER_APERTA, 400000));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 400100), ZW_APAGA);
    CHECK(ze_atual(&e) == ZE_APAGADO);
    NADA(ze_evento(&e, ZV_TICK, 9999999999LL));              /* apagada pelo Power fica apagada */
    NADA(ze_evento(&e, ZV_POWER_APERTA, 10000000000LL));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 10000000100LL), ZW_DESENHA_BLOQUEIO, ZW_ACENDE);
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
    CHECK(ze_pede(&e) == -1);
    /* sem PIN, volta a trancada no ocioso (nunca apaga) */
    NADA(ze_evento(&e, ZV_TICK, 10000000100LL + 299999));
    ACOES(ze_evento(&e, ZV_TICK, 10000000100LL + 300000), ZW_DESENHA_TRANCADO);
}

static void teste_trancado_power_no_pin_pedido_zera_destino(void)
{
    trancado();
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 400000), ZW_DESENHA_BLOQUEIO);
    power_curto(401000);
    CHECK(ze_atual(&e) == ZE_APAGADO);
    CHECK(ze_pede(&e) == -1);
    NADA(ze_evento(&e, ZV_POWER_APERTA, 500000));
    ACOES(ze_evento(&e, ZV_POWER_SOLTA, 500100), ZW_DESENHA_BLOQUEIO, ZW_ACENDE);
    ACOES(ze_evento(&e, ZV_PIN_OK, 501000), ZW_DESENHA_INICIO);   /* destino velho nao abre o terminal */
    CHECK(ze_atual(&e) == ZE_INICIO);
}

static void teste_ligada_boot_tranca(void)
{
    inicia(5);
    ze_ajusta(&e, 5, 1);
    NADA(ze_evento(&e, ZV_TICK, 299999));
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_DESENHA_TRANCADO);
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 300001), ZW_DESENHA_BLOQUEIO);
    ACOES(ze_evento(&e, ZV_PIN_OK, 300002), ZW_ABRE_TERMINAL);
}

static void teste_ligada_troca_tranca_e_zera_troca(void)
{
    inicio_ligada();
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 0), ZW_ABRE_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_TROCA_PIN, 1000), ZW_MATA_CONFIG);
    ACOES(ze_evento(&e, ZV_CFG_SAIU, 1001), ZW_DESENHA_BLOQUEIO);
    CHECK(ze_troca(&e) == 1);
    ACOES(ze_evento(&e, ZV_TICK, 301001), ZW_DESENHA_TRANCADO);
    CHECK(ze_troca(&e) == 0);
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 400000), ZW_DESENHA_BLOQUEIO);
    CHECK(ze_troca(&e) == 0);
    NADA(ze_evento(&e, ZV_TROCA_CANCELADA, 400001));          /* nao ha troca: nada abre sem PIN */
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
}

static void teste_trancado_alerta_so_vibra(void)
{
    trancado();
    ACOES(ze_alerta(&e, ZI_BATERIA, ZN_PERIGO, 400000), ZW_VIBRA);
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    CHECK(ze_alerta_titulo(&e) == ZI_BATERIA);
    NADA(ze_alerta(&e, ZI_BATERIA, ZN_PERIGO, 402000));
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 403000), ZW_DESENHA_BLOQUEIO);
    ACOES(ze_alerta(&e, ZI_DISCO, ZN_PERIGO, 404000), ZW_VIBRA);
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
    CHECK(ze_pede(&e) == ZE_CONFIG);
}

static void teste_trancado_alerta_na_espera_vibra(void)
{
    inicio_ligada();
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 0), ZW_ABRE_TERMINAL);
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_OCULTA_TERMINAL);
    NADA(ze_alerta(&e, ZI_TEMP, ZN_PERIGO, 300010));
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 300020), ZW_DESENHA_TRANCADO, ZW_VIBRA);
}

static void teste_trancado_power_na_espera_apaga(void)
{
    inicio_ligada();
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 0), ZW_ABRE_TERMINAL);
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_OCULTA_TERMINAL);
    power_curto(300010);
    ACOES(ze_evento(&e, ZV_TERM_OCULTO, 300200), ZW_APAGA);
    CHECK(ze_atual(&e) == ZE_APAGADO);
}

static void teste_trancado_voltar_e_toque_nada(void)
{
    trancado();
    NADA(ze_evento(&e, ZV_VOLTAR, 400000));
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    NADA(ze_evento(&e, ZV_TOQUE_DESCE, 400001));
    NADA(ze_evento(&e, ZV_TOQUE_SOBE, 400002));
    NADA(ze_evento(&e, ZV_TERM_ATIVIDADE, 400003));
    NADA(ze_evento(&e, ZV_CFG_SAIU, 400004));
    NADA(ze_evento(&e, ZV_TERM_OCULTO, 400005));
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 400006), ZW_DESENHA_BLOQUEIO);
    NADA(ze_evento(&e, ZV_VOLTAR, 400007));                  /* na tela de PIN Voltar nao faz nada */
    CHECK(ze_atual(&e) == ZE_BLOQUEADO);
}

static void teste_trancado_dedo_que_tranca_nao_aperta(void)
{
    /* o dedo que estava na tela quando trancou nao conta como toque no TERMINAL */
    inicio_ligada();
    NADA(ze_evento(&e, ZV_TOQUE_DESCE, 0));
    ACOES(ze_evento(&e, ZV_TICK, 300000), ZW_DESENHA_TRANCADO);
    CHECK(ze_toque_ignorado(&e) == 1);
    NADA(ze_evento(&e, ZV_BOTAO_TERMINAL, 300001));
    CHECK(ze_atual(&e) == ZE_TRANCADO);
    NADA(ze_evento(&e, ZV_TOQUE_SOBE, 300002));
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 300003), ZW_DESENHA_BLOQUEIO);
}

static void teste_trancado_desligado_volta_a_apagar(void)
{
    /* tela_ligada desligada com a tela trancada: o ocioso volta a apagar */
    trancado();
    ze_ajusta(&e, 5, 0);
    NADA(ze_evento(&e, ZV_TICK, 599999));
    ACOES(ze_evento(&e, ZV_TICK, 600000), ZW_APAGA);
}

static void teste_ligada_power_2000_desliga_trancado(void)
{
    trancado();
    NADA(ze_evento(&e, ZV_POWER_APERTA, 400000));
    ACOES(ze_evento(&e, ZV_TICK, 402000), ZW_DESLIGA);
}

/* como o executor faz: DESCE, BOTAO, e o TOQUE_SOBE da entrega do toque a tela de PIN (o dedo vira do teclado).
 * Ao voltar (ESC ou 30 s), o proximo toque no TERMINAL vale: nada de dedo preso engolindo o toque. */
static void teste_trancado_volta_sem_dedo_preso(void)
{
    trancado();
    NADA(ze_evento(&e, ZV_TOQUE_DESCE, 400000));
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 400000), ZW_DESENHA_BLOQUEIO);
    NADA(ze_evento(&e, ZV_TOQUE_SOBE, 400001));             /* entrega (input_fecha) */
    ACOES(ze_evento(&e, ZV_PIN_DESISTE, 405000), ZW_DESENHA_TRANCADO);
    CHECK(ze_toque_ignorado(&e) == 0);
    NADA(ze_evento(&e, ZV_TOQUE_DESCE, 406000));
    ACOES(ze_evento(&e, ZV_BOTAO_TERMINAL, 406000), ZW_DESENHA_BLOQUEIO);
    NADA(ze_evento(&e, ZV_TOQUE_SOBE, 406001));
    ACOES(ze_evento(&e, ZV_TICK, 436000), ZW_DESENHA_TRANCADO);   /* 30 s parado */
    CHECK(ze_toque_ignorado(&e) == 0);
    NADA(ze_evento(&e, ZV_TOQUE_DESCE, 437000));
    ACOES(ze_evento(&e, ZV_BOTAO_CONFIG, 437000), ZW_DESENHA_BLOQUEIO);
}

int main(void)
{
    teste_boot();
    teste_pin_certo();
    teste_pin_so_em_bloqueio();
    teste_tela_min_invalido();
    teste_power_curto();
    teste_power_2000_desliga_segurando();
    teste_power_solta_com_2000_sem_tick();
    teste_power_apagada_desliga();
    teste_power_repeticao_nao_zera();
    teste_boot_botao_apertado();
    teste_ocioso_bloqueio_e_inicio();
    teste_ocioso_terminal();
    teste_ocioso_config();
    teste_ocioso_apagada_nada();
    teste_saida_shell_nao_e_atividade();
    teste_atividade_reinicia();
    teste_toque_reinicia();
    teste_acende_reinicia_ocioso();
    teste_voltar_em_cada_tela();
    teste_voltar_do_terminal_oculta_antes();
    teste_voltar_da_config_mata_antes();
    teste_power_do_terminal_oculta_antes();
    teste_power_durante_espera_nao_mostra_terminal();
    teste_power_na_espera_do_ocioso_vence();
    teste_espera_ignora_eventos();
    teste_saida_durante_espera_confirma();
    teste_terminal_saida_sozinha();
    teste_bloqueio_nao_mata_terminal();
    teste_config_power_mata_e_acorda_em_bloqueio();
    teste_config_troca_pin();
    teste_config_morta_pelo_ssh();
    teste_alerta_apagada_acende_com_titulo();
    teste_alerta_nao_reacende_ate_resolver();
    teste_alerta_sem_dado_nao_libera();
    teste_alerta_cpu_ram_nao_acendem();
    teste_alerta_com_tela_acesa_nao_troca();
    teste_alerta_apaga_sem_toque();
    teste_toque_em_curso_ao_mudar();
    teste_toque_em_curso_ao_apagar();
    teste_espera_prazo_mata_terminal();
    teste_espera_prazo_mata_config_no_power();
    teste_alerta_na_espera_vai_a_inicio();
    teste_alerta_na_espera_apaga_e_apresenta();
    teste_alerta_tela_acesa_vibra_uma_vez_e_atualiza_titulo();
    teste_troca_cancelada();
    teste_troca_cancelada_ignorada_fora_de_troca();
    teste_apagar_zera_troca();
    teste_ocioso_nao_dispara_com_power_apertado();
    teste_term_oculto_sem_pedido();
    teste_troca_renova_ocioso();
    teste_troca_prazo_renova_ocioso();
    teste_alerta_resolvido_na_espera_nao_acende();
    teste_ligada_inicio_tranca_sem_apagar();
    teste_ligada_tela_min_zero_usa_5();
    teste_ajusta_valores_invalidos();
    teste_trancado_terminal_pede_pin();
    teste_trancado_terminal_vivo_mostra();
    teste_trancado_terminal_prazo_mata();
    teste_trancado_config_pede_pin();
    teste_trancado_desiste_volta();
    teste_trancado_pin_parado_30s();
    teste_trancado_power_apaga_e_acende_pede_pin();
    teste_trancado_power_no_pin_pedido_zera_destino();
    teste_ligada_boot_tranca();
    teste_ligada_troca_tranca_e_zera_troca();
    teste_trancado_alerta_so_vibra();
    teste_trancado_alerta_na_espera_vibra();
    teste_trancado_power_na_espera_apaga();
    teste_trancado_voltar_e_toque_nada();
    teste_trancado_dedo_que_tranca_nao_aperta();
    teste_trancado_desligado_volta_a_apagar();
    teste_ligada_power_2000_desliga_trancado();
    teste_trancado_volta_sem_dedo_preso();
    if (falhas) {
        fprintf(stderr, "%d falha(s)\n", falhas);
        return 1;
    }
    return 0;
}
