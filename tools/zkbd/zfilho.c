#include <string.h>
#include "zfilho.h"

void zf_init(zf_st *s)
{
    memset(s, 0, sizeof *s);
}

int zf_cmd(zf_st *s, int c)
{
    if (c == ZF_CMD_MOSTRA) return s->visivel ? 0 : ZF_A_MOSTRA;
    if (c == ZF_CMD_OCULTA) {
        int a = ZF_A_O;
        if (s->visivel) a |= ZF_A_OCULTA;
        s->visivel = 0;
        s->ignora = 0;
        return a;
    }
    return 0;
}

int zf_voltar(zf_st *s)
{
    if (!s->visivel) return 0;
    s->visivel = 0;
    s->ignora = 0;
    return ZF_A_OCULTA | ZF_A_V;
}

void zf_mostrou(zf_st *s, int dedo)
{
    s->visivel = 1;
    s->ignora = dedo ? 1 : 0;
}

void zf_falhou(zf_st *s)
{
    s->visivel = 0;
    s->ignora = 0;
}

int zf_toque_passa(zf_st *s, int down)
{
    if (!s->visivel) return 0;
    if (s->ignora) {
        if (down == 0) s->ignora = 0;   /* soltou o toque antigo: a partir daqui o toque e novo */
        return 0;
    }
    return 1;
}

int zf_atividade(zf_st *s, long long now_ms)
{
    if (!s->visivel) return 0;
    if (s->tem_ativ && now_ms - s->ult_ativ < ZF_ATIV_MS) return 0;
    s->tem_ativ = 1;
    s->ult_ativ = now_ms;
    return ZF_A_ATIV;
}

int zf_parse_fd(const char *s, int *fd)
{
    long v = 0;
    const char *p = s;
    if (!s || !*s) return 0;
    for (; *p; p++) {
        if (*p < '0' || *p > '9') return 0;
        v = v * 10 + (*p - '0');
        if (v > 1023) return 0;
    }
    if (v < 3) return 0;
    *fd = (int)v;
    return 1;
}

int zf_fds_distintos(int fd_cmd, int fd_evt)
{
    return fd_cmd >= 3 && fd_evt >= 3 && fd_cmd != fd_evt;
}
