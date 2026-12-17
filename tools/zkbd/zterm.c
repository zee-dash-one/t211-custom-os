/* zterm: terminal no aparelho (Tarefa 6). Uso: zterm [--seconds N] [--nograb]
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
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <vterm.h>
#include "keymap.h"
#include "zkbd.h"
#include "zinput.h"
#include "zui.h"
#include "zfont.h"
#include "zvar.h"
#include "zvib.h"
#include "zcell.h"

#define TPX 18                    /* px da fonte do terminal (DejaVu Sans Mono) */
#define MAXROWS 64
#define MAXCOLS 200
#define OBUF 4096
#define REDRAW_MS 33              /* no maximo ~30 redesenhos por segundo */
#define FB_W 1024
#define FB_H 600
#define DRAWER_H 400
#define C_FG 0x55f0a0u
#define C_BG 0x070a08u
#define C_TAB 0x3c3458u           /* accent suave: aba da gaveta escondida */
#define C_TAB_HI 0xb6a4ecu
#define LOG_NAME "zterm"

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

static void on_signal(int sig) { (void)sig; stop_flag = 1; }

/* ---- fila de escrita no pty (nunca bloqueia a tela) ---- */
static void queue_bytes(const char *s, size_t n)
{
    if (n > OBUF - olen) n = OBUF - olen;       /* cheio: descarta (teclas humanas, nao acontece na pratica) */
    memcpy(obuf + olen, s, n);
    olen += n;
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

static int cb_settermprop(VTermProp prop, VTermValue *val, void *u)
{
    (void)u;
    if (prop == VTERM_PROP_CURSORVISIBLE) {
        cur_vis = val->boolean;
        mark_rows(cur_pos.row, cur_pos.row + 1);
    }
    return 1;
}

static VTermScreenCallbacks scb = { .damage = cb_damage, .movecursor = cb_movecursor, .settermprop = cb_settermprop };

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
    if (!drawer_on)
        draw_tab();
    else
        kbd_draw_popup_if();
    pending = 0;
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
static void kbd_refresh(int force)
{
    zkbd_view nv, ov;
    zrect rn, old_r;
    int has, full, old_had;

    if (!drawer_on) return;
    zkbd_view_of(&kst, &nv);
    has = zkbd_popup_rect(&kst, &rn);
    ov = kv;
    old_had = pop_had;
    old_r = pop_r;
    if (!kv_valid || force) {
        full = 1;
    } else {
        full = has != pop_had || (has && (rn.x != pop_r.x || rn.y != pop_r.y || rn.w != pop_r.w || rn.h != pop_r.h))
            || ov.layer != nv.layer || ov.mods_armed != nv.mods_armed || ov.mods_locked != nv.mods_locked
            || ov.fn != nv.fn || ov.caps != nv.caps || ov.popup_open != nv.popup_open || ov.popup_hl != nv.popup_hl;
        if (!full && ov.pressed_key == nv.pressed_key)
            return;
    }
    pop_had = has;
    pop_r = rn;
    kv = nv;
    kv_valid = 1;
    if (full) {
        if (force) all_dirty = 1;
        /* linhas do terminal sob o popup antigo e sob o novo */
        if (old_had) mark_rect(old_r);
        if (has) mark_rect(rn);
        if (old_had || has) gap_clear();
        redraw();
        zkbd_draw(ZK_DRAWER, &nv);
        if (has) zkbd_popup_draw(&kst);
    } else {
        zkbd_draw(kbd_uniao(ov.pressed_key, nv.pressed_key), &nv);
    }
}

static void toggle_drawer(void)
{
    drawer_on = !drawer_on;
    zkbd_init(&kst);
    kv_valid = 0;
    pop_had = 0;
    apply_size();
    if (drawer_on) kbd_refresh(1);
}

/* toque: alca/aba alterna a gaveta; com a gaveta escondida o toque nao chega ao teclado */
static void on_touch(const ztouch *ev)
{
    zkey keys[8];
    char b[16];
    int n, i;

    if (grip_eat) {
        if (ev->down != 1) grip_eat = 0;
        return;
    }
    if (ev->down == 1) {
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
    if (!drawer_on) return;
    n = zkbd_touch(&kst, ev, keys, 8);
    for (i = 0; i < n; i++) {
        size_t k = keymap_bytes(&keys[i], b, sizeof b), j;
        if (k) queue_bytes(b, k);
        if (trace && k) {
            fprintf(stderr, "K");
            for (j = 0; j < k; j++) fprintf(stderr, " %02x", (unsigned char)b[j]);
            fprintf(stderr, "\n");
            fflush(stderr);
        }
    }
    kbd_refresh(0);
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
    setenv("HOME", "/root", 1);
    execl(shell, "sh", "-l", (char *)NULL);
    child_fail(wfd, 127);
}

static void usage(void)
{
    fprintf(stderr,
        "uso: zterm [--seconds N] [--nograb] [--trace] [--shell CAMINHO]\n"
        "  --seconds N     sai sozinho depois de N segundos\n"
        "  --nograb        nao toma o toque (teste)\n"
        "  --trace         grava K <hex> no stderr por tecla enviada (teste)\n"
        "  --shell CAMINHO shell a abrir (padrao /bin/sh; teste: caminho inexistente = falha do exec)\n");
}

int main(int argc, char **argv)
{
    int secs = 0, grab = 1, i, zr, rc = 0;
    const char *shell = "/bin/sh";
    long t0;
    char slave[64];
    int ep[2];
    struct sigaction sa;
    ztouch ev;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--seconds") && i + 1 < argc) secs = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--nograb")) grab = 0;
        else if (!strcmp(argv[i], "--trace")) trace = 1;
        else if (!strcmp(argv[i], "--shell") && i + 1 < argc) shell = argv[++i];
        else { usage(); return 2; }
    }
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    zvar_load("/etc/zterm/variants");
    zvib_conf_load("/etc/zterm/zterm.conf");
    zvib_set_sink(zvib_sysfs);
    if (zfont_init(FONTES, 4) == 0)
        fprintf(stderr, "%s: nenhuma fonte abriu (so tofu)\n", LOG_NAME);
    cw = zfont_text_w(TPX, "M");
    ch = zfont_line_h(TPX);
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;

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
        int e = 0;
        ssize_t got = read(ep[0], &e, sizeof e);
        close(ep[0]);
        if (got == (ssize_t)sizeof e) {  /* o filho nao conseguiu o shell (exec/open): sai com erro */
            int st;
            fprintf(stderr, "%s: nao abriu o shell: %s\n", LOG_NAME, strerror(e));
            waitpid(child, &st, 0);
            child = -1;
            close(master);
            return 1;
        }
    }

    if (zinput_open(grab)) {
        fprintf(stderr, "%s: sem toque (event0 ou /etc/touch.conf)\n", LOG_NAME);
        end_child();
        close(master);
        return 1;
    }
    zkbd_init(&kst);
    zui_open();
    zui_fill((zrect){0, 0, FB_W, FB_H}, C_BG);
    zui_flush((zrect){0, 0, FB_W, FB_H});
    kbd_refresh(1);
    redraw();

    t0 = zinput_now_ms();
    last_draw = t0;
    for (;;) {
        long now;
        if (stop_flag) break;
        now = zinput_now_ms();
        if (secs && now - t0 >= secs * 1000L) break;
        if (child_gone()) break;
        zr = zinput_wait(&ev, master);
        if (zr < 0) {
            fprintf(stderr, "%s: erro de leitura do toque\n", LOG_NAME);
            rc = 1;
            break;
        }
        if (zr == 1) {
            if (read_master() < 0) break;
        } else {
            on_touch(&ev);
        }
        now = zinput_now_ms();
        if (pending && now - last_draw >= REDRAW_MS) {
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
