/* Testes do modelo puro do zver: largura UTF-8, quebra de linha, cores SGR, busca e barra.
 * Sem terminal: a saida e comparada com bytes exatos. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zvermodelo.h"

static int falhas = 0;

#define CHECA(cond, nome)                                   \
    do {                                                    \
        if (!(cond)) {                                      \
            fprintf(stderr, "FALHA: %s (linha %d)\n", nome, __LINE__); \
            falhas++;                                       \
        }                                                   \
    } while (0)

/* Forma exibida de um caractere: texto de out, bytes consumidos e colunas. */
static void char_em(const char *s, size_t i, char *exibido, size_t *consumidos, size_t *cols)
{
    char out[4];
    size_t nout = 0;
    *consumidos = zvm_char((const unsigned char *)s, strlen(s), i, out, &nout, cols);
    memcpy(exibido, out, nout);
    exibido[nout] = '\0';
}

static void testa_char(void)
{
    char ex[8];
    size_t used, cols;

    char_em("a", 0, ex, &used, &cols);
    CHECA(!strcmp(ex, "a") && used == 1 && cols == 1, "char: ascii");

    char_em("\t", 0, ex, &used, &cols);
    CHECA(!strcmp(ex, "    ") && used == 1 && cols == 4, "char: tab vira 4 colunas");

    char_em("\x1b", 0, ex, &used, &cols);
    CHECA(!strcmp(ex, "^[") && used == 1 && cols == 2, "char: ESC nao vai cru");

    char_em("\x7f", 0, ex, &used, &cols);
    CHECA(!strcmp(ex, "^?") && used == 1 && cols == 2, "char: DEL vira ^?");

    char_em("\xc3\xa9", 0, ex, &used, &cols);
    CHECA(!strcmp(ex, "\xc3\xa9") && used == 2 && cols == 1, "char: e com acento, 2 bytes, 1 coluna");

    char_em("\xe4\xb8\xad", 0, ex, &used, &cols);
    CHECA(used == 3 && cols == 2, "char: CJK, 2 colunas");

    char_em("e\xcc\x81", 1, ex, &used, &cols);
    CHECA(used == 2 && cols == 0 && !strcmp(ex, "\xcc\x81"), "char: combinante tem 0 colunas");

    char_em("\xf0\x9f\x98\x80", 0, ex, &used, &cols);
    CHECA(used == 4 && cols == 2, "char: emoji, 4 bytes, 2 colunas");

    char_em("\xff", 0, ex, &used, &cols);
    CHECA(!strcmp(ex, "?") && used == 1 && cols == 1, "char: byte invalido vira ?");

    char_em("\xc3", 0, ex, &used, &cols);
    CHECA(!strcmp(ex, "?") && used == 1 && cols == 1, "char: sequencia cortada vira ?");

    char_em("\xc0\x80", 0, ex, &used, &cols);
    CHECA(used == 1 && cols == 1, "char: overlong recusado");

    char_em("\xed\xa0\x80", 0, ex, &used, &cols);
    CHECA(used == 1 && cols == 1, "char: surrogate recusado");
}

static size_t quebra(const char *s, size_t ini, size_t largura, size_t *cols)
{
    return zvm_quebra((const unsigned char *)s, strlen(s), ini, largura, cols);
}

static void testa_quebra(void)
{
    size_t cols = 0;

    CHECA(quebra("abcdef", 0, 4, &cols) == 4 && cols == 4, "quebra: corta em 4");
    CHECA(quebra("abcdef", 4, 4, &cols) == 6 && cols == 2, "quebra: resto da linha");

    /* e com acento tem 2 bytes e 1 coluna: 3 caracteres cabem em largura 3, sem cortar bytes */
    CHECA(quebra("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9", 0, 3, &cols) == 6 && cols == 3,
          "quebra: UTF-8 conta colunas, nao bytes");

    /* CJK tem 2 colunas: largura 3 cabe um so */
    CHECA(quebra("\xe4\xb8\xad\xe4\xb8\xad", 0, 3, &cols) == 3 && cols == 2,
          "quebra: CJK nao passa da largura");

    CHECA(quebra("\tx", 0, 4, &cols) == 1 && cols == 4, "quebra: tab ocupa 4 colunas");
    CHECA(quebra("\tx", 1, 4, &cols) == 2 && cols == 1, "quebra: caractere depois do tab");

    /* um caractere sempre entra, mesmo maior que a largura */
    CHECA(quebra("\xe4\xb8\xad", 0, 1, &cols) == 3 && cols == 2, "quebra: largura 1 nao trava com CJK");

    /* combinante fica junto do caractere base */
    CHECA(quebra("e\xcc\x81x", 0, 1, &cols) == 3 && cols == 1, "quebra: combinante fica na mesma linha");

    CHECA(quebra("\xff\xff", 0, 1, &cols) == 1 && cols == 1, "quebra: byte invalido e uma coluna");
    CHECA(quebra("", 0, 10, &cols) == 0 && cols == 0, "quebra: linha vazia");
    CHECA(quebra("abc", 3, 10, &cols) == 3 && cols == 0, "quebra: ini no fim");
    CHECA(quebra("abc", 0, 0, &cols) == 1 && cols == 1, "quebra: largura zero vira 1");
}

