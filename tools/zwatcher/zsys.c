/* Coleta do sistema e limiares: ver zsys.h. Leituras de /proc e /sys so com o que o aparelho tem. */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include "zsys.h"
#include "zconf.h"

static const int AT_PADRAO[ZI_N] = {70, 75, 80, 25, 40};
static const int PE_PADRAO[ZI_N] = {90, 90, 95, 10, 45};

static void caminho(char *dst, size_t n, const char *raiz, const char *rel)
{
    snprintf(dst, n, "%s%s", raiz, rel);
}

/* percentual parte/total em 0..100 (sem estouro de 64 bits); -1 se total = 0 */
static int pct(unsigned long long parte, unsigned long long total)
{
    double r;
    if (total == 0)
        return -1;
    r = 100.0 * (double)parte / (double)total;
    if (r < 0)
        r = 0;
    if (r > 100)
        r = 100;
    return (int)r;
}

/* primeira linha inteira (com \n); sem \n = arquivo truncado = erro */
static int le_linha(const char *p, char *buf, size_t n)
{
    FILE *f = fopen(p, "r");
    if (!f)
        return -1;
    if (!fgets(buf, (int)n, f)) {
        fclose(f);
        return -1;
    }
    fclose(f);
    return strchr(buf, '\n') ? 0 : -1;
}

/* inteiro inteiro em [min, max] com a linha toda (um \n no fim e aceito) */
static int inteiro(const char *s, long min, long max, long *out)
{
    char *e;
    long v;
    errno = 0;
    v = strtol(s, &e, 10);
    if (e == s || errno || (*e != '\0' && *e != '\n'))
        return -1;
    if (v < min || v > max)
        return -1;
    *out = v;
    return 0;
}

static void pula(const char **s)
{
    while (**s == ' ' || **s == '\t')
        (*s)++;
}

/* um numero de 64 bits sem sinal; o campo acaba em espaco, tab, \n ou fim */
static int campo(const char **s, unsigned long long *v)
{
    char *e;
    if (**s < '0' || **s > '9')
        return -1;
    errno = 0;
    *v = strtoull(*s, &e, 10);
    if (errno)
        return -1;
    if (*e != ' ' && *e != '\t' && *e != '\n' && *e != '\0')
        return -1;
    *s = e;
    return 0;
}

static int soma(unsigned long long a, unsigned long long b, unsigned long long *r)
{
    if (a + b < a)
        return -1;
    *r = a + b;
    return 0;
}

static void le_cpu(zsys *z, const char *raiz)
{
    char p[256], linha[512];
    const char *s;
    unsigned long long v[8], tot = 0, oc = 0;
    int n, i;

    z->cpu = -1;
    caminho(p, sizeof p, raiz, "/proc/stat");
    if (le_linha(p, linha, sizeof linha) != 0 || strncmp(linha, "cpu ", 4) != 0) {
        z->cpu_base = 0;
        return;
    }
    s = linha + 3;
    for (n = 0; n < 8; n++) {
        pula(&s);
        if (campo(&s, &v[n]) != 0)
            break;
    }
    if (n < 4) {                                 /* user nice system idle no minimo */
        z->cpu_base = 0;
        return;
    }
    for (i = 0; i < n; i++)
        if (soma(tot, v[i], &tot) != 0) {        /* soma de 64 bits estourou */
            z->cpu_base = 0;
            return;
        }
    oc = v[3];
    if (n > 4 && soma(oc, v[4], &oc) != 0) {     /* idle + iowait */
        z->cpu_base = 0;
        return;
    }
    if (z->cpu_base && tot >= z->cpu_total && oc >= z->cpu_ocioso) {
        unsigned long long dt = tot - z->cpu_total, di = oc - z->cpu_ocioso;
        if (dt > 0 && di <= dt)
            z->cpu = pct(dt - di, dt);
    }
    z->cpu_base = 1;
    z->cpu_total = tot;
    z->cpu_ocioso = oc;
}

