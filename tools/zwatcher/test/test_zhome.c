/* Testes da Tela Dispositivo (zhome): redesenho parcial, SEM_DADO, toque, formatos e extremos.
 * Roda no servidor com o quadro em memoria e as fontes do host (mesma cadeia do aparelho). */
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zhome.h"
#include "zui.h"
#include "zfont.h"
#include "zsys.h"

static int fails_n = 0, checks_n = 0;
#define CHECA(c) do { checks_n++; if (!(c)) { fails_n++; fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define W 1024
#define H 600
static uint32_t snap_a[W * H], snap_b[W * H], snap_c[W * H];

/* mesmos retangulos dos cartoes de zhome.c (cartoes: hora, BT, Wi-Fi, bateria no topo; 4 medidores; 4 tiles) */
static const zrect CARTOES[12] = {
    {940, 8, 70, 40}, {653, 14, 62, 28}, {727, 14, 80, 28}, {819, 14, 70, 28},
    {28, 111, 236, 182}, {272, 111, 236, 182}, {516, 111, 236, 182}, {760, 111, 236, 182},
    {28, 303, 235, 39}, {273, 303, 235, 39}, {517, 303, 235, 39}, {762, 303, 235, 39},
};
enum { C_CPU = 4, C_RAM, C_DISCO, C_BAT, C_REDE = 8, C_LIGADO, C_TEMP, C_TAILNET };

static zlimiar LIM;

static zsys normal(void) {
    zsys z;
    memset(&z, 0, sizeof z);
    z.cpu = 28; z.ram = 61; z.disco = 47; z.disco_dados = 34; z.bateria = 76;
    z.carregando = 0; z.na_tomada = 0; z.temp_bat = 360; z.rede_ok = 1;
    z.rx = 4280000000ULL; z.tx = 1370000000ULL;
    return z;
}

static zhome_extra extra_ok(void) {
    zhome_extra e = { .tailnet = 1, .bt = 0, .wifi = 4, .ligado_s = 273840, .hora_ok = 1,
                      .hora = 18, .minuto = 37, .dia_semana = 2, .dia = 16, .mes = 12 };
    return e;
}

static void tira(uint32_t *dst) {
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) dst[y * W + x] = zui_get(x, y);
}

static int dentro(zrect r, int x, int y) {
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

/* pixels que mudaram entre a e b: todos dentro de algum retangulo permitido */
static int mudou_so_em(const uint32_t *a, const uint32_t *b, const zrect *perm, int n, int *total) {
    int fora = 0;
    *total = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            if (a[y * W + x] == b[y * W + x]) continue;
            (*total)++;
            int ok = 0;
            for (int i = 0; i < n && !ok; i++) ok = dentro(perm[i], x, y);
            if (!ok) fora++;
        }
    return fora;
}

static int iguais(const uint32_t *a, const uint32_t *b) {
    for (int i = 0; i < W * H; i++)
        if (a[i] != b[i]) return 0;
    return 1;
}

static void carrega_fontes(void) {
    static const char *const F[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuMathTeXGyre.ttf",
    };
    CHECA(zfont_init(F, 3) == 3);
    zlimiar_carrega(&LIM, "/nao/existe/zwatcher.conf");
}

/* ---------- formatos ---------- */

static void testa_formatos(void) {
    char b[64];
    CHECA(zhome_fmt_pct(b, sizeof b, -1) > 0 && strcmp(b, "--") == 0);
    CHECA(zhome_fmt_pct(b, sizeof b, 28) > 0 && strcmp(b, "28%") == 0);
    CHECA(zhome_fmt_pct(b, sizeof b, 100) > 0 && strcmp(b, "100%") == 0);
    CHECA(zhome_fmt_bytes(b, sizeof b, 1536) > 0 && strcmp(b, "1.50 KB") == 0);
    CHECA(zhome_fmt_bytes(b, sizeof b, 0) > 0 && strcmp(b, "0.00 B") == 0);
    CHECA(zhome_fmt_bytes(b, sizeof b, ULLONG_MAX) > 0 && strcmp(b, "16777216 TB") == 0);
    CHECA(zhome_fmt_ligado(b, sizeof b, -1) == -1);
    CHECA(zhome_fmt_ligado(b, sizeof b, 59) > 0 && strcmp(b, "0min") == 0);
    CHECA(zhome_fmt_ligado(b, sizeof b, 3700) > 0 && strcmp(b, "1h 1min") == 0);
    CHECA(zhome_fmt_ligado(b, sizeof b, 90061) > 0 && strcmp(b, "1d 1h") == 0);
    CHECA(zhome_fmt_rede(b, sizeof b, 4280000000ULL, 1370000000ULL) > 0);
    CHECA(strcmp(b, "↓ 3.99 GB ↑ 1.28 GB") == 0);
    /* a rede em TB, no pior caso, ainda cabe na caixa do cartao (187 px de texto) em 9 px */
    CHECA(zhome_fmt_rede(b, sizeof b, ULLONG_MAX, ULLONG_MAX) > 0);
    CHECA(zfont_text_w(9, b) <= 187);
    CHECA(zfont_text_w(13, b) <= 187 || zfont_text_w(12, b) <= 187 || zfont_text_w(11, b) <= 187);
    /* buffer pequeno: nao escreve estouro, devolve erro */
    CHECA(zhome_fmt_rede(b, 4, 1, 1) == -1);
}

