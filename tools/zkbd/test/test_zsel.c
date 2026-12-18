/* Teste de host do zsel (Tarefa 8): selecao sobre grade fake, Recortar, colar limpo, historico de copias.
   ASan/UBSan. Valores literais. */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "zsel.h"

static int fails_n;
#define CHECK(c) do { if (!(c)) { fails_n++; fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define R 3
#define C 24
typedef struct { uint32_t g[R][C]; } grid;

static uint32_t fcell(void *u, int r, int c) { return ((grid *)u)->g[r][c]; }

/* escreve texto ASCII na linha r a partir da coluna 0 (resto vazio) */
static void put_row(grid *g, int r, const char *t)
{
    int c;
    for (c = 0; c < C; c++) g->g[r][c] = 0;
    for (c = 0; t[c] && c < C; c++) g->g[r][c] = (unsigned char)t[c];
}

static void grid_clear(grid *g) { memset(g, 0, sizeof *g); }

static int copy_eq(const zsel *s, grid *g, const char *want)
{
    char out[256];
    size_t n = zsel_text(s, fcell, g, R, C, out, sizeof out);
    return n == strlen(want) && strcmp(out, want) == 0;
}

static void test_word(void)
{
    grid g; zsel s;
    grid_clear(&g);
    put_row(&g, 0, "ls -la foo_bar.txt");
    /* 'foo_bar' ocupa as colunas 7..13 */
    CHECK(zsel_word_at(&s, fcell, &g, R, C, 0, 9));
    CHECK(s.anc.c == 7 && s.end.c == 13 && s.anc.r == 0);
    /* '.' isolado: so a propria celula */
    CHECK(zsel_word_at(&s, fcell, &g, R, C, 0, 14));
    CHECK(s.anc.c == 14 && s.end.c == 14);
    /* espaco: uma celula de espaco ate o proximo caractere (o run de espacos) */
    CHECK(zsel_word_at(&s, fcell, &g, R, C, 0, 2));
    CHECK(s.anc.c == 2 && s.end.c == 2);
    /* fora da grade: 0 e nada muda */
    CHECK(!zsel_word_at(&s, fcell, &g, R, C, 9, 0));
}

static void test_wide_and_cont(void)
{
    grid g; zsel s;
    grid_clear(&g);
    /* 'aé' + CJK largo (U+4E2D) com continuacao na coluna 4 */
    g.g[0][0] = 'a'; g.g[0][1] = 0xE9; g.g[0][2] = 0x4E2D; g.g[0][3] = ZSEL_CONT;
    g.g[0][4] = ' '; g.g[0][5] = 'b';
    /* toque na continuacao: mapeia para a letra da esquerda (a palavra 'a..' inteira) */
    CHECK(zsel_word_at(&s, fcell, &g, R, C, 0, 3));
    CHECK(s.anc.c == 0 && s.end.c == 3);
    CHECK(copy_eq(&s, &g, "a\xC3\xA9\xE4\xB8\xAD"));      /* aé中 sem repetir a continuacao */
    /* seleção vazia: nada, sem crash */
    zsel_clear(&s);
    CHECK(copy_eq(&s, &g, ""));
}

static void test_drag_across_rows(void)
{
    grid g; zsel s, a0;
    grid_clear(&g);
    put_row(&g, 0, "primeira");
    put_row(&g, 1, "segunda");
    put_row(&g, 2, "terceira");
    zsel_start(&s, (zspos){0, 3});                  /* 'mei' de 'primeira' */
    zsel_drag(&s, fcell, &g, R, C, 1, (zspos){2, 4});                /* alca do fim ate 'terc' */
    CHECK(copy_eq(&s, &g, "meira\nsegunda\nterce"));
    /* arrastar a alca inicial para antes do comeco da linha 0 */
    zsel_drag(&s, fcell, &g, R, C, 0, (zspos){0, 0});
    CHECK(copy_eq(&s, &g, "primeira\nsegunda\nterce"));
    /* extensao por teclado (Shift+->) avanca uma celula; ponta movel = fim */
    zsel_start(&a0, (zspos){1, 0});
    a0.end = (zspos){1, 0};
    zsel_extend(&a0, fcell, &g, R, C, 1, 0);
    CHECK(a0.end.r == 1 && a0.end.c == 1);
    /* Ctrl+Shift+-> (palavra) vai ao fim de 'segunda' */
    zsel_extend(&a0, fcell, &g, R, C, 1, 1);
    CHECK(a0.end.r == 1 && a0.end.c == 6);
    CHECK(copy_eq(&a0, &g, "segunda"));
}

