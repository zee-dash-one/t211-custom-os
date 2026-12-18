/* zkbd-type: teclado e campo de teste no aparelho (Tarefas 4 e 5). Uso: zkbd-type [--seconds N] [--nograb]
   Cada Enter (ou OK) acrescenta uma linha com o texto em /var/log/zkbd-type.log e limpa o campo.
   Popup de variantes: ao abrir, escreve no stderr as celulas ("C x y w h texto") para o roteiro achar o alvo.
   Sair: toque longo (1 s) no canto superior direito, ou quando --seconds N passar.
   O painel do aparelho tem de estar parado (test/dev_type.sh e dev_popup.sh cuidam disso). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zkbd.h"
#include "zinput.h"
#include "zui.h"
#include "zfont.h"
#include "zvar.h"
#include "zvib.h"

#define TXT_MAX 480
#define TXT_PX 40
#define LOGFILE "/var/log/zkbd-type.log"
#define C_FIELD 0x070a08u
#define C_TXT_W 0xffffffu

static const char *const FONTES[] = {
    "/usr/share/fonts/ztw/DejaVuSans.ttf",
    "/usr/share/fonts/ztw/FreeSans.ttf",
    "/usr/share/fonts/ztw/DejaVuMathTeXGyre.ttf",
};
static const zrect FIELD = {24, 40, 976, 140};

static char txt[TXT_MAX];
static int len, cur;

static int cont(char c) { return (c & 0xC0) == 0x80; }

/* insere n bytes UTF-8 na posicao do cursor (sem quebrar o limite) */
static void ins_bytes(const char *b, int n)
{
    int i;
    if (len + n >= TXT_MAX)
        return;
    memmove(txt + cur + n, txt + cur, (size_t)(len - cur + 1));
    for (i = 0; i < n; i++)
        txt[cur + i] = b[i];
    len += n;
    cur += n;
}

