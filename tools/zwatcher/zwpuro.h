#ifndef ZWPURO_H
#define ZWPURO_H

/* Decisoes puras do zwatcher (sem E/S): traducao dos bytes do zterm e dos resultados da tela de PIN em eventos
 * da maquina (zestado), barras do Wi-Fi, leitura da linha do coletor, intervalos de coleta, brilho a restaurar,
 * titulo do alerta e tela_min do /etc/zwatcher.conf. Testadas no servidor (test/test_zwpuro.c). */

#include "zestado.h"
#include "zhome.h"
#include "zwconf.h"   /* zw_tela_min, zw_tela_ligada */

/* byte do zterm (zfilho.h) -> evento: 'o' TERM_OCULTO, 'v' e 'x' VOLTAR (x = nao mostrou: volta ao inicio sem
 * matar a sessao), 'a' TERM_ATIVIDADE. Outro byte: -1 (ignorado). EOF do pipe e TERM_SAIDA (fora daqui). */
int zw_evt_terminal(int byte);

/* resultado de zpingate (ZPG_*) -> o que o zwatcher faz. pede = tela de PIN pedida da trancada (ze_pede >= 0).
 * ZW_PIN_EVENTO: mande *ev (PIN_OK; TROCA_CANCELADA so em modo troca; PIN_DESISTE no ESC com pede).
 * ZW_PIN_POWER: tela interrompida pelo event1: leia o Power e volte a pedir.
 * ZW_PIN_OCIOSO: sem toque por tela_min: mande ZV_TICK (a maquina apaga).
 * ZW_PIN_REPETE: fica bloqueado e pede de novo (erro: nunca abre nada). */
enum { ZW_PIN_EVENTO, ZW_PIN_POWER, ZW_PIN_OCIOSO, ZW_PIN_REPETE };
int zw_pin_resultado(int res, int troca, int pede, ze_tipo *ev);

/* como abrir a tela de PIN no estado atual: troca (modo trocar), pede (pedida da trancada), pode_criar (troca, ou
 * antes do 1o PIN certo), esc_sai (troca ou pede) e ocioso_s (ze_prazo_ocioso; pede = 30 s). */
typedef struct { int troca, pede, pode_criar, esc_sai, ocioso_s; } zw_pin_plano;
void zw_pin_plano_de(const zestado *e, int ja_desbloqueou, zw_pin_plano *p);

/* RSSI (dBm) -> barras 1..4 (>= -55: 4, >= -67: 3, >= -75: 2, senao 1); 0 dBm ou positivo = sem dado (-1) */
int zw_barras_rssi(int rssi);

/* linha do coletor: "bt=N wifi=N ts=N" ou "rssi=-NN" no lugar de wifi (vira barras) (ordem livre; chave ausente ou valor fora da faixa = -1).
 * bt -1..1, wifi -1..4 (barras), ts -1..1. Preenche so esses tres campos. 0 = linha lida; -1 = lixo. */
int zw_extra_parse(const char *linha, zhome_extra *x);

/* intervalo de coleta (ms) por estado: INICIO e TRANCADO 2000 (medidores na tela), APAGADO 60000, resto 15000 */
long long zw_intervalo_coleta(ze_estado e);
/* intervalo dos dados extras (BT, Wi-Fi, tailnet): so com a tela inicial (trancada ou nao); 30000 ms. Outros: 0 */
long long zw_intervalo_extra(ze_estado e);

/* brilho ao acender: o guardado se 1..max; senao 150 limitado a max (max <= 0: 150) */
int zw_brilho_acende(int guardado, int max);

/* titulo do alerta (ZI_BATERIA, ZI_TEMP, ZI_DISCO); NULL para -1 ou outro item */
const char *zw_alerta_titulo(int item);

/* relogio confiavel: ano >= 2025 (o aparelho liga em 1970/2000 sem rede) */
int zw_hora_ok(int ano);

#endif