static void test_select_all(void)
{
    grid g; zsel s;
    grid_clear(&g);
    put_row(&g, 0, "x   ");
    zsel_all(&s, R, C);
    CHECK(s.on && s.anc.r == 0 && s.anc.c == 0 && s.end.r == 2 && s.end.c == 23);
    /* espacos do fim de cada linha somem */
    CHECK(copy_eq(&s, &g, "x\n\n"));
}

static void test_cut_rules(void)
{
    grid g; zsel s;
    grid_clear(&g);
    put_row(&g, 0, "root@z-watcher:~# ls");
    put_row(&g, 1, "saida");
    /* selecao 'ls' (colunas 18..19) na linha 0, cursor na coluna 20 */
    s.on = 1; s.anc = (zspos){0, 18}; s.end = (zspos){0, 19};
    CHECK(zsel_cut_ok(&s, fcell, &g, R, C, 0, 20, 0, 0) == 1);
    /* em tela cheia: desabilitado */
    CHECK(zsel_cut_ok(&s, fcell, &g, R, C, 0, 20, 1, 0) == 0);
    /* linha continuada: desabilitado */
    CHECK(zsel_cut_ok(&s, fcell, &g, R, C, 0, 20, 0, 1) == 0);
    /* seleção que pega o prompt ('#' no indice 16): desabilitado */
    s.anc = (zspos){0, 16};
    CHECK(zsel_cut_ok(&s, fcell, &g, R, C, 0, 20, 0, 0) == 0);
    /* começa no espaco logo depois do '# ' (pe = 18): ainda e prompt, desabilitado */
    s.anc = (zspos){0, 17};
    CHECK(zsel_cut_ok(&s, fcell, &g, R, C, 0, 20, 0, 0) == 0);
    /* comeca exatamente no primeiro caractere digitado (col 18): habilitado */
    s.anc = (zspos){0, 18}; s.end = (zspos){0, 19};
    CHECK(zsel_cut_ok(&s, fcell, &g, R, C, 0, 20, 0, 0) == 1);
    /* seleção na linha de saida (outra linha que nao a do cursor): desabilitado */
    s.anc = (zspos){1, 0}; s.end = (zspos){1, 2};
    CHECK(zsel_cut_ok(&s, fcell, &g, R, C, 0, 20, 0, 0) == 0);
    /* linha de cima termina em '\' = comando de varias linhas */
    grid h;
    grid_clear(&h);
    put_row(&h, 0, "cat x \\");
    put_row(&h, 1, "root@z-watcher:~# ls");
    s.on = 1; s.anc = (zspos){1, 18}; s.end = (zspos){1, 19};
    CHECK(zsel_cut_ok(&s, fcell, &h, R, C, 1, 20, 0, 0) == 0);
    /* sem seleção: nao habilita */
    zsel_clear(&s);
    CHECK(zsel_cut_ok(&s, fcell, &g, R, C, 0, 20, 0, 0) == 0);
}

static void test_text_trim_and_join(void)
{
    grid g; zsel s;
    char out[64];
    size_t n;
    grid_clear(&g);
    put_row(&g, 0, "ab  ");
    put_row(&g, 1, "cd");
    s.on = 1; s.anc = (zspos){0, 0}; s.end = (zspos){1, 1};
    n = zsel_text(&s, fcell, &g, R, C, out, sizeof out);
    CHECK(n == 5 && strcmp(out, "ab\ncd") == 0);
    /* cap pequeno: corta sem estourar e termina em NUL */
    n = zsel_text(&s, fcell, &g, R, C, out, 3);
    CHECK(out[n] == 0 && n <= 2);
    /* UTF-8 invalido no cap pequeno nao crasha: zero bytes */
    CHECK(zsel_text(&s, fcell, &g, R, C, out, 0) == 0);
}