static void ins(uint32_t cp)
{
    char b[4];
    int n;

    if (cp < 0x80) { n = 1; b[0] = (char)cp; }
    else if (cp < 0x800) { n = 2; b[0] = (char)(0xC0 | (cp >> 6)); b[1] = (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { n = 3; b[0] = (char)(0xE0 | (cp >> 12)); b[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[2] = (char)(0x80 | (cp & 0x3F)); }
    else { n = 4; b[0] = (char)(0xF0 | (cp >> 18)); b[1] = (char)(0x80 | ((cp >> 12) & 0x3F)); b[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[3] = (char)(0x80 | (cp & 0x3F)); }
    ins_bytes(b, n);
}

static void del_prev(void)
{
    int p = cur;
    if (cur == 0)
        return;
    p--;
    while (p > 0 && cont(txt[p]))
        p--;
    memmove(txt + p, txt + cur, (size_t)(len - cur + 1));
    len -= cur - p;
    cur = p;
}

/* ^W: apaga de tras do cursor ate o inicio da palavra (espacos antes primeiro) */
static void del_word(void)
{
    int p = cur;
    while (p > 0 && txt[p - 1] == ' ') p--;
    while (p > 0 && txt[p - 1] != ' ') p--;
    memmove(txt + p, txt + cur, (size_t)(len - cur + 1));
    len -= cur - p;
    cur = p;
}

/* ^U: apaga do inicio ate o cursor */
static void del_line(void)
{
    memmove(txt, txt + cur, (size_t)(len - cur + 1));
    len -= cur;
    cur = 0;
}

static void del_next(void)
{
    int q = cur + 1;
    if (cur >= len)
        return;
    while (q < len && cont(txt[q]))
        q++;
    memmove(txt + cur, txt + q, (size_t)(len - q + 1));
    len -= q - cur;
}

static void move(int dir)
{
    int p = cur;
    if (dir < 0 && cur > 0) {
        p--;
        while (p > 0 && cont(txt[p])) p--;
        cur = p;
    } else if (dir > 0 && cur < len) {
        p++;
        while (p < len && cont(txt[p])) p++;
        cur = p;
    }
}

static void log_line(void)
{
    FILE *f = fopen(LOGFILE, "a");
    if (f) {
        fprintf(f, "%s\n", txt);
        fclose(f);
    }
    len = cur = 0;
    txt[0] = 0;
}

static void apply(const zkey *k)
{
    if (k->special) {
        switch (k->special) {
        case ZS_BKSP: del_prev(); break;
        case ZS_DEL: del_next(); break;
        case ZS_LEFT: move(-1); break;
        case ZS_RIGHT: move(1); break;
        case ZS_HOME: cur = 0; break;
        case ZS_END: cur = len; break;
        case ZS_DELWORD: del_word(); break;
        case ZS_DELLINE: del_line(); break;
        case ZS_ENTER:
        case ZS_OK: log_line(); break;
        default: break;             /* tab, esc, setas, PgUp/PgDn, paineis: nao usados aqui */
        }
    } else if (k->str[0]) {               /* celula do popup: texto inteiro (pode ser 2 caracteres) */
        ins_bytes(k->str, (int)strlen(k->str));
    } else if (k->cp) {
        ins(k->cp);
    }
}

static void draw_field(void)
{
    char pre[TXT_MAX];
    int x = FIELD.x + 16, y = FIELD.y + 20;
    zrect c;

    zui_fill(FIELD, C_FIELD);
    zui_text(TXT_PX, x, y, C_TXT_W, txt);
    memcpy(pre, txt, (size_t)cur);
    pre[cur] = 0;
    c.x = x + zfont_text_w(TXT_PX, pre);
    c.y = y;
    c.w = 2;
    c.h = TXT_PX + 4;
    zui_fill(c, C_TXT_W);
    zui_flush(FIELD);
}

/* repinta r (recortado ao quadro): fundo acima da gaveta, campo de texto e teclas que cruzam r */
static void repaint(zrect r, const zkbd_view *v)
{
    zrect c = r;
    int x1 = r.x + r.w, y1 = r.y + r.h;
    if (c.x < 0) c.x = 0;
    if (c.y < 0) c.y = 0;
    if (x1 > 1024) x1 = 1024;
    if (y1 > 600) y1 = 600;
    c.w = x1 - c.x;
    c.h = y1 - c.y;
    if (c.w <= 0 || c.h <= 0)
        return;
    zui_fill(c, 0x0b0c12u);
    if (c.x < FIELD.x + FIELD.w && FIELD.x < c.x + c.w && c.y < FIELD.y + FIELD.h && FIELD.y < c.y + c.h)
        draw_field();
    zkbd_draw(c, v);
    zui_flush(c);
}

/* uniao de dois retangulos */
static zrect junta(zrect a, zrect b)
{
    zrect r;
    int x2 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
    int y2 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
    r.x = a.x < b.x ? a.x : b.x;
    r.y = a.y < b.y ? a.y : b.y;
    r.w = x2 - r.x;
    r.h = y2 - r.y;
    return r;
}

/* celulas do popup no stderr: "C x y w h texto" (o roteiro dev_popup.sh le daqui) */
static void log_popup(const zkbd_state *st)
{
    int i;
    fprintf(stderr, "P %d %d %d %d\n", st->pop.r.x, st->pop.r.y, st->pop.r.w, st->pop.r.h);
    for (i = 0; i < st->pop.n; i++)
        fprintf(stderr, "C %d %d %d %d %s\n", st->pop.c[i].r.x, st->pop.c[i].r.y,
                st->pop.c[i].r.w, st->pop.c[i].r.h, st->pop.c[i].txt);
    fflush(stderr);
}

static zrect uniao(int a, int b)
{
    zrect r;
    if (a < 0) return ZK_KEYS[b].r;
    if (b < 0) return ZK_KEYS[a].r;
    r = ZK_KEYS[a].r;
    {
        int x2 = ZK_KEYS[b].r.x + ZK_KEYS[b].r.w, y2 = ZK_KEYS[b].r.y + ZK_KEYS[b].r.h;
        int x2a = r.x + r.w, y2a = r.y + r.h;
        if (ZK_KEYS[b].r.x < r.x) r.x = ZK_KEYS[b].r.x;
        if (ZK_KEYS[b].r.y < r.y) r.y = ZK_KEYS[b].r.y;
        r.w = (x2 > x2a ? x2 : x2a) - r.x;
        r.h = (y2 > y2a ? y2 : y2a) - r.y;
    }
    return r;
}

static int mudou_visual(const zkbd_view *a, const zkbd_view *b)
{
    return a->layer != b->layer || a->mods_armed != b->mods_armed || a->mods_locked != b->mods_locked
        || a->fn != b->fn || a->caps != b->caps || a->popup_open != b->popup_open || a->popup_hl != b->popup_hl;
}

int main(int argc, char **argv)
{
    int secs = 0, grab = 1, i, n;
    long inicio, canto = -1;
    zkbd_state st;
    zkbd_view ov, nv;
    zrect tela = {0, 0, 1024, 600}, ro, rn;
    int had, has;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--seconds") && i + 1 < argc) secs = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--nograb")) grab = 0;
        else {
            fprintf(stderr, "uso: zkbd-type [--seconds N] [--nograb]\n");
            return 2;
        }
    }
    zvar_load("/etc/zterm/variants");            /* variantes (configuracao do Hil; sem arquivo = sem popup) */
    zvib_conf_load("/etc/zterm/zterm.conf");     /* vibrar=1 (padrao) ou 0 */
    zvib_set_sink(zvib_sysfs);
    if (zfont_init(FONTES, 3) == 0)
        fprintf(stderr, "zkbd-type: nenhuma fonte abriu (so tofu)\n");
    if (zinput_open(grab)) {
        fprintf(stderr, "zkbd-type: sem toque (event0 ou /etc/touch.conf)\n");
        return 1;
    }
    zkbd_init(&st);
    zui_open();
    zui_fill(tela, 0x0b0c12u);
    zui_flush(tela);
    draw_field();
    zkbd_view_of(&st, &ov);
    zkbd_draw(ZK_DRAWER, &ov);

    inicio = zinput_now_ms();
    for (;;) {
        ztouch ev;
        zkey keys[8];

        if (zinput_next(&ev)) {
            fprintf(stderr, "zkbd-type: erro de leitura do toque (aparelho sumiu?)\n");
            zinput_close();
            zui_close();
            zfont_close();
            return 1;
        }
        if (secs && zinput_now_ms() - inicio >= secs * 1000L)
            break;
        if (ev.down == 1 && ev.x >= 824 && ev.y < 60) {       /* canto: 1 s segurado sai */
            if (canto < 0) canto = ev.ms;
            if (ev.ms - canto >= 1000) break;
        } else if (ev.down != -1) {
            canto = -1;
        }

        had = zkbd_popup_rect(&st, &ro);
        n = zkbd_touch(&st, &ev, keys, 8);
        for (i = 0; i < n; i++)
            apply(&keys[i]);
        has = zkbd_popup_rect(&st, &rn);
        zkbd_view_of(&st, &nv);
        if (n)                            /* o campo mostra o texto novo (repintar o popup tambem o refaz) */
            draw_field();
        if (had || has) {
            /* popup abriu, fechou ou mudou de celula: repinta o que estava embaixo e desenha por cima */
            if (has && !had)
                log_popup(&st);
            if (n || had != has || nv.popup_hl != ov.popup_hl || mudou_visual(&ov, &nv)) {
                zrect u = had && has ? junta(ro, rn) : had ? ro : rn;
                if (ov.pressed_key >= 0)          /* a tecla que abriu o popup sai do estado pressionado */
                    u = junta(u, ZK_KEYS[ov.pressed_key].r);
                repaint(u, &nv);
                if (has)
                    zkbd_popup_draw(&st);
            }
        } else if (mudou_visual(&ov, &nv)) {
            zkbd_draw(ZK_DRAWER, &nv);
        } else if (nv.pressed_key != ov.pressed_key) {
            zkbd_draw(uniao(ov.pressed_key, nv.pressed_key), &nv);
        }
        ov = nv;
    }
    zinput_close();
    zui_close();
    zfont_close();
    return 0;
}