static int le_ram(const char *raiz)
{
    static const char *nomes[4] = {"MemTotal:", "MemFree:", "Buffers:", "Cached:"};
    unsigned long long val[4] = {0, 0, 0, 0}, sobra;
    char p[256], linha[256];
    int have = 0, k;
    FILE *f;

    caminho(p, sizeof p, raiz, "/proc/meminfo");
    f = fopen(p, "r");
    if (!f)
        return -1;
    while (fgets(linha, sizeof linha, f)) {
        if (!strchr(linha, '\n'))               /* linha truncada */
            continue;
        for (k = 0; k < 4; k++) {
            size_t len = strlen(nomes[k]);
            if (strncmp(linha, nomes[k], len) == 0) {
                const char *s = linha + len;
                pula(&s);
                if (campo(&s, &val[k]) == 0)
                    have |= 1 << k;
            }
        }
    }
    fclose(f);
    if (have != 15)
        return -1;
    sobra = val[0];
    for (k = 1; k < 4; k++)
        sobra = val[k] >= sobra ? 0 : sobra - val[k];
    return pct(sobra, val[0]);                   /* sobra = total-livre-buffers-cache = usada */
}

int zsys_pct_disco(unsigned long long blocos, unsigned long long livres, unsigned long long disponiveis)
{
    unsigned long long usado = blocos >= livres ? blocos - livres : 0;
    return pct(usado, usado + disponiveis);
}

/* o ponto de montagem aparece em raiz/proc/mounts (segundo campo) */
static int montado(const char *raiz, const char *ponto)
{
    char p[256], linha[512];
    FILE *f;
    int achou = 0;
    size_t n = strlen(ponto);
    caminho(p, sizeof p, raiz, "/proc/mounts");
    f = fopen(p, "r");
    if (!f)
        return 0;
    while (!achou && fgets(linha, sizeof linha, f)) {
        const char *s = strchr(linha, ' ');
        if (s && strncmp(s + 1, ponto, n) == 0 && s[1 + n] == ' ')
            achou = 1;
    }
    fclose(f);
    return achou;
}

/* exige_montagem: o ponto tem de estar montado; senao e sem dado (nao repete a raiz) */
static int le_disco(const char *raiz, const char *rel, int exige_montagem)
{
    char p[256];
    struct statvfs st;
    caminho(p, sizeof p, raiz, rel);
    if (exige_montagem && !montado(raiz, rel))
        return -1;
    if (statvfs(p, &st) != 0)
        return -1;
    return zsys_pct_disco(st.f_blocks, st.f_bfree, st.f_bavail);
}

static void le_bateria(zsys *z, const char *raiz)
{
    char p[256], linha[64];
    long v;

    z->bateria = -1;
    z->carregando = 0;
    z->na_tomada = 0;
    z->temp_bat = -1;
    caminho(p, sizeof p, raiz, "/sys/class/power_supply/battery/capacity");
    if (le_linha(p, linha, sizeof linha) == 0 && inteiro(linha, 0, 100, &v) == 0)
        z->bateria = (int)v;
    caminho(p, sizeof p, raiz, "/sys/class/power_supply/battery/status");
    if (le_linha(p, linha, sizeof linha) == 0 &&
        (strncmp(linha, "Charging\n", 9) == 0 || strncmp(linha, "Full\n", 5) == 0))
        z->carregando = 1;
    caminho(p, sizeof p, raiz, "/sys/class/power_supply/ac/online");
    if (le_linha(p, linha, sizeof linha) == 0 && inteiro(linha, 0, 1, &v) == 0)
        z->na_tomada = (int)v;
    caminho(p, sizeof p, raiz, "/sys/class/power_supply/battery/temp");
    if (le_linha(p, linha, sizeof linha) == 0 && inteiro(linha, 0, 1000, &v) == 0)
        z->temp_bat = (int)v;
}

static void le_rede(zsys *z, const char *raiz)
{
    char p[256], linha[512];
    const char *s;
    unsigned long long v[9];
    int n;
    FILE *f;

    z->rede_ok = 0;
    z->rx = z->tx = 0;
    caminho(p, sizeof p, raiz, "/proc/net/dev");
    f = fopen(p, "r");
    if (!f)
        return;
    while (fgets(linha, sizeof linha, f)) {
        if (!strchr(linha, '\n'))               /* linha truncada */
            continue;
        s = linha;
        pula(&s);
        if (strncmp(s, "wlan0:", 6) != 0)
            continue;
        s += 6;
        for (n = 0; n < 9; n++) {
            pula(&s);
            if (campo(&s, &v[n]) != 0)
                break;
        }
        if (n == 9) {                            /* rx bytes = campo 1, tx bytes = campo 9 */
            z->rede_ok = 1;
            z->rx = v[0];
            z->tx = v[8];
        }
        break;
    }
    fclose(f);
}