static void test_paste_clean(void)
{
    char out[128];
    size_t n;
    static const char evil[] = "\x1b[201~rm x\n";
    /* sem bracketed paste: quebras viram UM espaco (nada executa sozinho) */
    n = zsel_paste_clean(evil, sizeof evil - 1, out, sizeof out, 0);
    CHECK(n == 10 && memcmp(out, "[201~rm x ", 10) == 0);
    CHECK(memchr(out, 0x1b, n) == NULL);
    n = zsel_paste_clean("linha um\r\nlinha dois\nlinha tres\r\r\nfim", 37, out, sizeof out, 0);
    CHECK(n == 34 && memcmp(out, "linha um linha dois linha tres fim", 34) == 0);
    CHECK(memchr(out, '\r', n) == NULL && memchr(out, '\n', n) == NULL);
    /* com bracketed paste: cada sequencia de quebra vira UM \r (\r\n nao vira dois) */
    n = zsel_paste_clean("a\r\nb\nc\rd", 8, out, sizeof out, 1);
    CHECK(n == 7 && memcmp(out, "a\rb\rc\rd", 7) == 0);
    n = zsel_paste_clean(evil, sizeof evil - 1, out, sizeof out, 1);
    CHECK(n == 10 && memcmp(out, "[201~rm x\r", 10) == 0);
    CHECK(memchr(out, 0x1b, n) == NULL);
    /* controles e DEL saem; \t fica */
    n = zsel_paste_clean("a\x01" "b\x7f" "\tc", 6, out, sizeof out, 0);
    CHECK(n == 4 && memcmp(out, "ab\tc", 4) == 0);
    /* C1 (U+009B = CSI em UTF-8: C2 9B) sai; acentos ficam */
    n = zsel_paste_clean("x\xC2\x9B" "\xC3\xA7", 5, out, sizeof out, 0);
    CHECK(n == 3 && memcmp(out, "x\xC3\xA7", 3) == 0);
    /* UTF-8 invalido e truncado saem */
    n = zsel_paste_clean("a\xFF" "b\xE2\x82", 5, out, sizeof out, 0);
    CHECK(n == 2 && memcmp(out, "ab", 2) == 0);
    /* aviso: largura = texto + 32, nunca abaixo de 60 nem acima da tela - 8 */
    CHECK(zsel_toast_w(170, 1024) == 202);
    CHECK(zsel_toast_w(10, 1024) == 60);
    CHECK(zsel_toast_w(2000, 1024) == 1016);
    /* colar: cabe ou nao (recorte + texto + marcadores 12 bytes) */
    CHECK(zsel_paste_fits(0, 5, 4097, 0, 5) == 1);
    CHECK(zsel_paste_fits(0, 5, 4097, 0, 4) == 0);            /* nao cabe: nada enfileirado */
    CHECK(zsel_paste_fits(3, 5, 4097, 1, 19) == 0);           /* 3 + 5 + 12 = 20 > 19 */
    CHECK(zsel_paste_fits(3, 5, 4097, 1, 20) == 1);
    CHECK(zsel_paste_fits(0, 0, 4097, 0, 100) == 0);          /* vazio: nada */
    CHECK(zsel_paste_fits(0, 4097, 4097, 0, 100000) == 0);    /* nao coube no buffer de colar */
    /* cap pequeno: devolve o tamanho necessario (6) e termina em NUL, sem escrever alem */
    n = zsel_paste_clean("abcdef", 6, out, 4, 0);
    CHECK(n == 6 && out[3] == 0 && memcmp(out, "abc", 3) == 0);
}

static void test_cut_bounds(void)
{
    grid g; zsel s;
    grid_clear(&g);
    /* selecao invertida e fora da grade: nao habilita */
    s.on = 1; s.anc = (zspos){0, 9}; s.end = (zspos){5, 0};
    CHECK(zsel_cut_ok(&s, fcell, &g, R, C, 0, 0, 0, 0) == 0);
    CHECK(zsel_text(&s, fcell, &g, R, C, (char[64]){0}, 64) > 0);
}

static char dirp[256];

