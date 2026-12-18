/* Testes do layout extraido do mockup (ZK_KEYS, gerado) e do desenho do teclado (x86, sem fb). */
#include <stdio.h>
#include <string.h>
#include "../zkbd.h"
#include "../zui.h"
#include "../zfont.h"

static int falhas = 0;
#define CHECA(c, msg) do { if (!(c)) { printf("FALHA: %s (linha %d)\n", msg, __LINE__); falhas++; } } while (0)

static int is_letter(const zkeydef *k) {
    return k->id[0] == 'c' && k->id[1] == '_' && strlen(k->label) == 1 && (k->label[0] >= 'a' && k->label[0] <= 'z');
}
static int has_id(int layer, const char *id) {
    for (int i = 0; i < ZK_NKEYS; i++)
        if (ZK_KEYS[i].layer == layer && strcmp(ZK_KEYS[i].id, id) == 0) return 1;
    return 0;
}
/* primeira tecla com (camada, id) e, se y >= 0, com esse y (o simbolo se repete no #+=) */
static const zkeydef *find(int layer, const char *id, int y) {
    for (int i = 0; i < ZK_NKEYS; i++)
        if (ZK_KEYS[i].layer == layer && strcmp(ZK_KEYS[i].id, id) == 0 && (y < 0 || ZK_KEYS[i].r.y == y))
            return &ZK_KEYS[i];
    return NULL;
}

static void checa_gaveta(void) {
    CHECA(ZK_DRAWER.h <= 200, "gaveta com altura > 200");
    CHECA(ZK_DRAWER.y == 400 && ZK_DRAWER.h == 200 && ZK_DRAWER.x == 0 && ZK_DRAWER.w == 1024, "gaveta fora de (0,400,1024,200)");
}

static void checa_tela(void) {
    for (int i = 0; i < ZK_NKEYS; i++) {
        const zrect *r = &ZK_KEYS[i].r;
        CHECA(r->x >= 0 && r->y >= 0 && r->w > 0 && r->h > 0 && r->x + r->w <= 1024 && r->y + r->h <= 600,
              "retangulo sai de 1024x600");
        CHECA(r->y >= ZK_DRAWER.y || ZK_KEYS[i].style == ZKS_CENTRO, "tecla acima da gaveta");
        CHECA(ZK_KEYS[i].layer >= 0 && ZK_KEYS[i].layer <= 2, "camada invalida");
        CHECA(strlen(ZK_KEYS[i].label) < 12 && strlen(ZK_KEYS[i].id) < 12, "label ou id sem terminador");
    }
    /* o #+= repete simbolos (@ # / em duas linhas): unico e por (camada, id, posicao) */
    for (int i = 0; i < ZK_NKEYS; i++)
        for (int j = i + 1; j < ZK_NKEYS; j++)
            if (ZK_KEYS[i].layer == ZK_KEYS[j].layer && strcmp(ZK_KEYS[i].id, ZK_KEYS[j].id) == 0)
                CHECA(ZK_KEYS[i].r.x != ZK_KEYS[j].r.x || ZK_KEYS[i].r.y != ZK_KEYS[j].r.y,
                      "tecla duplicada no mesmo lugar");
}

/* teclas da mesma linha (mesmo y) nao se sobrepoem; centro fica de fora (aninhado no painel) */
static void checa_sem_sobreposicao(void) {
    for (int l = 0; l < 3; l++)
        for (int i = 0; i < ZK_NKEYS; i++) {
            const zkeydef *a = &ZK_KEYS[i];
            if (a->layer != l || a->style == ZKS_CENTRO) continue;
            for (int j = 0; j < ZK_NKEYS; j++) {
                const zkeydef *b = &ZK_KEYS[j];
                if (j == i || b->layer != l || b->style == ZKS_CENTRO || b->r.y != a->r.y) continue;
                int sobrepoe = a->r.x < b->r.x + b->r.w && b->r.x < a->r.x + a->r.w;
                CHECA(!sobrepoe, "teclas da mesma linha se sobrepoem");
            }
        }
}

