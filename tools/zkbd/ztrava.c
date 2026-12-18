/* ztrava: trava por inatividade (ver ztrava.h). */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "zconf.h"
#include "ztrava.h"

int ztrava_min_de(const char *val)
{
    int v = 0, n = 0;
    if (!val) return ZTRAVA_PADRAO;
    for (; *val; val++, n++) {
        if (*val < '0' || *val > '9' || n >= 3) return ZTRAVA_PADRAO;
        v = v * 10 + (*val - '0');
    }
    if (n == 0 || v > ZTRAVA_MAX) return ZTRAVA_PADRAO;
    return v;
}

int ztrava_conf_load(const char *path)
{
    char line[ZCONF_LINE], *k, *v;
    int min = ZTRAVA_PADRAO;
    FILE *f = path ? fopen(path, "r") : NULL;
    if (!f) return ZTRAVA_PADRAO;
    while (fgets(line, sizeof line, f))
        if (zconf_line(line, &k, &v) && strcmp(k, "travar_min") == 0) min = ztrava_min_de(v);
    fclose(f);
    return min;
}

int ztrava_vence(long long agora, long long ultima, int min)
{
    if (min <= 0) return 0;
    if (agora < ultima) return 1;
    return agora - ultima >= (long long)min * 60000LL;
}

int ztrava_atividade(int zr, int down) { return zr == 0 && down != -1; }

int ztrava_estado(int pin_state) { return (pin_state == 0 || pin_state == 3) ? ZT_SEGUE : ZT_FECHA; }

long long ztrava_agora_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000LL + t.tv_nsec / 1000000L;
}
