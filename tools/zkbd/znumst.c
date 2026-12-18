#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include "znumst.h"

#define CONF_MAX 16384
#define PI_TXT "3.14159265358979"    /* valor de pi que o zcalc le; na tela e no estado o token e π */
#define PI_UTF8 "\xcf\x80"
#define ELLIPSIS "\xe2\x80\xa6"

static void set_err(znum *z, const char *m)
{
    z->err = 1;
    z->evald = 0;
    snprintf(z->errmsg, sizeof z->errmsg, "%s", m);
}

static int is_pi_at(const char *p)
{
    return p[0] == '\xcf' && p[1] == '\x80';
}

/* ---- estado por modo: NUM e CALC tem buffers separados (mockup: npVal e EXPR) ---- */
static void save_mode(znum *z)
{
    znbuf *b = &z->by[z->mode];
    memcpy(b->raw, z->raw, sizeof b->raw);
    b->nraw = z->nraw;
    b->evald = z->evald;
    b->res = z->res;
    b->err = z->err;
    memcpy(b->errmsg, z->errmsg, sizeof b->errmsg);
}

static void load_mode(znum *z, int m)
{
    const znbuf *b = &z->by[m];
    memcpy(z->raw, b->raw, sizeof z->raw);
    z->nraw = b->nraw;
    z->evald = b->evald;
    z->res = b->res;
    z->err = b->err;
    memcpy(z->errmsg, b->errmsg, sizeof z->errmsg);
}

void znum_init(znum *z, int fmt)
{
    memset(z, 0, sizeof *z);
    z->mode = ZN_NUM;
    z->fmt = fmt == ZF_PTBR ? ZF_PTBR : ZF_ISO;
}

void znum_set_mode(znum *z, int mode)
{
    int m = mode == ZN_CALC ? ZN_CALC : ZN_NUM;
    if (m == z->mode)
        return;
    save_mode(z);
    z->mode = m;
    load_mode(z, m);
}

/* ---- formato: tela e envio em decimal sem expoente, <= 10 casas, <= 15 digitos ---- */

/* floor(log10(a)) por divisao exata: log10 arredonda 99999999999999.9 para 14.0 */
static int exp10_floor(double a)
{
    int e = 0;
    double t = a;
    while (t >= 10) { t /= 10; e++; }
    while (t < 1) { t *= 10; e--; }
    return e;
}

/* ISO: ate 10 casas, sem zeros do fim; so chamada com |v| < 1e15 */
static void iso_fmt(double v, char *out, size_t n)
{
    double a = fabs(v);
    int ip = a >= 1 ? exp10_floor(a) + 1 : 0;
    int dec = 15 - ip, len;
    if (dec > 10) dec = 10;
    if (dec < 0) dec = 0;
    snprintf(out, n, "%.*f", dec, v);
    if (dec > 0 && strchr(out, '.')) {
        len = (int)strlen(out);
        while (out[len - 1] == '0') out[--len] = '\0';
        if (out[len - 1] == '.') out[--len] = '\0';
    }
    if (strcmp(out, "-0") == 0)
        snprintf(out, n, "0");
}

/* PT-BR a partir do ISO: milhar com '.', decimal com ',' */
static int to_ptbr(const char *iso, char *out, size_t n)
{
    const char *d = iso, *dot;
    size_t k = 0, il, i;
    if (*d == '-') {
        if (n < 2) return -1;
        out[k++] = '-';
        d++;
    }
    dot = strchr(d, '.');
    il = dot ? (size_t)(dot - d) : strlen(d);
    for (i = 0; i < il; i++) {
        if (i > 0 && (il - i) % 3 == 0) {
            if (k + 2 >= n) return -1;
            out[k++] = '.';
        }
        if (k + 2 >= n) return -1;
        out[k++] = d[i];
    }
    if (dot) {
        size_t fl = strlen(dot + 1);
        if (k + fl + 2 > n) return -1;
        out[k++] = ',';
        memcpy(out + k, dot + 1, fl);
        k += fl;
    }
    out[k] = '\0';
    return 0;
}