/* ---------- redesenho parcial ---------- */

static void testa_parcial_so_no_cartao(void) {
    zsys a = normal(), b = a;
    zhome_extra e = extra_ok();
    int total = 0;
    zui_open_mem(W, H);
    zhome_extra_set(&e);
    zhome_desenha(&a, &LIM, 1);
    tira(snap_a);

    /* so a CPU muda: nenhum pixel fora do cartao da CPU pode mudar */
    b.cpu = 55;
    zhome_desenha(&b, &LIM, 0);
    tira(snap_b);
    CHECA(mudou_so_em(snap_a, snap_b, &CARTOES[C_CPU], 1, &total) == 0);
    CHECA(total > 0);

    /* so a Rede muda (tile) */
    zsys c = b;
    c.rx = 9000000000ULL;
    zhome_desenha(&c, &LIM, 0);
    tira(snap_c);
    CHECA(mudou_so_em(snap_b, snap_c, &CARTOES[C_REDE], 1, &total) == 0);
    CHECA(total > 0);

    /* parcial == completo, pixel a pixel */
    zhome_desenha(&c, &LIM, 1);
    tira(snap_b);
    CHECA(iguais(snap_b, snap_c));
    zui_close();
}

/* fuzz: sequencia de estados aleatorios; o parcial sempre igual ao completo do mesmo estado */
static unsigned rs = 777u;
static unsigned rnd(void) { rs = rs * 1103515245u + 12345u; return (rs >> 8) & 0xffffffu; }
static int rv(int lo, int hi) { return lo + (int)(rnd() % (unsigned)(hi - lo + 1)); }

static void estado_aleatorio(zsys *z, zhome_extra *e) {
    z->cpu = rv(-1, 100); z->ram = rv(-1, 100); z->disco = rv(-1, 100); z->disco_dados = rv(-1, 100);
    z->bateria = rv(-1, 100); z->carregando = rv(0, 1); z->temp_bat = rv(-1, 1000);
    z->rede_ok = rv(0, 1); z->rx = ((unsigned long long)rnd() << 20) ^ rnd(); z->tx = rnd();
    e->tailnet = rv(-1, 1); e->bt = rv(-1, 1); e->wifi = rv(-1, 4); e->ligado_s = rv(-1, 200000);
    e->hora_ok = rv(0, 1); e->hora = rv(0, 23); e->minuto = rv(0, 59); e->dia_semana = rv(0, 6);
    e->dia = rv(0, 31); e->mes = rv(0, 12);
}

static void testa_fuzz_parcial_igual_ao_completo(void) {
    zsys z = normal();
    zhome_extra e = extra_ok();
    int total = 0;
    (void)total;
    zui_open_mem(W, H);
    zhome_desenha(&z, &LIM, 1);
    for (int k = 0; k < 60; k++) {
        estado_aleatorio(&z, &e);
        zhome_extra_set(&e);
        zhome_desenha(&z, &LIM, 0);
        tira(snap_a);
        zhome_desenha(&z, &LIM, 1);
        tira(snap_b);
        if (!iguais(snap_a, snap_b)) {
            CHECA(iguais(snap_a, snap_b));
            break;
        }
    }
    zui_close();
}

/* ---------- SEM_DADO ---------- */

