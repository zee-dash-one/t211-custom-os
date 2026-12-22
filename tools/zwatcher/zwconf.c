/* zwconf: ver zwconf.h. */
#include <string.h>
#include "zwconf.h"
#include "zconf.h"

/* 1 a 3 digitos, 0..120 */
static int tela_min_valida(const char *v, int *out)
{
    size_t i, n = strlen(v);
    int x = 0;
    if (n == 0 || n > 3) return -1;
    for (i = 0; i < n; i++) {
        if (v[i] < '0' || v[i] > '9') return -1;
        x = x * 10 + (v[i] - '0');
    }
    if (x > 120) return -1;
    *out = x;
    return 0;
}

int zw_tela_min(const char *conf)
{
    char v[16];
    int t;
    if (!zconf_get(conf, "tela_min", v, sizeof v)) return 5;
    return tela_min_valida(v, &t) == 0 ? t : 5;
}

int zw_tela_ligada(const char *conf)
{
    char v[16];
    return zconf_get(conf, "tela_ligada", v, sizeof v) && strcmp(v, "1") == 0;
}

int zw_grava_tela_ligada(const char *conf, int ligada)
{
    return zconf_set(conf, "tela_ligada", ligada ? "1" : "0") == 0 ? 0 : -1;
}
