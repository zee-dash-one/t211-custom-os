/* Mapa de teclas para bytes xterm (puro: sem I/O, testavel no servidor). */
#include <stdio.h>
#include <string.h>
#include "keymap.h"

typedef struct { char *out; size_t n, len; } kbuf;

static void put(kbuf *b, const char *s, size_t k)
{
    if (b->len + k > b->n) {            /* nao cabe: marca e nao escreve nada alem do limite */
        b->len = b->n + 1;
        return;
    }
    memcpy(b->out + b->len, s, k);
    b->len += k;
}

static void puts_(kbuf *b, const char *s) { put(b, s, strlen(s)); }

/* ESC[<tecla>;<m><final>  ou  ESC[<tecla><final>  quando m = 1 (sem modificador) */
static void csi(kbuf *b, const char *num, char fin, int m)
{
    char t[24];
    if (m > 1) {
        if (num[0]) snprintf(t, sizeof t, "\x1b[%s;%d%c", num, m, fin);
        else snprintf(t, sizeof t, "\x1b[1;%d%c", m, fin);
    } else {
        snprintf(t, sizeof t, "\x1b[%s%c", num, fin);
    }
    puts_(b, t);
}

static size_t utf8(uint32_t cp, char *o)
{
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

/* byte de controle de um caractere com Ctrl; 0 = sem mapa (manda o caractere) */
static int ctrl_of(uint32_t cp)
{
    if (cp >= 'a' && cp <= 'z') return (int)(cp - 'a' + 1);
    if (cp >= 'A' && cp <= 'Z') return (int)(cp - 'A' + 1);
    switch (cp) {
    case '[': return 0x1b;
    case '\\': return 0x1c;
    case ']': return 0x1d;
    case '@': case ' ': return 0x00;
    case '/': return 0x1f;
    default: return -1;
    }
}

size_t keymap_bytes(const zkey *k, char *out, size_t n)
{
    kbuf b = {out, n, 0};
    unsigned mods = k->mods;
    int alt = (mods & ZM_ALT) != 0, ctrl = (mods & ZM_CTRL) != 0, shift = (mods & ZM_SHIFT) != 0;
    int m = 1 + (shift ? 1 : 0) + (alt ? 2 : 0) + (ctrl ? 4 : 0);
    char c[8];
    size_t k2;

    if (k->str[0]) {                    /* celula do popup: texto inteiro, como esta */
        put(&b, k->str, strlen(k->str));
        return b.len > n ? 0 : b.len;
    }
    if (k->special) {
        switch (k->special) {
        case ZS_ENTER: case ZS_OK:  puts_(&b, "\r"); break;
        case ZS_BKSP:  puts_(&b, ctrl ? "\x08" : "\x7f"); break;
        case ZS_DEL:   csi(&b, "3", '~', m); break;
        case ZS_TAB:   puts_(&b, shift ? "\x1b[Z" : "\t"); break;
        case ZS_ESC:   puts_(&b, "\x1b"); break;
        case ZS_UP:    csi(&b, "", 'A', m); break;
        case ZS_DOWN:  csi(&b, "", 'B', m); break;
        case ZS_RIGHT: csi(&b, "", 'C', m); break;
        case ZS_LEFT:  csi(&b, "", 'D', m); break;
        case ZS_HOME:  csi(&b, "", 'H', m); break;
        case ZS_END:   csi(&b, "", 'F', m); break;
        case ZS_PGUP:  csi(&b, "5", '~', m); break;
        case ZS_PGDN:  csi(&b, "6", '~', m); break;
        case ZS_DELWORD: puts_(&b, "\x17"); break;
        case ZS_DELLINE: puts_(&b, "\x15"); break;
        default: return 0;              /* ZS_NONE e ZS_OPEN_*: os paineis entram em tarefas futuras */
        }
    } else {
        int cc;
        if (k->cp == 0 || k->cp > 0x10FFFF || (k->cp >= 0xD800 && k->cp <= 0xDFFF))
            return 0;
        cc = ctrl ? ctrl_of(k->cp) : -1;
        if (alt) puts_(&b, "\x1b");
        if (cc >= 0) {
            c[0] = (char)cc;
            put(&b, c, 1);
        } else {
            k2 = utf8(k->cp, c);
            put(&b, c, k2);
        }
    }
    if (b.len > n) return 0;            /* buffer pequeno: nada parcial */
    return b.len;
}