/* numero para tela/envio. -1 se |v| >= 1e15 ou nao-zero que vira 0 com 10 casas (ruling 31) */
int znum_fmt(double v, int fmt, char *out, size_t n)
{
    char iso[64];
    if (!out || !n || !isfinite(v) || fabs(v) >= ZN_BIG)
        return -1;
    if (v != 0 && fabs(v) < ZN_TINY)
        return -1;
    iso_fmt(v, iso, sizeof iso);
    if (fabs(strtod(iso, NULL)) >= ZN_BIG)          /* 999999999999999.5 mostraria 1000000000000000 */
        return -1;
    if (fmt == ZF_PTBR)
        return to_ptbr(iso, out, n);
    if (strlen(iso) + 1 > n)
        return -1;
    snprintf(out, n, "%s", iso);
    return 0;
}

/* continuacao da conta: 17 digitos significativos, decimal sem expoente (1/3 * 3 = 1) */
static int plain_full(double v, char *out, size_t n)
{
    char t[192];
    int dec, len;
    if (!out || !n || !isfinite(v))
        return -1;
    if (v == 0) {
        snprintf(out, n, "0");
        return 0;
    }
    dec = 16 - exp10_floor(fabs(v));
    if (dec < 0) dec = 0;
    if (dec > 60) dec = 60;
    snprintf(t, sizeof t, "%.*f", dec, v);
    if (strchr(t, '.')) {
        len = (int)strlen(t);
        while (t[len - 1] == '0') t[--len] = '\0';
        if (t[len - 1] == '.') t[--len] = '\0';
    }
    if (strlen(t) + 1 > n)
        return -1;
    snprintf(out, n, "%s", t);
    return 0;
}

int znum_show(const znum *z, int sym, char *out, size_t n)
{
    size_t k = 0;
    int i = 0;
    const int pt = z->mode == ZN_CALC && z->fmt == ZF_PTBR;

    if (!out || !n)
        return -1;
    while (z->raw[i]) {
        char c = z->raw[i];
        if (isdigit((unsigned char)c)) {
            int run = 0, p, after_dot = i > 0 && z->raw[i - 1] == '.';
            while (isdigit((unsigned char)z->raw[i + run]))
                run++;
            for (p = 0; p < run; p++) {
                if (k + 4 >= n)
                    return -1;
                out[k++] = z->raw[i + p];
                if (pt && !after_dot && p < run - 1 && (run - 1 - p) % 3 == 0)
                    out[k++] = '.';
            }
            i += run;
            continue;
        }
        if (k + 4 >= n)
            return -1;
        if (c == '.') {
            out[k++] = pt ? ',' : '.';
        } else if (c == '*' && sym) {
            out[k++] = '\xc3'; out[k++] = '\x97';          /* × */
        } else if (c == '/' && sym) {
            out[k++] = '\xc3'; out[k++] = '\xb7';          /* ÷ */
        } else {
            out[k++] = c;
        }
        i++;
    }
    out[k] = '\0';
    return 0;
}

/* troca π pelo texto que o zcalc le. 0 ok, -1 nao coube */
static int expand_pi(const char *in, char *out, size_t n)
{
    size_t k = 0, l = strlen(PI_TXT);
    const char *p = in;
    while (*p) {
        if (is_pi_at(p)) {
            if (k + l + 1 > n) return -1;
            memcpy(out + k, PI_TXT, l);
            k += l;
            p += 2;
        } else {
            if (k + 2 > n) return -1;
            out[k++] = *p++;
        }
    }
    out[k] = '\0';
    return 0;
}

/* ---- digitacao ---- */

/* conta ja avaliada: a proxima acao continua do resultado (raw = resultado, evald = 0) */
static void continue_from_res(znum *z)
{
    char tmp[192];
    if (!z->evald)
        return;
    if (plain_full(z->res, tmp, sizeof tmp) != 0)
        return;
    z->nraw = (int)strlen(tmp);
    memcpy(z->raw, tmp, (size_t)z->nraw + 1);
    z->evald = 0;
}

static void append(znum *z, const char *t)
{
    size_t l = strlen(t);
    memcpy(z->raw + z->nraw, t, l);
    z->nraw += (int)l;
    z->raw[z->nraw] = '\0';
}

/* texto que comeca conta nova (digito, ponto, parentese, pi, raiz) em vez de continuar o resultado */
static int starts_fresh(const char *t)
{
    unsigned char c = (unsigned char)t[0];
    return (c >= '0' && c <= '9') || c == '.' || c == '(' || c == 0xCF || c == 0xE2;
}

void znum_clear(znum *z)
{
    z->nraw = 0;
    z->raw[0] = '\0';
    z->evald = 0;
    z->err = 0;
    z->errmsg[0] = '\0';
}

