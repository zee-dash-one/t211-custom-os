/* Painel de macros (Tarefa 10): arquivo, lista de seguranca, paginas, toque e confirmacao. Logica pura. */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "zmacros.h"

/* geometria (quadro 1024x600; a gaveta comeca em y=400): coluna da esquerda + grade 5x3 */
#define BTN_X 12
#define BTN_W 96
#define BTN_Y0 420              /* abaixo da alca da gaveta (y 397..416) */
#define BTN_H 40
#define BTN_GAP 6
#define GRID_X0 124
#define GRID_Y0 420
#define CELL_W 172
#define CELL_H 52
#define CELL_GX 6
#define CELL_GY 6
#define COLS 5
#define ROWS 3

static int is_ws(char c) { return c == ' ' || c == '\t'; }

static int is_ctrl(unsigned char c) { return c < 0x20 || c == 0x7f; }

/* UTF-8 valido (so para o nome: o desenho nao aceita lixo) */
static int utf8_ok(const unsigned char *s, size_t n)
{
    size_t i = 0;
    while (i < n) {
        unsigned char c = s[i];
        size_t k, j;
        if (c < 0x80) { i++; continue; }
        if (c >= 0xc2 && c <= 0xdf) k = 1;
        else if (c >= 0xe0 && c <= 0xef) k = 2;
        else if (c >= 0xf0 && c <= 0xf4) k = 3;
        else return 0;
        for (j = 1; j <= k; j++)
            if (i + j >= n || (s[i + j] & 0xc0) != 0x80) return 0;
        i += k + 1;
    }
    return 1;
}

/* fronteira a esquerda da palavra: inicio, separador ou / (para /sbin/poweroff) */
static int word_left_ok(const char *c, size_t i)
{
    return i == 0 || strchr(" \t;|&(/`$", c[i - 1]) != NULL;
}

/* fronteira a direita: fim ou caractere que nao continua um nome (poweroff2 nao casa) */
static int word_right_ok(const char *c, size_t end)
{
    char r = c[end];
    if (r == 0) return 1;
    return !((r >= 'a' && r <= 'z') || (r >= 'A' && r <= 'Z') || (r >= '0' && r <= '9') || r == '_' || r == '-');
}

/* rm com opcao recursiva no mesmo comando (ate ; | & ou fim): -r, -rf, -fr, -Rf, --recursive */
static int rm_recursive_at(const char *c, size_t i)
{
    size_t j = i + 2;
    if (c[i] != 'r' || c[i + 1] != 'm' || !word_left_ok(c, i)) return 0;
    if (!(c[j] == ' ' || c[j] == '\t' || c[j] == 0)) return 0;
    while (c[j] && !strchr(";|&\n", c[j])) {
        size_t t = j, e;
        while (is_ws(c[t])) t++;
        e = t;
        while (c[e] && !is_ws(c[e]) && !strchr(";|&\n", c[e])) e++;
        if (c[t] == '-' && e - t >= 2) {
            if (e - t == 11 && strncmp(c + t, "--recursive", 11) == 0) return 1;
            if (c[t + 1] != '-') {
                size_t q;
                for (q = t + 1; q < e; q++) if (c[q] == 'r' || c[q] == 'R') return 1;
            }
        }
        j = e;
    }
    return 0;
}

/* normaliza para casar: tira aspas e \ (sh -c 'reboot', \rm, rm '-rf'), colapsa espacos e tabs */
static int norm_cmd(const char *in, char *out, size_t max)
{
    size_t i, o = 0;
    int sp = 0;
    for (i = 0; in[i]; i++) {
        char c = in[i];
        if (c == '\'' || c == '"' || c == '\\') continue;
        if (c == ' ' || c == '\t') {
            if (o && !sp) {
                if (o >= max - 1) return 0;
                out[o++] = ' ';
                sp = 1;
            }
            continue;
        }
        if (o >= max - 1) return 0;
        out[o++] = c;
        sp = 0;
    }
    if (o && out[o - 1] == ' ') o--;
    out[o] = 0;
    return 1;
}