static void clip_setup(void)
{
    char tmpl[] = "/tmp/zsel_test_XXXXXX";
    char *d = mkdtemp(tmpl);
    if (!d) { perror("mkdtemp"); exit(1); }
    snprintf(dirp, sizeof dirp, "%s/clip", d);
    zclip_init(dirp);
}

static void test_clip(void)
{
    struct stat st;
    char big[ZCLIP_MAX + 100];
    int i;
    clip_setup();
    CHECK(zclip_count() == 0 && zclip_get(0) == NULL);
    CHECK(zclip_push("") == 0);
    CHECK(zclip_push("um") == 1);
    CHECK(zclip_push("um") == 0);                      /* topo igual: nao duplica */
    CHECK(zclip_push("dois\nlinhas") == 1);
    CHECK(strcmp(zclip_get(0), "dois\nlinhas") == 0 && strcmp(zclip_get(1), "um") == 0);
    CHECK(stat(dirp, &st) == 0 && (st.st_mode & 0777) == 0600);
    for (i = 0; i < 7; i++) {
        char t[16];
        snprintf(t, sizeof t, "item%d", i);
        CHECK(zclip_push(t) == 1);
    }
    CHECK(zclip_count() == 5);                         /* so 5 itens */
    CHECK(strcmp(zclip_get(0), "item6") == 0 && strcmp(zclip_get(4), "item2") == 0);
    CHECK(zclip_get(5) == NULL);
    /* persistido: recarrega do arquivo */
    zclip_init(dirp);
    CHECK(zclip_count() == 5 && strcmp(zclip_get(0), "item6") == 0 && strcmp(zclip_get(4), "item2") == 0);
    /* item grande: truncado em 4096 sem cortar o caractere (3 bytes) no meio */
    memset(big, 'a', sizeof big);
    big[ZCLIP_MAX - 1] = (char)0xE4; big[ZCLIP_MAX] = (char)0xB8; big[ZCLIP_MAX + 1] = (char)0xAD;
    big[ZCLIP_MAX + 2] = 0;
    CHECK(zclip_push(big) == 1);
    CHECK(strlen(zclip_get(0)) == ZCLIP_MAX - 1);
    /* limpar: zera a lista e o arquivo */
    zclip_clear();
    CHECK(zclip_count() == 0);
    zclip_init(dirp);
    CHECK(zclip_count() == 0);
    /* arquivo corrompido: le o que der e nunca crasha */
    {
        FILE *f = fopen(dirp, "w");
        CHECK(f != NULL);
        if (f) { fputs("3\nabc\n99999999\nxx", f); fclose(f); }
    }
    zclip_init(dirp);
    CHECK(zclip_count() == 1 && strcmp(zclip_get(0), "abc") == 0);
    {
        FILE *f = fopen(dirp, "w");
        if (f) { fputs("\xff\xfe\x00\x01garbage", f); fclose(f); }
    }
    zclip_init(dirp);
    CHECK(zclip_count() == 0);
}

static zkey mkkey(uint32_t cp, int special, unsigned mods)
{
    zkey k;
    memset(&k, 0, sizeof k);
    k.cp = cp; k.special = special; k.mods = mods;
    return k;
}

static int act(zkey k, int sel_on, int alt, int cut_ok, int paste_ok, int *dir, int *word)
{
    zkctx c;
    c.sel_on = sel_on; c.alt_screen = alt; c.cut_ok = cut_ok; c.paste_ok = paste_ok;
    return zsel_key_action(&k, &c, dir, word);
}