/* o ultimo caractere da expressao fecha um valor (digito, ')' ou pi)? */
static int ends_value(const znum *z)
{
    char c;
    if (z->nraw == 0)
        return 0;
    if (z->nraw >= 2 && is_pi_at(z->raw + z->nraw - 2))
        return 1;
    c = z->raw[z->nraw - 1];
    return isdigit((unsigned char)c) || c == ')';
}

static int ends_pi(const znum *z)
{
    return z->nraw >= 2 && is_pi_at(z->raw + z->nraw - 2);
}

int znum_ins(znum *z, const char *t)
{
    size_t l;
    int need_mul = 0;
    if (!t || !*t)
        return 0;
    if (z->mode == ZN_CALC) {
        if (z->evald) {
            if (starts_fresh(t))
                znum_clear(z);
            else
                continue_from_res(z);
        }
        z->evald = 0;
        z->err = 0;
        z->errmsg[0] = '\0';
        if (strcmp(t, ",") == 0)
            t = ".";
        /* pi e valor: 2π = 2*π, π2 = π*2 (ruling 32); nunca concatena digitos */
        if (is_pi_at(t) && ends_value(z))
            need_mul = 1;
        else if (ends_pi(z) && (isdigit((unsigned char)t[0]) || t[0] == '('))
            need_mul = 1;
    }
    l = strlen(t) + (need_mul ? 1 : 0);
    if ((size_t)z->nraw + l > ZN_EXPR_MAX) {
        set_err(z, "expressão longa");
        return 0;
    }
    if (need_mul)
        append(z, "*");
    append(z, t);
    return 1;
}

void znum_back(znum *z)
{
    if (z->nraw == 0)
        return;
    /* UTF-8: apaga o caractere inteiro (√ e π ocupam mais de um byte) */
    do {
        z->nraw--;
    } while (z->nraw > 0 && ((unsigned char)z->raw[z->nraw] & 0xC0) == 0x80);
    z->raw[z->nraw] = '\0';
    z->evald = 0;
    z->err = 0;
    z->errmsg[0] = '\0';
}

/* troca a expressao por out (se couber no limite; senao erro, sem cortar) */
static void replace_raw(znum *z, const char *out)
{
    if (strlen(out) > ZN_EXPR_MAX) {
        set_err(z, "expressão longa");
        return;
    }
    z->nraw = 0;
    z->raw[0] = '\0';
    append(z, out);
    z->err = 0;
}

/* ultimo numero da expressao: inicio e tamanho (0 se nao houver) */
static int last_number(const znum *z, int *start, int *len)
{
    int i = z->nraw, e = z->nraw;
    while (i > 0 && ((z->raw[i - 1] >= '0' && z->raw[i - 1] <= '9') || z->raw[i - 1] == '.'))
        i--;
    if (i == e)
        return 0;
    *start = i;
    *len = e - i;
    return 1;
}

void znum_sign(znum *z)
{
    int s, l;
    char num[ZN_EXPR_MAX + 1], out[2 * ZN_EXPR_MAX + 16];
    int pre;

    continue_from_res(z);
    if (!last_number(z, &s, &l))
        return;
    memcpy(num, z->raw + s, (size_t)l);
    num[l] = '\0';
    pre = s;
    if (pre > 0 && z->raw[pre - 1] == '-' && (pre == 1 || strchr("+-*/^(", z->raw[pre - 2]))) {
        /* "-" unario: tira o sinal */
        snprintf(out, sizeof out, "%.*s%s", pre - 1, z->raw, num);
    } else if (pre == 0) {
        snprintf(out, sizeof out, "-%s", num);
    } else {
        snprintf(out, sizeof out, "%.*s(-%s)", pre, z->raw, num);
    }
    replace_raw(z, out);
}

