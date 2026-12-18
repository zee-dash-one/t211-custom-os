/* Teste da celula de continuacao de caractere largo (zcell.h) contra o libvterm de verdade. */
#include <stdio.h>
#include <string.h>
#include <vterm.h>
#include "../zcell.h"

static int falhas = 0;
#define CHECA(c, msg) do { if (!(c)) { printf("FALHA: %s (%s:%d)\n", msg, __FILE__, __LINE__); falhas++; } } while (0)

int main(void)
{
    VTerm *vt = vterm_new(3, 10);
    VTermScreen *vts;
    VTermScreenCell c;

    CHECA(vt != NULL, "vterm_new");
    vterm_set_utf8(vt, 1);
    vts = vterm_obtain_screen(vt);
    vterm_screen_reset(vts, 1);
    /* a | 中 (U+4E2D, largo) | b : colunas 0..4 */
    vterm_input_write(vt, "a\xe4\xb8\xad" "b", 5);
    vterm_screen_flush_damage(vts);

    vterm_screen_get_cell(vts, (VTermPos){0, 0}, &c);
    CHECA(!zcell_cont(&c), "a nao e continuacao");
    CHECA(c.width == 1, "a tem largura 1");

    vterm_screen_get_cell(vts, (VTermPos){0, 1}, &c);
    CHECA(c.chars[0] == 0x4E2D, "primeira metade = U+4E2D");
    CHECA(c.width == 2, "primeira metade tem largura 2");
    CHECA(!zcell_cont(&c), "primeira metade nao e continuacao");

    vterm_screen_get_cell(vts, (VTermPos){0, 2}, &c);
    CHECA(zcell_cont(&c), "segunda metade e continuacao (chars[0] == -1)");
    CHECA(c.width == 1, "segunda metade tem width 1 (por isso width == 0 nao serve)");

    vterm_screen_get_cell(vts, (VTermPos){0, 3}, &c);
    CHECA(!zcell_cont(&c) && c.chars[0] == 'b', "b depois do largo");

    vterm_free(vt);
    if (falhas) {
        printf("test_cell: %d falha(s)\n", falhas);
        return 1;
    }
    printf("test_cell: ok\n");
    return 0;
}
