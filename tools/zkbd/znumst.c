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
#define PI_TXT "3.14159265358979"

static void set_err(znum *z, const char *m)
{
    z->err = 1;
    z->evald = 0;
    snprintf(z->errmsg, sizeof z->errmsg, "%s", m);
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

/* ---- formato ---- */

int znum_fmt(double v, int fmt, char *out, size_t n)
{
    char iso[128];
    if (!out || !n || isnan(v) || isinf(v))
        return -1;
    zcalc_format(v, ZF_ISO, iso, sizeof iso);
    if (strlen(iso) > ZN_NUM_MAX)  /* MUTACAO*/
        return -1;
    zcalc_format(v, fmt == ZF_PTBR ? ZF_PTBR : ZF_ISO, out, n);
    return strlen(out) + 1 < n ? 0 : -1;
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
            if (pt) out[k++] = ',';
            else out[k++] = '.';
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

/* ---- digitacao ---- */

/* conta ja avaliada: a proxima acao continua do resultado (raw = resultado, evald = 0) */
static void continue_from_res(znum *z)
{
    char tmp[128];
    if (!z->evald)
        return;
    zcalc_format(z->res, ZF_ISO, tmp, sizeof tmp);
    z->nraw = 0;
    z->raw[0] = '\0';
    memcpy(z->raw, tmp, strlen(tmp) + 1);
    z->nraw = (int)strlen(tmp);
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

int znum_ins(znum *z, const char *t)
{
    size_t l;
    if (!t || !*t)
        return 0;
    if (strcmp(t, "\xcf\x80") == 0)      /* π: o zcalc nao le pi, entra o literal */
        t = PI_TXT;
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
    }
    l = strlen(t);
    if ((size_t)z->nraw + l > ZN_EXPR_MAX) {
        set_err(z, "expressão longa");
        return 0;
    }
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
    if ((size_t)z->nraw + 3 > ZN_EXPR_MAX) {
        set_err(z, "expressão longa");
        return;
    }
    append(z, "1/(");
    z->evald = 0;
    z->err = 0;
}

void znum_sq(znum *z)
{
    continue_from_res(z);
    znum_ins(z, "^2");      /* se nao coube, o erro fica (nao zera) e nada e enviado */
}

void znum_ans(znum *z)
{
    char t[160], n[128];
    if (!z->has_ans)
        return;
    zcalc_format(z->ans, ZF_ISO, n, sizeof n);
    snprintf(t, sizeof t, "(%s)", n);
    znum_ins(z, t);
}

int znum_eval(znum *z)
{
    char msg[ZN_ERR_MAX], tmp[128];
    double v = 0;
    if (z->err)                  /* erro pendente (ex.: expressao longa) nao vira conta */
        return -1;
    if (z->nraw == 0) {
        z->evald = 0;
        return -1;
    }
    if (zcalc_eval(z->raw, z->has_ans ? z->ans : 0, &v, msg, sizeof msg) != 0 || isnan(v) || isinf(v)) {
        set_err(z, msg[0] ? msg : "erro");
        return -1;
    }
    if (znum_fmt(v, ZF_ISO, tmp, sizeof tmp) != 0) {
        set_err(z, "muito grande");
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
    char msg[ZN_ERR_MAX];
    if (z->nraw == 0 || z->err)
        return 0;
    return zcalc_eval(z->raw, z->has_ans ? z->ans : 0, v, msg, sizeof msg) == 0 && !isnan(*v) && !isinf(*v);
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
    char res[128], tmp[2 * ZN_OUT_MAX], shown[ZN_OUT_MAX];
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
    if (strlen(shown) + strlen(res) + 4 > sizeof tmp)
        return -1;
    snprintf(tmp, sizeof tmp, "%s = %s", shown, res);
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
        if (ll >= sizeof line)
            return -1;                         /* mesmo limite da leitura: linha grande nao vira chave fantasma */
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
        if (cur && neu[cur - 1] != '\n' && cur + 1 < sizeof neu)
            neu[cur++] = '\n';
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