void znum_inv(znum *z)
{
    int s, l;
    char num[ZN_EXPR_MAX + 1], out[2 * ZN_EXPR_MAX + 16];

    continue_from_res(z);
    if (last_number(z, &s, &l)) {
        memcpy(num, z->raw + s, (size_t)l);
        num[l] = '\0';
        snprintf(out, sizeof out, "%.*s1/(%s)", s, z->raw, num);
        replace_raw(z, out);
        return;
    }
    if (ends_pi(z)) {                       /* 1/x aplica ao pi: π vira 1/(π), nunca π1/( */
        snprintf(out, sizeof out, "%.*s1/(" PI_UTF8 ")", z->nraw - 2, z->raw);
        replace_raw(z, out);
        return;
    }
    if (ends_value(z)) {                    /* fecha em ')': 1/x do bloco inteiro */
        snprintf(out, sizeof out, "1/(%s)", z->raw);
        replace_raw(z, out);
        return;
    }
    if ((size_t)z->nraw + 3 > ZN_EXPR_MAX) {
        set_err(z, "expressão longa");
        return;
    }
    append(z, "1/(");
    z->evald = 0;
    z->err = 0;
}

/* x2 aplica ao ultimo numero, com parenteses; -3 vira (-3)^2 = 9 (ruling) */
void znum_sq(znum *z)
{
    int s, l;
    char out[2 * ZN_EXPR_MAX + 16];

    if (z->err)                      /* erro pendente: nao limpa nem envia sem o quadrado */
        return;
    continue_from_res(z);
    if (last_number(z, &s, &l)) {
        if (s > 0 && z->raw[s - 1] == '-' && (s - 1 == 0 || strchr("+-*/^(", z->raw[s - 2])))
            s--;
        snprintf(out, sizeof out, "%.*s(%s)^2", s, z->raw, z->raw + s);
        replace_raw(z, out);
        return;
    }
    znum_ins(z, "^2");               /* se nao coube, o erro fica e nada e enviado */
}

void znum_ans(znum *z)
{
    char t[ZN_EXPR_MAX + 1], n[192];
    if (!z->has_ans)
        return;
    if (plain_full(z->ans, n, sizeof n) != 0)
        return;
    snprintf(t, sizeof t, "(%s)", n);
    znum_ins(z, t);
}

int znum_eval(znum *z)
{
    char msg[ZN_ERR_MAX], ex[2 * ZN_EXPR_MAX + 16];
    double v = 0;
    if (z->err)                  /* erro pendente (ex.: expressao longa) nao vira conta */
        return -1;
    if (z->nraw == 0) {
        z->evald = 0;
        return -1;
    }
    if (expand_pi(z->raw, ex, sizeof ex) != 0
        || zcalc_eval(ex, z->has_ans ? z->ans : 0, &v, msg, sizeof msg) != 0
        || !isfinite(v)) {
        set_err(z, msg[0] ? msg : "erro");
        return -1;
    }
    if (fabs(v) < 1e-13)                      /* R34: residuo de ponto flutuante (0.1+0.2-0.3) vira 0 */
        v = 0;
    {
        char rnd[64];
        iso_fmt(v, rnd, sizeof rnd);          /* o que aparece arredondado: >= 1e15 e muito grande */
        if (fabs(v) >= ZN_BIG || fabs(strtod(rnd, NULL)) >= ZN_BIG) {
            set_err(z, "muito grande");
            return -1;
        }
    }
    if (v != 0 && fabs(v) < ZN_TINY) {       /* nunca 0 silencioso */
        set_err(z, "muito pequeno");
        return -1;
    }
    z->res = v;
    z->evald = 1;
    z->err = 0;
    z->errmsg[0] = '\0';
    z->has_ans = 1;
    z->ans = v;
    return 0;
}

int znum_partial(const znum *z, double *v)
{
    char msg[ZN_ERR_MAX], ex[2 * ZN_EXPR_MAX + 16];
    if (z->nraw == 0 || z->err)
        return 0;
    if (expand_pi(z->raw, ex, sizeof ex) != 0)
        return 0;
    return zcalc_eval(ex, z->has_ans ? z->ans : 0, v, msg, sizeof msg) == 0
        && isfinite(*v) && fabs(*v) < ZN_BIG;
}

int znum_is_pure(const znum *z)
{
    const char *p = z->raw;
    int digits = 0;
    if (*p == '-')
        p++;
    while (*p >= '0' && *p <= '9') { p++; digits++; }
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9') { p++; digits++; }
    }
    return digits > 0 && *p == '\0';
}

int znum_nopts(const znum *z)
{
    if (z->mode != ZN_CALC)
        return 0;
    return znum_is_pure(z) ? 2 : 3;
}

int znum_opt_kind(const znum *z, int i)
{
    if (znum_is_pure(z))
        return i == 0 ? ZN_OPT_RES : ZN_OPT_RAW;
    return i;
}

