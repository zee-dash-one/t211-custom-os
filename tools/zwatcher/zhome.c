/* Tela Dispositivo: topo, medidores, cartoes e abas. Geometria e cores tiradas do mockup (tela Dispositivo),
 * medidas em 1024x600. O anel do medidor e um SDF so dentro da sua caixa; os glifos que a fonte nao tem sao
 * desenhados em vetor. Cada cartao guarda o estado que desenhou: so repinta quando ele muda. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "zhome.h"
#include "zui.h"
#include "zfont.h"

#define PI_D 3.14159265358979323846

/* cores (tokens do mockup). Lavanda fica so em interacao (engrenagem, TERMINAL, aba ativa). */
#define HC_FUNDO   0x0b0c12u
#define HC_SUPERF  0x181a26u
#define HC_BORDA   0x303140u
#define HC_TEXTO   0xe8e6f0u
#define HC_TEXTO2  0xb0adbfu
#define HC_TEXTO3  0x858196u
#define HC_LAV     0xb6a4ecu
#define HC_LAVFUN  0x262246u
#define HC_OK      0x34d39au
#define HC_ATENC   0xf5cc2fu
#define HC_PERIGO  0xd93526u
#define HC_TRILHO  0x2a2c3au
#define HC_GEO     0x77738du
#define HC_DESAB   0x4a4760u

/* painel (medidores e cartoes): retangulo com chanfro de 14 px, gradiente vertical */
#define PN_X 16
#define PN_Y 97
#define PN_W 992
#define PN_H 389
#define PN_CH 14
#define PN_TOPO_R 22
#define PN_TOPO_G 25
#define PN_TOPO_B 38
#define PN_BASE_R 14
#define PN_BASE_G 16
#define PN_BASE_B 24

#define TOPO_H 56
#define GS (236.0 / 230.0)   /* escala do svg do mockup (viewBox 230) para 236 px */

enum { CD_HORA, CD_BT, CD_WIFI, CD_BATCHIP, CD_CPU, CD_RAM, CD_DISCO, CD_BAT,
       CD_REDE, CD_LIGADO, CD_TEMP, CD_TAILNET, CD_N };
enum { TP_HORA, TP_CHIP_BT, TP_CHIP_WIFI, TP_CHIP_BAT, TP_MEDIDOR, TP_TILE };
enum { IC_NENHUM, IC_CPU, IC_RAM, IC_DISCO, IC_BAT, IC_REDE, IC_RELOGIO, IC_TERMO, IC_LOOP, IC_GEAR };

typedef struct {
    zrect r;
    int tipo;
    int icone;
    const char *rotulo;
    int com_estado;      /* 1: mostra o simbolo e a palavra do nivel (✓ OK, △ Atenção, × Perigo) */
} cartao;

static const cartao CARTAO[CD_N] = {
    {{940, 8, 70, 40}, TP_HORA, IC_NENHUM, NULL, 0},
    {{653, 14, 62, 28}, TP_CHIP_BT, IC_NENHUM, "BT", 0},
    {{727, 14, 80, 28}, TP_CHIP_WIFI, IC_NENHUM, "Wi-Fi", 0},
    {{819, 14, 70, 28}, TP_CHIP_BAT, IC_BAT, NULL, 0},
    {{28, 111, 236, 182}, TP_MEDIDOR, IC_CPU, "CPU", 1},
    {{272, 111, 236, 182}, TP_MEDIDOR, IC_RAM, "RAM", 1},
    {{516, 111, 236, 182}, TP_MEDIDOR, IC_DISCO, "DISCO", 1},
    {{760, 111, 236, 182}, TP_MEDIDOR, IC_BAT, "BATERIA", 1},
    {{28, 303, 235, 39}, TP_TILE, IC_REDE, "Rede", 0},
    {{273, 303, 235, 39}, TP_TILE, IC_RELOGIO, "Ligado há", 0},
    {{517, 303, 235, 39}, TP_TILE, IC_TERMO, "Temp", 1},
    {{762, 303, 235, 39}, TP_TILE, IC_LOOP, "tailnet", 0},
};

/* estado de um cartao: o que o desenho usa. Tudo que aparece na tela esta aqui (comparado para repintar). */
typedef struct {
    int valor;           /* 0..100 para medidor, barras para Wi-Fi, bateria no chip; -1 sem dado */
    int nivel;           /* zsys_nivel */
    int neutro;          /* 1: valor em cor neutra (nao e saude) */
    char txt[2][40];    /* [0] valor principal, [1] texto pequeno */
} zh_st;

