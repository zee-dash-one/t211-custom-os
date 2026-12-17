#include <stdio.h>
#include <string.h>
#include "zvar.h"

#define MAXKEYS 128
#define MAXGLYPH 8
#define MAXPER 10

typedef struct { char key[8]; zvarrow row; } zent;

static zent tab[MAXKEYS];
static int ntab;

static int u8len(unsigned char c)
{
    return c < 0xC0 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
}

static void add_tok(zvarrow *r, int g, const char *t)
{
    size_t len = strlen(t);
    char (*arr)[MAXGLYPH];
    int *cnt;

    if (len >= MAXGLYPH)
        return;
    if (g == 0) {
        arr = r->sp;
        cnt = &r->nsp;
    } else if (g == 1) {
        arr = r->ac;
        cnt = &r->nac;
    } else {
        arr = r->ipa;
        cnt = &r->nipa;
    }
    if (*cnt >= MAXPER)
        return;
    memcpy(arr[*cnt], t, len + 1);
    (*cnt)++;
}

/* chave = esp | ac | ipa ; "|" literal vai como "\|" */
static void parse_line(char *line)
{
    zent z;
    size_t kl, tl;
    const char *p;
    int g = 0, bad = 0;

    line[strcspn(line, "\r\n")] = '\0';
    if (line[0] == '\0' || line[0] == '#')
        return;
    kl = u8len((unsigned char)line[0]);
    if (kl >= sizeof z.key || strncmp(line + kl, " = ", 3) != 0)
        return;

    memset(&z, 0, sizeof z);
    memcpy(z.key, line, kl);
    z.key[kl] = '\0';

    p = line + kl + 3;
    for (;;) {
        char t[MAXGLYPH];
        while (*p == ' ')
            p++;
        if (*p == '\0')
            break;
        tl = strcspn(p, " ");
        if (tl == 1 && p[0] == '|') {
            g++;
        } else if (tl == 2 && p[0] == '\\' && p[1] == '|') {
            add_tok(&z.row, g > 2 ? 2 : g, "|");
            if (g > 2)
                bad = 1;
        } else {
            if (g > 2)
                bad = 1;
            else if (tl < MAXGLYPH) {
                memcpy(t, p, tl);
                t[tl] = '\0';
                add_tok(&z.row, g, t);
            }
        }
        p += tl;
    }
    if (bad || g != 2 || ntab >= MAXKEYS)
        return;
    tab[ntab] = z;
    ntab++;
}

int zvar_load(const char *path)
{
    FILE *f = fopen(path, "r");
    char buf[512];
    int c;

    if (!f)
        return -1;
    ntab = 0;
    while (fgets(buf, sizeof buf, f)) {
        if (!strchr(buf, '\n') && !feof(f)) {
            do {
                c = fgetc(f);
            } while (c != EOF && c != '\n');
        }
        parse_line(buf);
    }
    fclose(f);
    return 0;
}

int zvar_lookup(const char *key_utf8, zvarrow *out)
{
    int i;

    if (!key_utf8 || !out)
        return 0;
    for (i = 0; i < ntab; i++) {
        if (strcmp(tab[i].key, key_utf8) == 0) {
            *out = tab[i].row;
            return 1;
        }
    }
    return 0;
}
