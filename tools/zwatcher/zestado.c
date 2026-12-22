/* Maquina de estados da tela: ver zestado.h. Sem E/S: so memoria e aritmetica de tempo. */
#include <string.h>
#include "zestado.h"

#define DESLIGA_MS 2000LL
#define PRAZO_MS 2000LL
#define MIN_MS 60000LL
#define PEDE_MS 30000LL   /* tela de PIN pedida da trancada: parada tanto volta a trancada */

static ze_acoes nada(void)
{
    ze_acoes r;
    r.n = 0;
    return r;
}

static void add(ze_acoes *r, ze_acao a)
{
    if (r->n < ZE_MAX_ACOES)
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

/* entra direto numa tela (sem filho para esperar). Apagar e trancar zeram o modo troca; sair da tela de PIN
 * zera o destino guardado. */
static ze_acoes entra(zestado *e, ze_estado alvo)
{
    ze_acoes r = nada();
    muda(e, alvo);
    if (alvo != ZE_BLOQUEADO)
        e->pede = -1;
    if (alvo == ZE_TRANCADO) {
        e->troca = 0;
        add(&r, ZW_DESENHA_TRANCADO);
    } else if (alvo == ZE_INICIO) {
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
    if (alvo == ZE_INICIO || alvo == ZE_BLOQUEADO || alvo == ZE_TRANCADO)   /* tela nova: o ocioso recomeca */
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
    e->pede = -1;
    e->ultimo = ms;
    add(&r, ZW_DESENHA_BLOQUEIO);
    add(&r, ZW_ACENDE);
    return r;
}

ze_ms ze_prazo_ocioso(const zestado *e)
{
    int min = e->tela_min;
    if (e->estado == ZE_APAGADO || e->estado == ZE_CONFIG)   /* CONFIG: o zcfg sai sozinho */
        return 0;
    if (e->estado == ZE_BLOQUEADO && e->pede >= 0)
        return PEDE_MS;
    if (e->estado == ZE_TRANCADO && e->tela_ligada)          /* trancada nunca apaga sozinha */
        return 0;
    if (e->tela_ligada && min == 0)
        min = 5;
    return (ze_ms)min * MIN_MS;
}

/* Power apertado segura o ocioso. */
static int ociosa(const zestado *e, ze_ms ms)
{
    ze_ms prazo = ze_prazo_ocioso(e);
    return prazo > 0 && !e->apertado && ms - e->ultimo >= prazo;
}

/* para onde o ocioso leva: com tela_ligada tranca (a tela de PIN pedida volta a trancada); sem, apaga */
static ze_estado destino_ocioso(const zestado *e)
{
    if (e->estado == ZE_BLOQUEADO && e->pede >= 0)
        return ZE_TRANCADO;
    return e->tela_ligada ? ZE_TRANCADO : ZE_APAGADO;
}

static int tela_min_valido(int t)
{
    return (t >= 0 && t <= 120) ? t : 5;
}

void ze_ajusta(zestado *e, int tela_min, int tela_ligada)
{
    e->tela_min = tela_min_valido(tela_min);
    e->tela_ligada = tela_ligada == 1;
}

/* TRANCADO: TERMINAL ou CONFIG levam a tela de PIN com o destino guardado */
static ze_acoes pede_pin(zestado *e, ze_estado destino, ze_ms ms)
{
    ze_acoes r = entra(e, ZE_BLOQUEADO);
    e->pede = destino;
    e->ultimo = ms;
    return r;
}

/* entra no terminal (mostra o vivo ou abre um novo) */
static ze_acoes abre_terminal(zestado *e, ze_ms ms)
{
    ze_acoes r = nada();
    e->ultimo = ms;
    muda(e, ZE_TERMINAL);
    if (e->terminal_vivo) {
        add(&r, ZW_MOSTRA_TERMINAL);
    } else {
        e->terminal_vivo = 1;
        add(&r, ZW_ABRE_TERMINAL);
    }
    return r;
}

static ze_acoes abre_config(zestado *e, ze_ms ms)
{
    ze_acoes r = nada();
    e->ultimo = ms;
    muda(e, ZE_CONFIG);
    e->config_viva = 1;
    add(&r, ZW_ABRE_CONFIG);
    return r;
}

ze_acoes ze_init(zestado *e, int tela_min, ze_ms ms)
{
    ze_acoes r = nada();
    memset(e, 0, sizeof *e);
    e->tela_min = tela_min_valido(tela_min);
    e->tela_ligada = 0;
    e->pede = -1;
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
    case ZV_BOTAO_CONFIG:
        if (e->espera || e->ignora)
            break;
        if (e->estado == ZE_TRANCADO)
            r = pede_pin(e, t == ZV_BOTAO_TERMINAL ? ZE_TERMINAL : ZE_CONFIG, ms);
        else if (e->estado == ZE_INICIO)
            r = t == ZV_BOTAO_TERMINAL ? abre_terminal(e, ms) : abre_config(e, ms);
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
        if (!e->espera && ociosa(e, ms)) {   /* esperando o filho: o destino ja foi escolhido (Power) */
            ze_estado alvo = destino_ocioso(e);
            if (alvo == ZE_TRANCADO && e->estado != ZE_TERMINAL)
                e->ultimo = ms;
            r = vai(e, alvo, ms);
        }
        break;

    case ZV_PIN_OK:
        if (e->estado != ZE_BLOQUEADO || e->espera)
            break;
        e->troca = 0;
        e->ultimo = ms;
        if (e->pede == ZE_TERMINAL) {
            e->pede = -1;
            r = abre_terminal(e, ms);
        } else if (e->pede == ZE_CONFIG) {
            e->pede = -1;
            r = abre_config(e, ms);
        } else {
            r = entra(e, ZE_INICIO);
        }
        break;

    case ZV_PIN_DESISTE:
        if (e->estado != ZE_BLOQUEADO || e->pede < 0 || e->espera)
            break;
        e->ultimo = ms;
        r = entra(e, ZE_TRANCADO);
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

int ze_pede(const zestado *e)
{
    return e->pede;
}
