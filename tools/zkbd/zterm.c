/* zterm: terminal no aparelho (Tarefa 6). Uso: zterm [--seconds N] [--nograb] | --filho FD_CMD FD_EVT (modo do zwatcher, zfilho.h)
  Sem --filho: como antes (PIN, trava por inatividade). Com --filho: sem PIN, comeca oculto, obedece 'M'/'O'.
   pty + libvterm (vendor/libvterm) + grade de celulas no fb0; teclado em gaveta (zkbd) embaixo.
   Alca (pilula de 1 toque) mostra/esconde a gaveta: aberta, o terminal tem 400 px; escondida, 600 px.
   Sai quando o shell sai, em --seconds N, ou com SIGTERM/SIGINT/SIGHUP (sinalizador). O shell e morto e colhido. */
#define _XOPEN_SOURCE 700
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <vterm.h>
#include "keymap.h"
#include "zkbd.h"
#include "zpingate.h"
#include "zinput.h"
#include "zui.h"
#include "zfont.h"
#include "zvar.h"
#include "zvib.h"
#include "zcell.h"
#include "zpin.h"
#include "zsel.h"
#include "znum.h"
#include "zmacros.h"
#include "ztrava.h"
#include "zfilho.h"

#define TPX 18                    /* px da fonte do terminal (DejaVu Sans Mono) */
#define MAXROWS 64
#define MAXCOLS 200
#define OBUF 16384                /* cabe um colar de 4 KB com os marcadores de bracketed paste */
#define REDRAW_MS 33              /* no maximo ~30 redesenhos por segundo */
#define FB_W 1024
#define FB_H 600
#define DRAWER_H 400
#define C_FG 0x55f0a0u
#define C_BG 0x070a08u
#define C_TAB 0x3c3458u           /* accent suave: aba da gaveta escondida */
#define C_TAB_HI 0xb6a4ecu
#define LOG_NAME "zterm"
#define ZTERM_CONF "/etc/zterm/zterm.conf"   /* numfmt= (formato ISO/PT-BR do painel numerico) */

static const char *const FONTES[] = {
    "/usr/share/fonts/ztw/DejaVuSansMono.ttf",
    "/usr/share/fonts/ztw/DejaVuSans.ttf",
    "/usr/share/fonts/ztw/FreeSans.ttf",
    "/usr/share/fonts/ztw/DejaVuMathTeXGyre.ttf",
};
/* regioes de toque (calibradas no layout): alca da gaveta aberta, aba com a gaveta escondida */
static const zrect HANDLE_HIT = {468, 397, 88, 20};
static const zrect TAB = {462, 594, 100, 6};
static const zrect TAB_HIT = {462, 588, 100, 12};

static volatile sig_atomic_t stop_flag;
static VTerm *vt;
static VTermScreen *vts;
static int master = -1;
static pid_t child = -1;
static int rows = 24, cols = 80, cw = 10, ch = 20;
static int drawer_on = 1;
static int all_dirty = 1;
static unsigned char dirty[MAXROWS];
static int cur_vis = 1, pending = 0;
static VTermPos cur_pos;
static long last_draw = -1000;
static char obuf[OBUF];
static size_t olen;

static zkbd_state kst;
static zkbd_view kv;
static int kv_valid, pop_had;
static zrect pop_r;
static int grip_eat;
static int trace;                 /* --trace: K <hex> no stderr por tecla enviada (roteiro de teste) */
static int trocar;                /* --trocar-pin (ruling 36): so confere o PIN atual, grava o novo e sai; sem pty nem shell */
static int idle_fd = -1;          /* temporizador de ociosidade do gate no modo troca (ruling 37) */
#define TROCA_IDLE_S 120          /* telas de PIN no modo troca: sem toque por 120 s = sai mantendo o PIN antigo */
#define TROCA_AVISO_S 3           /* resultado da troca fica na tela ate tocar ou 3 s */
/* trava por inatividade (Ruling 38): fins do gate que so existem com o shell vivo */
#define ZG_TRAVA_FECHA 100        /* PIN apagado/corrompido (ou estado ruim) na trava: fecha, nunca cria PIN */
#define ZG_TRAVA_SHELL 101        /* o shell saiu enquanto travado */
#define ZG_LEITURA ZPG_COD_LEITURA /* o PIN nao pode ser lido (erro de E/S, nao ausencia): mostra, loga, fecha */
static int travar_min = ZTRAVA_PADRAO;
static long long ult_ativ;        /* ultimo toque real (relogio monotonico de 64 bits) */

static void on_signal(int sig) { (void)sig; stop_flag = 1; }

/* ---- fila de escrita no pty (nunca bloqueia a tela) ---- */
/* 1 = enfileirou tudo; 0 = nao coube e NADA foi enfileirado (nunca corta uma sequencia pela metade) */
static int queue_bytes(const char *s, size_t n)
{
    if (n > OBUF - olen) return 0;
    memcpy(obuf + olen, s, n);
    olen += n;
    return 1;
}

static void flush_out(void)
{
    ssize_t w;
    if (!olen || master < 0) return;
    w = write(master, obuf, olen);
    if (w > 0) {
        memmove(obuf, obuf + w, olen - (size_t)w);
        olen -= (size_t)w;
    } else if (w < 0 && errno != EAGAIN && errno != EINTR) {
        olen = 0;
    }
}

static void cb_output(const char *s, size_t len, void *u) { (void)u; queue_bytes(s, len); }

/* ---- callbacks do libvterm: so marcam linhas sujas ---- */
static void mark_rows(int r0, int r1)
{
    int r;
    if (r0 < 0) r0 = 0;
    if (r1 > rows) r1 = rows;
    for (r = r0; r < r1; r++) dirty[r] = 1;
    pending = 1;
}

static void mark_rect(zrect r)
{
    mark_rows(r.y / ch, (r.y + r.h + ch - 1) / ch);
}

/* ---- selecao (Tarefa 8): toque longo na grade, alcas, barra de acoes, historico (zsel) ---- */
#define LP_MS 450L                /* toque longo em texto */
#define LP_CANCEL2 100            /* 10 px ao quadrado: cancela o longo */
#define BAR_PX 16
#define BAR_H 34
#define HANDLE_R 11               /* alca de 22 px, como no mockup */
#define PAN_Y0 52
#define PAN_IH 48
#define PAN_GAP 8
#define C_SEL 0x3c3458u           /* accent suave: fundo da selecao */
#define C_HANDLE 0xb6a4ecu        /* accent: alcas */
#define C_BAR 0x151620u           /* superficie da barra e do painel */
#define C_BAR_TXT 0xe8e6f0u
#define C_BAR_OFF 0x5d5a6c       /* texto desabilitado (opacidade .35 no mockup) */

/* ids das acoes da barra */
enum { BA_ALL, BA_COPY, BA_PASTE, BA_CUT };
static const char *const BAR_SEL_LBL[4] = {"Selecionar tudo", "Copiar", "Colar", "Recortar"};
static const int BAR_SEL_ID[4] = {BA_ALL, BA_COPY, BA_PASTE, BA_CUT};
static const char *const BAR_PT_LBL[2] = {"Selecionar tudo", "Colar"};
static const int BAR_PT_ID[2] = {BA_ALL, BA_PASTE};

static zsel sel, shown_sel;
static int shown_bar_on;
static zrect bar_r, shown_bar;
static zrect bar_btn[4];
static const char *bar_lbl[4];
static int bar_id[4], bar_n, bar_w[4], bar_on;
static int pt_on, pt_r, pt_c;     /* toque longo depois do fim do prompt: barra so com Selecionar tudo e Colar */
static int alt_on;                /* tela cheia (alternate screen): sem selecao e sem atalhos */
static int tch_owner;            /* 0 nenhum, 1 teclado, 2 grade/selecao */
static int lp_st;                /* 0 nada; 1 espera o longo; 2 arrasta alca; 3 longo feito; 4 barra; 5 cancelado */
static int lp_handle, lp_x0, lp_y0;
static long lp_t0;
static int pan_on, pan_eat;      /* painel do historico aberto / engole ate soltar */
static int mac_on;               /* painel de macros aberto (ocupa a gaveta) */
static zmac_panel mpan;
static void kbd_refresh(int force);
static long toast_until;
static char toast_txt[40] = "copiado";   /* texto aviso (copiado / nada a colar / ...) */

static void sel_sync(void);
static void redraw(void);

static int in_sel(int r, int c)
{
    zspos a, b;
    if (!sel.on) return 0;
    zsel_range(&sel, &a, &b);
    if (r < a.r || r > b.r) return 0;
    if (r == a.r && c < a.c) return 0;
    if (r == b.r && c > b.c) return 0;
    return 1;
}

/* celula da grade visivel para zsel (ZSEL_CONT = segunda metade de largo) */
static uint32_t grid_cp(void *u, int r, int c)
{
    VTermScreenCell cell;
    (void)u;
    if (r < 0 || c < 0 || r >= rows || c >= cols) return 0;
    vterm_screen_get_cell(vts, (VTermPos){r, c}, &cell);
    if (zcell_cont(&cell)) return ZSEL_CONT;
    return cell.chars[0];
}

static void cell_at(int x, int y, int *r, int *c)
{
    *c = x < 0 ? 0 : x / cw;
    *r = y < 0 ? 0 : y / ch;
    if (*c >= cols) *c = cols - 1;
    if (*r >= rows) *r = rows - 1;
}

/* alca sob (x,y): 0 inicio, 1 fim, -1 nenhuma */
static int handle_at(int x, int y)
{
    zspos a, b;
    int ax, ay, bx, by, da, db;
    if (!sel.on) return -1;
    zsel_range(&sel, &a, &b);
    ax = a.c * cw; ay = (a.r + 1) * ch + HANDLE_R - 2;
    bx = (b.c + 1) * cw; by = (b.r + 1) * ch + HANDLE_R - 2;
    da = (x - ax) * (x - ax) + (y - ay) * (y - ay);
    db = (x - bx) * (x - bx) + (y - by) * (y - by);
    if (da <= 22 * 22 && da <= db) return 0;
    if (db <= 22 * 22) return 1;
    return -1;
}

static int bar_at(int x, int y)
{
    int i;
    if (!bar_on) return -1;
    for (i = 0; i < bar_n; i++)
        if (x >= bar_btn[i].x && x < bar_btn[i].x + bar_btn[i].w && y >= bar_btn[i].y && y < bar_btn[i].y + bar_btn[i].h)
            return i;
    return -1;
}

/* a linha r continua a de cima (quebra automatica): o comando nao cabe numa linha so */
static int row_cont(int r)
{
    const VTermLineInfo *li;
    if (r < 0 || r >= rows) return 0;
    li = vterm_state_get_lineinfo(vterm_obtain_state(vt), r);
    return li && li->continuation;
}

static int cut_allowed(void)
{
    return zsel_cut_ok(&sel, grid_cp, NULL, rows, cols, cur_pos.row, cur_pos.col, alt_on,
                       row_cont(cur_pos.row) || row_cont(cur_pos.row + 1));
}

static int paste_allowed(void)
{
    /* com selecao, colar substitui: so se a selecao for recortavel (no prompt) */
    return zclip_count() > 0 && (!sel.on || cut_allowed());
}

