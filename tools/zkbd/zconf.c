/* zterm.conf: leitura de linha e gravacao atomica de uma chave (usada por znumst e pelo zcfg). */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include "zconf.h"

#define CONF_MAX 16384

/* linha de configuracao: chave em key (sem espacos nas pontas), valor em val. 0 = comentario/sem '=' */
int zconf_line(char *line, char **key, char **val)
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

static int literal(const char *s)
{
    if (!*s)
        return 0;
    for (; *s; s++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_'))
            return 0;
    return 1;
}

int zconf_set(const char *path, const char *key, const char *val)
{
    static char old[CONF_MAX + 1], neu[CONF_MAX + 64];
    char tmp[512], line[ZCONF_LINE + 16];
    size_t len = 0, o = 0, cur;
    int found = 0, c;
    FILE *f;
    struct stat st;
    mode_t mode = 0644;

    if (!literal(key) || !literal(val))
        return -1;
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
        if (ll >= ZCONF_LINE)
            return -1;                         /* mesmo limite da leitura */
        memcpy(line, old + o, ll);
        line[ll] = '\0';
        {
            char work[ZCONF_LINE + 16], *k, *v;
            snprintf(work, sizeof work, "%s", line);
            if (zconf_line(work, &k, &v) && strcmp(k, key) == 0) {
                snprintf(line, sizeof line, "%s=%s\n", key, val);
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
            if (lastlen + 1 >= ZCONF_LINE)     /* o \n do fim faria uma linha de 512 bytes: nao grava */
                return -1;
            neu[cur++] = '\n';
        }
        if (snprintf(neu + cur, sizeof neu - cur, "%s=%s\n", key, val) >= (int)(sizeof neu - cur))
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

int zconf_get(const char *path, const char *key, char *out, size_t n)
{
    char linha[ZCONF_LINE];
    char *k, *v;
    int achou = 0;
    FILE *f;
    if (n == 0)
        return 0;
    out[0] = '\0';
    f = fopen(path, "r");
    if (!f)
        return 0;
    while (fgets(linha, sizeof linha, f)) {
        if (!strchr(linha, '\n') && !feof(f)) {   /* linha grande: pula o resto e ignora */
            int c;
            while ((c = fgetc(f)) != EOF && c != '\n')
                ;
            continue;
        }
        if (!zconf_line(linha, &k, &v) || strcmp(k, key) != 0)
            continue;
        if (strlen(v) < n) {
            memcpy(out, v, strlen(v) + 1);
            achou = 1;
        } else {
            out[0] = '\0';
            achou = 0;                            /* a ultima vale: valor grande = ausente */
        }
    }
    fclose(f);
    return achou;
}
