/* Parte pura do zver. Ver zvermodelo.h. Sem malloc fora do zvm_buf. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zvermodelo.h"

void zvm_buf_add(zvm_buf *b, const void *s, size_t n)
{
    if (b->falhou || n == 0) return;
    if (b->n + n > b->cap) {
        size_t cap = b->cap ? b->cap : 256;
        char *p;
        while (cap < b->n + n) cap *= 2;
        p = realloc(b->p, cap);
        if (!p) {
            b->falhou = 1;
            return;
        }
        b->p = p;
        b->cap = cap;
    }
    memcpy(b->p + b->n, s, n);
    b->n += n;
}

void zvm_buf_str(zvm_buf *b, const char *s)
{
    zvm_buf_add(b, s, strlen(s));
}

void zvm_buf_libera(zvm_buf *b)
{
    free(b->p);
    b->p = NULL;
    b->n = b->cap = 0;
    b->falhou = 0;
}

/* Decodifica UTF-8 estrito (sem overlong, sem surrogate, ate U+10FFFF). Devolve bytes lidos ou 0. */
static size_t decodifica(const unsigned char *s, size_t n, size_t i, unsigned long *cp)
{
    unsigned char b0 = s[i];
    size_t k, len;
    unsigned long v;

    if (b0 < 0x80) {
        *cp = b0;
        return 1;
    }
    if (b0 >= 0xc2 && b0 <= 0xdf) {
        len = 2;
        v = b0 & 0x1f;
    } else if (b0 >= 0xe0 && b0 <= 0xef) {
        len = 3;
        v = b0 & 0x0f;
    } else if (b0 >= 0xf0 && b0 <= 0xf4) {
        len = 4;
        v = b0 & 0x07;
    } else {
        return 0;
    }
    if (i + len > n) return 0;
    for (k = 1; k < len; k++) {
        unsigned char c = s[i + k];
        if ((c & 0xc0) != 0x80) return 0;
        v = (v << 6) | (c & 0x3f);
    }
    if ((len == 3 && (v < 0x800 || (v >= 0xd800 && v <= 0xdfff))) ||
        (len == 4 && (v < 0x10000 || v > 0x10ffff)))
        return 0;
    *cp = v;
    return len;
}

/* Faixas de combinantes (largura 0) e de caracteres largos (largura 2). Tabela pequena e fechada. */
struct faixa { unsigned long ini, fim; };

static const struct faixa COMBINANTES[] = {
    {0x0300, 0x036f}, {0x0483, 0x0489}, {0x0591, 0x05bd}, {0x0610, 0x061a}, {0x064b, 0x065f},
    {0x200b, 0x200f}, {0x20d0, 0x20ff}, {0xfe00, 0xfe0f}, {0xfe20, 0xfe2f}, {0xe0100, 0xe01ef},
};

static const struct faixa LARGOS[] = {
    {0x1100, 0x115f}, {0x2e80, 0x303e}, {0x3041, 0x33ff}, {0x3400, 0x4dbf}, {0x4e00, 0x9fff},
    {0xa000, 0xa4cf}, {0xac00, 0xd7a3}, {0xf900, 0xfaff}, {0xfe30, 0xfe4f}, {0xff00, 0xff60},
    {0xffe0, 0xffe6}, {0x1f300, 0x1f64f}, {0x1f900, 0x1f9ff}, {0x20000, 0x3fffd},
};

static int na_faixa(const struct faixa *t, size_t m, unsigned long cp)
{
    size_t k;
    for (k = 0; k < m; k++)
        if (cp >= t[k].ini && cp <= t[k].fim) return 1;
    return 0;
}

static size_t largura_cp(unsigned long cp)
{
    if (na_faixa(COMBINANTES, sizeof COMBINANTES / sizeof *COMBINANTES, cp)) return 0;
    if (na_faixa(LARGOS, sizeof LARGOS / sizeof *LARGOS, cp)) return 2;
    return 1;
}

size_t zvm_char(const unsigned char *s, size_t n, size_t i, char out[4], size_t *nout, size_t *cols)
{
    unsigned long cp = 0;
    size_t used;

    if (s[i] == '\t') {
        memset(out, ' ', 4);
        *nout = 4;
        *cols = 4;
        return 1;
    }
    if (s[i] < 0x20 || s[i] == 0x7f) {
        out[0] = '^';
        out[1] = s[i] == 0x7f ? '?' : (char)(s[i] + 0x40);
        *nout = 2;
        *cols = 2;
        return 1;
    }
    used = decodifica(s, n, i, &cp);
    if (used == 0) {
        out[0] = '?';
        *nout = 1;
        *cols = 1;
        return 1;
    }
    if (cp >= 0x80 && cp <= 0x9f) {          /* C1: controle, nao vai cru */
        out[0] = '?';
        *nout = 1;
        *cols = 1;
        return used;
    }
    memcpy(out, s + i, used);
    *nout = used;
    *cols = largura_cp(cp);
    return used;
}

