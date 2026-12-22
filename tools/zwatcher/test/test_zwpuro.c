/* Teste de host das decisoes puras do zwatcher (zwpuro). Uso: test_zwpuro DIR_TMP */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zwpuro.h"
#include "zpingate.h"

static int falhas = 0;
#define CHECK(c) do { if (!(c)) { falhas++; fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static const char *dir;

static void escreve(const char *nome, const char *txt)
{
    char p[512];
    FILE *f;
    snprintf(p, sizeof p, "%s/%s", dir, nome);
    f = fopen(p, "w");
    if (!f) { perror(p); exit(2); }
    fputs(txt, f);
    fclose(f);
}

static int tm_de(const char *txt)
{
    char p[512];
    escreve("zw.conf", txt);
    snprintf(p, sizeof p, "%s/zw.conf", dir);
    return zw_tela_min(p);
}

static void t_terminal(void)
{
    CHECK(zw_evt_terminal('o') == ZV_TERM_OCULTO);
    CHECK(zw_evt_terminal('v') == ZV_VOLTAR);
    CHECK(zw_evt_terminal('x') == ZV_VOLTAR);
    CHECK(zw_evt_terminal('a') == ZV_TERM_ATIVIDADE);
    CHECK(zw_evt_terminal('M') == -1);
    CHECK(zw_evt_terminal(0) == -1);
    CHECK(zw_evt_terminal(0x1ff) == -1);
}

static void t_pin(void)
{
    ze_tipo ev = (ze_tipo)-1;
    CHECK(zw_pin_resultado(ZPG_OK, 0, 0, &ev) == ZW_PIN_EVENTO && ev == ZV_PIN_OK);
    ev = (ze_tipo)-1;
    CHECK(zw_pin_resultado(ZPG_OK, 1, 0, &ev) == ZW_PIN_EVENTO && ev == ZV_PIN_OK);
    ev = (ze_tipo)-1;
    CHECK(zw_pin_resultado(ZPG_CANCEL, 1, 0, &ev) == ZW_PIN_EVENTO && ev == ZV_TROCA_CANCELADA);
    /* cancelar fora da troca nunca desbloqueia */
    CHECK(zw_pin_resultado(ZPG_CANCEL, 0, 0, &ev) == ZW_PIN_REPETE);
    CHECK(zw_pin_resultado(ZPG_INTERROMPIDO, 0, 0, &ev) == ZW_PIN_POWER);
    CHECK(zw_pin_resultado(ZPG_INTERROMPIDO, 1, 0, &ev) == ZW_PIN_POWER);
    CHECK(zw_pin_resultado(ZPG_OCIOSO, 0, 0, &ev) == ZW_PIN_OCIOSO);
    /* erros: fecha (fica bloqueado) */
    CHECK(zw_pin_resultado(ZPG_IO, 0, 0, &ev) == ZW_PIN_REPETE);
    CHECK(zw_pin_resultado(ZPG_LEITURA, 0, 0, &ev) == ZW_PIN_REPETE);
    CHECK(zw_pin_resultado(ZPG_FECHA, 0, 0, &ev) == ZW_PIN_REPETE);
    CHECK(zw_pin_resultado(ZPG_GRAVAR, 0, 0, &ev) == ZW_PIN_REPETE);
    CHECK(zw_pin_resultado(ZPG_SEMESCRITA, 0, 0, &ev) == ZW_PIN_REPETE);
    /* troca falhou na gravacao: volta ao inicio? nao: so OK ou cancelar saem da tela de PIN */
    CHECK(zw_pin_resultado(ZPG_GRAVAR, 1, 0, &ev) == ZW_PIN_REPETE);
    CHECK(zw_pin_resultado(99, 0, 0, &ev) == ZW_PIN_REPETE);
    CHECK(zw_pin_resultado(-1, 0, 0, &ev) == ZW_PIN_REPETE);
}

