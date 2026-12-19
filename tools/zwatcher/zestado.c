/* Maquina de estados da tela: ver zestado.h. Sem E/S: so memoria e aritmetica de tempo. */
#include <string.h>
#include "zestado.h"

#define DESLIGA_MS 2000LL
#define PRAZO_MS 2000LL
#define MIN_MS 60000LL

static ze_acoes nada(void)
{
    ze_acoes r;
    r.n = 0;
    return r;
}

static void add(ze_acoes *r, ze_acao a)
{
    r->a[r->n++] = a;
}

static void concat(ze_acoes *dst, ze_acoes src)
{
    int i;
    for (i = 0; i < src.n; i++)
        add(dst, src.a[i]);
}

/* troca o estado; toque em curso vira ignorado ate soltar */
static void muda(zestado *e, ze_estado novo)
{
    e->estado = novo;
    if (e->dedo)
        e->ignora = 1;
}

/* entra direto numa tela (sem filho para esperar). Apagar zera o modo troca. */
static ze_acoes entra(zestado *e, ze_estado alvo)
{
    ze_acoes r = nada();
    muda(e, alvo);
    if (alvo == ZE_INICIO) {
        add(&r, ZW_DESENHA_INICIO);
    } else if (alvo == ZE_BLOQUEADO) {
        add(&r, ZW_DESENHA_BLOQUEIO);
    } else if (alvo == ZE_APAGADO) {
        e->troca = 0;
        add(&r, ZW_APAGA);
    }
    return r;
}

/* titulo do alerta que ainda esta ativo (o mais recente, se houver mais de um) */
static int titulo_restante(const zestado *e)
{
    int i;
    if (e->alerta >= 0 && (e->latch & (1u << e->alerta)))
        return e->alerta;
    for (i = 0; i < 5; i++)
        if (e->latch & (1u << i))
            return i;
    return -1;
}

/* o filho saiu (confirmado ou morto): entra no destino guardado, e apresenta alerta pendente */
static ze_acoes chega(zestado *e, ze_ms ms, int morto)
{
    ze_estado alvo = e->destino;
    ze_acoes r;
    if (e->estado == ZE_CONFIG)
        e->config_viva = 0;
    if (e->estado == ZE_TERMINAL && morto)
        e->terminal_vivo = 0;
    e->espera = 0;
    if (alvo == ZE_INICIO || alvo == ZE_BLOQUEADO)   /* tela nova: o ocioso recomeca (troca de PIN incluida) */
        e->ultimo = ms;
    r = entra(e, alvo);
    if (e->pend) {
        e->pend = 0;
        if (alvo == ZE_APAGADO) {
            muda(e, ZE_BLOQUEADO);
            e->ultimo = ms;
            add(&r, ZW_DESENHA_BLOQUEIO);
            add(&r, ZW_ACENDE);
        }
        add(&r, ZW_VIBRA);
    }
    return r;
}

/* sai da tela atual rumo a alvo. Terminal e Config pedem o filho antes; o resto muda ja */
static ze_acoes vai(zestado *e, ze_estado alvo, ze_ms ms)
{
    ze_acoes r = nada();
    if (e->espera) {            /* ja esperando: so muda o destino */
        e->destino = alvo;
        return r;
    }
    if (e->estado == ZE_TERMINAL || e->estado == ZE_CONFIG) {
        e->espera = 1;
        e->espera_ms = ms;
        e->destino = alvo;
        if (e->dedo)
            e->ignora = 1;
        add(&r, e->estado == ZE_TERMINAL ? ZW_OCULTA_TERMINAL : ZW_MATA_CONFIG);
        return r;
    }
    return entra(e, alvo);
}

/* acende em BLOQUEADO: o quadro vai antes do acender (o fb guarda o ultimo quadro) */
static ze_acoes acende(zestado *e, ze_ms ms)
{
    ze_acoes r = nada();
    muda(e, ZE_BLOQUEADO);
    e->ultimo = ms;
    add(&r, ZW_DESENHA_BLOQUEIO);
    add(&r, ZW_ACENDE);
    return r;
}

/* CONFIG nao tem ocioso (o zcfg sai sozinho). Power apertado tambem segura o ocioso. */
static int ociosa(const zestado *e, ze_ms ms)
{
    return e->tela_min > 0 && !e->apertado && e->estado != ZE_APAGADO && e->estado != ZE_CONFIG
        && ms - e->ultimo >= e->tela_min * MIN_MS;
}

ze_acoes ze_init(zestado *e, int tela_min, ze_ms ms)
{
    ze_acoes r = nada();
    memset(e, 0, sizeof *e);
    e->tela_min = (tela_min >= 0 && tela_min <= 120) ? tela_min : 5;
    e->estado = ZE_BLOQUEADO;
    e->destino = ZE_INICIO;
    e->ultimo = ms;
    e->alerta = -1;
    add(&r, ZW_DESENHA_BLOQUEIO);
    return r;
}