size_t zvm_quebra(const unsigned char *s, size_t n, size_t ini, size_t largura, size_t *colunas)
{
    size_t i = ini, usado = 0;
    if (largura < 1) largura = 1;
    *colunas = 0;
    if (ini >= n) return n;
    while (i < n) {
        char out[4];
        size_t nout, c, bytes = zvm_char(s, n, i, out, &nout, &c);
        if (usado > 0 && usado + c > largura) break;
        usado += c;
        i += bytes;
    }
    *colunas = usado;
    return i;
}

int zvm_cor(zhl_classe c)
{
    switch (c) {
    case ZHL_PALAVRA: return 141;
    case ZHL_STRING: return 150;
    case ZHL_NUMERO: return 215;
    case ZHL_COMENTARIO: return 244;
    case ZHL_DEFINICAO: return 117;
    case ZHL_DECORADOR: return 179;
    case ZHL_CONSTANTE: return 215;
    default: return -1;
    }
}

/* Classe do byte pos: avanca o cursor sobre spans ja passados. */
static zhl_classe classe_em(const zhl_span *sp, size_t nsp, size_t *cur, size_t pos)
{
    while (*cur < nsp && sp[*cur].fim <= pos) (*cur)++;
    if (*cur < nsp && sp[*cur].ini <= pos) return sp[*cur].classe;
    return ZHL_TEXTO;
}

void zvm_pinta(zvm_buf *b, const unsigned char *s, size_t n, size_t ini, size_t fim,
               const zhl_span *sp, size_t nsp, size_t *cur)
{
    size_t i = ini;
    int atual = -1;

    while (i < fim && i < n) {
        char out[4];
        size_t nout, c;
        int cor = zvm_cor(classe_em(sp, nsp, cur, i));
        size_t bytes = zvm_char(s, n, i, out, &nout, &c);
        if (cor != atual) {
            char sgr[24];
            if (cor < 0) {
                zvm_buf_str(b, "\x1b[0m");
            } else {
                snprintf(sgr, sizeof sgr, "\x1b[38;5;%dm", cor);
                zvm_buf_str(b, sgr);
            }
            atual = cor;
        }
        zvm_buf_add(b, out, nout);
        i += bytes;
    }
    if (atual >= 0) zvm_buf_str(b, "\x1b[0m");
}

size_t zvm_busca(const unsigned char *s, size_t n, size_t de, const char *agulha, size_t m)
{
    size_t i;
    if (m == 0) return de <= n ? de : ZVM_NAO;
    if (m > n) return ZVM_NAO;
    for (i = de; i + m <= n; i++) {
        if (s[i] == (unsigned char)agulha[0] && memcmp(s + i, agulha, m) == 0) return i;
    }
    return ZVM_NAO;
}

size_t zvm_barra(zvm_buf *b, const char *arq, size_t x, size_t y, const char *lingua, size_t colunas)
{
    zvm_buf cheia = {0};
    size_t i = 0, usado = 0;
    char num[64];

    zvm_buf_str(&cheia, arq);
    zvm_buf_str(&cheia, "  linha ");
    snprintf(num, sizeof num, "%zu/%zu", x, y);
    zvm_buf_str(&cheia, num);
    zvm_buf_str(&cheia, "  ");
    zvm_buf_str(&cheia, lingua);

    while (i < cheia.n) {
        char out[4];
        size_t nout, c, bytes = zvm_char((const unsigned char *)cheia.p, cheia.n, i, out, &nout, &c);
        if (usado + c > colunas) break;
        zvm_buf_add(b, out, nout);
        usado += c;
        i += bytes;
    }
    zvm_buf_libera(&cheia);
    return usado;
}

const char *zvm_nome_lingua(zhl_lang l)
{
    switch (l) {
    case ZHL_PY: return "python";
    case ZHL_JS: return "javascript";
    case ZHL_TS: return "typescript";
    default: return "texto";
    }
}

size_t zvm_digitos(size_t v)
{
    size_t d = 1;
    while (v >= 10) {
        v /= 10;
        d++;
    }
    return d;
}