static int put(char *out, size_t n, const char *s)
{
    size_t l = strlen(s);
    if (l + 1 > n)
        return -1;                 /* nao cabe: nunca truncar */
    memcpy(out, s, l + 1);
    return 0;
}

int znum_opt_text(const znum *z, int opt, char *out, size_t n)
{
    char res[192], tmp[4 * ZN_OUT_MAX], shown[ZN_OUT_MAX], ex[2 * ZN_OUT_MAX];
    if (z->mode != ZN_CALC || !z->evald || !out || !n)
        return -1;
    if (opt == ZN_OPT_RES) {
        if (znum_fmt(z->res, z->fmt, tmp, sizeof tmp) != 0) return -1;
        return put(out, n, tmp);
    }
    if (opt == ZN_OPT_RAW) {
        if (znum_fmt(z->res, ZF_ISO, tmp, sizeof tmp) != 0) return -1;
        return put(out, n, tmp);
    }
    if (znum_fmt(z->res, z->fmt, res, sizeof res) != 0) return -1;
    if (znum_show(z, 0, shown, sizeof shown) != 0) return -1;
    if (expand_pi(shown, ex, sizeof ex) != 0) return -1;     /* o que vai para o terminal e ASCII */
    if (strlen(ex) + strlen(res) + 4 > sizeof tmp)
        return -1;
    snprintf(tmp, sizeof tmp, "%s = %s", ex, res);
    return put(out, n, tmp);
}

int znum_send_text(znum *z, char *out, size_t n)
{
    if (!out || !n)
        return -1;
    if (z->mode == ZN_NUM) {
        if (z->nraw == 0 || z->err)
            return -1;
        return put(out, n, z->raw);       /* NUM: cru, sempre ISO; se o buffer nao cabe, nada sai (-1) */
    }
    if (!z->evald && znum_eval(z) != 0)
        return -1;
    return znum_opt_text(z, ZN_OPT_RES, out, n);   /* se nao coube: -1, nada enviado */
}

void znum_fmt_toggle(znum *z)
{
    z->fmt = z->fmt == ZF_PTBR ? ZF_ISO : ZF_PTBR;
}

/* ---- ajuste de texto (R33): medido pela funcao tw (zfont no programa) ---- */

int znum_fit_px(const char *s, int maxw, int maxpx, int minpx, int (*tw)(int px, const char *s))
{
    int px;
    for (px = maxpx; px >= minpx; px--)
        if (tw(px, s) <= maxw)
            return px;
    return -1;
}

int znum_clip(const char *s, int px, int maxw, int tail, int (*tw)(int px, const char *s), char *out, size_t n)
{
    size_t len, i;
    if (!out || !n || !s || !tw)
        return -1;
    out[0] = '\0';
    len = strlen(s);
    if (len + 1 <= n && tw(px, s) <= maxw) {
        memcpy(out, s, len + 1);
        return 0;
    }
    if (tw(px, ELLIPSIS) > maxw)
        return -1;
    if (!tail) {
        /* mantem o inicio: maior prefixo (em caractere UTF-8) + reticencias */
        for (i = len; i > 0; i--) {
            int r;
            if (i < len && ((unsigned char)s[i] & 0xC0) == 0x80)
                continue;
            r = snprintf(out, n, "%.*s" ELLIPSIS, (int)i, s);
            if (r >= 0 && (size_t)r < n && tw(px, out) <= maxw)
                return 1;
        }
    } else {
        /* mantem o fim: reticencias + maior sufixo (em caractere UTF-8) */
        for (i = 0; i < len; i++) {
            int r;
            if (((unsigned char)s[i] & 0xC0) == 0x80)
                continue;
            r = snprintf(out, n, ELLIPSIS "%s", s + i);
            if (r >= 0 && (size_t)r < n && tw(px, out) <= maxw)
                return 1;
        }
    }
    out[0] = '\0';
    return -1;
}

/* ---- numfmt de zterm.conf ---- */

int znum_fmt_parse(const char *v)
{
    return v && strcmp(v, "ptbr") == 0 ? ZF_PTBR : ZF_ISO;
}