static zhome_extra extra = { .tailnet = -1, .bt = -1, .wifi = -1, .ligado_s = -1 };
static int trancado;   /* 1 = tela trancada (cadeado; TERMINAL e Config pedem o PIN) */
static zh_st cache[CD_N];
static int cache_ok[CD_N];

void zhome_extra_set(const zhome_extra *e) { extra = *e; }
void zhome_trancado(int on) { trancado = on ? 1 : 0; }

/* ---------- formatos ---------- */

int zhome_fmt_pct(char *dst, size_t n, int v) {
    int k;
    if (v < 0) k = snprintf(dst, n, "--");
    else k = snprintf(dst, n, "%d%%", v);
    return (k < 0 || (size_t)k >= n) ? -1 : k;
}

/* base 1000 (como o rotulo do mockup e das operadoras): 1 KB = 1000 B */
int zhome_fmt_bytes(char *dst, size_t n, unsigned long long b) {
    static const char *const UN[] = {"B", "KB", "MB", "GB", "TB"};
    double v = (double)b;
    int i = 0, prec, k;
    while (v >= 1000.0 && i < 4) { v /= 1000.0; i++; }
    prec = v < 10 ? 2 : v < 100 ? 1 : 0;
    k = snprintf(dst, n, "%.*f %s", prec, v, UN[i]);
    return (k < 0 || (size_t)k >= n) ? -1 : k;
}

int zhome_fmt_temp(char *dst, size_t n, int decimos_c) {
    int k;
    if (decimos_c < 0) k = snprintf(dst, n, "--");
    else k = snprintf(dst, n, "%d °C", decimos_c / 10);   /* trunca: 39,6 vira 39 */
    return (k < 0 || (size_t)k >= n) ? -1 : k;
}

int zhome_fmt_ligado(char *dst, size_t n, long long s) {
    long long d, h, m;
    int k;
    if (s < 0) return -1;
    d = s / 86400; h = (s % 86400) / 3600; m = (s % 3600) / 60;
    if (d > 0) k = snprintf(dst, n, "%lldd %lldh", d, h);
    else if (h > 0) k = snprintf(dst, n, "%lldh %lldmin", h, m);
    else k = snprintf(dst, n, "%lldmin", m);
    return (k < 0 || (size_t)k >= n) ? -1 : k;
}

int zhome_fmt_rede(char *dst, size_t n, unsigned long long rx, unsigned long long tx) {
    char a[24], b[24];
    int k;
    if (zhome_fmt_bytes(a, sizeof a, rx) < 0 || zhome_fmt_bytes(b, sizeof b, tx) < 0) return -1;
    k = snprintf(dst, n, "↓ %s ↑ %s", a, b);
    return (k < 0 || (size_t)k >= n) ? -1 : k;
}

/* ---------- niveis ---------- */

static uint32_t cor_nivel(zsys_nivel nv) {
    switch (nv) {
    case ZN_OK: return HC_OK;
    case ZN_ATENCAO: return HC_ATENC;
    case ZN_PERIGO: return HC_PERIGO;
    default: return HC_TEXTO3;
    }
}

static const char *simbolo_nivel(zsys_nivel nv) {
    switch (nv) {
    case ZN_OK: return "✓";
    case ZN_ATENCAO: return "△";
    case ZN_PERIGO: return "×";
    default: return "--";
    }
}

static const char *palavra_nivel(zsys_nivel nv) {
    switch (nv) {
    case ZN_OK: return "OK";
    case ZN_ATENCAO: return "Atenção";
    case ZN_PERIGO: return "Perigo";
    default: return "sem dado";
    }
}

/* ---------- texto e desenho basico ---------- */

static int larg(int px, const char *s) { return zfont_text_w(px, s); }

/* largura com espacamento entre letras (esp px a mais por letra, menos a ultima) */
static int larg_esp(int px, const char *s, int esp) {
    int w = 0, n = 0, k;
    uint32_t cp;
    const char *p = s;
    while ((k = zutf8_next(p, &cp)) > 0) {
        char c[8];
        memcpy(c, p, (size_t)k);
        c[k] = 0;
        w += zfont_text_w(px, c);
        p += k;
        n++;
    }
    return n > 0 ? w + esp * (n - 1) : 0;
}

