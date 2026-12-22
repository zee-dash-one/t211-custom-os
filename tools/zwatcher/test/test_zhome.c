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
    CHECA(zhome_fmt_bytes(b, sizeof b, 1536) > 0 && strcmp(b, "1.54 KB") == 0);
    CHECA(zhome_fmt_bytes(b, sizeof b, 0) > 0 && strcmp(b, "0.00 B") == 0);
    CHECA(zhome_fmt_bytes(b, sizeof b, ULLONG_MAX) > 0 && strcmp(b, "18446744 TB") == 0);
    CHECA(zhome_fmt_bytes(b, sizeof b, 1000000000ULL) > 0 && strcmp(b, "1.00 GB") == 0);
    CHECA(zhome_fmt_ligado(b, sizeof b, -1) == -1);
    CHECA(zhome_fmt_ligado(b, sizeof b, 59) > 0 && strcmp(b, "0min") == 0);
    CHECA(zhome_fmt_ligado(b, sizeof b, 3700) > 0 && strcmp(b, "1h 1min") == 0);
    CHECA(zhome_fmt_ligado(b, sizeof b, 90061) > 0 && strcmp(b, "1d 1h") == 0);
    CHECA(zhome_fmt_rede(b, sizeof b, 4280000000ULL, 1370000000ULL) > 0);
    CHECA(strcmp(b, "↓ 4.28 GB ↑ 1.37 GB") == 0);
    /* a rede em TB, no pior caso, ainda cabe na caixa do cartao (187 px de texto) em 9 px */
    CHECA(zhome_fmt_rede(b, sizeof b, ULLONG_MAX, ULLONG_MAX) > 0);
    CHECA(strcmp(b, "↓ 18446744 TB ↑ 18446744 TB") == 0);
    CHECA(zfont_text_w(9, b) <= 187);
    CHECA(zfont_text_w(13, b) <= 187 || zfont_text_w(12, b) <= 187 || zfont_text_w(11, b) <= 187);
    CHECA(zhome_fmt_temp(b, sizeof b, 396) > 0 && strcmp(b, "39 °C") == 0);   /* trunca, nao arredonda */
    CHECA(zhome_fmt_temp(b, sizeof b, 405) > 0 && strcmp(b, "40 °C") == 0);
    CHECA(zhome_fmt_temp(b, sizeof b, -1) > 0 && strcmp(b, "--") == 0);
    /* buffer pequeno: nao escreve estouro, devolve erro */
    CHECA(zhome_fmt_rede(b, 4, 1, 1) == -1);
    CHECA(zhome_fmt_bytes(b, sizeof b, 999) > 0 && strcmp(b, "999 B") == 0);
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


/* ---------- quadro x fb: o fb recebe o quadro inteiro quando tudo=1 ---------- */

static unsigned char FB[4096 * H];

static int fb_igual_quadro(void) {
    int diff = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint32_t c = zui_get(x, y);
            const unsigned char *p = FB + y * 4096 + x * 4;
            if (p[0] != (c & 0xff) || p[1] != ((c >> 8) & 0xff) || p[2] != ((c >> 16) & 0xff)) diff++;
        }
    return diff;
}

static void testa_fb(void) {
    zsys z = normal(), z2;
    zhome_extra e = extra_ok();
    memset(FB, 0x55, sizeof FB);
    zui_open_fake(W, H, FB, 4096);
    zhome_extra_set(&e);
    zhome_desenha(&z, &LIM, 1);
    CHECA(fb_igual_quadro() == 0);           /* abas, topo, painel e logo chegam ao fb */
    z2 = z;
    z2.cpu = 55;
    zhome_desenha(&z2, &LIM, 0);
    CHECA(fb_igual_quadro() == 0);           /* parcial: so o cartao da CPU */
    zhome_desenha(&z2, &LIM, 1);
    CHECA(fb_igual_quadro() == 0);
    zui_close();
}

/* ---------- pilula e arco por cartao (cor, palavra e posicao) ---------- */

#define COR_OK 0x34d39au
#define COR_ATENC 0xf5cc2fu
#define COR_PERIGO 0xd93526u
#define COR_TRILHO 0x2a2c3au