static int bar_enabled(int id)
{
    if (id == BA_ALL) return 1;
    if (id == BA_COPY) return sel.on;
    if (id == BA_PASTE) return paste_allowed();
    return sel.on && cut_allowed();
}

/* barra: botoes centrados sobre a selecao (ou embaixo se nao cabe em cima); no toque depois do prompt, no ponto */
static void sel_bar_layout(void)
{
    zspos a, b;
    int i, w = 0, x, y, top, bot, ax, n;
    const char *const *lbl;
    const int *ids;
    bar_on = 0;
    if (sel.on) {
        zsel_range(&sel, &a, &b);
        n = 4; lbl = BAR_SEL_LBL; ids = BAR_SEL_ID;
        top = a.r * ch;
        bot = (b.r + 1) * ch;
        ax = (a.c * cw + (b.c + 1) * cw) / 2;
    } else if (pt_on) {
        n = 2; lbl = BAR_PT_LBL; ids = BAR_PT_ID;
        top = pt_r * ch;
        bot = (pt_r + 1) * ch;
        ax = pt_c * cw;
    } else {
        return;
    }
    bar_on = 1;
    bar_n = n;
    for (i = 0; i < n; i++) {
        bar_lbl[i] = lbl[i];
        bar_id[i] = ids[i];
        bar_w[i] = zfont_text_w(BAR_PX, lbl[i]) + 24;
        w += bar_w[i];
    }
    x = ax - w / 2;
    if (x > FB_W - w - 4) x = FB_W - w - 4;
    if (x < 4) x = 4;
    y = top - BAR_H - 14;
    if (y < 2) y = bot + 22;
    if (y > rows * ch - BAR_H - 2) y = rows * ch - BAR_H - 2;
    if (y < 2) y = 2;
    bar_r = (zrect){x, y, w, BAR_H};
    for (i = 0; i < n; i++) {
        bar_btn[i] = (zrect){x, y, bar_w[i], BAR_H};
        x += bar_w[i];
    }
}

/* retangulo do aviso: acompanha a largura medida do texto atual (zfont), centrado, dentro da tela */
static zrect toast_rect(void)
{
    int w = zsel_toast_w(zfont_text_w(BAR_PX, toast_txt), FB_W);
    zrect t = {(FB_W - w) / 2, rows * ch - 34, w, 26};
    if (t.y < 2) t.y = 2;
    return t;
}

/* marca as linhas de antes e de agora (selecao, alcas, barra, aviso); o redraw repinta e desenha por cima */
static void sel_sync(void)
{
    zspos a, b;
    sel_bar_layout();
    if (shown_sel.on) {
        zsel_range(&shown_sel, &a, &b);
        mark_rows(a.r - 1, b.r + 2);
    }
    if (sel.on) {
        zsel_range(&sel, &a, &b);
        mark_rows(a.r - 1, b.r + 2);
    }
    if (shown_bar_on) mark_rect(shown_bar);
    if (bar_on) mark_rect(bar_r);
    shown_sel = sel;
    shown_bar_on = bar_on;
    shown_bar = bar_r;
    pending = 1;
}

static void sel_draw_overlay(void)
{
    zspos a, b;
    int i;
    if (sel.on) {
        zsel_range(&sel, &a, &b);
        /* alca so onde couber acima da gaveta (sem desenhar por cima do teclado) */
        if ((a.r + 1) * ch + HANDLE_R - 2 + HANDLE_R <= DRAWER_H || !drawer_on)
            zui_disc(a.c * cw, (a.r + 1) * ch + HANDLE_R - 2, HANDLE_R, C_HANDLE, 1.0);
        if ((b.r + 1) * ch + HANDLE_R - 2 + HANDLE_R <= DRAWER_H || !drawer_on)
            zui_disc((b.c + 1) * cw, (b.r + 1) * ch + HANDLE_R - 2, HANDLE_R, C_HANDLE, 1.0);
        zui_flush((zrect){a.c * cw - 14, (a.r + 1) * ch - 4, 30, 30});
        zui_flush((zrect){(b.c + 1) * cw - 16, (b.r + 1) * ch - 4, 30, 30});
    }
    if (bar_on) {
        zui_rrect(bar_r, 8, C_BAR, 1.0);
        for (i = 0; i < bar_n; i++) {
            zui_text(BAR_PX, bar_btn[i].x + 12, bar_btn[i].y + (BAR_H - zfont_line_h(BAR_PX)) / 2,
                     bar_enabled(bar_id[i]) ? C_BAR_TXT : C_BAR_OFF, bar_lbl[i]);
        }
        zui_flush(bar_r);
    }
    if (toast_until && zinput_now_ms() < toast_until) {
        zrect t = toast_rect();
        zui_rrect(t, 6, C_BAR, 1.0);
        zui_text(BAR_PX, t.x + (t.w - zfont_text_w(BAR_PX, toast_txt)) / 2, t.y + 4, C_FG, toast_txt);
        zui_flush(t);
    }
}

/* ---- acoes: copiar, recortar, colar (bracketed paste so se o app pediu) ---- */
static void toast_msg(const char *m)
{
    mark_rect(toast_rect());                     /* linhas do aviso antigo (largura antiga) */
    snprintf(toast_txt, sizeof toast_txt, "%s", m);
    toast_until = zinput_now_ms() + 1200;
    mark_rect(toast_rect());
    pending = 1;
}

static void toast_show(void)
{
    mark_rect(toast_rect());
    snprintf(toast_txt, sizeof toast_txt, "%s", "copiado");
    toast_until = zinput_now_ms() + 1200;
    mark_rect(toast_rect());
    pending = 1;
}

static void sel_unsel(void)
{
    if (!sel.on && !pt_on) return;
    zsel_clear(&sel);
    pt_on = 0;
    sel_sync();
}

static void sel_copy(void)
{
    char buf[ZCLIP_MAX + 1];
    size_t n;
    if (!sel.on) return;
    n = zsel_text(&sel, grid_cp, NULL, rows, cols, buf, sizeof buf);
    if (n) { zclip_push(buf); toast_show(); }
    zsel_clear(&sel);
    sel_sync();
}

/* apaga a selecao no prompt (so o que o shell digitou): ← ou → ate o fim dela e DEL por caractere */
static void queue_cut_keys(void)
{
    char buf[ZCLIP_MAX + 64];
    size_t n = zsel_cut_bytes(&sel, grid_cp, NULL, rows, cols, cur_pos.col, buf, sizeof buf);
    if (n) queue_bytes(buf, n);
}

static void sel_drop(void)
{
    if (sel.on && cut_allowed()) queue_cut_keys();
    zsel_clear(&sel);
    sel_sync();
}

static void sel_cut(void)
{
    char buf[ZCLIP_MAX + 1];
    size_t n;
    if (!sel.on || !cut_allowed()) return;
    n = zsel_text(&sel, grid_cp, NULL, rows, cols, buf, sizeof buf);
    if (n) { zclip_push(buf); toast_show(); }
    queue_cut_keys();
    zsel_clear(&sel);
    sel_sync();
}

/* Colar um item: texto limpo (com ou sem bracketed paste, conforme o app pediu), validado ANTES de enfileirar:
   vazio ou que nao cabe no buffer junto com 'pre' (recorte) = nada e enfileirado e o aviso aparece.
   Devolve 1 se colou. */
static int paste_item(const char *t, const char *pre, size_t pre_n)
{
    char p[ZCLIP_MAX + 1];
    int br = vterm_state_get_bracketpaste(vterm_obtain_state(vt));
    size_t n = t ? zsel_paste_clean(t, strlen(t), p, sizeof p, br) : 0;
    if (!n || n >= sizeof p) { toast_msg("nada a colar"); return 0; }
    if (!zsel_paste_fits(pre_n, n, sizeof p, br, OBUF - olen)) { toast_msg("sem espaco para colar"); return 0; }
    if (pre_n) queue_bytes(pre, pre_n);
    if (br) vterm_keyboard_start_paste(vt);     /* so emite ESC[200~ se o app pediu o modo 2004 */
    queue_bytes(p, n);
    if (br) vterm_keyboard_end_paste(vt);
    return 1;
}

/* colar o topo do historico; com selecao recortavel no prompt, ela e substituida (sem gravar no historico).
   Tudo ou nada: se o colar nao cabe, o recorte nao e enfileirado. */
static void sel_paste(void)
{
    char cb[ZCLIP_MAX + 64];
    size_t cn = 0;
    if (!paste_allowed()) return;
    if (sel.on) cn = zsel_cut_bytes(&sel, grid_cp, NULL, rows, cols, cur_pos.col, cb, sizeof cb);
    if (paste_item(zclip_get(0), cb, cn)) {
        zsel_clear(&sel);
        pt_on = 0;
    }
    sel_sync();
}

/* Selecionar tudo (mockup): com selecao, a entrada do prompt se ela comeca ali, senao a grade; sem selecao,
   a entrada do prompt da linha do cursor (vazia = nada) */
static void sel_select_all(void)
{
    if (sel.on) {
        if (!zsel_prompt_all(&sel, grid_cp, NULL, rows, cols, cur_pos.row)) zsel_all(&sel, rows, cols);
    } else {
        zsel_prompt_input(&sel, grid_cp, NULL, rows, cols, cur_pos.row, cur_pos.col);
    }
    pt_on = 0;
    sel_sync();
}

static void sel_bar_act(int id)
{
    if (!bar_enabled(id)) return;            /* botao desabilitado nao faz nada */
    if (id == BA_ALL) sel_select_all();
    else if (id == BA_COPY) sel_copy();
    else if (id == BA_PASTE) sel_paste();
    else sel_cut();
}

/* teclado com selecao (decisao em zsel_key_action): Shift+setas, Ctrl+A/C/X/V; digitar/⌫/Del apagam.
   1 = tecla tratada (nao vai ao shell). Tela cheia: nada e interceptado. */
static int sel_key(const zkey *k)
{
    zkctx c;
    int dir = 0, word = 0, a;
    if (pt_on && !k->str[0]) {        /* qualquer tecla que vai ao shell tira a barra do ponto */
        pt_on = 0;
        sel_sync();
    }
    c.sel_on = sel.on;
    c.alt_screen = alt_on;
    c.cut_ok = sel.on && cut_allowed();
    c.paste_ok = paste_allowed();
    a = zsel_key_action(k, &c, &dir, &word);
    switch (a) {
    case ZA_PASS: return 0;
    case ZA_EAT: return 1;
    case ZA_ALL: sel_select_all(); return 1;
    case ZA_COPY: sel_copy(); return 1;
    case ZA_CUT: sel_cut(); return 1;
    case ZA_PASTE: sel_paste(); return 1;
    case ZA_EXTEND:
        if (!sel.on) {
            /* o cursor fica entre celulas: Shift+<- comeca na celula antes dele; Shift+-> na que esta sob ele */
            int p = cur_pos.row * cols + cur_pos.col;
            if (dir == 0 && p > 0) p--;
            zsel_start(&sel, (zspos){p / cols, p % cols});
            if (dir >= 2 || word) zsel_extend(&sel, grid_cp, NULL, rows, cols, dir, word);
        } else {
            zsel_extend(&sel, grid_cp, NULL, rows, cols, dir, word);
        }
        pt_on = 0;
        sel_sync();
        return 1;
    case ZA_DROP_PASS: sel_drop(); return 0;
    case ZA_DROP_EAT: sel_drop(); return 1;
    case ZA_CLEAR_PASS: sel_unsel(); return 0;
    }
    return 0;
}