/* y e o topo da linha; base e a linha de base */
static void escreve(int px, int x, int y, uint32_t c, const char *s) { zui_text(px, x, y, c, s); }

static void escreve_esp(int px, int x, int y, uint32_t c, const char *s, int esp) {
    int pen = x, k;
    uint32_t cp;
    const char *p = s;
    while ((k = zutf8_next(p, &cp)) > 0) {
        char ch[8];
        memcpy(ch, p, (size_t)k);
        ch[k] = 0;
        zui_text(px, pen, y, c, ch);
        pen += zfont_text_w(px, ch) + esp;
        p += k;
    }
}

/* topo da linha que centraliza texto de altura px dentro de uma caixa de altura h no y */
static int centro_y(int px, int y, int h) { return y + (h - zfont_line_h(px)) / 2; }

/* topo da linha para que a linha de base caia em base */
static int topo_base(int px, int base) { return base - zfont_ascent(px); }

static void caixa_cheia(zrect r, uint32_t borda, uint32_t fundo) {
    zui_fill(r, borda);
    zui_fill((zrect){r.x + 1, r.y + 1, r.w - 2, r.h - 2}, fundo);
}

/* chip arredondado: o fundo sob ele ja foi pintado pelo chamador */
static void chip(zrect r) {
    zui_rrect(r, 9, HC_BORDA, 1);
    zui_rrect((zrect){r.x + 1, r.y + 1, r.w - 2, r.h - 2}, 8, HC_SUPERF, 1);
}

static void seg(double x0, double y0, double x1, double y1, double th, uint32_t c) {
    zui_line(x0, y0, x1, y1, th, c, 1.0);
}

static void caixa_vazia(double x, double y, double w, double h, double th, uint32_t c) {
    seg(x, y, x + w, y, th, c);
    seg(x + w, y, x + w, y + h, th, c);
    seg(x + w, y + h, x, y + h, th, c);
    seg(x, y + h, x, y, th, c);
}

static void circulo(double cx, double cy, double r, double th, uint32_t c) {
    for (int i = 0; i < 32; i++) {
        double a0 = 2 * PI_D * i / 32, a1 = 2 * PI_D * (i + 1) / 32;
        seg(cx + r * cos(a0), cy - r * sin(a0), cx + r * cos(a1), cy - r * sin(a1), th, c);
    }
}

/* ---------- icones em vetor (cx, cy = centro, s = lado em px) ---------- */

static void icone_bateria(double cx, double cy, double s, uint32_t c) {
    double w = s * 0.85, h = s * 0.5, x = cx - s * 0.45, y = cy - h / 2;
    caixa_vazia(x, y, w, h, 1.4, c);
    zui_fill((zrect){(int)(x + w + 1), (int)(cy - s * 0.14), 2, (int)(s * 0.28 + 0.5)}, c);
}

static void icone(int tipo, double cx, double cy, double s, uint32_t c) {
    double h = s / 2;
    switch (tipo) {
    case IC_CPU:   /* quadrado com miolo */
        caixa_vazia(cx - h, cy - h, s, s, 1.3, c);
        zui_rrect((zrect){(int)(cx - s / 4), (int)(cy - s / 4), (int)(s / 2), (int)(s / 2)}, 0, c, 1);
        break;
    case IC_RAM:   /* retangulo largo */
        caixa_vazia(cx - h, cy - s * 0.3, s, s * 0.6, 1.3, c);
        break;
    case IC_DISCO: /* quadrado com tres linhas */
        caixa_vazia(cx - h, cy - h, s, s, 1.3, c);
        seg(cx - h + 2, cy - s / 4, cx + h - 2, cy - s / 4, 1.2, c);
        seg(cx - h + 2, cy, cx + h - 2, cy, 1.2, c);
        seg(cx - h + 2, cy + s / 4, cx + h - 2, cy + s / 4, 1.2, c);
        break;
    case IC_BAT:
        icone_bateria(cx, cy, s, c);
        break;
    case IC_REDE:  /* seta para cima a esquerda, para baixo a direita */
        seg(cx - s / 4, cy - h, cx - s / 4, cy + h, 1.4, c);
        seg(cx - s / 4, cy - h, cx - s / 2, cy - h / 2, 1.4, c);
        seg(cx - s / 4, cy - h, cx, cy - h / 2, 1.4, c);
        seg(cx + s / 4, cy - h, cx + s / 4, cy + h, 1.4, c);
        seg(cx + s / 4, cy + h, cx, cy + h / 2, 1.4, c);
        seg(cx + s / 4, cy + h, cx + s / 2, cy + h / 2, 1.4, c);
        break;
    case IC_RELOGIO:
        circulo(cx, cy, h, 1.3, c);
        seg(cx, cy, cx, cy - s * 0.3, 1.3, c);
        seg(cx, cy, cx + s * 0.25, cy, 1.3, c);
        break;
    case IC_TERMO:
        seg(cx, cy - h, cx, cy + s / 6, 1.6, c);
        zui_disc(cx, cy + s / 3, s / 4, c, 1);
        break;
    case IC_LOOP:  /* anel com cabeca de seta */
        circulo(cx, cy, h, 1.4, c);
        {
            double xy[6] = {cx + h - 1, cy - h - 3, cx + h + 3, cy - h + 3, cx + h - 4, cy - h + 3};
            zui_poly(xy, 3, c, 1);
        }
        break;
    case IC_GEAR:
        circulo(cx, cy, s * 0.32, 2.0, c);
        for (int i = 0; i < 8; i++) {
            double a = 2 * PI_D * i / 8;
            seg(cx + s * 0.32 * cos(a), cy - s * 0.32 * sin(a), cx + s * 0.5 * cos(a), cy - s * 0.5 * sin(a), 3.0, c);
        }
        zui_disc(cx, cy, s * 0.12, c, 1);
        break;
    default:
        break;
    }
}

