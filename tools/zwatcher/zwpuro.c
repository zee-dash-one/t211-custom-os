/* zwpuro: ver zwpuro.h. Sem E/S (a leitura do zwatcher.conf fica em zwconf). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zwpuro.h"
#include "zpingate.h"

int zw_evt_terminal(int byte)
{
    switch (byte) {
    case 'o': return ZV_TERM_OCULTO;
    case 'v': return ZV_VOLTAR;
    case 'x': return ZV_VOLTAR;   /* nao mostrou: volta ao inicio sem matar a sessao */
    case 'a': return ZV_TERM_ATIVIDADE;
    default: return -1;
    }
}

int zw_pin_resultado(int res, int troca, int pede, ze_tipo *ev)
{
    switch (res) {
    case ZPG_OK:
        *ev = ZV_PIN_OK;
        return ZW_PIN_EVENTO;
    case ZPG_CANCEL:
        if (pede) {                         /* PIN pedido da trancada: ESC volta a ela */
            *ev = ZV_PIN_DESISTE;
            return ZW_PIN_EVENTO;
        }
        if (!troca) return ZW_PIN_REPETE;   /* nada atras do bloqueio */
        *ev = ZV_TROCA_CANCELADA;
        return ZW_PIN_EVENTO;
    case ZPG_INTERROMPIDO: return ZW_PIN_POWER;
    case ZPG_OCIOSO: return ZW_PIN_OCIOSO;
    default: return ZW_PIN_REPETE;
    }
}

int zw_barras_rssi(int rssi)
{
    if (rssi >= 0) return -1;
    if (rssi >= -55) return 4;
    if (rssi >= -67) return 3;
    if (rssi >= -75) return 2;
    return 1;
}

/* valor inteiro pequeno com sinal opcional, terminado em espaco/fim; fora de [lo,hi] = -1 */
static int valor(const char *s, int lo, int hi)
{
    int neg = 0, n = 0, d = 0;
    if (*s == '-') { neg = 1; s++; }
    while (*s >= '0' && *s <= '9' && d < 3) { n = n * 10 + (*s - '0'); s++; d++; }
    if (d == 0 || (*s && *s != ' ' && *s != '\n' && *s != '\t' && *s != '\r')) return -1;
    if (neg) n = -n;
    return (n < lo || n > hi) ? -1 : n;
}

int zw_extra_parse(const char *linha, zhome_extra *x)
{
    const char *p;
    int achou = 0;
    x->bt = x->wifi = x->tailnet = -1;
    if (!linha) return -1;
    for (p = linha; *p; p++) {
        if (p != linha && p[-1] != ' ' && p[-1] != '\t') continue;
        if (!strncmp(p, "bt=", 3)) { x->bt = valor(p + 3, -1, 1); achou = 1; }
        else if (!strncmp(p, "wifi=", 5)) { x->wifi = valor(p + 5, -1, 4); achou = 1; }
        else if (!strncmp(p, "rssi=", 5)) {
            int r = valor(p + 5, -150, 0);   /* -1 = sem dado (tambem -1 dBm, que nao existe na pratica) */
            x->wifi = r == -1 ? -1 : zw_barras_rssi(r);
            achou = 1;
        }
        else if (!strncmp(p, "ts=", 3)) { x->tailnet = valor(p + 3, -1, 1); achou = 1; }
    }
    return achou ? 0 : -1;
}

void zw_pin_plano_de(const zestado *e, int ja_desbloqueou, zw_pin_plano *p)
{
    p->troca = ze_troca(e) ? 1 : 0;
    p->pede = ze_pede(e) >= 0;
    p->pode_criar = p->troca || !ja_desbloqueou;
    p->esc_sai = p->troca || p->pede;
    p->ocioso_s = (int)(ze_prazo_ocioso(e) / 1000);
}

long long zw_intervalo_coleta(ze_estado e)
{
    if (e == ZE_INICIO || e == ZE_TRANCADO) return 2000;
    if (e == ZE_APAGADO) return 60000;
    return 15000;
}

long long zw_intervalo_extra(ze_estado e)
{
    return (e == ZE_INICIO || e == ZE_TRANCADO) ? 30000 : 0;
}

int zw_brilho_acende(int guardado, int max)
{
    if (max <= 0) return guardado >= 1 && guardado <= 255 ? guardado : 150;
    if (guardado >= 1 && guardado <= max) return guardado;
    return 150 < max ? 150 : max;
}

const char *zw_alerta_titulo(int item)
{
    switch (item) {
    case ZI_BATERIA: return "Bateria baixa sem carregador";
    case ZI_TEMP: return "Bateria quente";
    case ZI_DISCO: return "Disco quase cheio";
    default: return NULL;
    }
}

int zw_hora_ok(int ano)
{
    return ano >= 2025;
}