ze_acoes ze_evento(zestado *e, ze_tipo t, ze_ms ms)
{
    ze_acoes r = nada();
    switch (t) {
    case ZV_TOQUE_DESCE:
        e->dedo = 1;
        if (!e->ignora && !e->espera && e->estado != ZE_APAGADO)
            e->ultimo = ms;
        break;

    case ZV_TOQUE_SOBE:
        e->dedo = 0;
        e->ignora = 0;
        break;

    case ZV_BOTAO_TERMINAL:
        if (e->estado != ZE_INICIO || e->espera || e->ignora)
            break;
        e->ultimo = ms;
        muda(e, ZE_TERMINAL);
        if (e->terminal_vivo) {
            add(&r, ZW_MOSTRA_TERMINAL);
        } else {
            e->terminal_vivo = 1;
            add(&r, ZW_ABRE_TERMINAL);
        }
        break;

    case ZV_BOTAO_CONFIG:
        if (e->estado != ZE_INICIO || e->espera || e->ignora)
            break;
        e->ultimo = ms;
        muda(e, ZE_CONFIG);
        e->config_viva = 1;
        add(&r, ZW_ABRE_CONFIG);
        break;

    case ZV_VOLTAR:
        if (e->espera)
            break;
        if (e->estado == ZE_TERMINAL || e->estado == ZE_CONFIG) {
            e->ultimo = ms;
            r = vai(e, ZE_INICIO, ms);
        } else if (e->estado == ZE_INICIO) {
            e->ultimo = ms;
        }
        break;

    case ZV_POWER_APERTA:
        if (!e->apertado) {
            e->apertado = 1;
            e->desligou = 0;
            e->power_ms = ms;
        }
        break;

    case ZV_POWER_SOLTA:
        if (!e->apertado)
            break;
        e->apertado = 0;
        if (e->desligou)
            break;
        if (ms - e->power_ms >= DESLIGA_MS) {
            e->desligou = 1;
            add(&r, ZW_DESLIGA);
            break;
        }
        if (e->estado == ZE_APAGADO)
            r = acende(e, ms);
        else
            r = vai(e, ZE_APAGADO, ms);
        break;

    case ZV_TICK:
        if (e->apertado && !e->desligou && ms - e->power_ms >= DESLIGA_MS) {
            e->desligou = 1;
            add(&r, ZW_DESLIGA);
            break;
        }
        if (e->espera && ms - e->espera_ms >= PRAZO_MS) {
            /* prazo estourado: mata o filho e considera saido */
            int morto_terminal = e->estado == ZE_TERMINAL;
            add(&r, morto_terminal ? ZW_MATA_TERMINAL : ZW_MATA_CONFIG);
            concat(&r, chega(e, ms, 1));
            break;
        }
        if (ociosa(e, ms))
            r = vai(e, ZE_APAGADO, ms);
        break;

    case ZV_PIN_OK:
        if (e->estado != ZE_BLOQUEADO || e->espera)
            break;
        e->troca = 0;
        e->ultimo = ms;
        r = entra(e, ZE_INICIO);
        break;

    case ZV_TROCA_CANCELADA:
        if (!e->troca || e->estado != ZE_BLOQUEADO || e->espera)
            break;
        e->troca = 0;
        e->ultimo = ms;
        r = entra(e, ZE_INICIO);
        break;

    case ZV_CFG_TROCA_PIN:
        if (e->estado != ZE_CONFIG || e->espera)
            break;
        e->troca = 1;
        r = vai(e, ZE_BLOQUEADO, ms);
        break;

    case ZV_TERM_ATIVIDADE:
        if (e->estado == ZE_TERMINAL)
            e->ultimo = ms;
        break;

    case ZV_TERM_SAIDA:
        e->terminal_vivo = 0;
        if (e->estado != ZE_TERMINAL)
            break;
        if (e->espera)
            r = chega(e, ms, 0);
        else
            r = entra(e, ZE_INICIO);
        break;

    case ZV_TERM_OCULTO:
        if (e->espera && e->estado == ZE_TERMINAL)
            r = chega(e, ms, 0);
        break;

    case ZV_CFG_SAIU:
        if (e->estado != ZE_CONFIG)
            break;
        if (e->espera) {
            r = chega(e, ms, 0);
        } else {
            e->config_viva = 0;
            e->ultimo = ms;
            r = entra(e, ZE_INICIO);
        }
        break;
    }
    return r;
}

ze_acoes ze_alerta(zestado *e, int item, zsys_nivel nivel, ze_ms ms)
{
    ze_acoes r = nada();
    unsigned bit;
    if (item != ZI_BATERIA && item != ZI_TEMP && item != ZI_DISCO)
        return r;
    bit = 1u << item;
    if (nivel == ZN_OK || nivel == ZN_ATENCAO) {
        e->pend &= ~bit;
        if (e->latch & bit) {
            e->latch &= ~bit;
            if (e->alerta == item)
                e->alerta = titulo_restante(e);
        }
        return r;
    }
    if (nivel != ZN_PERIGO || (e->latch & bit))
        return r;
    e->latch |= bit;
    e->alerta = item;
    if (e->espera) {            /* guarda; apresenta ao fim da espera */
        e->pend |= bit;
        return r;
    }
    if (e->estado == ZE_APAGADO) {
        r = acende(e, ms);
    }
    add(&r, ZW_VIBRA);
    return r;
}

ze_estado ze_atual(const zestado *e)
{
    return e->estado;
}

int ze_toque_ignorado(const zestado *e)
{
    return e->ignora;
}

int ze_alerta_titulo(const zestado *e)
{
    return e->alerta;
}

int ze_troca(const zestado *e)
{
    return e->troca;
}