/* cadeado: corpo cheio e arco em cima. (cx, cy) = centro do corpo; s = altura total */
static void cadeado(double cx, double cy, double s, uint32_t c, uint32_t fundo) {
    double w = s * 0.72, h = s * 0.52, r = s * 0.24, th = s * 0.11 < 1.4 ? 1.4 : s * 0.11;
    double ay = cy - h / 2;                               /* topo do corpo: base do arco */
    for (int i = 0; i < 16; i++) {
        double a0 = PI_D * i / 16, a1 = PI_D * (i + 1) / 16;
        seg(cx + r * cos(a0), ay - r * sin(a0), cx + r * cos(a1), ay - r * sin(a1), th, c);
    }
    seg(cx - r, ay, cx - r, ay + 1, th, c);
    seg(cx + r, ay, cx + r, ay + 1, th, c);
    zui_rrect((zrect){(int)(cx - w / 2), (int)ay, (int)w, (int)h}, 2, c, 1);
    zui_disc(cx, cy - h * 0.05, s * 0.07 < 1 ? 1 : s * 0.07, fundo, 1);   /* buraco da chave */
}

/* marcas da tela trancada: pilula BLOQUEADO na faixa do subtitulo, cadeado na engrenagem e na aba TERMINAL.
 * Nada de rede (IP, SSID) aparece em lugar nenhum da tela, trancada ou nao. */
static void pinta_trancado(void) {
    static const char *const ROT = "BLOQUEADO";
    static const char *const DICA = "TERMINAL e Config pedem o PIN";
    int py = 64, ph = 28, wr = larg_esp(13, ROT, 1), wd = larg(12, DICA);
    int pw = 14 + 18 + 6 + wr + 14, px = 1008 - pw, ty;
    /* dica a esquerda da pilula, em texto secundario */
    escreve(12, px - 12 - wd, centro_y(12, py, ph), HC_TEXTO2, DICA);
    zui_rrect((zrect){px, py, pw, ph}, 9, HC_LAV, 1);
    zui_rrect((zrect){px + 1, py + 1, pw - 2, ph - 2}, 8, HC_LAVFUN, 1);
    cadeado(px + 14 + 9, py + ph / 2.0 + 3, 18, HC_LAV, HC_LAVFUN);
    ty = centro_y(13, py, ph);
    escreve_esp(13, px + 14 + 18 + 6, ty, HC_TEXTO, ROT, 1);
    /* engrenagem: cadeado pequeno no canto de baixo */
    zui_disc(934, 41, 8, HC_FUNDO, 1);
    cadeado(934, 43, 11, HC_LAV, HC_FUNDO);
    /* aba TERMINAL: cadeado no canto direito */
    cadeado(990, 537, 14, HC_LAV, HC_SUPERF);
}

/* ---------- painel e medidor ---------- */