static void t_pin_pede(void)
{
    ze_tipo ev = (ze_tipo)-1;
    /* tela de PIN pedida da trancada: ESC desiste (volta a trancada), parado vira TICK, PIN certo abre */
    CHECK(zw_pin_resultado(ZPG_CANCEL, 0, 1, &ev) == ZW_PIN_EVENTO && ev == ZV_PIN_DESISTE);
    CHECK(zw_pin_resultado(ZPG_OCIOSO, 0, 1, &ev) == ZW_PIN_OCIOSO);
    CHECK(zw_pin_resultado(ZPG_OK, 0, 1, &ev) == ZW_PIN_EVENTO && ev == ZV_PIN_OK);
    CHECK(zw_pin_resultado(ZPG_INTERROMPIDO, 0, 1, &ev) == ZW_PIN_POWER);
    CHECK(zw_pin_resultado(ZPG_LEITURA, 0, 1, &ev) == ZW_PIN_REPETE);
}

static void t_pin_plano(void)
{
    zestado e;
    zw_pin_plano p;
    ze_init(&e, 5, 0);
    zw_pin_plano_de(&e, 0, &p);                 /* boot: cria se nao houver PIN; ESC nao sai */
    CHECK(p.troca == 0 && p.pode_criar == 1 && p.esc_sai == 0 && p.ocioso_s == 300 && p.pede == 0);
    zw_pin_plano_de(&e, 1, &p);                 /* depois do 1o PIN: nunca cria */
    CHECK(p.pode_criar == 0);
    ze_ajusta(&e, 0, 0);
    zw_pin_plano_de(&e, 1, &p);
    CHECK(p.ocioso_s == 0);                     /* 0 = nunca apaga */
    ze_ajusta(&e, 0, 1);
    zw_pin_plano_de(&e, 1, &p);
    CHECK(p.ocioso_s == 300);                   /* tela_ligada: 0 vale 5 min */
    ze_evento(&e, ZV_PIN_OK, 0);
    ze_evento(&e, ZV_TICK, 300000);             /* trancou */
    ze_evento(&e, ZV_BOTAO_TERMINAL, 300001);
    zw_pin_plano_de(&e, 1, &p);
    CHECK(p.pede == 1 && p.esc_sai == 1 && p.ocioso_s == 30 && p.troca == 0 && p.pode_criar == 0);
    /* pin-reset (rm do PIN + S90zwatcher restart): o zwatcher novo ainda nao desbloqueou e oferece CRIAR,
     * tambem pela tela trancada (tela_ligada: o PIN do boot parado tranca antes de alguem criar) */
    ze_init(&e, 5, 0);
    ze_ajusta(&e, 5, 1);
    zw_pin_plano_de(&e, 0, &p);
    CHECK(p.pode_criar == 1 && p.troca == 0);
    ze_evento(&e, ZV_TICK, 300000);
    ze_evento(&e, ZV_BOTAO_CONFIG, 300001);
    zw_pin_plano_de(&e, 0, &p);
    CHECK(p.pede == 1 && p.pode_criar == 1);
}

static void t_rssi(void)
{
    CHECK(zw_barras_rssi(-40) == 4);
    CHECK(zw_barras_rssi(-55) == 4);
    CHECK(zw_barras_rssi(-56) == 3);
    CHECK(zw_barras_rssi(-67) == 3);
    CHECK(zw_barras_rssi(-68) == 2);
    CHECK(zw_barras_rssi(-75) == 2);
    CHECK(zw_barras_rssi(-76) == 1);
    CHECK(zw_barras_rssi(-120) == 1);
    CHECK(zw_barras_rssi(0) == -1);
    CHECK(zw_barras_rssi(5) == -1);
}