/* toque na grade: arrasta alca, barra, toque longo (palavra, ou barra no fim do prompt), toque curto limpa */
static void sel_grid_touch(const ztouch *ev)
{
    int r, c, h, bi;
    if (ev->down == 1 && lp_st == 0) {
        h = handle_at(ev->x, ev->y);
        if (h >= 0) { lp_st = 2; lp_handle = h; return; }
        bi = bar_at(ev->x, ev->y);
        if (bi >= 0) { lp_st = 4; sel_bar_act(bar_id[bi]); return; }
        sel_unsel();                                  /* toque fora limpa a selecao */
        lp_st = 1; lp_x0 = ev->x; lp_y0 = ev->y; lp_t0 = ev->ms;
        return;
    }
    if (ev->down == 0) { lp_st = 0; return; }
    if (lp_st == 1) {
        int dx = ev->x - lp_x0, dy = ev->y - lp_y0;
        if (dx * dx + dy * dy > LP_CANCEL2) { lp_st = 5; return; }
        if (ev->ms - lp_t0 >= LP_MS) {
            cell_at(lp_x0, lp_y0, &r, &c);
            if (grid_cp(NULL, r, c) == 0) {
                /* vazio: so depois do fim do texto da linha do cursor (barra Colar / Selecionar tudo) */
                if (r == cur_pos.row && c > zsel_last_col(grid_cp, NULL, rows, cols, r)) {
                    pt_on = 1; pt_r = r; pt_c = c;
                    zvib_pulse(15);
                    lp_st = 3;
                    sel_sync();
                } else {
                    lp_st = 5;
                }
            } else if (zsel_word_at(&sel, grid_cp, NULL, rows, cols, r, c)) {
                pt_on = 0;
                zvib_pulse(15);                       /* vibracao curta ao iniciar a selecao */
                lp_st = 3;
                sel_sync();
            } else {
                lp_st = 5;
            }
        }
        return;
    }
    if (lp_st == 2 && ev->down == 1) {
        int yy = ev->y - 12;                    /* a alca fica acima do dedo (como no mockup) */
        r = yy < 0 ? 0 : yy / ch;
        if (r >= rows) r = rows - 1;
        c = zsel_edge_col(ev->x, cw, cols, lp_handle);
        zsel_drag(&sel, grid_cp, NULL, rows, cols, lp_handle, (zspos){r, c});
        sel_sync();
    }
}

/* historico de copias (mockup: cartao sobre o terminal, "ÚLTIMAS CÓPIAS · 5", limpar): tocar um item cola */
#define CARD_X 12
#define CARD_Y 40
#define CARD_W 420
#define CARD_H 314
#define CARD_ROW0 84
#define CARD_RH 44
static const zrect CARD_LIMPAR = {CARD_X + CARD_W - 104, CARD_Y + 12, 90, 26};

static zrect card_rect(void) { return (zrect){CARD_X, CARD_Y, CARD_W, CARD_H}; }

static void pan_draw(void)
{
    zrect card = card_rect();
    int i, n = zclip_count();
    char t[16];
    zui_rrect(card, 12, C_BAR, 1.0);
    zui_text(12, CARD_X + 16, CARD_Y + 18, 0x858196u, "ÚLTIMAS CÓPIAS · ");
    snprintf(t, sizeof t, "%d", n);
    zui_text(12, CARD_X + 16 + zfont_text_w(12, "ÚLTIMAS CÓPIAS · "), CARD_Y + 18, 0x858196u, t);
    zui_rrect(CARD_LIMPAR, 6, 0x0d0e15u, 1.0);
    zui_text(14, CARD_LIMPAR.x + (CARD_LIMPAR.w - zfont_text_w(14, "limpar")) / 2, CARD_LIMPAR.y + 6, 0xb0adbfu, "limpar");
    if (!n) zui_text(16, CARD_X + 16, CARD_ROW0 + 8, C_BAR_TXT, "Nenhuma cópia ainda");
    for (i = 0; i < n; i++) {
        zrect r = {CARD_X + 8, CARD_ROW0 + i * CARD_RH, CARD_W - 16, CARD_RH};
        char lab[200];
        const char *tx = zclip_get(i);
        size_t k = 0;
        char num[12];
        /* so a primeira linha; UTF-8 invalido vira '?' (o zui_text nao recebe lixo); corte sem partir caractere */
        while (tx[k] && tx[k] != '\n' && k < sizeof lab - 8) {
            uint32_t cp;
            int kk = zsel_utf8_dec((const unsigned char *)tx + k, strlen(tx + k), &cp);
            if (kk == 0) { lab[k++] = '?'; continue; }
            memcpy(lab + k, tx + k, (size_t)kk);
            k += (size_t)kk;
        }
        lab[k] = 0;
        snprintf(num, sizeof num, "%d", i + 1);
        zui_text(16, r.x + 12, r.y + 12, C_HANDLE, num);
        zui_clip((zrect){r.x + 34, r.y, r.w - 40, r.h});
        zui_text(16, r.x + 34, r.y + 12, C_BAR_TXT, lab);
        zui_clip_reset();
        if (i < n - 1) zui_fill((zrect){r.x + 4, r.y + r.h - 1, r.w - 8, 1}, 0x2a2b3a);
    }
    zui_flush(card);
}

/* abre o historico: o terminal fica visivel por baixo (redesenho completo antes do cartao) */
static void pan_open(void)
{
    pan_on = 1;
    zsel_clear(&sel);
    pt_on = 0;
    sel_sync();
    all_dirty = 1;
    redraw();
    pan_draw();
}

static void pan_close(void)
{
    pan_on = 0;
    pan_eat = 1;
    all_dirty = 1;
    pending = 1;
}

static void pan_touch(const ztouch *ev)
{
    int i, n = zclip_count();
    zrect card = card_rect();
    if (ev->down != 1) return;
    if (ev->x >= CARD_LIMPAR.x && ev->x < CARD_LIMPAR.x + CARD_LIMPAR.w
        && ev->y >= CARD_LIMPAR.y && ev->y < CARD_LIMPAR.y + CARD_LIMPAR.h) {
        zclip_clear();
        pan_draw();
        return;
    }
    for (i = 0; i < n; i++) {
        int y0 = CARD_ROW0 + i * CARD_RH;
        if (ev->x >= card.x && ev->x < card.x + card.w && ev->y >= y0 && ev->y < y0 + CARD_RH) {
            paste_item(zclip_get(i), NULL, 0);
            pan_close();
            return;
        }
    }
    pan_close();                         /* fora do cartao: fecha */
}

/* ---- painel de macros (Tarefa 10): ocupa a gaveta; /etc/zterm/macros; tocar executa ou confirma ---- */
#define MAC_PATH "/etc/zterm/macros"
#define BTN_X_MAC 12              /* coluna da esquerda e grade (mesma geometria de zmacros.c) */
#define GRID_X0_MAC 124
#define C_MAC_DANGER 0xff9b92u
#define C_MAC_WARN_BG 0x2c1714u   /* vermelho suave: macro perigosa */
#define C_MAC_CONF 0xd93526u      /* vermelho: Confirmar */
#define C_MAC_DIM 0x858196u       /* texto de comando */
static const zrect MAC_DLG = {124, 420, 888, 168};   /* grade inteira: a confirmacao cobre so ela */

static void mac_draw(void)
{
    zrect area = {0, DRAWER_H, FB_W, FB_H - DRAWER_H};
    int i, x, y, w, h, pages = zmac_pages(&mpan);
    char t[32];

    zui_fill(area, C_BG);
    /* coluna da esquerda: teclado (ou Cancelar), Confirmar (so na confirmacao), pagina */
    zmac_button_rect(0, &x, &y, &w, &h);
    if (mpan.confirm >= 0) {
        /* Cancelar = padrao (acento cheio); Confirmar = so contorno vermelho, longe da macro tocada */
        zui_rrect((zrect){x, y, w, h}, 9, C_HANDLE, 1.0);
        zui_text(14, x + (w - zfont_text_w(14, "Cancelar")) / 2, y + 12, 0x101119u, "Cancelar");
        zmac_button_rect(1, &x, &y, &w, &h);
        zui_rrect((zrect){x, y, w, h}, 9, C_MAC_CONF, 1.0);
        zui_rrect((zrect){x + 2, y + 2, w - 4, h - 4}, 7, 0x2c1714u, 1.0);
        zui_text(14, x + (w - zfont_text_w(14, "Confirmar")) / 2, y + 12, C_MAC_DANGER, "Confirmar");
    } else {
        zui_rrect((zrect){x, y, w, h}, 9, C_BAR, 1.0);
        zui_text(14, x + (w - zfont_text_w(14, "teclado")) / 2, y + 12, C_BAR_TXT, "teclado");
    }
    snprintf(t, sizeof t, "%d/%d", mpan.page + 1, pages);
    zmac_button_rect(2, &x, &y, &w, &h);
    zui_text(14, x + (w - zfont_text_w(14, t)) / 2, y + 12, C_MAC_DIM, t);
    if (mpan.ignored > 0) {
        snprintf(t, sizeof t, "%d ignorada(s)", mpan.ignored);
        zui_text(11, BTN_X_MAC, 556, C_MAC_DIM, t);
    }

    if (mpan.status != ZMAC_LOAD_OK || mpan.n == 0) {
        const char *msg = mpan.status == ZMAC_LOAD_MISSING ? "Sem arquivo de macros em /etc/zterm/macros"
                        : mpan.status == ZMAC_LOAD_EMPTY ? "Arquivo de macros sem entradas"
                        : "Arquivo de macros ilegivel";
        zui_text(16, GRID_X0_MAC, 420, C_BAR_TXT, msg);
    } else {
        for (i = 0; i < ZMAC_PER_PAGE; i++) {
            int idx = mpan.page * ZMAC_PER_PAGE + i, nx, ny, nw, nh;
            zrect c;
            if (idx >= mpan.n) break;
            zmac_slot_rect(i, &nx, &ny, &nw, &nh);
            c = (zrect){nx, ny, nw, nh};
            zui_rrect(c, 9, mpan.m[idx].danger ? C_MAC_WARN_BG : C_BAR, 1.0);
            zui_clip((zrect){nx + 8, ny, nw - 16, nh});
            zui_text(15, nx + 10, ny + 8, mpan.m[idx].danger ? C_MAC_DANGER : C_BAR_TXT,
                     mpan.m[idx].danger ? "! " : "");
            zui_text(15, nx + 10 + (mpan.m[idx].danger ? zfont_text_w(15, "! ") : 0), ny + 8,
                     mpan.m[idx].danger ? C_MAC_DANGER : C_BAR_TXT, mpan.m[idx].name);
            zui_text(12, nx + 10, ny + 32, C_MAC_DIM, mpan.m[idx].cmd);
            zui_clip_reset();
        }
    }

    if (mpan.confirm >= 0) {
        /* confirmacao: comando inteiro, em 2 linhas (o limite do comando cabe nelas) */
        const char *cmd = mpan.m[mpan.confirm].cmd;
        size_t len = strlen(cmd), cut = len > 60 ? 60 : len;
        char l1[64], l2[64];
        memcpy(l1, cmd, cut);
        l1[cut] = 0;
        l2[0] = 0;
        if (len > cut) snprintf(l2, sizeof l2, "%s", cmd + cut);
        zui_rrect(MAC_DLG, 12, C_BAR, 1.0);
        zui_text(16, MAC_DLG.x + 20, MAC_DLG.y + 20, C_BAR_TXT, "Executar este comando?");
        zui_text(14, MAC_DLG.x + 20, MAC_DLG.y + 60, C_MAC_DANGER, l1);
        zui_text(14, MAC_DLG.x + 20, MAC_DLG.y + 88, C_MAC_DANGER, l2);
    }
    zui_flush(area);
}