static void checa_camada_abc_simbolos(int l) {
    /* letras: 56 px nas linhas 1-3 (so a camada ABC tem letras) */
    if (l == 0) {
        int n = 0;
        for (int i = 0; i < ZK_NKEYS; i++) {
            const zkeydef *k = &ZK_KEYS[i];
            if (k->layer != l || !is_letter(k) || k->r.y > 511) continue;
            CHECA(k->r.w == 56, "letra fora de 56 px");
            n++;
        }
        CHECA(n == 26, "letras das linhas 1-3 fora de 26");
    }
    /* 92 px: Esc, shift, bksp, ok; 61 px: tab, enter */
    const char *w92[] = {"esc", "shift", "bksp", "ok"};
    for (int i = 0; i < 4; i++) {
        const zkeydef *k = find(l, w92[i], -1);
        CHECA(k != NULL, "tecla de borda ausente");
        if (k) CHECA(k->r.w == 92, "tecla de borda fora de 92 px");
    }
    const char *w61[] = {"tab", "enter"};
    for (int i = 0; i < 2; i++) {
        const zkeydef *k = find(l, w61[i], -1);
        CHECA(k != NULL, "tab/enter ausente");
        if (k) CHECA(k->r.w == 61, "tab/enter fora de 61 px");
    }
    /* linha 4: Ctrl fn Alt ☺ mic @ > | espaco | ! ? # / ´ (camada ABC e #+=) */
    const char *ord[] = {"ctrl", "fn", "alt", "smile", "mic", "c_40", "c_3e", "space", "c_21", "c_3f", "c_23", "c_2f", "c_b4"};
    const zkeydef *ant = NULL;
    for (int i = 0; i < 13; i++) {
        const zkeydef *k = find(l, ord[i], 558);
        CHECA(k != NULL, "tecla da linha 4 ausente");
        if (!k) continue;
        CHECA(k->r.y == 558, "linha 4 fora de y=558");
        if (ant) CHECA(ant->r.x + ant->r.w <= k->r.x, "linha 4 fora de ordem");
        ant = k;
    }
    const zkeydef *sp = find(l, "space", 558);
    if (sp) CHECA(sp->r.w >= 330, "espaco menor que 330");
}

static void checa_centro(int l) {
    const zkeydef *p = find(l, "panel", -1);
    CHECA(p != NULL, "painel central ausente");
    if (p) CHECA(p->r.w == 186, "centro fora de 186 px");
    const char *c[] = {"seg_abc", "seg_123", "seg_sym", "up", "down", "left", "right", "hist", "macros", "pill"};
    for (int i = 0; i < 10; i++) CHECA(has_id(l, c[i]), "item do centro ausente");
}

static int indice(const zkeydef *k) { return (int)(k - ZK_KEYS); }

/* pixel do quadro: RRGGBB */
static uint32_t px(int x, int y) { return zui_get(x, y); }
static int perto(uint32_t got, uint32_t want, int tol) {
    for (int sh = 16; sh >= 0; sh -= 8) {
        int a = (int)((got >> sh) & 255), b = (int)((want >> sh) & 255);
        if (a - b > tol || b - a > tol) return 0;
    }
    return 1;
}
#define PROBE_BG   0x101119u
#define PROBE_Q    0x151620u
#define PROBE_ESC  0x0d0e15u
#define PROBE_ROXO 0xb6a4ecu
#define PROBE_VERM 0x301718u   /* #d93526 a .16 sobre #101119 = (48,23,27) */