/* a borda da pilula e a cor do nivel com alfa 0,33 sobre o painel: compara a mistura exata (+-3) */
static int mistura_igual(uint32_t pixel, uint32_t bg, uint32_t cor) {
    for (int sh = 0; sh < 24; sh += 8) {
        int b = (int)((bg >> sh) & 255), c = (int)((cor >> sh) & 255), p = (int)((pixel >> sh) & 255);
        int esp = b + (int)(0.33 * (c - b) + (c >= b ? 0.5 : -0.5));
        if (p < esp - 3 || p > esp + 3) return 0;
    }
    return 1;
}

/* geometria do medidor i (mesma de zhome.c: svg 230 escalado para 236) */
static void geo(int i, double *cx, double *cy, double *R) {
    double s = 236.0 / 230.0;
    *cx = CARTOES[C_CPU + i].x + 115 * s;
    *cy = 111 + 120 * s;
    *R = 90 * s;
}

static uint32_t ponto(int i, double graus) {
    double cx, cy, R, rad = graus * 3.14159265358979 / 180;
    geo(i, &cx, &cy, &R);
    return zui_get((int)(cx + R * cos(rad)), (int)(cy - R * sin(rad)));
}

/* o arco de v% (de 180 graus ate 180 - 1,8 v) tem a cor do nivel no meio e trilho depois do fim */
static void checa_arco(int i, int v, uint32_t cor) {
    if (v > 0) CHECA(ponto(i, 180.0 - 0.9 * v) == cor);
    if (v < 95) CHECA(ponto(i, 180.0 - 1.8 * v - 8) == COR_TRILHO);
}

/* pilula: largura = texto "simbolo palavra" + 18, borda na cor do nivel (nao so proxima) */
static void checa_pilula(int i, const char *est, uint32_t cor_esperada) {
    const zrect r = CARTOES[C_CPU + i];
    int row = r.y + 161 + 10, x0 = -1, x1 = -1;
    uint32_t bg = zui_get(r.x + 2, row);
    for (int x = r.x; x < r.x + r.w; x++)
        if (zui_get(x, row) != bg) { x0 = x; break; }
    for (int x = r.x + r.w - 1; x >= r.x; x--)
        if (zui_get(x, row) != bg) { x1 = x; break; }
    CHECA(x0 >= 0 && x1 > x0);
    if (x0 < 0 || x1 <= x0) return;
    CHECA(x1 - x0 + 1 == zfont_text_w(12, est) + 18);
    CHECA(mistura_igual(zui_get(x0, row), bg, cor_esperada));
}

static void testa_pilulas_e_arcos(void) {
    zsys z = normal();
    zhome_extra e = extra_ok();
    zui_open_mem(W, H);
    zhome_extra_set(&e);
    /* normal: CPU 28, RAM 61, DISCO 47, BATERIA 76 (todos OK) */
    zhome_desenha(&z, &LIM, 1);
    checa_pilula(0, "✓ OK", COR_OK);
    checa_pilula(1, "✓ OK", COR_OK);
    checa_pilula(2, "✓ OK", COR_OK);
    checa_pilula(3, "✓ OK", COR_OK);
    checa_arco(0, 28, COR_OK);
    checa_arco(1, 61, COR_OK);          /* RAM nao invertida: 61% cheio, nao 39% */
    checa_arco(2, 47, COR_OK);
    checa_arco(3, 76, COR_OK);          /* bateria cheia e verde */
    /* alerta: CPU 74 atencao, RAM 93 perigo, DISCO 85 atencao, BATERIA 9 perigo */
    z.cpu = 74; z.ram = 93; z.disco = 85; z.bateria = 9;
    zhome_desenha(&z, &LIM, 0);
    checa_pilula(0, "△ Atenção", COR_ATENC);
    checa_pilula(1, "× Perigo", COR_PERIGO);
    checa_pilula(2, "△ Atenção", COR_ATENC);
    checa_pilula(3, "× Perigo", COR_PERIGO);
    checa_arco(0, 74, COR_ATENC);
    checa_arco(1, 93, COR_PERIGO);
    checa_arco(3, 9, COR_PERIGO);
    /* 0% e 100%: sem progresso e progresso cheio */
    z.cpu = 0; z.ram = 100; z.disco = -1; z.bateria = 100;
    zhome_desenha(&z, &LIM, 0);
    CHECA(ponto(0, 90) == COR_TRILHO);
    CHECA(ponto(1, 1) == COR_PERIGO);  /* RAM 100% e perigo, o progresso e vermelho */
    CHECA(ponto(3, 90) == COR_OK);
    /* sem dado: pilula neutra e nenhum progresso */
    checa_pilula(2, "-- sem dado", 0x858196u);
    CHECA(ponto(2, 90) == COR_TRILHO);
    zui_close();
}