/* zera o teclado ao trocar de painel (como o numerico): o dedo que abriu nao deixa tecla presa; Caps fica */
static void mac_kbd_reset(void)
{
    int caps = kst.caps;
    zkbd_init(&kst);
    kst.caps = caps;
    kv_valid = 0;
    pop_had = 0;
    tch_owner = 0;
}

/* abre: le o arquivo de novo (editar vale sem reiniciar); a gaveta vira o painel */
static void mac_open(void)
{
    zmac_load(MAC_PATH, &mpan);
    mac_kbd_reset();
    mac_on = 1;
    zsel_clear(&sel);
    pt_on = 0;
    sel_sync();
    all_dirty = 1;
    redraw();
    mac_draw();
}

/* fecha: volta o teclado inteiro */
static void mac_close(void)
{
    mac_on = 0;
    zmac_reset(&mpan);
    mac_kbd_reset();
    all_dirty = 1;
    redraw();
    kbd_refresh(1);
}

static void mac_touch(const ztouch *ev)
{
    zmac_act o;
    char buf[ZMAC_CMD_MAX + 4];
    size_t n;
    zmac_touch(&mpan, ev, &o);
    if (o.act == ZMA_CLOSE) {
        mac_close();
    } else if (o.act == ZMA_RUN) {
        /* rechecado no momento do envio (tambem depois da confirmacao): so com o shell em primeiro plano */
        if (!zmac_can_send(tcgetpgrp(master), child, alt_on)) {
            toast_msg("feche o programa primeiro");
        } else {
            /* Ctrl-E Ctrl-U + comando + \r de uma vez: se nao coube no buffer do pty, nada e enviado */
            n = zmac_send_bytes(o.cmd, buf, sizeof buf);
            if (!n || !queue_bytes(buf, n)) toast_msg("sem espaco para o comando");
        }
        mac_draw();
    } else if (o.act == ZMA_REDRAW) {
        mac_draw();
    }
}

/* 1 = o toque e da grade ou da barra (nao e da gaveta) */
static int sel_claim(const ztouch *ev)
{
    if (drawer_on && ev->y >= DRAWER_H) return 0;          /* a gaveta nunca e reivindicada pela selecao */
    if ((sel.on || pt_on) && (handle_at(ev->x, ev->y) >= 0 || bar_at(ev->x, ev->y) >= 0)) return 1;
    return drawer_on ? ev->y < DRAWER_H : 1;
}

static int cb_damage(VTermRect r, void *u) { (void)u; mark_rows(r.start_row, r.end_row); return 1; }

static int cb_movecursor(VTermPos pos, VTermPos old, int vis, void *u)
{
    (void)u;
    mark_rows(old.row, old.row + 1);
    mark_rows(pos.row, pos.row + 1);
    cur_pos = pos;
    cur_vis = vis;
    return 1;
}

static int cb_moverect(VTermRect dst, VTermRect src, void *u)
{
    (void)u; (void)src;
    if (sel.on) zsel_clear(&sel);      /* rolagem: a selecao ja nao aponta para o mesmo texto */
    pt_on = 0;                         /* e a barra do ponto some junto */
    mark_rows(dst.start_row, dst.end_row);
    sel_sync();
    return 1;
}

static int cb_settermprop(VTermProp prop, VTermValue *val, void *u)
{
    (void)u;
    if (prop == VTERM_PROP_ALTSCREEN) {
        alt_on = val->boolean;
        if (alt_on && sel.on) zsel_clear(&sel);
        sel_sync();
    }
    if (prop == VTERM_PROP_CURSORVISIBLE) {
        cur_vis = val->boolean;
        mark_rows(cur_pos.row, cur_pos.row + 1);
    }
    return 1;
}

static VTermScreenCallbacks scb = { .damage = cb_damage, .movecursor = cb_movecursor, .settermprop = cb_settermprop,
                                    .moverect = cb_moverect };

/* ---- cores: padrao do terminal; paleta xterm de 256 ---- */
static const uint32_t BASE16[16] = {
    0x000000, 0xcd0000, 0x00cd00, 0xcdcd00, 0x0000ee, 0xcd00cd, 0x00cdcd, 0xe5e5e5,
    0x7f7f7f, 0xff0000, 0x00ff00, 0xffff00, 0x5c5cff, 0xff00ff, 0x00ffff, 0xffffff,
};

static uint32_t col_rgb(VTermColor c, int isfg, int bold)
{
    static const int LV[6] = {0, 95, 135, 175, 215, 255};
    uint32_t v;
    if (isfg ? VTERM_COLOR_IS_DEFAULT_FG(&c) : VTERM_COLOR_IS_DEFAULT_BG(&c))
        return isfg ? C_FG : C_BG;
    if (isfg && bold && VTERM_COLOR_IS_INDEXED(&c) && c.indexed.idx < 8)
        c.indexed.idx += 8;
    if (VTERM_COLOR_IS_INDEXED(&c)) {
        int i = c.indexed.idx;
        if (i < 16) v = BASE16[i];
        else if (i < 232) {
            int k = i - 16;
            v = ((uint32_t)LV[k / 36] << 16) | ((uint32_t)LV[(k / 6) % 6] << 8) | (uint32_t)LV[k % 6];
        } else {
            v = (uint32_t)(8 + 10 * (i - 232)) * 0x010101u;
        }
        return v;
    }
    vterm_screen_convert_color_to_rgb(vts, &c);
    return ((uint32_t)c.rgb.red << 16) | ((uint32_t)c.rgb.green << 8) | c.rgb.blue;
}