/* testes do desenho: pixels de referencia (tambem usados pelo aparelho) e recorte do dirty */
static void checa_desenho(void) {
    zkbd_view v = {0, 0, 0, 0, 0, -1, 0, 0};
    const zkeydef *q = find(0, "c_71", -1), *esc = find(0, "esc", -1), *bk = find(0, "bksp", -1), *ok = find(0, "ok", -1);
    CHECA(q && esc && bk && ok, "teclas de referencia ausentes");
    if (!(q && esc && bk && ok)) return;
    zui_open_mem(1024, 600);
    zkbd_draw(ZK_DRAWER, &v);
    CHECA(perto(px(5, 440), PROBE_BG, 6), "fundo da gaveta");
    CHECA(perto(px(q->r.x + 8, q->r.y + q->r.h / 2), PROBE_Q, 6), "tecla principal q");
    CHECA(perto(px(esc->r.x + 8, esc->r.y + esc->r.h / 2), PROBE_ESC, 6), "tecla de comando Esc");
    CHECA(perto(px(bk->r.x + 8, bk->r.y + bk->r.h / 2), PROBE_VERM, 6), "tecla vermelha bksp");
    CHECA(perto(px(ok->r.x + 8, ok->r.y + ok->r.h / 2), PROBE_ROXO, 6), "tecla OK roxa");

    /* pressionada: brilho x1.5 na tecla e so nela */
    zkbd_view p = v;
    p.pressed_key = indice(q);
    zkbd_draw((zrect){q->r.x, q->r.y, q->r.w, q->r.h}, &p);
    CHECA(perto(px(q->r.x + 8, q->r.y + q->r.h / 2), 0x202130u, 6), "tecla pressionada sem brilho");

    /* dirty: so a tecla redesenhada muda; o resto do quadro (canvas inteiro) fica igual */
    const char *dirty_ids[] = {"c_77", "up", "seg_123", "seg_abc"};
    for (int n = 0; n < 4; n++) {
        const zkeydef *w = find(0, dirty_ids[n], -1);
        CHECA(w != NULL, "tecla do teste de dirty ausente");
        if (!w) continue;
        zkbd_draw(ZK_DRAWER, &v);
        static uint32_t antes[1024 * 600];
        for (int y = 0; y < 600; y++) for (int x = 0; x < 1024; x++) antes[y * 1024 + x] = px(x, y);
        zkbd_view t = v;
        t.pressed_key = indice(w);
        zkbd_draw((zrect){w->r.x, w->r.y, w->r.w, w->r.h}, &t);
        int fora = 0;
        for (int y = 0; y < 600; y++) for (int x = 0; x < 1024; x++) {
            int dentro = x >= w->r.x && x < w->r.x + w->r.w && y >= w->r.y && y < w->r.y + w->r.h;
            if (!dentro && px(x, y) != antes[y * 1024 + x]) fora++;
        }
        CHECA(fora == 0, "dirty alterou pixels fora da tecla redesenhada");
    }
    /* canto do segmento ABC (fora do raio): o painel aparece por tras, nao o fundo do segmento */
    const zkeydef *seg = find(0, "seg_abc", -1);
    zkbd_draw(ZK_DRAWER, &v);
    if (seg) CHECA(perto(px(seg->r.x, seg->r.y), 0x181a26u, 6), "canto do segmento ABC sem o painel por tras");
    zkbd_draw((zrect){seg->r.x, seg->r.y, seg->r.w, seg->r.h}, &v);
    CHECA(perto(px(seg->r.x, seg->r.y), 0x181a26u, 6), "canto do segmento ABC apos redesenho");
    CHECA(px(q->r.x + 8, q->r.y + q->r.h / 2) == PROBE_Q, "redesenho do segmento mexeu em q");
    zui_close();
}

/* ha algum pixel com valor intermediario (borda suave) na caixa x0..x1, y0..y1 */
static int meio_tom(int a, int x0, int y0, int x1, int y1) {
    (void)a;
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        uint32_t v = px(x, y);
        if (v > 0 && v < 0xffffffu) return 1;
    }
    return 0;
}

/* primitivas: centro, borda suave, fora do quadro sem laco */
static void checa_primitivas(void) {
    zui_open_mem(64, 64);
    zui_disc(20, 20, 8, 0xffffffu, 1);
    CHECA(px(20, 20) == 0xffffffu, "disco: centro");
    CHECA(px(40, 40) == 0, "disco: fora");
    CHECA(meio_tom(0, 12, 12, 28, 28), "disco: borda sem suavizar");
    zui_line(5, 50, 30, 50, 3.5, 0xffffffu, 1);
    CHECA(px(15, 50) == 0xffffffu, "linha: meio");
    CHECA(meio_tom(0, 10, 47, 20, 53), "linha: borda sem suavizar");
    double tri[] = {40, 5, 60, 5, 50, 25};
    zui_poly(tri, 3, 0xffffffu, 1);
    CHECA(px(50, 10) == 0xffffffu, "poligono: dentro");
    CHECA(px(41, 22) == 0, "poligono: fora");
    zui_rrect((zrect){-30, -30, 200, 200}, 9, 0x00ff00u, 1);
    zui_rrect((zrect){10, 10, 0, 5}, 3, 0xff0000u, 1);
    zui_rrect((zrect){10, 40, 20, 10}, 0, 0x0000ffu, 1);
    CHECA(px(15, 45) == 0x0000ffu, "rrect raio 0 nao preenche");
    zui_disc(-100, -100, 5, 0xffffffu, 1);
    zui_line(-50, -50, 500, 500, 3, 0xffffffu, 1);
    zui_poly(tri, 3, 0xffffffu, 1);
    CHECA(px(50, 10) == 0xffffffu, "poligono apos desenho fora da tela");
    zui_close();
}

