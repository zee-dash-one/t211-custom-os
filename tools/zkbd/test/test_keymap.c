/* Testes do mapa de teclas -> bytes xterm (keymap.c). Valores LITERAIS. */
#include <stdio.h>
#include <string.h>
#include "../keymap.h"

static int falhas = 0;
#define CHECA(c, msg) do { if (!(c)) { printf("FALHA: %s (%s:%d)\n", msg, __FILE__, __LINE__); falhas++; } } while (0)

static zkey K(uint32_t cp, int special, unsigned mods)
{
    zkey k;
    memset(&k, 0, sizeof k);
    k.cp = cp; k.special = special; k.mods = mods;
    return k;
}

/* compara a saida inteira com o literal (esperado tem len bytes, sem NUL no meio) */
static void eq(zkey k, const char *esperado, size_t len, const char *nome)
{
    char buf[64];
    size_t n = keymap_bytes(&k, buf, sizeof buf);
    CHECA(n == len && (len == 0 || memcmp(buf, esperado, len) == 0), nome);
    if (!(n == len && (len == 0 || memcmp(buf, esperado, len) == 0)))
        printf("  saiu %zu bytes\n", n);
}

#define EQ(k, lit, nome) eq(k, lit, sizeof(lit) - 1, nome)

int main(void)
{
    char small[3];
    zkey z;
    size_t n;

    /* especiais do brief */
    EQ(K(0, ZS_ENTER, 0), "\r", "ENTER = CR");
    EQ(K(0, ZS_OK, 0), "\r", "OK = CR (ruling)");
    EQ(K(0, ZS_BKSP, 0), "\x7f", "BKSP = DEL 0x7f");
    EQ(K(0, ZS_DEL, 0), "\x1b[3~", "DEL = ESC[3~");
    EQ(K(0, ZS_UP, 0), "\x1b[A", "UP = ESC[A");
    EQ(K(0, ZS_DOWN, 0), "\x1b[B", "DOWN = ESC[B");
    EQ(K(0, ZS_RIGHT, 0), "\x1b[C", "RIGHT = ESC[C");
    EQ(K(0, ZS_LEFT, 0), "\x1b[D", "LEFT = ESC[D");
    EQ(K(0, ZS_HOME, 0), "\x1b[H", "HOME = ESC[H");
    EQ(K(0, ZS_END, 0), "\x1b[F", "END = ESC[F");
    EQ(K(0, ZS_PGUP, 0), "\x1b[5~", "PGUP = ESC[5~");
    EQ(K(0, ZS_PGDN, 0), "\x1b[6~", "PGDN = ESC[6~");
    EQ(K(0, ZS_TAB, 0), "\t", "TAB = HT");
    EQ(K(0, ZS_ESC, 0), "\x1b", "ESC = 0x1b");
    EQ(K(0, ZS_DELWORD, 0), "\x17", "^W");
    EQ(K(0, ZS_DELLINE, 0), "\x15", "^U");
    EQ(K(0, ZS_TAB, ZM_SHIFT), "\x1b[Z", "Shift+Tab = ESC[Z");

    /* Ctrl+letra (qualquer caixa) e simbolos */
    EQ(K('c', 0, ZM_CTRL), "\x03", "Ctrl+c = 0x03");
    EQ(K('d', 0, ZM_CTRL), "\x04", "Ctrl+d = 0x04");
    EQ(K('C', 0, ZM_CTRL), "\x03", "Ctrl+C maiusculo = 0x03");
    EQ(K('z', 0, ZM_CTRL), "\x1a", "Ctrl+z = 0x1a");
    EQ(K('[', 0, ZM_CTRL), "\x1b", "Ctrl+[ = ESC");
    EQ(K('\\', 0, ZM_CTRL), "\x1c", "Ctrl+\\ = 0x1c");
    EQ(K(']', 0, ZM_CTRL), "\x1d", "Ctrl+] = 0x1d");
    EQ(K('@', 0, ZM_CTRL), "\x00", "Ctrl+@ = 0x00");
    EQ(K(' ', 0, ZM_CTRL), "\x00", "Ctrl+espaco = 0x00");
    EQ(K('/', 0, ZM_CTRL), "\x1f", "Ctrl+/ = 0x1f");

    /* modificadores em setas e teclas com til */
    EQ(K(0, ZS_LEFT, ZM_CTRL), "\x1b[1;5D", "Ctrl+LEFT = ESC[1;5D");
    EQ(K(0, ZS_RIGHT, ZM_SHIFT), "\x1b[1;2C", "Shift+RIGHT = ESC[1;2C");
    EQ(K(0, ZS_UP, ZM_ALT), "\x1b[1;3A", "Alt+UP = ESC[1;3A");
    EQ(K(0, ZS_DOWN, ZM_CTRL | ZM_SHIFT), "\x1b[1;6B", "Ctrl+Shift+DOWN = ESC[1;6B");
    EQ(K(0, ZS_DEL, ZM_CTRL), "\x1b[3;5~", "Ctrl+DEL = ESC[3;5~");
    EQ(K(0, ZS_PGUP, ZM_SHIFT), "\x1b[5;2~", "Shift+PGUP = ESC[5;2~");
    EQ(K(0, ZS_HOME, ZM_CTRL), "\x1b[1;5H", "Ctrl+HOME = ESC[1;5H");

    /* Alt+caractere = ESC + caractere */
    EQ(K('x', 0, ZM_ALT), "\x1bx", "Alt+x = ESC x");
    EQ(K('.', 0, ZM_ALT), "\x1b.", "Alt+. = ESC .");

    /* caractere comum e acentuado (UTF-8) */
    EQ(K('a', 0, 0), "a", "a simples");
    EQ(K('A', 0, ZM_SHIFT), "A", "A (zkbd ja manda maiuscula; keymap nao soma Shift)");
    EQ(K(0xE7, 0, 0), "\xc3\xa7", "c-cedilha = UTF-8 C3 A7");
    EQ(K(0x20AC, 0, 0), "\xe2\x82\xac", "euro = UTF-8 E2 82 AC");
    EQ(K(0x1F4CB, 0, 0), "\xf0\x9f\x93\x8b", "4 bytes UTF-8");

    /* zkey.str (multi-caractere, ex. dʒ) vai como esta */
    memset(&z, 0, sizeof z);
    z.cp = 'd'; strcpy(z.str, "d\xca\x92");
    EQ(z, "d\xca\x92", "str multi-caractere = bytes do str");

    /* ruling: nao enviam nada */
    EQ(K(0, ZS_NONE, 0), "", "ZS_NONE = 0 bytes");
    EQ(K(0, ZS_OPEN_CLIP, 0), "", "ZS_OPEN_CLIP = 0 bytes");
    EQ(K(0, ZS_OPEN_MACROS, 0), "", "ZS_OPEN_MACROS = 0 bytes");
    EQ(K(0, ZS_OPEN_NUMPAD, 0), "", "ZS_OPEN_NUMPAD = 0 bytes");

    /* codepoint invalido: 0 bytes */
    EQ(K(0x110000, 0, 0), "", "cp > 0x10FFFF = 0 bytes");
    EQ(K(0xD800, 0, 0), "", "surrogate = 0 bytes");
    EQ(K(0, 0, 0), "", "cp 0 sem especial = 0 bytes");

    /* buffer pequeno: 0 e nunca escreve alem de n */
    memset(small, 'Z', sizeof small);
    n = keymap_bytes(&(zkey){.cp = 0, .special = ZS_LEFT, .mods = ZM_CTRL}, small, sizeof small);
    CHECA(n == 0, "buffer pequeno (6 bytes em 3) = 0");
    CHECA(small[0] == 'Z' && small[1] == 'Z' && small[2] == 'Z', "buffer pequeno nao escreve");
    n = keymap_bytes(&(zkey){.cp = 0xE7, .special = 0, .mods = 0}, small, 1);
    CHECA(n == 0, "acento em buffer de 1 byte = 0");

    if (falhas) {
        printf("%d falha(s)\n", falhas);
        return 1;
    }
    printf("test_keymap: ok\n");
    return 0;
}