/* bateria carregando e na tomada: texto pequeno ao lado de BATERIA (muda so esse cartao) */
static void testa_bateria_estado(void) {
    zsys a = normal(), b;
    zhome_extra e = extra_ok();
    int total = 0;
    zui_open_mem(W, H);
    zhome_extra_set(&e);
    zhome_desenha(&a, &LIM, 1);
    tira(snap_a);
    b = a;
    b.carregando = 1;
    zhome_desenha(&b, &LIM, 0);
    tira(snap_b);
    CHECA(mudou_so_em(snap_a, snap_b, &CARTOES[C_BAT], 1, &total) == 0);
    CHECA(total > 0);
    b = a;
    b.na_tomada = 1;
    zhome_desenha(&b, &LIM, 0);
    tira(snap_c);
    CHECA(mudou_so_em(snap_a, snap_c, &CARTOES[C_BAT], 1, &total) == 0);
    CHECA(total > 0);
    zui_close();
}

/* trancada: cadeado so na faixa do subtitulo, na engrenagem e na aba TERMINAL; cartoes e toque iguais */
static void testa_trancado(void) {
    static const zrect PERM[3] = {{560, 60, 450, 36}, {897, 6, 44, 44}, {816, 510, 192, 50}};
    zsys a = normal(), b = a;
    zhome_extra e = extra_ok();
    int total = 0;
    zui_open_mem(W, H);
    zhome_extra_set(&e);
    zhome_trancado(0);
    zhome_desenha(&a, &LIM, 1);
    tira(snap_a);
    zhome_trancado(1);
    zhome_desenha(&a, &LIM, 1);
    tira(snap_b);
    CHECA(mudou_so_em(snap_a, snap_b, PERM, 3, &total) == 0);
    CHECA(total > 500);                              /* o cadeado aparece */
    for (int i = 0; i < 3; i++) {                    /* nas tres marcas */
        int n = 0;
        for (int y = PERM[i].y; y < PERM[i].y + PERM[i].h; y++)
            for (int x = PERM[i].x; x < PERM[i].x + PERM[i].w; x++) n += snap_a[y * W + x] != snap_b[y * W + x];
        CHECA(n > 20);
    }
    CHECA(zhome_toque(919, 28) == ZH_CONFIG);        /* os alvos nao mudam */
    CHECA(zhome_toque(900, 535) == ZH_TERMINAL);
    /* parcial na trancada: so o cartao muda e o cadeado fica */
    b.cpu = 81;
    zhome_desenha(&b, &LIM, 0);
    tira(snap_c);
    CHECA(mudou_so_em(snap_b, snap_c, &CARTOES[C_CPU], 1, &total) == 0);
    zhome_desenha(&b, &LIM, 1);
    tira(snap_b);
    CHECA(iguais(snap_b, snap_c));
    /* destrancar volta ao quadro de sempre */
    zhome_trancado(0);
    zhome_desenha(&a, &LIM, 1);
    tira(snap_b);
    CHECA(iguais(snap_a, snap_b));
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
    testa_fb();
    testa_pilulas_e_arcos();
    testa_bateria_estado();
    testa_trancado();
    zfont_close();
    printf("zhome: %d checagens, %d falhas\n", checks_n, fails_n);
    return fails_n ? 1 : 0;
}