/* codepoint para UTF-8; o que nao for codepoint valido vira U+FFFD (nunca passa lixo para a fonte) */
static int enc(uint32_t cp, char *o)
{
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) { o[0] = (char)cp; return 1; }
    if (cp < 0x800) { o[0] = (char)(0xC0 | (cp >> 6)); o[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000) {
        o[0] = (char)(0xE0 | (cp >> 12)); o[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        o[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    o[0] = (char)(0xF0 | (cp >> 18)); o[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    o[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); o[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

static void draw_cell(int r, int c, const VTermScreenCell *cell)
{
    zrect rc;
    uint32_t fg, bg, t;
    int is_cur = cur_vis && cur_pos.row == r && cur_pos.col == c;
    char s[32];
    int k = 0, i;

    if (zcell_cont(cell)) return;          /* segunda metade de caractere largo: ja pintada pela primeira */
    rc.x = c * cw; rc.y = r * ch; rc.w = cell->width * cw; rc.h = ch;
    fg = col_rgb(cell->fg, 1, cell->attrs.bold);
    bg = col_rgb(cell->bg, 0, 0);
    if (in_sel(r, c)) bg = C_SEL;
    if (cell->attrs.reverse ^ is_cur) { t = fg; fg = bg; bg = t; }
    if (bg != C_BG) zui_fill(rc, bg);
    for (i = 0; i < VTERM_MAX_CHARS_PER_CELL && cell->chars[i]; i++)
        k += enc(cell->chars[i], s + k);
    s[k] = 0;
    if (cell->chars[0] && !zfont_has(cell->chars[0])) {
        /* sem glifo na cadeia: caixa de 1 px inteira dentro da celula (a fonte de tofu passa da largura) */
        int x0 = rc.x + 1, x1 = rc.x + rc.w - 2, y0 = rc.y + ch / 4, y1 = rc.y + ch - ch / 4;
        zui_fill((zrect){x0, y0, x1 - x0 + 1, 1}, fg);
        zui_fill((zrect){x0, y1, x1 - x0 + 1, 1}, fg);
        zui_fill((zrect){x0, y0, 1, y1 - y0 + 1}, fg);
        zui_fill((zrect){x1, y0, 1, y1 - y0 + 1}, fg);
    } else if (k && !(k == 1 && s[0] == ' ')) {
        zui_clip(rc);
        zui_text(TPX, rc.x, rc.y, fg, s);
        zui_clip_reset();
    }
    if (cell->attrs.underline)
        zui_fill((zrect){rc.x, rc.y + ch - 2, rc.w, 1}, fg);
}

/* a aba escondida: pilula fina no pe da tela (toque nela mostra a gaveta) */
static void draw_tab(void)
{
    zui_fill(TAB, C_TAB);
    zui_flush(TAB);
}

static void draw_row(int r)
{
    zrect rr = {0, r * ch, cols * cw, ch};
    VTermScreenCell cell;
    int c;

    zui_fill(rr, C_BG);
    for (c = 0; c < cols; c++) {
        vterm_screen_get_cell(vts, (VTermPos){r, c}, &cell);
        draw_cell(r, c, &cell);
    }
    zui_flush(rr);
}

static void kbd_draw_popup_if(void);
static int redraw_sem_popup;      /* kbd_refresh: o popup e pintado depois da gaveta, nao no redraw */

/* faixa abaixo da ultima linha do terminal (400 nao e multiplo da altura): fica com o fundo do terminal */
static void gap_clear(void)
{
    int y0 = rows * ch, y1 = drawer_on ? DRAWER_H : FB_H;
    zrect g;
    if (y1 <= y0) return;
    g.x = 0; g.y = y0; g.w = FB_W; g.h = y1 - y0;
    zui_fill(g, C_BG);
    zui_flush(g);
}

/* repinta as linhas sujas (depois de flush_damage do libvterm) e a aba/popup por cima */
static void redraw(void)
{
    int r;
    zrect area = {0, 0, FB_W, drawer_on ? DRAWER_H : FB_H};

    zui_lote_inicio();                /* um quadro so: linhas, selecao, aba/popup e painel juntos */
    vterm_screen_flush_damage(vts);
    if (all_dirty) {
        zui_fill(area, C_BG);
        zui_flush(area);
        memset(dirty, 1, sizeof dirty);
        all_dirty = 0;
    }
    for (r = 0; r < rows; r++)
        if (dirty[r]) {
            dirty[r] = 0;
            draw_row(r);
        }
    sel_draw_overlay();
    if (!drawer_on)
        draw_tab();
    else if (!redraw_sem_popup)
        kbd_draw_popup_if();
    if (znum_is_open()) znum_draw();
    pending = 0;
    zui_lote_fim();
}

/* tamanho do terminal = area acima da gaveta (ou tela toda), e avisa o shell (TIOCSWINSZ + libvterm) */
static void apply_size(void)
{
    int h = drawer_on ? DRAWER_H : FB_H;
    struct winsize ws;

    rows = h / ch;
    cols = FB_W / cw;
    if (rows > MAXROWS) rows = MAXROWS;
    if (cols > MAXCOLS) cols = MAXCOLS;
    if (rows < 1) rows = 1;
    if (cols < 1) cols = 1;
    vterm_set_size(vt, rows, cols);
    memset(&ws, 0, sizeof ws);
    ws.ws_row = (unsigned short)rows;
    ws.ws_col = (unsigned short)cols;
    ws.ws_xpixel = FB_W;
    ws.ws_ypixel = (unsigned short)h;
    if (master >= 0) ioctl(master, TIOCSWINSZ, &ws);
    all_dirty = 1;
    pending = 1;
}

/* ---- teclado (zkbd) e gaveta ---- */
static void kbd_draw_popup_if(void)
{
    if (kv_valid && kv.popup_open) zkbd_popup_draw(&kst);
}

/* uniao de duas teclas do layout (-1 = nenhuma): como zkbd_type.c, so repinta o que mudou */
static zrect kbd_uniao(int a, int b)
{
    zrect r;
    int x2, y2;
    if (a < 0) return ZK_KEYS[b].r;
    if (b < 0) return ZK_KEYS[a].r;
    r = ZK_KEYS[a].r;
    x2 = ZK_KEYS[b].r.x + ZK_KEYS[b].r.w;
    y2 = ZK_KEYS[b].r.y + ZK_KEYS[b].r.h;
    if (ZK_KEYS[b].r.x < r.x) r.x = ZK_KEYS[b].r.x;
    if (ZK_KEYS[b].r.y < r.y) r.y = ZK_KEYS[b].r.y;
    if (x2 < r.x + r.w) x2 = r.x + r.w;
    if (y2 < r.y + r.h) y2 = r.y + r.h;
    r.w = x2 - r.x;
    r.h = y2 - r.y;
    return r;
}

/* repinta o teclado quando algo visivel mudou. Tecla pressionada: so a uniao das duas teclas.
   Camada, modificador, caps ou popup: gaveta inteira + linhas do terminal sob o popup antigo e o novo */
static zrect une(zrect a, zrect b)
{
    int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w, y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
    zrect r;
    r.x = a.x < b.x ? a.x : b.x;
    r.y = a.y < b.y ? a.y : b.y;
    r.w = x1 - r.x;
    r.h = y1 - r.y;
    return r;
}

static void kbd_refresh(int force)
{
    zkbd_view nv, ov;
    zrect rn, old_r;
    int has, full, old_had, muda_pop = 0, so_hl = 0;

    if (!drawer_on || mac_on) return;
    zkbd_view_of(&kst, &nv);
    has = zkbd_popup_rect(&kst, &rn);
    ov = kv;
    old_had = pop_had;
    old_r = pop_r;
    if (!kv_valid || force) {
        full = 1;
    } else {
        /* teclas mudam de cara (camada, modificador, fn, Caps): gaveta inteira */
        full = ov.layer != nv.layer || ov.mods_armed != nv.mods_armed || ov.mods_locked != nv.mods_locked
            || ov.fn != nv.fn || ov.caps != nv.caps;
        /* popup abriu, fechou ou mudou de lugar: so a area dele (antigo e novo) por baixo, e ele por cima */
        muda_pop = has != pop_had || (has && (rn.x != pop_r.x || rn.y != pop_r.y || rn.w != pop_r.w || rn.h != pop_r.h))
            || ov.popup_open != nv.popup_open;
        /* popup igual, so o destaque mudou: as duas celulas */
        so_hl = !full && !muda_pop && has && ov.popup_hl != nv.popup_hl;
        if (!full && !muda_pop && !so_hl && ov.pressed_key == nv.pressed_key)
            return;
    }
    pop_had = has;
    pop_r = rn;
    kv = nv;
    kv_valid = 1;
    /* um quadro so: linhas, gaveta e popup vao juntos para a tela (sem gaveta por cima do popup no meio) */
    zui_lote_inicio();
    if (full || muda_pop) {
        zrect area = ZK_DRAWER;
        if (force) all_dirty = 1;
        /* linhas do terminal sob o popup antigo e sob o novo */
        if (old_had) mark_rect(old_r);
        if (has) mark_rect(rn);
        if (old_had || has) gap_clear();
        redraw_sem_popup = 1;              /* o popup vem depois da gaveta: nao pinta duas vezes */
        redraw();
        redraw_sem_popup = 0;
        if (!full) {                       /* so popup: gaveta sob o antigo e o novo, e a tecla sob o dedo */
            int n = 0;
            if (old_had) { area = old_r; n = 1; }
            if (has) { area = n ? une(area, rn) : rn; n = 1; }
            if (ov.pressed_key != nv.pressed_key) {
                zrect u = kbd_uniao(ov.pressed_key, nv.pressed_key);
                area = n ? une(area, u) : u;
            }
        }
        zkbd_draw(area, &nv);              /* recorta na gaveta */
        if (has) zkbd_popup_draw(&kst);
    } else {
        if (ov.pressed_key != nv.pressed_key) {
            zrect u = kbd_uniao(ov.pressed_key, nv.pressed_key);
            zkbd_draw(u, &nv);
            if (has) zkbd_popup_draw_in(&kst, u);    /* popup por cima so onde a gaveta foi repintada */
        }
        if (so_hl) zkbd_popup_draw_hl(&kst, ov.popup_hl);
    }
    zui_lote_fim();
}

static void toggle_drawer(void)
{
    drawer_on = !drawer_on;
    if (pan_on) {                 /* historico aberto: fecha junto (senao cola itens invisiveis) */
        pan_on = 0;
        all_dirty = 1;
        pending = 1;
    }
    mac_on = 0;
    zmac_reset(&mpan);
    zkbd_init(&kst);
    kv_valid = 0;
    pop_had = 0;
    apply_size();
    zsel_clear(&sel);
    pt_on = 0;
    lp_st = 0;
    tch_owner = 0;
    sel_sync();
    if (drawer_on) kbd_refresh(1);
}

/* painel numerico (fn + #): abre/fecha e zera o teclado (o dedo que o abriu nao deixa tecla presa) */
static void numpad_reset(void)
{
    int caps = kst.caps;          /* fechar o painel nao desliga o Caps Lock */
    zkbd_init(&kst);
    kst.caps = caps;
    kv_valid = 0;
    pop_had = 0;
    tch_owner = 0;
}

static void numpad_open(void)
{
    if (znum_is_open()) return;
    numpad_reset();
    znum_open(ZTERM_CONF);
    mark_rect(znum_bounds());
}

/* toque: alca/aba alterna a gaveta; a grade e a selecao ficam com o toque (tch_owner 2); o painel engole */
static void on_touch(const ztouch *ev)
{
    zkey keys[8];
    char b[16];
    int n, i;

    if (znum_is_open()) {
        /* painel aberto: so ele recebe toque; fora do painel nao vaza para a grade nem para o teclado */
        char txt[ZNUM_OUT];
        zrect before = znum_bounds(), after;
        int r = znum_touch(ev, txt, sizeof txt);
        after = znum_bounds();
        if (r == ZNUM_SEND) {
            mark_rect(before);
            if (!queue_bytes(txt, strlen(txt)))
                toast_msg("nao coube no envio");   /* buffer do pty cheio: aviso, nada e cortado */
            numpad_reset();
        } else if (r == ZNUM_CLOSE) {
            mark_rect(before);
            zsel_clear(&sel);          /* fechar o painel limpa a selecao ativa */
            sel_sync();
            numpad_reset();
        } else if (r == ZNUM_REDRAW) {
            /* so o painel mudou: desenha por cima (sem repintar as linhas, que piscaria) */
            if (before.x != after.x || before.y != after.y || before.w != after.w || before.h != after.h) {
                mark_rect(before);
                mark_rect(after);
            } else {
                znum_draw();
            }
        }
        return;
    }
    if (grip_eat) {
        if (ev->down != 1) grip_eat = 0;
        return;
    }
    if (pan_eat) {
        if (ev->down == 0) pan_eat = 0;
        return;
    }
    if (ev->down == 1 && tch_owner == 0) {
        int hit_h = drawer_on ? (ev->x >= HANDLE_HIT.x && ev->x < HANDLE_HIT.x + HANDLE_HIT.w
                                 && ev->y >= HANDLE_HIT.y && ev->y < HANDLE_HIT.y + HANDLE_HIT.h)
                              : (ev->x >= TAB_HIT.x && ev->x < TAB_HIT.x + TAB_HIT.w
                                 && ev->y >= TAB_HIT.y && ev->y < TAB_HIT.y + TAB_HIT.h);
        if (hit_h) {
            grip_eat = 1;
            toggle_drawer();
            return;
        }
    }
    if (pan_on) {
        pan_touch(ev);
        return;
    }
    if (mac_on) {
        mac_touch(ev);
        if (ev->down == 0) tch_owner = 0;
        return;
    }
    /* popup de variantes aberto: ele sobe ate y=300, por cima do terminal; o toque e do teclado, nao da selecao */
    if (ev->down == 1 && tch_owner == 0) tch_owner = (drawer_on && kst.pop.open) ? 1 : (sel_claim(ev) ? 2 : 1);
    if (tch_owner == 2) {
        sel_grid_touch(ev);
        if (ev->down == 0) tch_owner = 0;
        return;
    }
    if (!drawer_on) return;
    n = zkbd_touch(&kst, ev, keys, 8);
    for (i = 0; i < n; i++) {
        size_t k, j;
        if (keys[i].special == ZS_OPEN_CLIP) { pan_open(); break; }
        if (keys[i].special == ZS_OPEN_NUMPAD) { numpad_open(); break; }
        if (keys[i].special == ZS_OPEN_MACROS) { mac_open(); break; }
        if (sel_key(&keys[i])) continue;
        k = keymap_bytes(&keys[i], b, sizeof b);
        if (k) queue_bytes(b, k);
        if (trace && k) {
            fprintf(stderr, "K");
            for (j = 0; j < k; j++) fprintf(stderr, " %02x", (unsigned char)b[j]);
            fprintf(stderr, "\n");
            fflush(stderr);
        }
    }
    if (ev->down == 0) tch_owner = 0;
    if (!pan_on) kbd_refresh(0);
}

/* ---- PIN: tela antes de qualquer pty/shell. Regras e estado no zpingate (zpg_*); aqui so o E/S do zterm ---- */
#define PIN_MAXD 12
#define C_PIN_TXT 0xb0adbfu
#define C_PIN_ERR 0xd93526u

static zpg_st pgate;              /* estado do gate: entrada, PIN digitado e resultado (zpingate.h) */
static int gate_io_fail;          /* o zinput falhou durante o PIN */

/* falhas do PIN/toque: motivo fixo (nunca PIN nem o que foi digitado) em /var/log/zterm.log; sem o arquivo, so o log some */
static void zlog_falha(const char *m)
{
    char b[160];
    int fd = open("/var/log/zterm.log", O_WRONLY | O_CREAT | O_APPEND, 0600);
    if (fd < 0) return;
    snprintf(b, sizeof b, "%ld zterm: %s\n", (long)time(NULL), m);
    if (write(fd, b, strlen(b)) < 0) { /* so log */ }
    close(fd);
}

/* motivo da falha do gate na tela (3 s): o zui ja esta aberto; ZG_CANCEL (ESC) nao e falha */
static void falha_aviso(const char *m)
{
    zui_fill((zrect){0, 0, FB_W, FB_H}, C_BG);
    zui_text(40, 60, 40, C_FG, "Terminal nao abriu");
    zui_text(24, 60, 200, C_PIN_TXT, m);
    zui_flush((zrect){0, 0, FB_W, FB_H});
    sleep(3);
}

/* o gate so redesenha quando muda o que se ve: camada, modificadores, fn, Caps, popup (nao a tecla sob o dedo) */
static int view_mudou(const zkbd_view *a, const zkbd_view *b)
{
    return a->layer != b->layer || a->mods_armed != b->mods_armed || a->mods_locked != b->mods_locked
        || a->fn != b->fn || a->caps != b->caps || a->popup_open != b->popup_open || a->popup_hl != b->popup_hl;
}

static void gate_draw(void)
{
    zpg_view v;
    zkbd_view kv;
    char dots[PIN_MAXD * 3 + 1];
    int i;
    zpg_ver(&pgate, &v);
    zui_fill((zrect){0, 0, FB_W, DRAWER_H}, C_BG);
    zui_text(40, 60, 40, C_FG, v.titulo);
    dots[0] = 0;
    for (i = 0; i < v.pontos; i++) strcat(dots, "\xe2\x80\xa2");   /* so pontos */
    zui_text(40, 60, 120, C_FG, dots);
    zui_text(24, 60, 200, v.bloqueado ? C_PIN_ERR : C_PIN_TXT, v.linha);
    if (v.msg[0]) zui_text(24, 60, 260, C_PIN_TXT, v.msg);
    zkbd_view_of(&kst, &kv);
    zkbd_draw(ZK_DRAWER, &kv);
    zui_flush((zrect){0, 0, FB_W, FB_H});
}

static void idle_arm(int secs)
{
    struct itimerspec it;
    memset(&it, 0, sizeof it);
    it.it_value.tv_sec = secs;
    timerfd_settime(idle_fd, 0, &it, NULL);
}

/* resultado da troca (modo --trocar-pin): mensagem na propria tela ate tocar ou 3 s. Cancelar nao mostra nada. */
static void trocar_aviso(int r)
{
    ztouch ev;
    char m[120];
    if (r == ZG_OK) snprintf(m, sizeof m, "O novo PIN vale a partir de agora");
    else if (r == ZG_OCIOSO) snprintf(m, sizeof m, "PIN nao foi trocado: tempo esgotado (PIN antigo mantido)");
    else if (r == ZG_GRAVAR) snprintf(m, sizeof m, "PIN nao foi trocado: nao gravei o novo PIN");
    else if (r == ZG_SEMESCRITA) snprintf(m, sizeof m, "PIN nao foi trocado: sem escrita em /etc/zterm");
    else if (r == ZG_LEITURA) snprintf(m, sizeof m, "PIN nao trocado: nao consegui ler o PIN");
    else return;
    /* so o resultado: sem campo de PIN, sem teclado e com titulo proprio (T11 pendente) */
    zui_fill((zrect){0, 0, FB_W, FB_H}, C_BG);      /* tela inteira: nada do teclado de PIN fica por baixo */
    zui_text(40, 60, 40, C_FG, r == ZG_OK ? "PIN trocado" : "PIN nao trocado");
    zui_text(24, 60, 200, C_PIN_TXT, m);
    zui_flush((zrect){0, 0, FB_W, FB_H});
    idle_arm(TROCA_AVISO_S);
    for (;;) {                        /* o toque que fechou o PIN (soltar) nao conta: so um toque novo */
        int zr = zinput_wait(&ev, idle_fd);
        if (zr != 0 || ev.down == 1) break;
    }
}

/* motivo do fim: ZG_OK = PIN verificado ou criado; os demais saem sem shell (ver zpin_fim_gate) */
static int read_master(void);
static int child_gone(void);

/* fim do gate -> codigo do zterm (ZG_OK..ZG_SEMESCRITA sao os do zpingate; fechar na trava = ZG_TRAVA_FECHA) */
static int gate_res(void)
{
    return zpg_codigo_zterm(pgate.res);
}

/* retrava = 1: o shell esta vivo. A saida do pty continua sendo lida (nada e desenhado) e as respostas
   automaticas do libvterm seguem (flush_out); toque nenhum vira byte para o shell. PIN sem arquivo ou
   corrompido nunca vira "crie um PIN": fecha (ZG_TRAVA_FECHA). */
static int gate_loop(int secs, long t0, int retrava);
/* toda saida do gate apaga o que foi digitado (zpg_apaga) */
static int gate_run(int secs, long t0, int retrava)
{
    int r = gate_loop(secs, t0, retrava);
    zpg_apaga(&pgate);
    return r;
}

static int gate_loop(int secs, long t0, int retrava)
{
    ztouch ev;
    zkey keys[8];
    zkbd_view vb, va;
    zpingate_cfg c;
    int n, i, zr, st;
    st = zpin_state();
    if (retrava && ztrava_estado(st) == ZT_FECHA) return st == 4 ? ZG_LEITURA : ZG_TRAVA_FECHA;
    zpg_cfg_zterm(&c, trocar, retrava);      /* boot cria; trava nunca cria; --trocar-pin cria o novo */
    zpg_init(&pgate, &c, &zpg_ops_zpin);
    zkbd_init(&kst);
    zpg_teclado_pin(&kst);            /* 123, sem popup (o layout final do PIN vem na Tarefa 9) */
    kv_valid = 0;
    if (zpg_fim(&pgate)) return gate_res();
    zpg_mudou(&pgate, 0);
    gate_draw();
    if (trocar) idle_arm(TROCA_IDLE_S);      /* prazo de ociosidade: so reinicia com toque (ticks nao contam) */
    for (;;) {
        if (stop_flag) return ZG_CANCEL;
        if (secs && zinput_now_ms() - t0 >= secs * 1000L) return ZG_CANCEL;
        if (retrava && child_gone()) return ZG_TRAVA_SHELL;
        zpg_tique(&pgate);                       /* bloqueio: conta e volta a pedir ao zerar */
        if (zpg_fim(&pgate)) return gate_res();
        if (zpg_mudou(&pgate, 0)) gate_draw();   /* so o que se ve (o contador do bloqueio, inclusive) */
        zr = zinput_wait(&ev, retrava ? master : idle_fd);
        if (zr < 0) { gate_io_fail = 1; return ZG_CANCEL; }
        if (zr == 1 && retrava) {            /* saida do shell: le (o libvterm guarda), nao desenha */
            if (read_master() < 0) return ZG_TRAVA_SHELL;
            flush_out();                     /* so respostas automaticas do libvterm */
            continue;
        }
        if (zr == 1) return ZG_OCIOSO;       /* so o temporizador: nenhum toque no prazo (modo troca) */
        zkbd_view_of(&kst, &vb);
        n = zkbd_touch(&kst, &ev, keys, 8);
        zkbd_view_of(&kst, &va);
        if (trocar && (n > 0 || ev.down == 1)) idle_arm(TROCA_IDLE_S);   /* toque reinicia o prazo */
        for (i = 0; i < n; i++) {
            zpg_tecla(&pgate, &keys[i]);
            if (zpg_fim(&pgate)) return gate_res();
        }
        if (retrava) flush_out();
        {
            int mudou = zpg_mudou(&pgate, view_mudou(&vb, &va));
            if (n > 0 || mudou) gate_draw();   /* tecla ou estado visivel; nunca a cada evento de dedo */
        }
    }
}

/* ---- pty ---- */
/* le a saida do shell enquanto couber em ~100 ms e nao houver toque esperando (o toque nunca fica
   atras de mais que isso; o libvterm custa ~12 us por byte no aparelho) */
static int read_master(void)
{
    char b[4096];
    long t0 = zinput_now_ms();
    for (;;) {
        ssize_t n = read(master, b, sizeof b);
        if (n > 0) {
            vterm_input_write(vt, b, (size_t)n);
            if (zinput_now_ms() - t0 >= 100 || zinput_pending()) return 0;
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == EAGAIN) return 0;
        return -1;                   /* EIO: o shell fechou o slave (saiu); 0: fim */
    }
}

/* 1 = o shell ja saiu (colhido aqui) */
static int child_gone(void)
{
    int st;
    if (child <= 0) return 1;
    if (waitpid(child, &st, WNOHANG) == child) {
        kill(-child, SIGHUP);        /* o shell saiu sozinho: derruba os jobs de fundo do grupo */
        child = -1;
        return 1;
    }
    return 0;
}

/* SIGHUP no grupo do shell; se nao sair em 300 ms, SIGKILL; sempre colhe (sem zumbi) */
static void end_child(void)
{
    int st, i;
    if (child <= 0) return;
    if (child_gone()) return;
    kill(-child, SIGHUP);
    kill(child, SIGHUP);
    for (i = 0; i < 30; i++) {
        nanosleep(&(struct timespec){0, 10000000L}, NULL);
        if (child_gone()) return;
    }
    kill(-child, SIGKILL);
    kill(child, SIGKILL);
    waitpid(child, &st, 0);
    child = -1;
}

/* fecha tudo o que estiver aberto (painel numerico, historico, macros, selecao, aviso, popup, tecla em
   repeticao). Marca linhas mas nao desenha: quem chama repinta (tela_inteira) ou so oculta. */
static void fecha_tudo(void)
{
    if (znum_is_open()) znum_close();
    pan_on = 0;
    pan_eat = 0;
    mac_on = 0;
    zmac_reset(&mpan);
    zsel_clear(&sel);
    pt_on = 0;
    lp_st = 0;
    tch_owner = 0;
    grip_eat = 0;
    toast_until = 0;
    sel_sync();
    zkbd_init(&kst);                  /* popup, modificadores e repeticao zerados */
    kv_valid = 0;
    pop_had = 0;
}

/* repinta a tela inteira: fundo, teclado (gaveta) e grade do que o shell mandou */
static void tela_inteira(void)
{
    all_dirty = 1;
    pending = 1;
    zui_fill((zrect){0, 0, FB_W, FB_H}, C_BG);
    if (drawer_on) kbd_refresh(1);
    else redraw();
}

/* Trava por inatividade (Ruling 38): fecha o que estiver aberto (historico, macros e confirmacao, painel
   numerico, selecao, aviso, popup, tecla em repeticao) e volta ao gate do PIN com o shell vivo.
   0 = PIN certo (tela restaurada); 1 = sair do terminal (ESC, shell saiu); 2 = falha: fechado. */
static int travar(int secs, long t0)
{
    int gr;
    flush_out();                      /* o que foi digitado antes da trava segue; depois, nada do usuario */
    fecha_tudo();
    gr = gate_run(secs, t0, 1);
    if (gr != ZG_OK) {
        if (gr == ZG_LEITURA) {
            zlog_falha("trava: nao consegui ler o PIN: terminal fechado");
            end_child();
            falha_aviso("Nao consegui ler o PIN: terminal fechado");
            return 2;
        }
        if (gr == ZG_TRAVA_FECHA) {
            zlog_falha("trava: PIN apagado ou corrompido com o shell aberto: terminal fechado");
            end_child();
            falha_aviso("PIN apagado ou corrompido: terminal fechado");
            return 2;
        }
        if (gate_io_fail) {
            zlog_falha("falha de toque na trava: terminal fechado");
            return 2;
        }
        if (gr == ZG_SEMESCRITA) {
            zlog_falha("sem escrita em /etc/zterm na trava: terminal fechado");
            return 2;
        }
        return 1;
    }
    /* PIN certo: o teclado volta com popups e a tela inteira e repintada com o que o shell mandou */
    zkbd_init(&kst);
    kv_valid = 0;
    pop_had = 0;
    tela_inteira();
    ult_ativ = ztrava_agora_ms();
    return 0;
}

static int open_pty(char *slave_name, size_t cap)
{
    char *nm;
    int fl;
    master = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (master < 0) return -1;
    if (grantpt(master) < 0 || unlockpt(master) < 0) return -1;
    nm = ptsname(master);
    if (!nm) return -1;
    strncpy(slave_name, nm, cap - 1);
    slave_name[cap - 1] = 0;
    fl = fcntl(master, F_GETFL);
    fcntl(master, F_SETFL, fl | O_NONBLOCK);
    return 0;
}

/* filho: nova sessao, tty de controle, 0/1/2 no slave, sem outros fds, shell de login */
/* falha antes do exec: manda o errno ao pai pelo pipe (CLOEXEC) e sai; sem isso o pai nao sabe */
static void child_fail(int wfd, int code)
{
    int e = errno;
    if (write(wfd, &e, sizeof e) < 0) { /* o pai vera so o fim do pipe */ }
    _exit(code);
}

static void child_exec(const char *slave_name, int wfd, const char *shell)
{
    int fd, i, maxfd;
    sigset_t all;
    int sigs[] = {SIGINT, SIGTERM, SIGHUP, SIGCHLD, SIGWINCH, SIGPIPE};

    setsid();
    fd = open(slave_name, O_RDWR);
    if (fd < 0) child_fail(wfd, 126);
    ioctl(fd, TIOCSCTTY, 0);
    dup2(fd, 0);
    dup2(fd, 1);
    dup2(fd, 2);
    maxfd = (int)sysconf(_SC_OPEN_MAX);
    if (maxfd < 0 || maxfd > 4096) maxfd = 4096;
    for (i = 3; i < maxfd; i++)
        if (i != wfd) close(i);      /* o pipe de falha fica aberto (CLOEXEC: fecha sozinho no exec bem-sucedido) */
    for (i = 0; i < (int)(sizeof sigs / sizeof sigs[0]); i++) signal(sigs[i], SIG_DFL);
    sigemptyset(&all);
    sigprocmask(SIG_SETMASK, &all, NULL);
    setenv("TERM", "xterm-256color", 1);
    setenv("ZTERM", "1", 1);   /* programas de tela cheia (zhw) se recusam aqui dentro */
    setenv("HOME", "/root", 1);
    execl(shell, "sh", "-l", (char *)NULL);
    child_fail(wfd, 127);
}

/* abre o pty, o libvterm e o shell de login (depois do PIN no modo normal; no --filho, ao nascer).
   0 = shell no ar; 1 = falha (mensagem no stderr; quem chama fecha o toque e o fb). */
static int start_shell(const char *shell)
{
    char slave[64];
    int ep[2];

    if (open_pty(slave, sizeof slave) < 0) {
        fprintf(stderr, "%s: sem pty\n", LOG_NAME);
        return 1;
    }
    vt = vterm_new(rows, cols);
    if (!vt) {
        fprintf(stderr, "%s: sem memoria para o libvterm\n", LOG_NAME);
        close(master);
        return 1;
    }
    vterm_set_utf8(vt, 1);
    vterm_output_set_callback(vt, cb_output, NULL);
    vts = vterm_obtain_screen(vt);
    vterm_screen_set_callbacks(vts, &scb, NULL);
    vterm_screen_enable_altscreen(vts, 1);
    vterm_screen_reset(vts, 1);
    apply_size();

    if (pipe(ep) < 0) {
        fprintf(stderr, "%s: pipe falhou\n", LOG_NAME);
        close(master);
        return 1;
    }
    fcntl(ep[0], F_SETFD, FD_CLOEXEC);
    fcntl(ep[1], F_SETFD, FD_CLOEXEC);
    child = fork();
    if (child < 0) {
        fprintf(stderr, "%s: fork falhou\n", LOG_NAME);
        close(ep[0]); close(ep[1]);
        close(master);
        return 1;
    }
    if (child == 0) {
        close(ep[0]);
        child_exec(slave, ep[1], shell);
    }
    close(ep[1]);
    {
        /* 0 bytes = exec deu certo (CLOEXEC fechou o pipe); EINTR repete a leitura; o resto e falha */
        int e = 0;
        ssize_t got;
        do got = read(ep[0], &e, sizeof e); while (got < 0 && errno == EINTR);
        close(ep[0]);
        if (got != 0) {
            int st;
            fprintf(stderr, "%s: nao abriu o shell: %s\n", LOG_NAME,
                    got == (ssize_t)sizeof e ? strerror(e) : "falha no pipe de erro");
            kill(child, SIGKILL);
            waitpid(child, &st, 0);
            child = -1;
            close(master);
            return 1;
        }
    }
    return 0;
}

/* ---- modo --filho (Tela Dispositivo): o zwatcher e o dono do aparelho. Sem PIN, sem trava: o zwatcher bloqueia.
   Nasce oculto (nada desenhado, toque solto, fb intocado; o fb so e aberto no primeiro 'M'). Protocolo em zfilho.h.
   Os dois fds sao herdados do zwatcher: pipes validados (S_ISFIFO, sentido certo) e marcados CLOEXEC; os demais
   fds (3..1023) sao fechados antes de tudo; child_exec fecha tudo no shell. */
static zf_st zf;
static int fd_evt = -1;
static int quadro_aberto;         /* o fb so e aberto no primeiro 'M' (nascer oculto nao toca no fb) */
static int filho_eof;             /* EOF/erro no fd_cmd: pinta de preto antes de sair (so se visivel) */

#ifdef ZTERM_TEST
/* teste de host: fb em memoria; SIGUSR1 despeja o fb em ZTERM_TESTE_FB_OUT (e no fim, se houver) */
static unsigned char fb_teste[FB_W * FB_H * 4];
static volatile sig_atomic_t dump_pedido;
static void on_dump(int sig) { (void)sig; dump_pedido = 1; }
static void dump_fb(void)
{
    const char *p = getenv("ZTERM_TESTE_FB_OUT");
    FILE *f = p ? fopen(p, "wb") : NULL;
    if (!f) return;
    fwrite(fb_teste, 1, sizeof fb_teste, f);
    fclose(f);
}
#endif

static void evt_envia(char c)
{
    /* fd de evento sem bloqueio: zwatcher que nao le nao trava o zterm (o byte se perde); o fim do pipe aparece
       como EOF no fd_cmd */
    if (write(fd_evt, &c, 1) < 0) { /* o zwatcher vera o fim pelo fd_cmd */ }
}

/* abre o toque (grab exigido). 1 = ok. Teste de host: ZTERM_TESTE_SEM_TOQUE finge o toque (sem /dev/input) */
static int abre_toque(void)
{
#ifdef ZTERM_TEST
    if (getenv("ZTERM_TESTE_SEM_TOQUE")) return 1;
#endif
    return zinput_open2(1, 1) == 0;
}

/* mostra: abre o fb (primeira vez), o toque (grab) e redesenha a tela inteira. Sem toque: 'x' e segue oculto */
static void filho_mostra(void)
{
    if (!quadro_aberto) {
#ifdef ZTERM_TEST
        if (getenv("ZTERM_TESTE_FB_MEM")) zui_open_fake(FB_W, FB_H, fb_teste, FB_W * 4);
        else
#endif
        zui_open();
        quadro_aberto = 1;
    }
    if (!abre_toque()) {
        zlog_falha("--filho: sem toque ao mostrar: segue oculto");
        evt_envia(ZF_EVT_NAO_MOSTROU);
        zf_falhou(&zf);
        return;
    }
    zui_mudo(0);
    zf_mostrou(&zf);
    tela_inteira();
    zui_flush((zrect){0, 0, FB_W, FB_H});
    last_draw = zinput_now_ms();
}

/* executa as acoes do zfilho.h na ordem: oculta (para tudo) antes de responder 'o'/'v'; 'a' por ultimo */
static void filho_aplica(int acoes)
{
    if (acoes & ZF_A_OCULTA) {
        fecha_tudo();
        zinput_close();          /* solta o grab: o toque volta ao zwatcher */
        /* o terminal nao fica no fb (tela trancada, queda do zwatcher): preto antes do 'o'/'v'. Um so desenhista:
           o zwatcher so desenha depois do 'o'/'v' ou de matar o zterm e esperar o waitpid */
        if (quadro_aberto) {
            zui_fill((zrect){0, 0, FB_W, FB_H}, 0x000000u);
            zui_flush((zrect){0, 0, FB_W, FB_H});
        }
        zui_mudo(1);             /* nada mais chega ao fb */
#ifdef ZTERM_TEST
        /* costura de teste: desenha uma marca depois de mudo; se o fb mudar, a mudez falhou */
        if (getenv("ZTERM_TESTE_DESENHA_OCULTO")) {
            zui_fill((zrect){0, 0, 100, 100}, 0xff0000u);
            zui_flush((zrect){0, 0, 100, 100});
        }
#endif
    }
    if (acoes & ZF_A_MOSTRA) filho_mostra();
    if (acoes & ZF_A_O) evt_envia(ZF_EVT_OCULTO);
    if (acoes & ZF_A_V) evt_envia(ZF_EVT_VOLTAR);
    if (acoes & ZF_A_ATIV) evt_envia(ZF_EVT_ATIV);
}

/* le os comandos pendentes sem bloquear. -1 = EOF ou erro no fd_cmd (o zwatcher caiu): sai */
static int filho_comandos(int fd_cmd)
{
    char b[32];
    ssize_t n;
    int i;
    for (;;) {
        n = read(fd_cmd, b, sizeof b);
        if (n == 0) { filho_eof = 1; return -1; }
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN) return 0;
            filho_eof = 1;
            return -1;
        }
        for (i = 0; i < (int)n; i++) filho_aplica(zf_cmd(&zf, (unsigned char)b[i]));   /* outro byte = 0 */
    }
}

/* 0 = saiu por EOF no fd_cmd ou sinal; 1 = falha. O shell e morto antes de sair (nada fica na tela). */
static int filho_run(const char *shell, int fd_cmd)
{
    int rc = 0;
    ztouch ev;

    zclip_init(NULL);
    zvar_load("/etc/zterm/variants");
    zvib_conf_load("/etc/zterm/zterm.conf");
    zvib_set_sink(zvib_sysfs);
    if (zfont_init(FONTES, 4) == 0)
        fprintf(stderr, "%s: nenhuma fonte abriu (so tofu)\n", LOG_NAME);
    cw = zfont_text_w(TPX, "M");
    ch = zfont_line_h(TPX);
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    zui_mudo(1);                     /* nasce oculto: nada no fb ate o 'M' */
    zkbd_init(&kst);
    if (start_shell(shell)) {
        zfont_close();
        return 1;
    }
    zf_init(&zf);
    zinput_voltar_on(1);
    last_draw = zinput_now_ms();
    for (;;) {
        long now;
        int zr;
        if (stop_flag) break;
#ifdef ZTERM_TEST
        if (dump_pedido) { dump_pedido = 0; dump_fb(); }
#endif
        if (filho_comandos(fd_cmd) < 0) break;   /* EOF: o zwatcher caiu */
        if (child_gone()) break;
        if (zf.visivel) {
            zr = zinput_wait(&ev, master);       /* o tique de 100 ms tambem olha o fd_cmd */
            if (zr < 0) { rc = 1; break; }
            if (zr == 0 && zinput_back_tomou()) {
                filho_aplica(zf_voltar(&zf));
            } else if (zr == 0 && ev.down != -1) {
                if (ev.down == 1) filho_aplica(zf_atividade(&zf, ztrava_agora_ms()));
                on_touch(&ev);
            } else if (zr == 1) {
                if (read_master() < 0) break;
            }
        } else {
            fd_set rs;
            int top = master > fd_cmd ? master : fd_cmd;
            FD_ZERO(&rs);
            FD_SET(master, &rs);
            FD_SET(fd_cmd, &rs);
            if (select(top + 1, &rs, NULL, NULL, NULL) < 0) {
                if (errno == EINTR) continue;
                rc = 1;
                break;
            }
            if (FD_ISSET(master, &rs) && read_master() < 0) break;   /* a saida do shell continua lida */
        }
        now = zinput_now_ms();
        if (toast_until && now >= toast_until) {
            toast_until = 0;
            mark_rect(toast_rect());
        }
        if (zf.visivel && pending && !pan_on && now - last_draw >= REDRAW_MS) {
            redraw();
            last_draw = zinput_now_ms();
        }
        flush_out();
    }
    if (filho_eof && zf.visivel) {   /* o zwatcher caiu com o terminal na tela: nada de quadro antigo */
        zui_fill((zrect){0, 0, FB_W, FB_H}, 0);
        zui_flush((zrect){0, 0, FB_W, FB_H});
    }
#ifdef ZTERM_TEST
    dump_fb();
#endif
    zinput_close();
    end_child();
    if (master >= 0) close(master);
    if (quadro_aberto) zui_close();
    zfont_close();
    vterm_free(vt);
    return rc;
}

/* valida os argumentos do --filho antes de qualquer abertura: fds inteiros, distintos, pipes (S_ISFIFO),
   sentido certo (cmd so leitura, evt so escrita). Marca os dois CLOEXEC e fecha os demais fds (3..1023).
   0 = ok; senao o motivo no stderr. */
static int filho_fds(const char *sc, const char *se, int *fd_cmd_out)
{
    int c, e, fl, i;
    struct stat st;
    if (!zf_parse_fd(sc, &c) || !zf_parse_fd(se, &e) || !zf_fds_distintos(c, e)) {
        fprintf(stderr, "%s: --filho: fds invalidos\n", LOG_NAME);
        return 1;
    }
    if (fstat(c, &st) < 0 || !S_ISFIFO(st.st_mode) || fstat(e, &st) < 0 || !S_ISFIFO(st.st_mode)) {
        fprintf(stderr, "%s: --filho: os fds tem de ser pipes\n", LOG_NAME);
        return 1;
    }
    fl = fcntl(c, F_GETFL);
    if (fl < 0 || (fl & O_ACCMODE) == O_WRONLY) {
        fprintf(stderr, "%s: --filho: fd de comando sem leitura\n", LOG_NAME);
        return 1;
    }
    fl = fcntl(e, F_GETFL);
    if (fl < 0 || (fl & O_ACCMODE) == O_RDONLY) {
        fprintf(stderr, "%s: --filho: fd de evento sem escrita\n", LOG_NAME);
        return 1;
    }
    for (i = 3; i < 1024; i++)
        if (i != c && i != e) close(i);          /* fds herdados desconhecidos: fora */
    fcntl(c, F_SETFD, FD_CLOEXEC);
    fcntl(e, F_SETFD, FD_CLOEXEC);
    fcntl(c, F_SETFL, fcntl(c, F_GETFL) | O_NONBLOCK);
    fcntl(e, F_SETFL, fcntl(e, F_GETFL) | O_NONBLOCK);
    *fd_cmd_out = c;
    fd_evt = e;
    return 0;
}

static void usage(void)
{
    fprintf(stderr,
#ifdef ZTERM_TEST
        "uso: zterm [--seconds N] [--nograb] [--trace] [--trocar-pin] [--filho FD_CMD FD_EVT] [--shell CAMINHO]\n"
#else
        "uso: zterm [--seconds N] [--nograb] [--trace] [--trocar-pin] [--filho FD_CMD FD_EVT]\n"
#endif
        "  --seconds N     sai sozinho depois de N segundos\n"
        "  --nograb        nao toma o toque (teste)\n"
        "  --trace         grava K <hex> no stderr por tecla enviada (teste)\n"
        "  --trocar-pin    confere o PIN atual, pede o novo (duas vezes), grava e sai: nunca abre o shell\n"
        "  --filho FD_CMD FD_EVT  filho do zwatcher (Tela Dispositivo): sem PIN, comeca oculto; so pipes herdados\n"
#ifdef ZTERM_TEST
        "  --shell CAMINHO shell a abrir (SO no build de teste; caminho inexistente = falha do exec)\n"
#endif
        "");
}

int main(int argc, char **argv)
{
    int secs = 0, grab = 1, i, zr, rc = 0, gr, act;
    const char *shell = "/bin/sh";
    const char *fc = NULL, *fe = NULL;
    long t0;
    struct sigaction sa;
    ztouch ev;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--seconds") && i + 1 < argc) secs = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--nograb")) grab = 0;
        else if (!strcmp(argv[i], "--trace")) trace = 1;
        else if (!strcmp(argv[i], "--trocar-pin")) trocar = 1;
        else if (!strcmp(argv[i], "--filho") && i + 2 < argc) { fc = argv[++i]; fe = argv[++i]; }
#ifdef ZTERM_TEST
        else if (!strcmp(argv[i], "--shell") && i + 1 < argc) shell = argv[++i];
#endif
        else { usage(); return 2; }
    }
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    if (fc) {                         /* --filho: o zwatcher e o dono; sem PIN nem trava (ver filho_run) */
        int fd_cmd;
#ifdef ZTERM_TEST
        memset(&sa, 0, sizeof sa);   /* sigaction, nao signal(): o handler nao pode virar SIG_DFL na 1a vez */
        sa.sa_handler = on_dump;
        sigaction(SIGUSR1, &sa, NULL);
#endif
        if (trocar || secs || !grab || trace) { usage(); return 2; }
        if (filho_fds(fc, fe, &fd_cmd)) return 2;
        return filho_run(shell, fd_cmd);
    }

    zclip_init(NULL);                 /* /var/lib/zterm/clip (5 copias) */
    zvar_load("/etc/zterm/variants");
    zvib_conf_load("/etc/zterm/zterm.conf");
    travar_min = ztrava_conf_load(ZTERM_CONF);
    zvib_set_sink(zvib_sysfs);
    if (zfont_init(FONTES, 4) == 0)
        fprintf(stderr, "%s: nenhuma fonte abriu (so tofu)\n", LOG_NAME);
    cw = zfont_text_w(TPX, "M");
    ch = zfont_line_h(TPX);
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;

    /* PIN antes de qualquer pty/fork: sem PIN verificado nao existe shell */
    t0 = zinput_now_ms();
    if (zinput_open(grab)) {
        fprintf(stderr, "%s: sem toque (event0 ou /etc/touch.conf)\n", LOG_NAME);
        zlog_falha("sem toque (event0 ou /etc/touch.conf): nada aberto");
        zui_open();
        falha_aviso("Sem toque: nada aberto");
        zui_close();
        zfont_close();
        return 1;
    }
    zkbd_init(&kst);
    zui_open();
    /* decisao unica (zpin_fim_gate): modo troca sai aqui com o motivo, antes de qualquer pty/fork */
    if (trocar) {
        idle_fd = timerfd_create(CLOCK_MONOTONIC, 0);
        if (idle_fd < 0) {
            zinput_close(); zui_close(); zfont_close();
            return ZG_CANCEL;
        }
    }
    gr = gate_run(secs, t0, 0);
    act = zpin_fim_gate(trocar, gr);
    if (gate_io_fail) zlog_falha("falha de toque durante o PIN: nada aberto");
    else if (gr == ZG_SEMESCRITA) zlog_falha("sem escrita em /etc/zterm: nada aberto");
    else if (gr == ZG_GRAVAR) zlog_falha("nao gravei o PIN em /etc/zterm: nada aberto");
    else if (gr == ZG_LEITURA) zlog_falha("nao consegui ler o PIN: nada aberto");
    if (trocar) trocar_aviso(gr);
    else if (act >= 0 && (gate_io_fail || gr == ZG_SEMESCRITA || gr == ZG_GRAVAR || gr == ZG_LEITURA)) {
        falha_aviso(gate_io_fail ? "Falha de toque: nada aberto"
                    : gr == ZG_SEMESCRITA ? "Sem escrita em /etc/zterm: nada aberto"
                    : gr == ZG_LEITURA ? "Nao consegui ler o PIN: fechado"
                    : "Nao gravei o PIN em /etc/zterm: nada aberto");
    }
    if (act >= 0) {
        if (!trocar) fprintf(stderr, "%s: sem PIN verificado: nada foi aberto\n", LOG_NAME);
        zinput_close();
        zui_close();
        zfont_close();
        if (idle_fd >= 0) close(idle_fd);
        return act;
    }

    if (start_shell(shell)) {
        zinput_close(); zui_close(); zfont_close();
        return 1;
    }
    zkbd_init(&kst);
    zui_fill((zrect){0, 0, FB_W, FB_H}, C_BG);
    zui_flush((zrect){0, 0, FB_W, FB_H});
    kbd_refresh(1);
    redraw();

    last_draw = zinput_now_ms();
    ult_ativ = ztrava_agora_ms();
    for (;;) {
        long now;
        if (stop_flag) break;
        now = zinput_now_ms();
        if (secs && now - t0 >= secs * 1000L) break;
        if (child_gone()) break;
        if (ztrava_vence(ztrava_agora_ms(), ult_ativ, travar_min)) {
            int tr = travar(secs, t0);
            if (tr) { if (tr == 2) rc = 1; break; }
        }
        zr = zinput_wait(&ev, master);
        if (zr < 0) {
            fprintf(stderr, "%s: erro de leitura do toque\n", LOG_NAME);
            rc = 1;
            break;
        }
        if (zr == 0 && ztrava_atividade(zr, ev.down)) ult_ativ = ztrava_agora_ms();
        if (zr == 1) {
            if (read_master() < 0) break;
        } else {
            on_touch(&ev);
        }
        now = zinput_now_ms();
        if (toast_until && now >= toast_until) {
            toast_until = 0;
            mark_rect(toast_rect());
        }
        if (pending && !pan_on && now - last_draw >= REDRAW_MS) {
            redraw();
            last_draw = zinput_now_ms();   /* depois de desenhar: o intervalo conta a partir do fim */
        }
        flush_out();
    }
    zinput_close();
    end_child();
    if (master >= 0) close(master);
    zui_close();
    zfont_close();
    vterm_free(vt);
    return rc;
}
