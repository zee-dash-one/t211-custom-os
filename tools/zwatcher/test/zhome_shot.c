/* Render de revisao da Tela Dispositivo no host: grava um .raw (BGRX, stride 4096) por cenario e
 * mede o tempo de desenho completo e de um cartao. Uso: zhome_shot DIR_SAIDA
 * Os PNG saem de fb2png.py (make -C tools/zwatcher shots). */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "zhome.h"
#include "zui.h"
#include "zfont.h"
#include "zsys.h"

#define W 1024
#define H 600
#define STRIDE 4096

static const char *FONTES[] = {
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuMathTeXGyre.ttf",
};

static zlimiar LIM;

static void grava_raw(const char *dir, const char *nome) {
    char path[512];
    unsigned char *linha = malloc(STRIDE);
    FILE *f;
    snprintf(path, sizeof path, "%s/%s.raw", dir, nome);
    f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    for (int y = 0; y < H; y++) {
        memset(linha, 0, STRIDE);
        for (int x = 0; x < W; x++) {
            uint32_t c = zui_get(x, y);
            linha[x * 4] = c & 0xff;
            linha[x * 4 + 1] = (c >> 8) & 0xff;
            linha[x * 4 + 2] = (c >> 16) & 0xff;
        }
        fwrite(linha, 1, STRIDE, f);
    }
    fclose(f);
    free(linha);
}

static zsys cenario_normal(void) {
    zsys z;
    memset(&z, 0, sizeof z);
    z.cpu = 28; z.ram = 61; z.disco = 47; z.disco_dados = 34; z.bateria = 76;
    z.carregando = 0; z.na_tomada = 0; z.temp_bat = 360; z.rede_ok = 1;
    z.rx = 4280000000ULL; z.tx = 1370000000ULL;
    return z;
}

static zsys cenario_alerta(void) {
    zsys z = cenario_normal();
    z.cpu = 74; z.ram = 93; z.disco = 85; z.bateria = 9; z.temp_bat = 420;
    z.rx = 187000000000ULL; z.tx = 9900000000ULL;
    return z;
}

static zsys cenario_sem_dados(void) {
    zsys z;
    memset(&z, 0, sizeof z);
    z.cpu = z.ram = z.disco = z.disco_dados = z.bateria = z.temp_bat = -1;
    return z;
}

static zhome_extra extra_normal(void) {
    zhome_extra e = { .tailnet = 1, .bt = 0, .wifi = 4, .ligado_s = 18 * 86400 + 3 * 3600,
                      .hora_ok = 1, .hora = 18, .minuto = 37, .dia_semana = 2, .dia = 16, .mes = 12 };
    return e;
}

static zhome_extra extra_alerta(void) {
    zhome_extra e = extra_normal();
    e.tailnet = 0;
    e.bt = 1;
    e.wifi = 2;
    e.ligado_s = 2 * 3600 + 14 * 60;
    return e;
}

static zhome_extra extra_sem(void) {
    zhome_extra e = { .tailnet = -1, .bt = -1, .wifi = -1, .ligado_s = -1, .hora_ok = 0 };
    return e;
}

static double agora_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

static int cmp_d(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

#define AMOSTRAS 201

static void mede(const zsys *z_a, const zsys *z_b) {
    static double tempos[AMOSTRAS];
    zsys z = *z_a;
    /* quadro completo */
    for (int i = 0; i < AMOSTRAS; i++) {
        double t0 = agora_us();
        zhome_desenha(z_a, &LIM, 1);
        tempos[i] = agora_us() - t0;
    }
    qsort(tempos, AMOSTRAS, sizeof tempos[0], cmp_d);
    printf("tempo quadro completo (mediana): %.0f us (min %.0f, max %.0f)\n", tempos[AMOSTRAS / 2], tempos[0], tempos[AMOSTRAS - 1]);
    /* um cartao: a CPU alterna entre dois valores, so o cartao da CPU repinta */
    zhome_desenha(z_a, &LIM, 1);
    for (int i = 0; i < AMOSTRAS; i++) {
        zsys w = z;
        w.cpu = (i & 1) ? z_b->cpu : z_a->cpu;
        double t0 = agora_us();
        zhome_desenha(&w, &LIM, 0);
        tempos[i] = agora_us() - t0;
    }
    qsort(tempos, AMOSTRAS, sizeof tempos[0], cmp_d);
    printf("tempo de um cartao (CPU, mediana): %.0f us (min %.0f, max %.0f)\n", tempos[AMOSTRAS / 2], tempos[0], tempos[AMOSTRAS - 1]);
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    zsys normal = cenario_normal(), alerta = cenario_alerta(), sem = cenario_sem_dados();
    zhome_extra e_normal = extra_normal(), e_alerta = extra_alerta(), e_sem = extra_sem();

    if (zfont_init(FONTES, 3) != 3) { fprintf(stderr, "fontes do host nao abriram\n"); return 2; }
    zlimiar_carrega(&LIM, "/nao/existe/zwatcher.conf");
    zui_open_mem(W, H);

    zhome_extra_set(&e_normal);
    zhome_desenha(&normal, &LIM, 1);
    grava_raw(dir, "normal");

    zhome_extra_set(&e_alerta);
    zhome_desenha(&alerta, &LIM, 1);
    grava_raw(dir, "atencao_perigo");

    zhome_extra_set(&e_sem);
    zhome_desenha(&sem, &LIM, 1);
    grava_raw(dir, "sem_dados");

    zhome_extra_set(&e_normal);
    zhome_trancado(1);
    zhome_desenha(&normal, &LIM, 1);
    grava_raw(dir, "trancado");
    zhome_extra_set(&e_alerta);
    zhome_desenha(&alerta, &LIM, 1);
    grava_raw(dir, "trancado_perigo");
    zhome_trancado(0);

    zhome_extra_set(&e_normal);
    mede(&normal, &alerta);
    zui_close();
    zfont_close();
    printf("raw gravados em %s\n", dir);
    return 0;
}