static void testa_sem_dado(void) {
    zsys z;
    zhome_extra e = { .tailnet = -1, .bt = -1, .wifi = -1, .ligado_s = -1, .hora_ok = 0 };
    int total = 0;
    uint32_t verde_cpu = 0;
    /* ponto no anel do medidor CPU a 150 graus: dentro do progresso de 28% (de 180 a 129,6 graus) */
    double s = 236.0 / 230.0, cx = 28 + 115 * s, cy = 111 + 120 * s, R = 90 * s;
    int px = (int)(cx + R * cos(150.0 * 3.14159265358979 / 180)), py = (int)(cy - R * sin(150.0 * 3.14159265358979 / 180));
    memset(&z, 0, sizeof z);
    z.cpu = z.ram = z.disco = z.bateria = z.temp_bat = -1;
    z.disco_dados = -1;
    z.rede_ok = 0;
    zui_open_mem(W, H);
    zhome_extra_set(&e);
    zhome_desenha(&z, &LIM, 1);
    tira(snap_a);
    verde_cpu = zui_get(px, py);
    CHECA(verde_cpu != 0x34d39au);       /* sem dado: nada de cor de saude no anel */

    /* SEM_DADO -> OK -> SEM_DADO: a troca repinta o cartao e volta igual */
    z = normal();
    zhome_desenha(&z, &LIM, 0);
    CHECA(zui_get(px, py) == 0x34d39au); /* com dado (28%): progresso na cor de saude */
    zsys sem;
    memset(&sem, 0, sizeof sem);
    sem.cpu = sem.ram = sem.disco = sem.bateria = sem.temp_bat = -1;
    sem.disco_dados = -1;
    zhome_desenha(&sem, &LIM, 0);
    tira(snap_b);
    CHECA(mudou_so_em(snap_a, snap_b, CARTOES, 12, &total) == 0);
    zhome_desenha(&sem, &LIM, 1);
    tira(snap_c);
    CHECA(iguais(snap_b, snap_c));

    char b[16];
    CHECA(zhome_fmt_pct(b, sizeof b, -1) > 0 && strcmp(b, "--") == 0);
    zui_close();
}

/* ---------- toque ---------- */

static void testa_toque(void) {
    /* engrenagem: alvo de 44 px centrado em (919, 28) */
    CHECA(zhome_toque(919, 28) == ZH_CONFIG);
    CHECA(zhome_toque(897, 6) == ZH_CONFIG);
    CHECA(zhome_toque(940, 49) == ZH_CONFIG);
    CHECA(zhome_toque(941, 28) == ZH_NADA);
    CHECA(zhome_toque(896, 28) == ZH_NADA);
    CHECA(zhome_toque(919, 50) == ZH_NADA);
    /* TERMINAL: 816..1007 x 510..559 */
    CHECA(zhome_toque(816, 510) == ZH_TERMINAL);
    CHECA(zhome_toque(1007, 559) == ZH_TERMINAL);
    CHECA(zhome_toque(900, 540) == ZH_TERMINAL);
    CHECA(zhome_toque(1008, 520) == ZH_NADA);
    CHECA(zhome_toque(815, 520) == ZH_NADA);
    CHECA(zhome_toque(900, 560) == ZH_NADA);
    /* abas apagadas e a ativa nao respondem */
    CHECA(zhome_toque(100, 530) == ZH_NADA);     /* DISPOSITIVO */
    CHECA(zhome_toque(300, 530) == ZH_NADA);     /* SERVIDOR */
    CHECA(zhome_toque(500, 530) == ZH_NADA);     /* PROJETOS */
    CHECA(zhome_toque(700, 530) == ZH_NADA);     /* AGENTES */
    /* o resto da tela */
    CHECA(zhome_toque(680, 28) == ZH_NADA);      /* chip BT */
    CHECA(zhome_toque(1000, 20) == ZH_NADA);     /* relogio */
    CHECA(zhome_toque(500, 300) == ZH_NADA);     /* medidores */
}

/* ---------- extremos: texto longo e valores no limite, sem sair do cartao ---------- */

static void testa_extremos(void) {
    zsys z = normal(), x;
    zhome_extra e = extra_ok();
    int total = 0;
    zui_open_mem(W, H);
    zhome_extra_set(&e);
    zhome_desenha(&z, &LIM, 1);
    tira(snap_a);

    x = z;
    x.cpu = 100; x.ram = 100; x.disco = 100; x.bateria = 0; x.carregando = 0;
    x.temp_bat = 1000; x.rx = ULLONG_MAX; x.tx = ULLONG_MAX; x.disco_dados = 100;
    e.ligado_s = 9999999999LL; e.tailnet = 0; e.wifi = 0; e.bt = 1;
    zhome_extra_set(&e);
    zhome_desenha(&x, &LIM, 0);
    tira(snap_b);
    {
        /* tudo o que mudou esta dentro de algum cartao (nenhum vazamento para o painel) */
        int fora = mudou_so_em(snap_a, snap_b, CARTOES, 12, &total);
        CHECA(fora == 0);
        CHECA(total > 0);
    }
    /* completo com os mesmos valores: parcial == completo */
    zhome_desenha(&x, &LIM, 1);
    tira(snap_c);
    CHECA(iguais(snap_b, snap_c));
    zui_close();
}

int main(void) {
    carrega_fontes();
    testa_formatos();
    testa_parcial_so_no_cartao();
    testa_fuzz_parcial_igual_ao_completo();
    testa_sem_dado();
    testa_toque();
    testa_extremos();
    zfont_close();
    printf("zhome: %d checagens, %d falhas\n", checks_n, fails_n);
    return fails_n ? 1 : 0;
}