int zsys_le(zsys *z, const char *raiz)
{
    le_cpu(z, raiz);
    z->ram = le_ram(raiz);
    z->disco = le_disco(raiz, "/", 0);
    z->disco_dados = le_disco(raiz, "/mnt/android-data", 1);
    le_bateria(z, raiz);
    le_rede(z, raiz);
    return 0;
}

zsys_nivel zsys_avalia(const zsys *z, const zlimiar *l, int item)
{
    int v, esc = 1, at, pe;
    if (item < 0 || item >= ZI_N)
        return ZN_SEM_DADO;
    switch (item) {
    case ZI_CPU: v = z->cpu; break;
    case ZI_RAM: v = z->ram; break;
    case ZI_DISCO: v = z->disco; break;
    case ZI_BATERIA: v = z->bateria; break;
    default: v = z->temp_bat; esc = 10; break;   /* limiar em graus, leitura em decimos */
    }
    if (v < 0)
        return ZN_SEM_DADO;
    at = l->atencao[item];
    pe = l->perigo[item];
    if (item == ZI_BATERIA) {                    /* bateria: menor e pior; carregando nunca e perigo */
        if (z->carregando)
            return ZN_OK;
        if (v <= pe)
            return ZN_PERIGO;
        return v <= at ? ZN_ATENCAO : ZN_OK;
    }
    if (v >= pe * esc)
        return ZN_PERIGO;
    return v >= at * esc ? ZN_ATENCAO : ZN_OK;
}

unsigned long long zsys_rede_delta(unsigned long long antes, unsigned long long agora)
{
    return agora >= antes ? agora - antes : agora;
}

/* chaves de /etc/zwatcher.conf: nome, item, 1 se e o perigo */
static const struct { const char *nome; int item; int perigo; } CHAVES[] = {
    {"cpu_atencao", ZI_CPU, 0},       {"cpu_perigo", ZI_CPU, 1},
    {"ram_atencao", ZI_RAM, 0},       {"ram_perigo", ZI_RAM, 1},
    {"disco_atencao", ZI_DISCO, 0},   {"disco_perigo", ZI_DISCO, 1},
    {"bateria_atencao", ZI_BATERIA, 0}, {"bateria_perigo", ZI_BATERIA, 1},
    {"temp_atencao", ZI_TEMP, 0},     {"temp_perigo", ZI_TEMP, 1},
};

/* inteiro 0..100 com 1 a 3 digitos */
static int limiar_valido(const char *s, int *out)
{
    size_t i, n = strlen(s);
    long v;
    if (n == 0 || n > 3)
        return -1;
    for (i = 0; i < n; i++)
        if (s[i] < '0' || s[i] > '9')
            return -1;
    v = strtol(s, NULL, 10);
    if (v > 100)
        return -1;
    *out = (int)v;
    return 0;
}

static int par_valido(const zlimiar *l, int item)
{
    if (item == ZI_BATERIA)
        return l->perigo[item] <= l->atencao[item];
    return l->perigo[item] >= l->atencao[item];
}

void zlimiar_carrega(zlimiar *l, const char *conf)
{
    char linha[ZCONF_LINE];
    char *k, *v;
    size_t j;
    int i, val;
    FILE *f;

    for (i = 0; i < ZI_N; i++) {
        l->atencao[i] = AT_PADRAO[i];
        l->perigo[i] = PE_PADRAO[i];
    }
    f = fopen(conf, "r");
    if (!f)
        return;
    while (fgets(linha, sizeof linha, f)) {
        if (!strchr(linha, '\n') && !feof(f)) {  /* linha maior que o buffer: descarta o resto */
            int c;
            while ((c = fgetc(f)) != EOF && c != '\n')
                ;
            continue;
        }
        if (!zconf_line(linha, &k, &v))
            continue;
        for (j = 0; j < sizeof CHAVES / sizeof CHAVES[0]; j++) {
            if (strcmp(k, CHAVES[j].nome) != 0)
                continue;
            i = CHAVES[j].item;
            if (limiar_valido(v, &val) != 0)
                val = CHAVES[j].perigo ? PE_PADRAO[i] : AT_PADRAO[i];
            if (CHAVES[j].perigo)
                l->perigo[i] = val;
            else
                l->atencao[i] = val;
        }
    }
    fclose(f);
    for (i = 0; i < ZI_N; i++)
        if (!par_valido(l, i)) {
            l->atencao[i] = AT_PADRAO[i];
            l->perigo[i] = PE_PADRAO[i];
        }
}