/* linha de configuracao: chave em key (sem espacos nas pontas), valor em val. 0 = comentario/sem '=' */
static int conf_line(char *line, char **key, char **val)
{
    char *p = line, *eq, *v;
    while (*p == ' ' || *p == '\t')
        p++;
    if (*p == '#' || (p[0] == '/' && p[1] == '/'))
        return 0;
    eq = strchr(p, '=');
    if (!eq)
        return 0;
    v = eq + 1;
    *eq = '\0';
    while (eq > p && (eq[-1] == ' ' || eq[-1] == '\t'))
        *--eq = '\0';
    while (*v == ' ' || *v == '\t')
        v++;
    while (*v && strchr(" \t\r\n", v[strlen(v) - 1]))
        v[strlen(v) - 1] = '\0';
    *key = p;
    *val = v;
    return 1;
}

/* leitura e gravacao usam o mesmo limite: a linha inteira (com \n) tem de caber em ZN_CONF_LINE bytes */
int znum_conf_fmt(const char *path)
{
    FILE *f = fopen(path, "r");
    char buf[ZN_CONF_LINE];
    int fmt = ZF_ISO;
    if (!f)
        return ZF_ISO;
    while (fgets(buf, sizeof buf, f)) {
        char *k, *v;
        if (!strchr(buf, '\n') && !feof(f)) {     /* linha maior que o limite: ignorada inteira */
            int c;
            do c = fgetc(f); while (c != EOF && c != '\n');
            continue;
        }
        if (conf_line(buf, &k, &v) && strcmp(k, "numfmt") == 0)
            fmt = znum_fmt_parse(v);   /* a ultima linha vence */
    }
    fclose(f);
    return fmt;
}

int znum_conf_save(const char *path, int fmt)
{
    static char old[CONF_MAX + 1], neu[CONF_MAX + 64];
    char tmp[512], line[ZN_CONF_LINE + 16];
    const char *val = fmt == ZF_PTBR ? "ptbr" : "iso";
    size_t len = 0, o = 0, cur;
    int found = 0, c;
    FILE *f;
    struct stat st;
    mode_t mode = 0644;

    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp)
        return -1;
    f = fopen(path, "r");
    if (f) {
        if (fstat(fileno(f), &st) == 0)
            mode = st.st_mode & 0777;
        len = fread(old, 1, CONF_MAX, f);
        if (ferror(f)) {                       /* falha de leitura: nao grava (nao perde vibrar= nem comentarios) */
            fclose(f);
            return -1;
        }
        c = fgetc(f);
        fclose(f);
        if (c != EOF)
            return -1;                         /* maior que o buffer: nao mexe */
        old[len] = '\0';
    } else if (errno != ENOENT) {
        return -1;                             /* so arquivo ausente conta como novo */
    }
    neu[0] = '\0';
    cur = 0;
    while (o < len) {
        size_t e = o, ll, l2;
        while (e < len && old[e] != '\n')
            e++;
        ll = e - o + (e < len ? 1 : 0);
        if (ll >= ZN_CONF_LINE)
            return -1;                         /* mesmo limite da leitura */
        memcpy(line, old + o, ll);
        line[ll] = '\0';
        {
            char work[ZN_CONF_LINE + 16], *k, *v;
            snprintf(work, sizeof work, "%s", line);
            if (conf_line(work, &k, &v) && strcmp(k, "numfmt") == 0) {
                snprintf(line, sizeof line, "numfmt=%s\n", val);
                found = 1;
            }
        }
        l2 = strlen(line);
        if (cur + l2 >= sizeof neu)
            return -1;
        memcpy(neu + cur, line, l2 + 1);
        cur += l2;
        o = e < len ? e + 1 : e;
    }
    if (!found) {
        if (cur && neu[cur - 1] != '\n') {
            const char *nl = strrchr(neu, '\n');
            size_t lastlen = nl ? (size_t)(neu + cur - (nl + 1)) : cur;
            if (lastlen + 1 >= ZN_CONF_LINE)   /* o \n do fim faria uma linha de 512 bytes: nao grava */
                return -1;
            neu[cur++] = '\n';
        }
        if (snprintf(neu + cur, sizeof neu - cur, "numfmt=%s\n", val) >= (int)(sizeof neu - cur))
            return -1;
        cur = strlen(neu);
    }
    f = fopen(tmp, "w");
    if (!f)
        return -1;
    if (fwrite(neu, 1, strlen(neu), f) != strlen(neu) || fflush(f) != 0 || fsync(fileno(f)) != 0) {
        fclose(f);
        remove(tmp);
        return -1;
    }
    fclose(f);
    chmod(tmp, mode);
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}
