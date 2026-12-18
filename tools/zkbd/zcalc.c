#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "zcalc.h"

#define MAXDEPTH 64

/* pct: 1 quando o ultimo operando de nivel superior terminou em % (regra de + e -). */
typedef struct {
    const char *p;
    double ans;
    int depth, pct, bad;
    char *err;
    size_t errsz;
} zp;

static void fail(zp *s, const char *msg)
{
    if (!s->bad && s->errsz)
        snprintf(s->err, s->errsz, "%s", msg);
    s->bad = 1;
}

static double check(zp *s, double v)
{
    if (s->bad)
        return 0;
    if (isnan(v))
        fail(s, "resultado indefinido");
    else if (isinf(v))
        fail(s, "estouro");
    return v;
}

static int at(const zp *s, const char *lit)
{
    return strncmp(s->p, lit, strlen(lit)) == 0;
}

static void skip(zp *s)
{
    while (*s->p == ' ' || *s->p == '\t')
        s->p++;
}

static double expr(zp *s);

static double number(zp *s)
{
    double iv = 0;
    int digits = 0, dots = 0, frac = 0;

    while (isdigit((unsigned char)*s->p) || *s->p == '.') {
        if (*s->p == '.') {
            dots++;
        } else {
            digits++;
            iv = iv * 10 + (*s->p - '0');
            if (dots)
                frac++;
        }
        s->p++;
    }
    if (dots > 1 || digits == 0) {
        fail(s, "número inválido");
        return 0;
    }
    if (frac)
        iv = iv / pow(10.0, frac);
    return check(s, iv);
}

static double primary(zp *s)
{
    double v;

    if (s->bad)
        return 0;
    skip(s);
    if (*s->p == '\0') {
        fail(s, "expressão incompleta");
        return 0;
    }
    if (*s->p == '(') {
        s->p++;
        if (++s->depth > MAXDEPTH) {
            fail(s, "expressão muito profunda");
            return 0;
        }
        v = expr(s);
        skip(s);
        if (!s->bad && *s->p == ')')
            s->p++;
        else if (!s->bad && *s->p != '\0')
            fail(s, "caractere inválido");
        s->depth--;
        s->pct = 0;
        return v;
    }
    if (isdigit((unsigned char)*s->p) || *s->p == '.')
        return number(s);
    if (strncmp(s->p, "ans", 3) == 0 && !isalnum((unsigned char)s->p[3])) {
        s->p += 3;
        return s->ans;
    }
    fail(s, "caractere inválido");
    return 0;
}

static double postfix(zp *s)
{
    double v = primary(s);

    s->pct = 0;
    while (!s->bad) {
        skip(s);
        if (*s->p != '%')
            break;
        s->p++;
        v = v / 100;
        s->pct = 1;
    }
    return v;
}

static double unary(zp *s);

static double power(zp *s)
{
    double b = postfix(s), e;

    if (s->bad)
        return 0;
    skip(s);
    if (*s->p != '^')
        return b;
    s->p++;
    e = unary(s);
    s->pct = 0;
    if (s->bad)
        return 0;
    return check(s, pow(b, e));
}

static double unary(zp *s)
{
    double v;
    int neg = 0;

    if (s->bad)
        return 0;
    skip(s);
    if (*s->p == '-' || *s->p == '+' || at(s, "\xE2\x88\x92")) {
        if (*s->p == '-') {
            neg = 1;
            s->p++;
        } else if (*s->p == '+') {
            s->p++;
        } else {
            neg = 1;
            s->p += 3;
        }
        if (++s->depth > MAXDEPTH) {
            fail(s, "expressão muito profunda");
            return 0;
        }
        v = unary(s);
        s->depth--;
        return neg ? -v : v;
    }
    if (at(s, "\xE2\x88\x9A")) { /* raiz quadrada */
        s->p += 3;
        if (++s->depth > MAXDEPTH) {
            fail(s, "expressão muito profunda");
            return 0;
        }
        v = unary(s);
        s->depth--;
        if (s->bad)
            return 0;
        if (v < 0) {
            fail(s, "raiz de número negativo");
            return 0;
        }
        s->pct = 0;
        return sqrt(v);
    }
    return power(s);
}