static int acesos(int w, int h) {
    int n = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) n += px(x, y) != 0;
    return n;
}

/* icones: cada um desenha algo sobre quadro LIMPO (zerado antes), e nao sai do quadro.
   Negativos: alfa 0, nome desconhecido e lado 0 tem de acender 0 pixels. */
static void checa_icones(void) {
    const char *nomes[] = {"mic", "clip", "bolt", "battery", "temp"};
    zui_open_mem(64, 64);
    for (int i = 0; i < 5; i++) {
        zui_fill((zrect){0, 0, 64, 64}, 0);
        zkbd_icon(nomes[i], 32, 32, 16, 0xffffffu, 1);
        CHECA(acesos(64, 64) > 10, "icone vazio (quadro zerado antes)");
        zui_fill((zrect){0, 0, 64, 64}, 0);
        zkbd_icon(nomes[i], 0, 0, 40, 0xffffffu, 1);
        zkbd_icon(nomes[i], 63, 63, 40, 0xffffffu, 1);
    }
    zui_fill((zrect){0, 0, 64, 64}, 0);
    zkbd_icon("mic", 32, 32, 16, 0xffffffu, 0);
    CHECA(acesos(64, 64) == 0, "negativo: alfa 0 acendeu pixels");
    zkbd_icon("nao_existe", 32, 32, 16, 0xffffffu, 1);
    CHECA(acesos(64, 64) == 0, "negativo: icone desconhecido acendeu pixels");
    zkbd_icon("clip", 32, 32, 0, 0xffffffu, 1);
    CHECA(acesos(64, 64) == 0, "negativo: lado 0 acendeu pixels");
    zui_close();
}

/* ---- medidas literais do mockup (Global Constraints) ---- */
static const zkeydef *at(int l, int x, int y) {
    for (int i = 0; i < ZK_NKEYS; i++)
        if (ZK_KEYS[i].layer == l && ZK_KEYS[i].r.x == x && ZK_KEYS[i].r.y == y) return &ZK_KEYS[i];
    return NULL;
}
static int ok_at(int l, int x, int y, const char *id, int w) {
    const zkeydef *k = at(l, x, y);
    return k && strcmp(k->id, id) == 0 && k->r.w == w && k->r.h == 42;
}
static int linha_y(int r) { return 417 + 47 * r; }