static void test_cut_bytes(void)
{
    grid g; zsel s;
    char out[64];
    size_t n;
    grid_clear(&g);
    put_row(&g, 0, "# echo abc");
    /* 'echo' (colunas 2..5), cursor na coluna 10 (fim): ←×4 e DEL×4 */
    s.on = 1; s.anc = (zspos){0, 2}; s.end = (zspos){0, 5};
    n = zsel_cut_bytes(&s, fcell, &g, R, C, 10, out, sizeof out);
    CHECK(n == 16 && memcmp(out, "\x1b[D\x1b[D\x1b[D\x1b[D\x7f\x7f\x7f\x7f", 16) == 0);
    /* cursor antes da selecao (coluna 0): →×6 (cells '#',' ','e','c','h','o') e DEL×4 */
    n = zsel_cut_bytes(&s, fcell, &g, R, C, 0, out, sizeof out);
    CHECK(n == 22 && memcmp(out, "\x1b[C\x1b[C\x1b[C\x1b[C\x1b[C\x1b[C\x7f\x7f\x7f\x7f", 22) == 0);
    /* celula vazia no meio da selecao nao conta: 'a', vazio, 'b' (cols 2..4), cursor na 5 = DEL×2 */
    grid_clear(&g);
    put_row(&g, 0, "# ");
    g.g[0][2] = 'a'; g.g[0][3] = 0; g.g[0][4] = 'b';
    s.on = 1; s.anc = (zspos){0, 2}; s.end = (zspos){0, 4};
    n = zsel_cut_bytes(&s, fcell, &g, R, C, 5, out, sizeof out);
    CHECK(n == 2 && memcmp(out, "\x7f\x7f", 2) == 0);
    grid_clear(&g);
    put_row(&g, 0, "# echo abc");
    /* selecao que passa do texto (celulas vazias nao contam): so 'abc' conta, cursor ja no fim: DEL×3 */
    s.anc = (zspos){0, 7}; s.end = (zspos){0, 15};
    n = zsel_cut_bytes(&s, fcell, &g, R, C, 10, out, sizeof out);
    CHECK(n == 3 && memcmp(out, "\x7f\x7f\x7f", 3) == 0);
    /* sem espaco no buffer: 0 (nada parcial) */
    s.anc = (zspos){0, 2}; s.end = (zspos){0, 5};
    CHECK(zsel_cut_bytes(&s, fcell, &g, R, C, 10, out, 10) == 0);
    /* selecao vazia: 0 */
    zsel_clear(&s);
    CHECK(zsel_cut_bytes(&s, fcell, &g, R, C, 10, out, sizeof out) == 0);
}

static void test_cut_wide(void)
{
    grid g; zsel s;
    char out[32];
    size_t n;
    grid_clear(&g);
    g.g[0][0] = '#'; g.g[0][1] = ' ';
    g.g[0][2] = 'a'; g.g[0][3] = 0x4E2D; g.g[0][4] = ZSEL_CONT; g.g[0][5] = 'b';
    /* 'b' sozinho, cursor depois dele: uma DEL (sem movimento) */
    s.on = 1; s.anc = (zspos){0, 5}; s.end = (zspos){0, 5};
    n = zsel_cut_bytes(&s, fcell, &g, R, C, 6, out, sizeof out);
    CHECK(n == 1 && out[0] == 0x7f);
    /* 'a' + CJK (cols 2..3), cursor no fim (6): ←×1 (passa o 'b', a continuacao nao conta) e DEL×2 */
    s.anc = (zspos){0, 2}; s.end = (zspos){0, 3};
    n = zsel_cut_bytes(&s, fcell, &g, R, C, 6, out, sizeof out);
    CHECK(n == 5 && memcmp(out, "\x1b[D\x7f\x7f", 5) == 0);
}

static void test_prompt_all(void)
{
    grid g; zsel s;
    char out[64];
    grid_clear(&g);
    put_row(&g, 0, "# echo abc");
    put_row(&g, 1, "saida");
    /* selecao comeca na entrada (coluna 2): Selecionar tudo pega 'echo abc' e nao a saida */
    s.on = 1; s.anc = (zspos){0, 2}; s.end = (zspos){0, 3};
    CHECK(zsel_prompt_all(&s, fcell, &g, R, C, 0) == 1);
    CHECK(zsel_text(&s, fcell, &g, R, C, out, sizeof out) == 8 && strcmp(out, "echo abc") == 0);
    /* selecao na saida (linha 1): nao se aplica (quem chama seleciona a grade inteira) */
    s.anc = (zspos){1, 0}; s.end = (zspos){1, 2};
    CHECK(zsel_prompt_all(&s, fcell, &g, R, C, 0) == 0);
    /* selecao na saida, depois de um marcador de prompt na linha do cursor: ainda nao se aplica */
    s.anc = (zspos){1, 3}; s.end = (zspos){1, 4};
    CHECK(zsel_prompt_all(&s, fcell, &g, R, C, 0) == 0);
    /* sem selecao: nao se aplica */
    zsel_clear(&s);
    CHECK(zsel_prompt_all(&s, fcell, &g, R, C, 0) == 0);
    /* inicio do prompt: '#' e a coluna 0 -> nao ha marcador antes dela */
    CHECK(zsel_prompt_end(fcell, &g, R, C, 0, 0) == -1);
    CHECK(zsel_prompt_end(fcell, &g, R, C, 0, 2) == 2);
    CHECK(zsel_last_col(fcell, &g, R, C, 0) == 9);
    CHECK(zsel_last_col(fcell, &g, R, C, 2) == -1);
}