/* fundo do painel (chanfro, gradiente e borda) dentro de a. Chamado com o recorte do cartao. */
static void painel_fundo(zrect a) {
    int y0 = a.y > PN_Y ? a.y : PN_Y;
    int y1 = a.y + a.h < PN_Y + PN_H ? a.y + a.h : PN_Y + PN_H;
    for (int y = y0; y < y1; y++) {
        int r = y - PN_Y, ins = 0, xa, xb;
        int fim = PN_H - 1 - r;
        uint32_t cor;
        if (r < PN_CH) ins = PN_CH - r;
        if (fim < PN_CH && PN_CH - fim > ins) ins = PN_CH - fim;
        cor = ((uint32_t)(PN_TOPO_R + (PN_BASE_R - PN_TOPO_R) * r / (PN_H - 1)) << 16) |
              ((uint32_t)(PN_TOPO_G + (PN_BASE_G - PN_TOPO_G) * r / (PN_H - 1)) << 8) |
              (uint32_t)(PN_TOPO_B + (PN_BASE_B - PN_TOPO_B) * r / (PN_H - 1));
        xa = PN_X + ins;
        xb = PN_X + PN_W - ins;
        zui_fill((zrect){xa, y, xb - xa, 1}, cor);
        if (r == 0 || r == PN_H - 1) zui_fill((zrect){xa, y, xb - xa, 1}, HC_BORDA);
        else {
            zui_pixel(PN_X + ins, y, HC_BORDA, 1);
            zui_pixel(PN_X + PN_W - 1 - ins, y, HC_BORDA, 1);
        }
    }
}

static void marcas(double cx, double cy, double s) {
    for (int i = 0; i <= 20; i++) {
        double a = PI_D * (1.0 - i / 20.0), r1 = (90 + 9) * s, r2 = (90 + (i % 5 == 0 ? 17 : 13)) * s;
        double th = (i % 5 == 0 ? 2.2 : 1.3) * s;
        zui_line(cx + r1 * cos(a), cy - r1 * sin(a), cx + r2 * cos(a), cy - r2 * sin(a), th, HC_GEO, 0.7);
    }
}

/* arco de 180 graus (de 180 a 0, sentido horario em cima). Progresso de v% entre a ponta esquerda e
 * o angulo final. Um pixel esta no progresso quando o seu angulo >= angulo final: sinal do produto vetorial,
 * sem atan2. So o anel (SDF) e percorrido, na faixa de linhas em que ele existe. */
static void arco(double cx, double cy, double R, double W, int v, uint32_t cor) {
    double ang = PI_D * (1.0 - v / 100.0), ex = cos(ang), ey = sin(ang);
    double ro = R + W / 2 + 1;
    int y0 = (int)floor(cy - ro), y1 = (int)ceil(cy);
    for (int y = y0; y <= y1; y++) {
        double dy = cy - (y + 0.5), hx;
        int xa, xb;
        if (dy < 0 || dy > ro) continue;
        hx = sqrt(ro * ro - dy * dy);
        xa = (int)floor(cx - hx);
        xb = (int)ceil(cx + hx);
        for (int x = xa; x <= xb; x++) {
            double dx = x + 0.5 - cx, d = sqrt(dx * dx + dy * dy), cov = W / 2 - fabs(d - R) + 0.5;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            zui_pixel(x, y, (v > 0 && ex * dy - ey * dx >= 0) ? cor : HC_TRILHO, cov);
        }
    }
    zui_disc(cx - R, cy, W / 2, v > 0 ? cor : HC_TRILHO, 1);
    zui_disc(cx + R, cy, W / 2, v >= 100 ? cor : HC_TRILHO, 1);
    if (v > 0 && v < 100) zui_disc(cx + R * ex, cy - R * ey, W / 2, cor, 1);
}