int zmac_danger(const char *cmd)
{
    /* palavra inteira; mkfs casa como prefixo (mkfs.ext4) */
    static const struct { const char *w; int prefix; } words[] = {
        {"poweroff", 0}, {"halt", 0}, {"reboot", 0}, {"shutdown", 0}, {"init 0", 0}, {"init 6", 0},
        {"S90panel restart", 0}, {"S90panel stop", 0}, {"docker stop", 0}, {"docker kill", 0},
        {"docker container stop", 0}, {"docker container kill", 0}, {"dd", 0}, {"mkfs", 1}
    };
    char nb[256];
    const char *c;
    size_t i, w;
    if (!cmd) return 0;
    if (!norm_cmd(cmd, nb, sizeof nb)) return 1;          /* longo demais para casar: fecha */
    c = nb;
    if (strstr(c, "/dev/mmcblk")) return 1;               /* qualquer referencia ao cartao/eMMC */
    for (i = 0; c[i]; i++) {
        if (rm_recursive_at(c, i)) return 1;
        if (!word_left_ok(c, i)) continue;
        for (w = 0; w < sizeof words / sizeof words[0]; w++) {
            size_t l = strlen(words[w].w);
            if (strncmp(c + i, words[w].w, l) != 0) continue;
            if (words[w].prefix || word_right_ok(c, i + l)) return 1;
        }
    }
    return 0;
}

int zmac_parse_line(const char *ln, size_t n, zmac *out)
{
    size_t s = 0, p1, p2, i, a, b, c0, c1, e, fe;
    while (n && ln[n - 1] == '\r') n--;
    p1 = n;
    p2 = n;
    while (s < n && is_ws(ln[s])) s++;
    if (s == n) return 1;
    if (ln[s] == '#' || (ln[s] == '/' && s + 1 < n && ln[s + 1] == '/')) return 1;
    for (i = 0; i < n; i++) {
        if (ln[i] != '|') continue;
        if (p1 == n) p1 = i;
        p2 = i;
    }
    if (p1 == n || p1 == p2) return -1;
    /* nome: antes do primeiro |; flag: depois do ultimo |; comando: o meio (pode ter | dentro) */
    a = 0;
    while (a < p1 && is_ws(ln[a])) a++;
    b = p1;
    while (b > a && is_ws(ln[b - 1])) b--;
    c0 = p1 + 1;
    while (c0 < p2 && is_ws(ln[c0])) c0++;
    c1 = p2;
    while (c1 > c0 && is_ws(ln[c1 - 1])) c1--;
    e = p2 + 1;
    while (e < n && is_ws(ln[e])) e++;
    fe = n;
    while (fe > e && is_ws(ln[fe - 1])) fe--;
    if (fe - e != 1 || (ln[e] != '0' && ln[e] != '1')) return -1;
    if (b == a || c1 == c0) return -1;
    if (b - a > ZMAC_NAME_MAX || c1 - c0 > ZMAC_CMD_MAX) return -1;
    if (!utf8_ok((const unsigned char *)ln + a, b - a)) return -1;
    for (i = a; i < b; i++) if (is_ctrl((unsigned char)ln[i])) return -1;
    for (i = c0; i < c1; i++) {
        unsigned char ch = (unsigned char)ln[i];
        if (ch < 0x20 || ch >= 0x7f) return -1;       /* comando so ASCII imprimivel: ESC e controles rejeitados */
    }
    memcpy(out->name, ln + a, b - a);
    out->name[b - a] = 0;
    memcpy(out->cmd, ln + c0, c1 - c0);
    out->cmd[c1 - c0] = 0;
    out->danger = ln[e] == '1' || zmac_danger(out->cmd);
    return 0;
}

/* conta a linha ignorada e avisa no stderr so com o numero e o motivo (nunca o conteudo) */
static void skip_line(zmac_panel *p, int no, const char *why)
{
    p->ignored++;
    fprintf(stderr, "zmacros: linha %d ignorada (%s)\n", no, why);
}