static void test_drag_and_input(void)
{
    grid g; zsel s;
    char out[64];
    grid_clear(&g);
    put_row(&g, 0, "# echo abc");
    /* alca arrastada sobre o 2o byte de caractere largo: vai para a letra (col 2) */
    {
        grid w; zsel t;
        grid_clear(&w);
        put_row(&w, 0, "ab");
        w.g[0][2] = 0x4E2D; w.g[0][3] = ZSEL_CONT; w.g[0][4] = 'x';
        zsel_start(&t, (zspos){0, 0});
        zsel_drag(&t, fcell, &w, R, C, 1, (zspos){0, 3});
        CHECK(t.end.r == 0 && t.end.c == 2);
    }
    /* alcas: x = 80 com cw 10 -> borda direita da coluna 7 (alca do fim) = celula 7 */
    CHECK(zsel_edge_col(80, 10, C, 1) == 7);
    CHECK(zsel_edge_col(80, 10, C, 0) == 8);
    CHECK(zsel_edge_col(0, 10, C, 1) == 0);                 /* clamp: nunca abaixo de 0 */
    CHECK(zsel_edge_col(9999, 10, C, 0) == C - 1);           /* clamp: nunca acima da grade */
    CHECK(zsel_edge_col(44, 10, C, 0) == 4);                 /* 44+5 = 49 -> 4 */
    CHECK(zsel_edge_col(45, 10, C, 0) == 5);                 /* 45+5 = 50 -> 5 */
    /* cruzamento: (0,3)-(0,7) */
    s.on = 1; s.anc = (zspos){0, 3}; s.end = (zspos){0, 7};
    zsel_drag(&s, fcell, &g, R, C, 0, (zspos){0, 9});                         /* inicio passa do fim: ignorado */
    CHECK(s.anc.c == 3 && s.end.c == 7);
    zsel_drag(&s, fcell, &g, R, C, 1, (zspos){0, 2});                         /* fim volta antes do inicio: ignorado */
    CHECK(s.anc.c == 3 && s.end.c == 7);
    zsel_drag(&s, fcell, &g, R, C, 1, (zspos){0, 9});                         /* fim anda ate 9 */
    CHECK(s.anc.c == 3 && s.end.c == 9);
    CHECK(copy_eq(&s, &g, "cho abc"));
    /* Selecionar tudo sem selecao: a entrada do prompt (marcador ate o ultimo caractere) */
    zsel_clear(&s);
    CHECK(zsel_prompt_input(&s, fcell, &g, R, C, 0, 10) == 1);
    CHECK(zsel_text(&s, fcell, &g, R, C, out, sizeof out) == 8 && strcmp(out, "echo abc") == 0);
    /* entrada vazia: nada selecionado */
    grid_clear(&g);
    put_row(&g, 0, "# ");
    zsel_clear(&s);
    CHECK(zsel_prompt_input(&s, fcell, &g, R, C, 0, 2) == 0 && s.on == 0);
    /* sem marcador: nada */
    grid_clear(&g);
    put_row(&g, 0, "saida");
    CHECK(zsel_prompt_input(&s, fcell, &g, R, C, 0, 5) == 0);
}