/* ABC e #+= : blocos de 397 com vao de 10 ate o centro; letras 56; bordas 92; Tab/Enter 61; linha 4 */
static void checa_medidas_brick(int l) {
    const int ys[4] = {417, 464, 511, 558};
    CHECA(ZK_GRIP.h == 12, "alca com altura != 12");
    CHECA(ZK_DRAWER.y == 400 && ZK_DRAWER.h <= 200, "gaveta: topo ou altura fora");
    /* linha 1 esquerda 12..409 (397) e direita 615..1012 (397); vao de 10 ate o painel (419..605) */
    int e_min = 9999, e_max = -1, d_min = 9999, d_max = -1;
    for (int i = 0; i < ZK_NKEYS; i++) {
        const zkeydef *k = &ZK_KEYS[i];
        if (k->layer != l || k->style == ZKS_CENTRO || k->r.y != 417) continue;
        if (k->r.x < 407) { if (k->r.x < e_min) e_min = k->r.x; if (k->r.x + k->r.w > e_max) e_max = k->r.x + k->r.w; }
        else { if (k->r.x < d_min) d_min = k->r.x; if (k->r.x + k->r.w > d_max) d_max = k->r.x + k->r.w; }
    }
    CHECA(e_min == 12 && e_max - e_min <= 397 && e_max == 409, "bloco esquerdo fora de 12..409");
    CHECA(d_min == 615 && d_max == 1012, "bloco direito fora de 615..1012");
    const zkeydef *p = find(l, "panel", -1);
    CHECA(p && p->r.x == 419 && p->r.w == 186, "centro fora de x=419 w=186");
    CHECA(p && p->r.x - e_max == 10 && d_min - (p->r.x + p->r.w) == 10, "vao de 10 px ao centro ausente");
    /* teclas de linha: altura 42 e topos em 417/464/511/558 */
    for (int i = 0; i < ZK_NKEYS; i++) {
        const zkeydef *k = &ZK_KEYS[i];
        if (k->layer != l || k->style == ZKS_CENTRO || !strncmp(k->id, "seg", 3)) continue;
        int ok_y = 0;
        for (int r = 0; r < 4; r++) if (k->r.y == ys[r]) ok_y = 1;
        CHECA(ok_y && k->r.h == 42, "tecla fora dos topos 417/464/511/558 ou altura != 42");
        /* letras, simbolos das linhas 1-3: 56 ; bordas 92 ; Tab/Enter 61 */
        if (k->r.y <= 511) {
            const char *borda[] = {"esc", "shift", "bksp", "ok"};
            int e = 0;
            for (int b = 0; b < 4; b++) if (!strcmp(k->id, borda[b])) { CHECA(k->r.w == 92, "borda fora de 92"); e = 1; }
            if (!strcmp(k->id, "tab") || !strcmp(k->id, "enter")) { CHECA(k->r.w == 61, "tab/enter fora de 61"); e = 1; }
            if (!e && k->id[0] == 'c') CHECA(k->r.w == 56, "letra/simbolo fora de 56");
        }
    }
    /* linha 2 deslocada meia letra para fora: a (78) contra q (109) */
    if (l == 0) {
        CHECA(at(0, 78, 464) && !strcmp(at(0, 78, 464)->id, "c_61"), "linha 2 sem a em x=78");
        CHECA(at(0, 109, 417) && !strcmp(at(0, 109, 417)->id, "c_71"), "linha 1 sem q em x=109");
        int d = 109 - 78;
        CHECA(d >= 28 && d <= 34, "deslocamento da linha 2 fora de 28..34");
    }
    /* linha 4: Ctrl 52, fn 50, Alt 52, smile 46, mic 46, @ 46, > 46 ; espaco 330..380 ; direita 46 */
    CHECA(ok_at(l, 12, 558, "ctrl", 52) && ok_at(l, 69, 558, "fn", 50) && ok_at(l, 124, 558, "alt", 52), "linha 4: Ctrl/fn/Alt fora de 52/50/52");
    CHECA(ok_at(l, 181, 558, "smile", 46) && ok_at(l, 232, 558, "mic", 46), "linha 4: smile/mic fora de 46");
    CHECA(ok_at(l, 283, 558, "c_40", 46) && ok_at(l, 334, 558, "c_3e", 46), "linha 4: @ e > fora de 46");
    const zkeydef *sp = find(l, "space", 558);
    CHECA(sp && sp->r.w >= 330 && sp->r.w <= 380, "espaco fora de 330..380");
    CHECA(ok_at(l, 762, 558, "c_21", 46) && ok_at(l, 813, 558, "c_3f", 46) && ok_at(l, 864, 558, "c_23", 46) &&
          ok_at(l, 915, 558, "c_2f", 46) && ok_at(l, 966, 558, "c_b4", 46), "linha 4: ! ? # / ´ fora de 46");
}