static void parse_buf(const char *buf, size_t n, zmac_panel *p)
{
    size_t i = 0;
    int no = 0;
    while (i < n) {
        const char *nl = memchr(buf + i, '\n', n - i);
        size_t len = nl ? (size_t)(nl - (buf + i)) : n - i;
        zmac e;
        int r;
        no++;
        if (len > ZMAC_LINE_MAX) {
            skip_line(p, no, "longa demais");           /* inteira: nunca cortada e executada */
        } else {
            r = zmac_parse_line(buf + i, len, &e);
            if (r < 0) skip_line(p, no, "malformada");
            else if (r == 0) {
                if (p->n < ZMAC_MAX) p->m[p->n++] = e;
                else skip_line(p, no, "alem do limite de 45");
            }
        }
        i += len + (nl ? 1 : 0);
    }
}

void zmac_load(const char *path, zmac_panel *p)
{
    static char buf[ZMAC_FILE_MAX + 1];
    FILE *f;
    size_t n;

    memset(p->m, 0, sizeof p->m);
    p->n = 0;
    p->ignored = 0;
    p->page = 0;
    p->press = ZMAC_HIT_NONE;
    p->confirm = -1;
    p->confirm_ms = 0;
    p->held = 0;
    p->last_ms = 0;
    f = fopen(path, "rb");
    if (!f) {
        p->status = errno == ENOENT ? ZMAC_LOAD_MISSING : ZMAC_LOAD_BAD;
        return;
    }
    n = fread(buf, 1, ZMAC_FILE_MAX + 1, f);
    if (ferror(f)) {                  /* diretorio, sem permissao etc.: painel vazio com aviso */
        fclose(f);
        p->status = ZMAC_LOAD_BAD;
        return;
    }
    fclose(f);
    if (n > ZMAC_FILE_MAX) {
        /* arquivo grande: so as linhas inteiras do comeco; a cauda parcial nunca e executada */
        size_t k = ZMAC_FILE_MAX;
        while (k > 0 && buf[k - 1] != '\n') k--;
        n = k;
        p->ignored++;
    }
    parse_buf(buf, n, p);
    p->status = p->n ? ZMAC_LOAD_OK : ZMAC_LOAD_EMPTY;
}

int zmac_pages(const zmac_panel *p)
{
    int pg = (p->n + ZMAC_PER_PAGE - 1) / ZMAC_PER_PAGE;
    return pg < 1 ? 1 : pg;
}

void zmac_slot_rect(int slot, int *x, int *y, int *w, int *h)
{
    *x = GRID_X0 + (slot % COLS) * (CELL_W + CELL_GX);
    *y = GRID_Y0 + (slot / COLS) * (CELL_H + CELL_GY);
    *w = CELL_W;
    *h = CELL_H;
}

void zmac_button_rect(int btn, int *x, int *y, int *w, int *h)
{
    *x = BTN_X;
    *y = BTN_Y0 + btn * (BTN_H + BTN_GAP);
    *w = BTN_W;
    *h = BTN_H;
}

/* 1 se (x,y) cai dentro de uma celula de uma grade cw x ch com vao gx/gy a partir de (x0,y0) */
static int grid_cell(int x, int y, int x0, int y0, int cw, int ch, int gx, int gy, int *col, int *row)
{
    int dx, dy;
    if (x < x0 || y < y0) return 0;
    dx = x - x0;
    dy = y - y0;
    if (dx % (cw + gx) >= cw || dy % (ch + gy) >= ch) return 0;
    *col = dx / (cw + gx);
    *row = dy / (ch + gy);
    return 1;
}

int zmac_hit(const zmac_panel *p, int x, int y)
{
    int col, row;
    /* coluna da esquerda: botao 0 (teclado / Cancelar), 1 (Confirmar, so na confirmacao), 2 (pagina) */
    if (grid_cell(x, y, BTN_X, BTN_Y0, BTN_W, BTN_H, BTN_GAP, BTN_GAP, &col, &row) && col == 0 && row < 3) {
        if (p->confirm >= 0) {
            if (row == 0) return ZMAC_HIT_CANCEL;
            if (row == 1) return ZMAC_HIT_OK;
            return ZMAC_HIT_NONE;
        }
        if (row == 0) return ZMAC_HIT_KBD;
        if (row == 2) return ZMAC_HIT_PAGE;
        return ZMAC_HIT_NONE;
    }
    /* na confirmacao a grade nao responde: tocar nela cancela (zmac_touch) */
    if (p->confirm >= 0) return ZMAC_HIT_NONE;
    if (grid_cell(x, y, GRID_X0, GRID_Y0, CELL_W, CELL_H, CELL_GX, CELL_GY, &col, &row)
        && col < COLS && row < ROWS)
        return row * COLS + col;
    return ZMAC_HIT_NONE;
}