static void testa_cor(void)
{
    CHECA(zvm_cor(ZHL_PALAVRA) == 141, "cor: palavra 141");
    CHECA(zvm_cor(ZHL_STRING) == 150, "cor: string 150");
    CHECA(zvm_cor(ZHL_NUMERO) == 215, "cor: numero 215");
    CHECA(zvm_cor(ZHL_COMENTARIO) == 244, "cor: comentario 244");
    CHECA(zvm_cor(ZHL_DEFINICAO) == 117, "cor: definicao 117");
    CHECA(zvm_cor(ZHL_DECORADOR) == 179, "cor: decorador 179");
    CHECA(zvm_cor(ZHL_CONSTANTE) == 215, "cor: constante 215");
    CHECA(zvm_cor(ZHL_TEXTO) == -1, "cor: texto sem cor");
}

/* Pinta s[ini,fim) e compara com o esperado. */
static int pinta_eh(const char *s, size_t ini, size_t fim, const zhl_span *sp, size_t nsp,
                    const char *esperado)
{
    zvm_buf b = {0};
    size_t cur = 0;
    int ok;
    zvm_pinta(&b, (const unsigned char *)s, strlen(s), ini, fim, sp, nsp, &cur);
    ok = b.n == strlen(esperado) && memcmp(b.p, esperado, b.n) == 0;
    if (!ok) {
        fprintf(stderr, "  obtido: [");
        fwrite(b.p, 1, b.n, stderr);
        fprintf(stderr, "]\n");
    }
    zvm_buf_libera(&b);
    return ok;
}

static void testa_pinta(void)
{
    const zhl_span def_f[] = {{0, 3, ZHL_PALAVRA}, {4, 5, ZHL_DEFINICAO}};
    const zhl_span um[] = {{0, 3, ZHL_PALAVRA}};

    CHECA(pinta_eh("def f", 0, 5, def_f, 2,
                   "\x1b[38;5;141mdef\x1b[0m \x1b[38;5;117mf\x1b[0m"),
          "pinta: cores por span e volta ao texto");

    CHECA(pinta_eh("abcdef", 2, 5, um, 1, "\x1b[38;5;141mc\x1b[0mde"),
          "pinta: trecho comeca no meio do span");

    CHECA(pinta_eh("abc", 0, 3, NULL, 0, "abc"), "pinta: sem spans e texto puro");

    CHECA(pinta_eh("a\x1b" "b", 0, 3, NULL, 0, "a^[b"),
          "pinta: ESC do arquivo nao vai cru");

    CHECA(pinta_eh("a\tb", 0, 3, NULL, 0, "a    b"), "pinta: tab vira espacos");
}

static void testa_busca(void)
{
    const unsigned char s[] = "abcabc";
    CHECA(zvm_busca(s, 6, 0, "bc", 2) == 1, "busca: primeira ocorrencia");
    CHECA(zvm_busca(s, 6, 2, "bc", 2) == 4, "busca: a partir de depois");
    CHECA(zvm_busca(s, 6, 5, "bc", 2) == ZVM_NAO, "busca: nao achou");
    CHECA(zvm_busca(s, 6, 0, "Bc", 2) == ZVM_NAO, "busca: diferencia maiusculas");
    CHECA(zvm_busca(s, 6, 9, "a", 1) == ZVM_NAO, "busca: de alem do fim");
}

static void testa_barra(void)
{
    zvm_buf b = {0};
    zvm_barra(&b, "arquivo.py", 3, 120, "python", 80);
    CHECA(b.n == strlen("arquivo.py  linha 3/120  python")
          && memcmp(b.p, "arquivo.py  linha 3/120  python", b.n) == 0, "barra: texto completo");
    zvm_buf_libera(&b);

    zvm_barra(&b, "arquivo.py", 3, 120, "python", 10);
    CHECA(b.n == 10 && memcmp(b.p, "arquivo.py", 10) == 0, "barra: corta na largura");
    zvm_buf_libera(&b);

    zvm_barra(&b, "\xc3\xa1\xc3\xa1", 1, 1, "texto", 2);
    CHECA(b.n == 4 && memcmp(b.p, "\xc3\xa1\xc3\xa1", 4) == 0, "barra: corta por coluna, nao por byte");
    zvm_buf_libera(&b);
}

static void testa_util(void)
{
    CHECA(!strcmp(zvm_nome_lingua(ZHL_NENHUMA), "texto"), "lingua: texto");
    CHECA(!strcmp(zvm_nome_lingua(ZHL_PY), "python"), "lingua: python");
    CHECA(!strcmp(zvm_nome_lingua(ZHL_JS), "javascript"), "lingua: javascript");
    CHECA(!strcmp(zvm_nome_lingua(ZHL_TS), "typescript"), "lingua: typescript");
    CHECA(zvm_digitos(0) == 1 && zvm_digitos(9) == 1 && zvm_digitos(10) == 2
          && zvm_digitos(120) == 3, "digitos");
}

static void testa_buf(void)
{
    zvm_buf b = {0};
    size_t i;
    for (i = 0; i < 5000; i++) zvm_buf_str(&b, "xy");
    CHECA(b.n == 10000 && !b.falhou, "buf: cresce sem perder bytes");
    zvm_buf_libera(&b);
}

int main(void)
{
    testa_char();
    testa_quebra();
    testa_cor();
    testa_pinta();
    testa_busca();
    testa_barra();
    testa_util();
    testa_buf();
    if (falhas) {
        fprintf(stderr, "%d falha(s)\n", falhas);
        return 1;
    }
    printf("test_zvermodelo: todos os testes passaram\n");
    return 0;
}