/* 123: grade reta. esquerda 6 slots iguais de 62 (vao 5); direita numpad 5 colunas 75/76 */
static void checa_grade123(void) {
    const int xs[6] = {12, 79, 146, 213, 280, 347};
    const int ys[3] = {417, 464, 511};
    for (int r = 0; r < 3; r++) {
        int n = 0;
        for (int i = 0; i < ZK_NKEYS; i++) {
            const zkeydef *k = &ZK_KEYS[i];
            if (k->layer != 1 || k->r.y != ys[r] || k->r.x >= 407) continue;
            n++;
            int ok = 0;
            for (int c = 0; c < 6; c++) if (k->r.x == xs[c]) ok = 1;
            CHECA(ok && k->r.w == 62 && k->r.h == 42, "123: tecla da esquerda fora da grade de 62");
        }
        CHECA(n == 6, "123: esquerda sem 6 teclas na linha");
    }
    /* linha 4 esquerda (ctrl fn alt smile mic space) e numpad na direita */
    CHECA(ok_at(1, 12, 558, "ctrl", 52) && ok_at(1, 69, 558, "fn", 50) && ok_at(1, 124, 558, "alt", 52), "123 linha 4: Ctrl/fn/Alt");
    CHECA(ok_at(1, 181, 558, "smile", 46) && ok_at(1, 232, 558, "mic", 46), "123 linha 4: smile/mic");
    const zkeydef *sp = find(1, "space", 558);
    CHECA(sp && sp->r.x == 283 && sp->r.w == 322, "123: espaco fora de 283/322 (valor do mock)");
    /* numpad: colunas e ids por posicao (cols 615,695,776,856,937; larguras 75,76,75,76,75) */
    const int cx[5] = {615, 695, 776, 856, 937}, cw[5] = {75, 76, 75, 76, 75};
    const char *ids[4][5] = {
        {"c_37", "c_38", "c_39", "c_2f", "bksp"},
        {"c_34", "c_35", "c_36", "c_2a", "enter"},
        {"c_31", "c_32", "c_33", "c_2d", "ok"},
        {"c_30", "c_2c", "c_2e", "c_2b", "c_3d"},
    };
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 5; c++)
            CHECA(ok_at(1, cx[c], linha_y(r), ids[r][c], cw[c]), "123 numpad: tecla fora da posicao");
}

int main(void) {
    checa_primitivas();
    checa_icones();
    checa_desenho();
    checa_gaveta();
    checa_tela();
    checa_sem_sobreposicao();
    checa_camada_abc_simbolos(0);
    checa_camada_abc_simbolos(2);
    checa_centro(0); checa_centro(1); checa_centro(2);
    checa_medidas_brick(0);
    checa_medidas_brick(2);
    checa_grade123();

    /* camada 123: grade de numpad (5 colunas) e sem @ > */
    CHECA(has_id(1, "esc") && has_id(1, "shift") && has_id(1, "bksp") && has_id(1, "enter"), "123 sem bordas");
    CHECA(!has_id(1, "c_40") && !has_id(1, "c_3e"), "123 com @ ou >");
    const char *np[] = {"c_30", "c_2c", "c_2e", "c_2b", "c_3d"};
    for (int i = 0; i < 5; i++) CHECA(has_id(1, np[i]), "123 sem numpad da linha 4");
    /* 123: linha 4 na ordem ctrl fn alt smile mic space (sem @ >) e 5 teclas por linha no numpad (x >= 600) */
    const char *ord123[] = {"ctrl", "fn", "alt", "smile", "mic", "space"};
    const zkeydef *ant1 = NULL;
    for (int i = 0; i < 6; i++) {
        const zkeydef *k = find(1, ord123[i], 558);
        CHECA(k != NULL, "123: linha 4 sem tecla");
        if (!k) continue;
        if (ant1) CHECA(ant1->r.x + ant1->r.w <= k->r.x, "123: linha 4 fora de ordem");
        ant1 = k;
    }
    int linhas_y[4] = {417, 464, 511, 558};
    for (int r = 0; r < 4; r++) {
        int n = 0;
        for (int i = 0; i < ZK_NKEYS; i++)
            if (ZK_KEYS[i].layer == 1 && ZK_KEYS[i].r.y == linhas_y[r] && ZK_KEYS[i].r.x >= 600) n++;
        CHECA(n == 5, "123: bloco numerico nao tem 5 teclas por linha");
    }

    if (falhas) { printf("%d falhas\n", falhas); return 1; }
    printf("test_layout: %d teclas ok\n", ZK_NKEYS);
    return 0;
}