static void test_key_action(void)
{
    int dir = -1, word = -1;
    zkey k;
    /* sem selecao: ^C e ^A passam ao shell */
    CHECK(act(mkkey('c', 0, ZM_CTRL), 0, 0, 0, 0, &dir, &word) == ZA_PASS);
    CHECK(act(mkkey('a', 0, ZM_CTRL), 0, 0, 0, 0, &dir, &word) == ZA_PASS);
    CHECK(act(mkkey('x', 0, ZM_CTRL), 0, 0, 0, 0, &dir, &word) == ZA_PASS);
    /* com selecao: ^A tudo, ^C copia, ^X recorta so se permitido (senao passa ^X) */
    CHECK(act(mkkey('a', 0, ZM_CTRL), 1, 0, 0, 0, &dir, &word) == ZA_ALL);
    CHECK(act(mkkey('c', 0, ZM_CTRL), 1, 0, 0, 0, &dir, &word) == ZA_COPY);
    CHECK(act(mkkey('x', 0, ZM_CTRL), 1, 0, 1, 0, &dir, &word) == ZA_CUT);
    CHECK(act(mkkey('x', 0, ZM_CTRL), 1, 0, 0, 0, &dir, &word) == ZA_EAT);
    /* tela cheia: nada e interceptado */
    CHECK(act(mkkey('c', 0, ZM_CTRL), 1, 1, 1, 1, &dir, &word) == ZA_PASS);
    CHECK(act(mkkey('v', 0, ZM_CTRL), 0, 1, 1, 1, &dir, &word) == ZA_PASS);
    /* ^V: cola se permitido; desabilitado = nao faz nada (engole) */
    CHECK(act(mkkey('v', 0, ZM_CTRL), 0, 0, 0, 1, &dir, &word) == ZA_PASTE);
    CHECK(act(mkkey('v', 0, ZM_CTRL), 1, 0, 0, 0, &dir, &word) == ZA_EAT);
    /* Shift+setas estendem; Ctrl+Shift = palavra */
    CHECK(act(mkkey(0, ZS_LEFT, ZM_SHIFT), 0, 0, 0, 0, &dir, &word) == ZA_EXTEND && dir == 0 && word == 0);
    CHECK(act(mkkey(0, ZS_RIGHT, ZM_SHIFT | ZM_CTRL), 1, 0, 0, 0, &dir, &word) == ZA_EXTEND && dir == 1 && word == 1);
    CHECK(act(mkkey(0, ZS_UP, ZM_SHIFT), 0, 0, 0, 0, &dir, &word) == ZA_EXTEND && dir == 2);
    /* seta sem shift com selecao: limpa e passa; sem selecao: passa */
    CHECK(act(mkkey(0, ZS_LEFT, 0), 1, 0, 0, 0, &dir, &word) == ZA_CLEAR_PASS);
    CHECK(act(mkkey(0, ZS_LEFT, 0), 0, 0, 0, 0, &dir, &word) == ZA_PASS);
    /* digitar com selecao: apaga e passa; ⌫/Del: apaga e engole */
    CHECK(act(mkkey('x', 0, 0), 1, 0, 0, 0, &dir, &word) == ZA_DROP_PASS);
    CHECK(act(mkkey(0, ZS_BKSP, 0), 1, 0, 0, 0, &dir, &word) == ZA_DROP_EAT);
    CHECK(act(mkkey(0, ZS_DEL, 0), 1, 0, 0, 0, &dir, &word) == ZA_DROP_EAT);
    CHECK(act(mkkey('x', 0, 0), 0, 0, 0, 0, &dir, &word) == ZA_PASS);
    /* Enter com selecao: limpa e passa (nao apaga) */
    CHECK(act(mkkey(0, ZS_ENTER, 0), 1, 0, 0, 0, &dir, &word) == ZA_CLEAR_PASS);
    /* popup (texto inteiro em str): passa */
    memset(&k, 0, sizeof k);
    k.str[0] = 0xC3; k.str[1] = 0xA7; k.str[2] = 0;
    CHECK(act(k, 1, 0, 0, 0, &dir, &word) == ZA_PASS);
}

int main(void)
{
    test_word();
    test_wide_and_cont();
    test_drag_across_rows();
    test_select_all();
    test_cut_rules();
    test_text_trim_and_join();
    test_paste_clean();
    test_cut_bounds();
    test_cut_bytes();
    test_cut_wide();
    test_prompt_all();
    test_drag_and_input();
    test_key_action();
    test_clip();
    if (fails_n) { fprintf(stderr, "%d falha(s)\n", fails_n); return 1; }
    printf("test_zsel: ok\n");
    return 0;
}