static double term(zp *s)
{
    double v = unary(s), r;

    while (!s->bad) {
        skip(s);
        if (*s->p == '*' || at(s, "\xC3\x97")) {
            s->p += (*s->p == '*') ? 1 : 2;
            r = unary(s);
            v = check(s, v * r);
        } else if (*s->p == '/' || at(s, "\xC3\xB7")) {
            s->p += (*s->p == '/') ? 1 : 2;
            r = unary(s);
            if (s->bad)
                break;
            if (r == 0) {
                fail(s, "divisão por zero");
                break;
            }
            v = check(s, v / r);
        } else {
            break;
        }
        s->pct = 0;
    }
    return v;
}

static double expr(zp *s)
{
    double v = term(s), r;

    while (!s->bad) {
        int plus, wasp;

        skip(s);
        if (*s->p == '+')
            plus = 1;
        else if (*s->p == '-' || at(s, "\xE2\x88\x92"))
            plus = 0;
        else
            break;
        s->p += (*s->p == '+' || *s->p == '-') ? 1 : 3;
        r = term(s);
        wasp = s->pct;
        if (s->bad)
            break;
        /* 200+10% = 200+200*0.10 */
        v = check(s, v + (plus ? 1 : -1) * (wasp ? v * r : r));
        s->pct = 0;
    }
    return v;
}

int zcalc_eval(const char *expr_s, double ans, double *out, char *err, size_t errsz)
{
    zp s;
    double v;

    if (!expr_s || !out || !err)
        return 1;
    if (errsz)
        err[0] = '\0';
    s.p = expr_s;
    s.ans = ans;
    s.depth = 0;
    s.pct = 0;
    s.bad = 0;
    s.err = err;
    s.errsz = errsz;

    v = expr(&s);
    skip(&s);
    if (!s.bad && *s.p)
        fail(&s, *s.p == ')' ? "parêntese sobrando" : "caractere inválido");
    if (s.bad)
        return 1;
    *out = v;
    return 0;
}

static void put(char *o, size_t n, size_t *k, char c)
{
    if (*k + 1 < n)
        o[*k] = c;
    (*k)++;
}

/* Agrupa a parte inteira com '.', troca o separador decimal dec_in por dec_out. */
static void pt_group(const char *src, char dec_in, char dec_out, char *out, size_t n)
{
    size_t k = 0, il, i;
    const char *q = src;

    if (*q == '-') {
        put(out, n, &k, '-');
        q++;
    }
    il = strspn(q, "0123456789");
    for (i = 0; i < il; i++) {
        if (i && (il - i) % 3 == 0)
            put(out, n, &k, '.');
        put(out, n, &k, q[i]);
    }
    q += il;
    if (*q == dec_in) {
        put(out, n, &k, dec_out);
        q++;
    }
    for (; *q; q++)
        put(out, n, &k, *q);
    out[k < n ? k : n - 1] = '\0';
}

void zcalc_format(double v, int fmt, char *out, size_t n)
{
    char t[400];
    size_t len;
    int dec;

    if (!out || !n)
        return;
    if (isnan(v)) {
        snprintf(out, n, "%s", "indefinido");
        return;
    }
    if (isinf(v)) {
        snprintf(out, n, "%s", "estouro");
        return;
    }
    /* ate 10 casas, mas no maximo 15 algarismos significativos (ruido do double) */
    dec = 10;
    if (fabs(v) >= 1) {
        double a = fabs(v);
        int nd = 0;
        while (a >= 1) {
            a /= 10;
            nd++;
        }
        dec = 15 - nd < 0 ? 0 : (15 - nd < 10 ? 15 - nd : 10);
    }
    snprintf(t, sizeof t, "%.*f", dec, v);
    len = strlen(t);
    if (strchr(t, '.')) {
        while (t[len - 1] == '0')
            t[--len] = '\0';
        if (t[len - 1] == '.')
            t[--len] = '\0';
    }
    if (strcmp(t, "-0") == 0)
        strcpy(t, "0");
    if (fmt == ZF_PTBR)
        pt_group(t, '.', ',', out, n);
    else
        snprintf(out, n, "%s", t);
}

void zcalc_group_typing(const char *raw, int fmt, char *out, size_t n)
{
    if (!raw || !out || !n)
        return;
    if (fmt == ZF_PTBR)
        pt_group(raw, ',', ',', out, n);
    else
        snprintf(out, n, "%s", raw);
}