static void pinta_medidor(zrect r, const cartao *c, const zh_st *s) {
    double sc = GS, cx = r.x + 115 * sc, cy = r.y + 120 * sc, R = 90 * sc, W = 16 * sc;
    uint32_t cor = cor_nivel(s->nivel);
    int v = s->valor > 100 ? 100 : s->valor, lw, px = 12, pw, py = r.y + 161, ty;
    char rot[24];
    painel_fundo(r);
    marcas(cx, cy, sc);
    arco(cx, cy, R, W, v < 0 ? 0 : v, cor);
    icone(c->icone, cx, r.y + 68, 17, HC_TEXTO2);
    /* valor, grande, centrado */
    zui_text(41, (int)(cx - larg(41, s->txt[0]) / 2), topo_base(41, r.y + 111), HC_TEXTO, s->txt[0]);
    /* rotulo com espacamento, centrado */
    snprintf(rot, sizeof rot, "%s", c->rotulo);
    lw = larg_esp(12, rot, 1);
    escreve_esp(12, (int)(cx - lw / 2), topo_base(12, r.y + 133), HC_TEXTO2, rot, 1);
    if (s->txt[1][0]) escreve(11, (int)(cx + lw / 2 + 8), topo_base(11, r.y + 133), HC_TEXTO3, s->txt[1]);
    /* pilula de estado: cor, simbolo e palavra */
    {
        char est[40];
        int w;
        if (c->com_estado) {
            snprintf(est, sizeof est, "%s %s", simbolo_nivel(s->nivel), palavra_nivel(s->nivel));
            w = larg(px, est) + 18;
            pw = w;
            zui_rrect((zrect){(int)(cx - pw / 2), py, pw, 21}, 7, cor, 0.33);
            zui_rrect((zrect){(int)(cx - pw / 2) + 1, py + 1, pw - 2, 19}, 6, HC_SUPERF, 1);
            ty = centro_y(px, py, 21);
            escreve(px, (int)(cx - larg(px, est) / 2), ty, cor, est);
        }
    }
}

/* ---------- tile (cartao de uma linha) ---------- */

static void pinta_tile(zrect r, const cartao *c, const zh_st *s) {
    int xv, px = 13, ty = centro_y(13, r.y, r.h), avail, w;
    uint32_t cor = s->nivel == ZN_SEM_DADO ? HC_TEXTO3 : s->neutro ? HC_TEXTO : cor_nivel(s->nivel);
    char est[40];
    painel_fundo(r);
    caixa_cheia(r, HC_BORDA, HC_SUPERF);
    icone(c->icone, r.x + 20, r.y + r.h / 2.0, 15, HC_TEXTO3);
    escreve(13, r.x + 36, ty, HC_TEXTO2, c->rotulo);
    xv = r.x + 36 + larg(13, c->rotulo) + 6;
    avail = r.x + r.w - 12 - xv;
    while (px > 9 && larg(px, s->txt[0]) > avail) px--;
    escreve(px, xv, centro_y(px, r.y, r.h), cor, s->txt[0]);
    if (c->com_estado && s->nivel != ZN_SEM_DADO) {
        snprintf(est, sizeof est, " %s %s", simbolo_nivel(s->nivel), palavra_nivel(s->nivel));
        w = larg(px, s->txt[0]);
        escreve(13, xv + w, ty, cor_nivel(s->nivel), est);
    }
}

/* ---------- topo ---------- */

static void pinta_hora(zrect r, const zh_st *s) {
    zui_fill(r, HC_FUNDO);
    escreve(18, 1006 - larg(18, s->txt[0]), 12, HC_TEXTO, s->txt[0]);
    escreve(11, 1006 - larg(11, s->txt[1]), 30, HC_TEXTO3, s->txt[1]);
}

static void pinta_chip_bt(zrect r, const zh_st *s) {
    int x = r.x + 10, ty = centro_y(13, r.y, r.h);
    const char *est = s->valor == 1 ? "on" : s->valor == 0 ? "off" : "--";
    zui_fill(r, HC_FUNDO);
    chip(r);
    escreve(13, x, ty, HC_TEXTO2, "BT");
    escreve(13, x + larg(13, "BT") + 5, ty, s->valor == 1 ? HC_TEXTO : HC_TEXTO3, est);
}

static void pinta_chip_wifi(zrect r, const zh_st *s) {
    static const int ALT[4] = {5, 8, 11, 13};
    int x = r.x + 10, ty = centro_y(13, r.y, r.h), xb = x + larg(13, "Wi-Fi") + 7;
    zui_fill(r, HC_FUNDO);
    chip(r);
    escreve(13, x, ty, HC_TEXTO2, "Wi-Fi");
    if (s->valor < 0) {
        escreve(13, xb, ty, HC_TEXTO3, "--");
        return;
    }
    for (int i = 0; i < 4; i++)
        zui_fill((zrect){xb + i * 5, r.y + 20 - ALT[i], 3, ALT[i]}, i < s->valor ? HC_OK : HC_BORDA);
}

static void pinta_chip_bat(zrect r, const cartao *c, const zh_st *s) {
    int ty = centro_y(13, r.y, r.h);
    uint32_t cor = cor_nivel(s->nivel);
    zui_fill(r, HC_FUNDO);
    chip(r);
    icone(c->icone, r.x + 17, r.y + r.h / 2.0, 14, cor);
    escreve(13, r.x + 30, ty, s->valor < 0 ? HC_TEXTO3 : HC_TEXTO2, s->txt[0]);
}