static void t_extra(void)
{
    zhome_extra x;
    memset(&x, 0x55, sizeof x);
    x.ligado_s = 77;
    CHECK(zw_extra_parse("bt=1 wifi=3 ts=0\n", &x) == 0);
    CHECK(x.bt == 1 && x.wifi == 3 && x.tailnet == 0);
    CHECK(x.ligado_s == 77);   /* so os tres campos */
    CHECK(zw_extra_parse("ts=1 bt=0 wifi=0", &x) == 0);
    CHECK(x.bt == 0 && x.wifi == 0 && x.tailnet == 1);
    /* ausente ou fora da faixa = -1 */
    CHECK(zw_extra_parse("bt=1", &x) == 0);
    CHECK(x.bt == 1 && x.wifi == -1 && x.tailnet == -1);
    CHECK(zw_extra_parse("bt=7 wifi=9 ts=-3", &x) == 0);
    CHECK(x.bt == -1 && x.wifi == -1 && x.tailnet == -1);
    CHECK(zw_extra_parse("bt=1x wifi= ts=", &x) == 0);
    CHECK(x.bt == -1 && x.wifi == -1 && x.tailnet == -1);
    CHECK(zw_extra_parse("wifi=-1 bt=-1 ts=1", &x) == 0);
    CHECK(x.bt == -1 && x.wifi == -1 && x.tailnet == 1);
    /* rssi (coletor) vira barras; wifi=0 = desconectado */
    CHECK(zw_extra_parse("bt=1 rssi=-60 ts=1", &x) == 0);
    CHECK(x.wifi == 3);
    CHECK(zw_extra_parse("bt=1 rssi=-80 ts=1", &x) == 0 && x.wifi == 1);
    CHECK(zw_extra_parse("bt=1 rssi=0 ts=1", &x) == 0 && x.wifi == -1);
    CHECK(zw_extra_parse("bt=1 rssi=x ts=1", &x) == 0 && x.wifi == -1);
    CHECK(zw_extra_parse("bt=1 rssi= ts=1", &x) == 0 && x.wifi == -1);
    CHECK(zw_extra_parse("bt=1 wifi=0 ts=1", &x) == 0 && x.wifi == 0);
    /* lixo: tudo sem dado, devolve -1 */
    x.bt = 1;
    CHECK(zw_extra_parse("", &x) == -1);
    CHECK(x.bt == -1 && x.wifi == -1 && x.tailnet == -1);
    CHECK(zw_extra_parse("qualquer coisa", &x) == -1);
    CHECK(zw_extra_parse(NULL, &x) == -1);
    /* linha enorme nao estoura */
    {
        char big[4096];
        memset(big, 'a', sizeof big - 1);
        big[sizeof big - 1] = 0;
        memcpy(big, "bt=1 ", 5);
        CHECK(zw_extra_parse(big, &x) == 0 && x.bt == 1);
    }
}

static void t_intervalos(void)
{
    CHECK(zw_intervalo_coleta(ZE_INICIO) == 2000);
    CHECK(zw_intervalo_coleta(ZE_APAGADO) == 60000);
    CHECK(zw_intervalo_coleta(ZE_BLOQUEADO) == 15000);
    CHECK(zw_intervalo_coleta(ZE_TERMINAL) == 15000);
    CHECK(zw_intervalo_coleta(ZE_CONFIG) == 15000);
    CHECK(zw_intervalo_extra(ZE_INICIO) == 30000);
    CHECK(zw_intervalo_extra(ZE_APAGADO) == 0);
    CHECK(zw_intervalo_extra(ZE_TERMINAL) == 0);
    CHECK(zw_intervalo_extra(ZE_BLOQUEADO) == 0);
    CHECK(zw_intervalo_coleta(ZE_TRANCADO) == 2000);   /* trancada: medidores continuam atualizando */
    CHECK(zw_intervalo_extra(ZE_TRANCADO) == 30000);
}

static void t_brilho(void)
{
    CHECK(zw_brilho_acende(150, 255) == 150);
    CHECK(zw_brilho_acende(40, 255) == 40);
    CHECK(zw_brilho_acende(255, 255) == 255);
    CHECK(zw_brilho_acende(0, 255) == 150);     /* caiu com a tela apagada: nunca volta escuro */
    CHECK(zw_brilho_acende(-1, 255) == 150);
    CHECK(zw_brilho_acende(300, 255) == 150);
    CHECK(zw_brilho_acende(0, 100) == 100);
    CHECK(zw_brilho_acende(0, 0) == 150);
    CHECK(zw_brilho_acende(0, -1) == 150);
}

static void t_titulo(void)
{
    CHECK(zw_alerta_titulo(ZI_BATERIA) && strstr(zw_alerta_titulo(ZI_BATERIA), "Bateria"));
    CHECK(zw_alerta_titulo(ZI_TEMP) && strstr(zw_alerta_titulo(ZI_TEMP), "quente"));
    CHECK(zw_alerta_titulo(ZI_DISCO) && strstr(zw_alerta_titulo(ZI_DISCO), "Disco"));
    CHECK(zw_alerta_titulo(-1) == NULL);
    CHECK(zw_alerta_titulo(ZI_CPU) == NULL);
    CHECK(zw_alerta_titulo(99) == NULL);
}

