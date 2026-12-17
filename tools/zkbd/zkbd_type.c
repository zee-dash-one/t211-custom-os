/* zkbd-type: teclado e campo de teste no aparelho (Tarefa 4). Uso: zkbd-type [--seconds N] [--nograb]
   Cada Enter (ou OK) acrescenta uma linha com o texto em /var/log/zkbd-type.log e limpa o campo.
   Sair: toque longo (1 s) no canto superior direito, ou quando --seconds N passar.
   O painel do aparelho tem de estar parado (test/dev_type.sh cuida disso). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zkbd.h"
#include "zinput.h"
#include "zui.h"
#include "zfont.h"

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

static void ins(uint32_t cp)
{
    char b[4];
    int n, i;

    if (cp < 0x80) { n = 1; b[0] = (char)cp; }
    else if (cp < 0x800) { n = 2; b[0] = (char)(0xC0 | (cp >> 6)); b[1] = (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { n = 3; b[0] = (char)(0xE0 | (cp >> 12)); b[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[2] = (char)(0x80 | (cp & 0x3F)); }
    else { n = 4; b[0] = (char)(0xF0 | (cp >> 18)); b[1] = (char)(0x80 | ((cp >> 12) & 0x3F)); b[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[3] = (char)(0x80 | (cp & 0x3F)); }
    if (len + n >= TXT_MAX)
        return;
    memmove(txt + cur + n, txt + cur, (size_t)(len - cur + 1));
    for (i = 0; i < n; i++)
        txt[cur + i] = b[i];
    len += n;
    cur += n;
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
        case ZS_ENTER:
        case ZS_OK: log_line(); break;
        default: break;             /* tab, esc, setas, PgUp/PgDn, paineis: nao usados aqui */
        }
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
        || a->fn != b->fn || a->caps != b->caps;
}

int main(int argc, char **argv)
{
    int secs = 0, grab = 1, i, n;
    long inicio, canto = -1;
    zkbd_state st;
    zkbd_view ov, nv;
    zrect tela = {0, 0, 1024, 600};

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--seconds") && i + 1 < argc) secs = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--nograb")) grab = 0;
        else {
            fprintf(stderr, "uso: zkbd-type [--seconds N] [--nograb]\n");
            return 2;
        }
    }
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

        n = zkbd_touch(&st, &ev, keys, 8);
        for (i = 0; i < n; i++)
            apply(&keys[i]);
        if (n)
            draw_field();
        zkbd_view_of(&st, &nv);
        if (mudou_visual(&ov, &nv))
            zkbd_draw(ZK_DRAWER, &nv);
        else if (nv.pressed_key != ov.pressed_key)
            zkbd_draw(uniao(ov.pressed_key, nv.pressed_key), &nv);
        ov = nv;
    }
    zinput_close();
    zui_close();
    zfont_close();
    return 0;
}