/* ---------- desenho dos cartoes e da tela fixa ---------- */

static void pinta_cartao(int i, const zh_st *s) {
    const cartao *c = &CARTAO[i];
    switch (c->tipo) {
    case TP_HORA: pinta_hora(c->r, s); break;
    case TP_CHIP_BT: pinta_chip_bt(c->r, s); break;
    case TP_CHIP_WIFI: pinta_chip_wifi(c->r, s); break;
    case TP_CHIP_BAT: pinta_chip_bat(c->r, c, s); break;
    case TP_MEDIDOR: pinta_medidor(c->r, c, s); break;
    case TP_TILE: pinta_tile(c->r, c, s); break;
    default: break;
    }
}

static void pinta_abas(void) {
    static const char *const ROT[5] = {"DISPOSITIVO", "SERVIDOR", "PROJETOS", "AGENTES", "TERMINAL"};
    static const char *const ICO[5] = {"▭", "▤", "◆", "◎", "▸_"};
    for (int i = 0; i < 5; i++) {
        zrect r = {16 + 200 * i, 510, 192, 50};
        int ativo = i == 0, apagada = i >= 1 && i <= 3, px = 13;
        uint32_t cor_txt = ativo ? HC_TEXTO : apagada ? HC_DESAB : HC_TEXTO2;
        uint32_t cor_ico = apagada ? HC_DESAB : (ativo || i == 4) ? HC_LAV : HC_TEXTO3;
        int total = larg(px, ICO[i]) + 8 + larg(px, ROT[i]), x = r.x + (r.w - total) / 2;
        int ty = centro_y(px, r.y, r.h);
        caixa_cheia(r, ativo ? 0x4a3f78u : HC_BORDA, ativo ? HC_LAVFUN : HC_SUPERF);
        escreve(px, x, ty, cor_ico, ICO[i]);
        escreve(px, x + larg(px, ICO[i]) + 8, ty, cor_txt, ROT[i]);
    }
}

/* tudo que nao muda com os dados: fundo, topo, subtitulo, painel, abas */
static void pinta_fixo(void) {
    zrect tela = {0, 0, 1024, 600};
    zui_clip_reset();
    zui_fill(tela, HC_FUNDO);
    zui_fill((zrect){0, TOPO_H - 1, 1024, 1}, HC_BORDA);
    zui_disc(34, 28, 16, HC_LAV, 1);
    zui_disc(34, 28, 14, HC_FUNDO, 1);
    escreve(16, 34 - larg(16, "Z") / 2, centro_y(16, 12, 32), HC_LAV, "Z");
    escreve_esp(15, 62, 18, HC_TEXTO, "Z-WATCHER", 2);
    chip((zrect){901, 12, 36, 32});
    icone(IC_GEAR, 919, 28, 16, HC_TEXTO2);
    escreve_esp(14, 18, centro_y(14, 68, 21), HC_TEXTO, "DISPOSITIVO", 1);
    escreve(13, 18 + larg_esp(14, "DISPOSITIVO", 1) + 10, centro_y(13, 68, 21), HC_TEXTO3, "· T211 (SO Z-Watcher)");
    painel_fundo((zrect){PN_X, PN_Y, PN_W, PN_H});
    pinta_abas();
    if (trancado) pinta_trancado();
}

/* ---------- estado dos cartoes ---------- */