static void t_tela_min(void)
{
    char p[512];
    snprintf(p, sizeof p, "%s/nao_existe.conf", dir);
    CHECK(zw_tela_min(p) == 5);
    CHECK(tm_de("tela_min=1\n") == 1);
    CHECK(tm_de("tela_min=0\n") == 0);
    CHECK(tm_de("tela_min=120\n") == 120);
    CHECK(tm_de("tela_min=121\n") == 5);
    CHECK(tm_de("tela_min=-1\n") == 5);
    CHECK(tm_de("tela_min=abc\n") == 5);
    CHECK(tm_de("tela_min=\n") == 5);
    CHECK(tm_de("tela_min= 7 \n") == 7);
    CHECK(tm_de("# tela_min=9\n") == 5);
    CHECK(tm_de("tela_min=3\ntela_min=8\n") == 8);
    CHECK(tm_de("cpu_perigo=90\n") == 5);
    CHECK(tm_de("tela_min=0007\n") == 5);   /* mais de 3 digitos */
}

static int tl_de(const char *txt)
{
    char p[512];
    escreve("zw.conf", txt);
    snprintf(p, sizeof p, "%s/zw.conf", dir);
    return zw_tela_ligada(p);
}

static void t_tela_ligada(void)
{
    char p[512], b[512];
    FILE *f;
    size_t k;
    snprintf(p, sizeof p, "%s/nao_existe.conf", dir);
    CHECK(zw_tela_ligada(p) == 0);
    CHECK(tl_de("tela_ligada=1\n") == 1);
    CHECK(tl_de("tela_ligada=0\n") == 0);
    CHECK(tl_de("tela_ligada= 1 \n") == 1);
    CHECK(tl_de("tela_ligada=2\n") == 0);
    CHECK(tl_de("tela_ligada=01\n") == 0);
    CHECK(tl_de("tela_ligada=sim\n") == 0);
    CHECK(tl_de("tela_ligada=1x\n") == 0);
    CHECK(tl_de("tela_ligada=10\n") == 0);
    CHECK(tl_de("tela_ligada=\n") == 0);
    CHECK(tl_de("# tela_ligada=1\n") == 0);
    CHECK(tl_de("tela_ligada=1\ntela_ligada=0\n") == 0);
    CHECK(tl_de("tela_ligada=0\ntela_ligada=1\n") == 1);
    /* gravacao: preserva linhas e comentarios, troca a chave e acrescenta se faltar */
    escreve("zw.conf", "# limiares\ncpu_perigo=90\ntela_min=7\n");
    snprintf(p, sizeof p, "%s/zw.conf", dir);
    CHECK(zw_grava_tela_ligada(p, 1) == 0);
    CHECK(zw_tela_ligada(p) == 1 && zw_tela_min(p) == 7);
    CHECK(zw_grava_tela_ligada(p, 0) == 0);
    f = fopen(p, "r");
    k = f ? fread(b, 1, sizeof b - 1, f) : 0;
    if (f) fclose(f);
    b[k] = 0;
    CHECK(strcmp(b, "# limiares\ncpu_perigo=90\ntela_min=7\ntela_ligada=0\n") == 0);
    snprintf(p, sizeof p, "%s/sem_dir/zw.conf", dir);
    CHECK(zw_grava_tela_ligada(p, 1) != 0);     /* falha devolve erro (a Config mostra) */
}

static void t_hora(void)
{
    CHECK(zw_hora_ok(2026) == 1);
    CHECK(zw_hora_ok(2025) == 1);
    CHECK(zw_hora_ok(2024) == 0);
    CHECK(zw_hora_ok(1970) == 0);
}

int main(int argc, char **argv)
{
    dir = argc > 1 ? argv[1] : "/tmp";
    t_terminal();
    t_pin();
    t_pin_pede();
    t_pin_plano();
    t_rssi();
    t_extra();
    t_intervalos();
    t_brilho();
    t_titulo();
    t_tela_min();
    t_tela_ligada();
    t_hora();
    if (falhas) { fprintf(stderr, "test_zwpuro: %d falha(s)\n", falhas); return 1; }
    printf("test_zwpuro: ok\n");
    return 0;
}