int zmac_can_send(int fg_pgrp, int shell_pid, int alt_screen)
{
    if (alt_screen) return 0;
    if (shell_pid <= 0 || fg_pgrp <= 0) return 0;
    return fg_pgrp == shell_pid;
}

size_t zmac_send_bytes(const char *cmd, char *out, size_t max)
{
    size_t n = strlen(cmd);
    if (n + 3 > max) return 0;
    out[0] = 0x05;                 /* Ctrl-E: fim da linha */
    out[1] = 0x15;                 /* Ctrl-U: apaga a linha inteira no ash */
    memcpy(out + 2, cmd, n);
    out[n + 2] = '\r';
    return n + 3;
}

/* macro tocada (soltou no mesmo alvo): sem perigo executa; com perigo abre a confirmacao */
static void fire_slot(zmac_panel *p, int slot, long ms, zmac_act *o)
{
    int idx = p->page * ZMAC_PER_PAGE + slot;
    if (idx >= p->n) return;
    if (p->m[idx].danger) {
        p->confirm = idx;
        p->confirm_ms = ms;
        o->act = ZMA_REDRAW;
        return;
    }
    o->act = ZMA_RUN;
    memcpy(o->cmd, p->m[idx].cmd, sizeof o->cmd);
}

void zmac_touch(zmac_panel *p, const ztouch *ev, zmac_act *o)
{
    int h, was;
    o->act = ZMA_NONE;
    o->cmd[0] = 0;
    if (ev->down == -1) return;                          /* so tempo: nao e toque */
    if (ev->down == 1) {
        /* dedo ja pressionado: e movimento do mesmo toque (nao troca o alvo); sem evento por ZMAC_LOST_MS a soltura se perdeu */
        if (p->held && ev->ms - p->last_ms <= ZMAC_LOST_MS) {
            p->last_ms = ev->ms;
            return;
        }
        p->held = 1;
        p->last_ms = ev->ms;
        h = zmac_hit(p, ev->x, ev->y);
        p->press = ZMAC_HIT_NONE;
        if (p->confirm >= 0) {
            if (h == ZMAC_HIT_OK) {
                /* o Confirmar so vale depois do atraso: duplo toque no mesmo lugar nao confirma */
                if (ev->ms - p->confirm_ms >= ZMAC_CONFIRM_MS) p->press = h;
                return;
            }
            /* cancelar, grade ou fora: cancela (nunca confirma) */
            p->confirm = -1;
            o->act = ZMA_REDRAW;
            return;
        }
        p->press = h;
        return;
    }
    /* soltou: decide pelo alvo da descida */
    p->held = 0;
    p->last_ms = ev->ms;
    was = p->press;
    p->press = ZMAC_HIT_NONE;
    if (was == ZMAC_HIT_NONE) return;
    if (zmac_hit(p, ev->x, ev->y) != was) return;      /* soltou fora do alvo: nada */
    if (was == ZMAC_HIT_KBD) { o->act = ZMA_CLOSE; return; }
    if (was == ZMAC_HIT_PAGE) {
        p->page = (p->page + 1) % zmac_pages(p);
        o->act = ZMA_REDRAW;
        return;
    }
    if (was == ZMAC_HIT_OK) {
        int idx = p->confirm;
        if (idx < 0 || idx >= p->n) return;
        p->confirm = -1;
        o->act = ZMA_RUN;
        memcpy(o->cmd, p->m[idx].cmd, sizeof o->cmd);
        return;
    }
    if (was >= 0 && was < ZMAC_PER_PAGE) fire_slot(p, was, ev->ms, o);
}

void zmac_reset(zmac_panel *p)
{
    p->confirm = -1;
    p->press = ZMAC_HIT_NONE;
    p->held = 0;
}