static void monta(const zsys *z, const zlimiar *l, const zhome_extra *e, zh_st s[CD_N]) {
    static const char *const DIAS[7] = {"Dom", "Seg", "Ter", "Qua", "Qui", "Sex", "Sáb"};
    static const char *const MESES[12] = {"Jan", "Fev", "Mar", "Abr", "Mai", "Jun",
                                          "Jul", "Ago", "Set", "Out", "Nov", "Dez"};
    zsys_nivel nv;
    memset(s, 0, sizeof(zh_st) * CD_N);
    for (int i = 0; i < CD_N; i++) { s[i].valor = -1; s[i].nivel = ZN_SEM_DADO; }

    if (e->hora_ok) snprintf(s[CD_HORA].txt[0], 40, "%02d:%02d", e->hora, e->minuto);
    else snprintf(s[CD_HORA].txt[0], 40, "--:--");
    if (e->hora_ok && e->dia >= 1 && e->mes >= 1 && e->mes <= 12 && e->dia_semana >= 0 && e->dia_semana <= 6)
        snprintf(s[CD_HORA].txt[1], 40, "%s, %d %s", DIAS[e->dia_semana], e->dia, MESES[e->mes - 1]);
    else snprintf(s[CD_HORA].txt[1], 40, "--");

    s[CD_BT].valor = e->bt;
    s[CD_WIFI].valor = e->wifi;

    nv = zsys_avalia(z, l, ZI_BATERIA);
    s[CD_BATCHIP].valor = z->bateria; s[CD_BATCHIP].nivel = nv;
    zhome_fmt_pct(s[CD_BATCHIP].txt[0], 40, z->bateria);

    nv = zsys_avalia(z, l, ZI_CPU);
    s[CD_CPU].valor = z->cpu; s[CD_CPU].nivel = nv;
    zhome_fmt_pct(s[CD_CPU].txt[0], 40, z->cpu);

    nv = zsys_avalia(z, l, ZI_RAM);
    s[CD_RAM].valor = z->ram; s[CD_RAM].nivel = nv;
    zhome_fmt_pct(s[CD_RAM].txt[0], 40, z->ram);

    nv = zsys_avalia(z, l, ZI_DISCO);
    s[CD_DISCO].valor = z->disco; s[CD_DISCO].nivel = nv;
    zhome_fmt_pct(s[CD_DISCO].txt[0], 40, z->disco);
    if (z->disco_dados >= 0) snprintf(s[CD_DISCO].txt[1], 40, "dados %d%%", z->disco_dados);

    s[CD_BAT].valor = z->bateria; s[CD_BAT].nivel = zsys_avalia(z, l, ZI_BATERIA);
    zhome_fmt_pct(s[CD_BAT].txt[0], 40, z->bateria);
    if (z->carregando) snprintf(s[CD_BAT].txt[1], 40, "carregando");
    else if (z->na_tomada) snprintf(s[CD_BAT].txt[1], 40, "na tomada");

    if (z->rede_ok && zhome_fmt_rede(s[CD_REDE].txt[0], 40, z->rx, z->tx) >= 0) {
        s[CD_REDE].nivel = ZN_OK;
        s[CD_REDE].neutro = 1;
    } else snprintf(s[CD_REDE].txt[0], 40, "--");

    if (e->ligado_s >= 0 && zhome_fmt_ligado(s[CD_LIGADO].txt[0], 40, e->ligado_s) >= 0) {
        s[CD_LIGADO].nivel = ZN_OK;
        s[CD_LIGADO].neutro = 1;
    } else snprintf(s[CD_LIGADO].txt[0], 40, "--");

    zhome_fmt_temp(s[CD_TEMP].txt[0], 40, z->temp_bat);
    s[CD_TEMP].nivel = zsys_avalia(z, l, ZI_TEMP);

    if (e->tailnet == 1) {
        snprintf(s[CD_TAILNET].txt[0], 40, "✓");
        s[CD_TAILNET].nivel = ZN_OK;
    } else if (e->tailnet == 0) snprintf(s[CD_TAILNET].txt[0], 40, "off");
    else snprintf(s[CD_TAILNET].txt[0], 40, "--");
}

/* ---------- API ---------- */

void zhome_desenha(const zsys *z, const zlimiar *l, int tudo) {
    zh_st s[CD_N];
    monta(z, l, &extra, s);
    zui_lote_inicio();
    if (tudo) {
        pinta_fixo();
        zui_flush((zrect){0, 0, 1024, 600});   /* o fb recebe a tela toda, nao so os cartoes */
        for (int i = 0; i < CD_N; i++) cache_ok[i] = 0;
    }
    for (int i = 0; i < CD_N; i++) {
        if (cache_ok[i] && memcmp(&cache[i], &s[i], sizeof s[i]) == 0) continue;
        zui_clip(CARTAO[i].r);
        pinta_cartao(i, &s[i]);
        zui_clip_reset();
        zui_flush(CARTAO[i].r);
        cache[i] = s[i];
        cache_ok[i] = 1;
    }
    zui_lote_fim();
}

zhome_alvo zhome_toque(int x, int y) {
    if (x >= 897 && x < 941 && y >= 6 && y < 50) return ZH_CONFIG;
    if (x >= 816 && x < 1008 && y >= 510 && y < 560) return ZH_TERMINAL;
    return ZH_NADA;
}
