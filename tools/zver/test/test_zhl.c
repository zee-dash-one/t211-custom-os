/* Testes do lexer zhl. Tabela: cada linha do fonte e comparada com a saida renderizada.
 * Letras: P palavra, K constante, S string, N numero, C comentario, D definicao, @ decorador.
 * Formato: "P0-3 D4-5" (spans em bytes [ini,fim)). Linhas separadas por '\n'. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zhl.h"

#define MAX_SPANS 256

static int falhas = 0;

struct caso {
    const char *nome;
    zhl_lang lang;
    const char *src;
    const char *esperado;
};

static const struct caso CASOS[] = {
    /* Python */
    {"py: iffy e format nao sao palavra-chave", ZHL_PY, "iffy = format(1)", "N14-15"},
    {"py: string sem fechar nao vaza para a linha seguinte", ZHL_PY, "x = 'abc\ny = 1", "S4-8\nN4-5"},
    {"py: def e nome de definicao", ZHL_PY, "def f(x):", "P0-3 D4-5"},
    {"py: class e nome", ZHL_PY, "class A:", "P0-5 D6-7"},
    {"py: constantes e palavras", ZHL_PY, "x = None if True else False", "K4-8 P9-11 K12-16 P17-21 K22-27"},
    {"py: print nao e palavra-chave", ZHL_PY, "print(len(x))", ""},
    {"py: comentario", ZHL_PY, "# comentario", "C0-12"},
    {"py: strings simples", ZHL_PY, "s = 'ab' + \"cd\" + 'e\\'f'", "S4-8 S11-15 S18-24"},
    {"py: numeros", ZHL_PY, "n = 0x1F + 1_000 + 1e-3 + 3.14", "N4-8 N11-16 N19-23 N26-30"},
    {"py: imaginario", ZHL_PY, "z = 2j", "N4-6"},
    {"py: decorador com nome pontuado", ZHL_PY, "@app.route(\"/x\")", "@0-10 S11-15"},
    {"py: decorador indentado", ZHL_PY, "    @property", "@4-13"},
    {"py: arroba no meio e matmul", ZHL_PY, "x = a @ b", ""},
    {"py: triplas atravessam linhas", ZHL_PY, "x = \"\"\"ini\nmeio\nfim\"\"\" + 1", "S4-10\nS0-4\nS0-6 N9-10"},
    {"py: f-string tripla atravessa", ZHL_PY, "f\"\"\"a\nb\"\"\"", "S0-5\nS0-4"},
    {"py: prefixos r e b", ZHL_PY, "r'\\d+' + b\"x\"", "S0-6 S9-13"},
    {"py: tripla ignora comentario", ZHL_PY, "s = \"\"\"#x\"\"\"", "S4-12"},
    {"py: aspa simples dentro de tripla", ZHL_PY, "x = 'a\"\"\"'", "S4-10"},
    {"py: string sem fechar vai ao fim", ZHL_PY, "x = 'abc", "S4-8"},
    {"py: import relativo nao quebra", ZHL_PY, "from . import x", "P0-4 P7-13"},
    {"py: UTF-8 em string", ZHL_PY, "print(\"\xc3\xa9\")", "S6-10"},
    {"py: identificador UTF-8 inteiro", ZHL_PY, "a\xc3\xa7\xc3\xa3o = 1", "N9-10"},
    {"py: palavra depois de UTF-8", ZHL_PY, "\xc3\xa7 if", "P3-5"},
    {"py: CR final e tratado como texto", ZHL_PY, "x = 'a'\r", "S4-7"},
    {"py: linha vazia", ZHL_PY, "", ""},

    /* JavaScript */
    {"js: template fundo vira texto", ZHL_JS, "`1${`2${`it's`}`}` + 1", "S0-18 N21-22"},
    {"js: template fundo nao vaza para a linha seguinte", ZHL_JS, "`1${`2${`it's`}`}` + 1\nlet y = 1", "S0-18 N21-22\nP0-3 N8-9"},
    {"js: iffy e format nao sao palavra-chave", ZHL_JS, "iffy = format(1)", "N14-15"},
    {"js: string sem fechar nao vaza para a linha seguinte", ZHL_JS, "x = \"abc\ny = 1", "S4-8\nN4-5"},
    {"js: comentario de bloco dentro de ${} atravessa linhas", ZHL_JS, "`a${ /* ini\nfim */ x}`", "S0-4 C5-11\nC0-6 S8-10"},
    {"js: #privado depois de ponto nao e palavra", ZHL_JS, "this.#get()", "P0-4"},
    {"js: const e numero", ZHL_JS, "const x = 10;", "P0-5 N10-12"},
    {"js: constante undefined", ZHL_JS, "let y = undefined;", "P0-3 K8-17"},
    {"js: function e nome", ZHL_JS, "function f() {", "P0-8 D9-10"},
    {"js: class extends nao e nome", ZHL_JS, "class A extends B {}", "P0-5 D6-7 P8-15"},
    {"js: depois de ponto nao e palavra", ZHL_JS, "x.class + y.if", ""},
    {"js: get e palavra-chave fora de ponto", ZHL_JS, "get(1)", "P0-3 N4-5"},
    {"js: comentario de linha", ZHL_JS, "// oi", "C0-5"},
    {"js: comentario de bloco na mesma linha", ZHL_JS, "x = 1; /* c */ y", "N4-5 C7-14"},
    {"js: comentario de bloco atravessa linhas", ZHL_JS, "a = 1 /* ini\nmeio\nfim */ b", "N4-5 C6-12\nC0-4\nC0-6"},
    {"js: strings com escape", ZHL_JS, "\"a\\\"b\" + 'c'", "S0-6 S9-12"},
    {"js: string sem fechar vai ao fim", ZHL_JS, "x = \"abc", "S4-8"},
    {"js: template simples", ZHL_JS, "`ab`", "S0-4"},
    {"js: template com expressao", ZHL_JS, "`a${x + 1}b`", "S0-4 N8-9 S9-12"},
    {"js: template atravessa linhas", ZHL_JS, "`ini ${\nx}done`", "S0-7\nS1-7"},
    {"js: template aninhado", ZHL_JS, "`a${ `b${x}` }c`", "S0-4 S5-9 S10-12 S13-16"},
    {"js: comentario de bloco dentro de ${}", ZHL_JS, "`${ /* c */ x}`", "S0-3 C4-11 S13-15"},
    {"js: divisao em a / b / c", ZHL_JS, "a / b / c", ""},
    {"js: regex depois de =", ZHL_JS, "x = /ab+c/g", "S4-11"},
    {"js: regex depois de return", ZHL_JS, "return /x/.test(s)", "P0-6 S7-10"},
    {"js: regex com classe com barra", ZHL_JS, "r = /[/]+/", "S4-10"},
    {"js: regex depois de ?", ZHL_JS, "a = b ? /x/ : 2", "S8-11 N14-15"},
    {"js: regex depois de ( e barra de divisao depois de )", ZHL_JS, "f(/x/) / 2", "S2-5 N9-10"},
    {"js: divisao depois de )", ZHL_JS, "(a) / 2 / b", "N6-7"},
    {"js: hexadecimal e bigint", ZHL_JS, "a = 0x1F + 1_000n + .5", "N4-8 N11-17 N20-22"},
    {"js: E em hexadecimal nao e expoente", ZHL_JS, "z = 0xE-3", "N4-7 N8-9"},
    {"js: expoente com sinal", ZHL_JS, "q = 1e-3", "N4-8"},
    {"js: decorador", ZHL_JS, "@dec class A {}", "@0-4 P5-10 D11-12"},
    {"js: linha de shebang e comentario", ZHL_JS, "#!/usr/bin/env node", "C0-19"},
    {"js: export default class sem nome", ZHL_JS, "export default class {", "P0-6 P7-14 P15-20"},
    {"js: function* com nome", ZHL_JS, "function* gen() {}", "P0-8 D10-13"},
    {"js: function get e nome", ZHL_JS, "function get() {}", "P0-8 D9-12"},
    {"js: async function", ZHL_JS, "async function f() {}", "P0-5 P6-14 D15-16"},

    /* TypeScript */
    {"ts: string e comentario", ZHL_TS, "const s = 'a'; // c", "P0-5 S10-13 C15-19"},
    {"ts: constante", ZHL_TS, "let ok: boolean = true;", "P0-3 K18-22"},
    {"ts: decorador", ZHL_TS, "@Component({})", "@0-10"},
    {"ts: interface e palavra extra", ZHL_TS, "interface A {}", "P0-9"},
    {"ts: as e any", ZHL_TS, "x as any", "P2-4 P5-8"},
    {"ts: type", ZHL_TS, "type T = 1", "P0-4 N9-10"},
    {"ts: implements nao e nome", ZHL_TS, "class A implements B {}", "P0-5 D6-7 P8-18"},
    {"ts: any nao e palavra em js", ZHL_JS, "x as any", "P2-4"},

    /* Linhas com estado e bordas */
    {"linha vazia em js", ZHL_JS, "", ""},
    {"NENHUMA nao colore", ZHL_NENHUMA, "def f(): return 1", ""},
};

static char letra_de(zhl_classe c) {
    switch (c) {
    case ZHL_PALAVRA: return 'P';
    case ZHL_STRING: return 'S';
    case ZHL_NUMERO: return 'N';
    case ZHL_COMENTARIO: return 'C';
    case ZHL_DEFINICAO: return 'D';
    case ZHL_DECORADOR: return '@';
    case ZHL_CONSTANTE: return 'K';
    default: return '?';
    }
}

static void renderiza(const zhl_span *sp, int k, char *dst, size_t cap) {
    size_t len = 0;
    int i;
    dst[0] = '\0';
    for (i = 0; i < k; i++) {
        int w = snprintf(dst + len, cap - len, "%s%c%zu-%zu", i ? " " : "",
                         letra_de(sp[i].classe), sp[i].ini, sp[i].fim);
        if (w < 0 || (size_t)w >= cap - len) break;
        len += (size_t)w;
    }
}

static void falha(const char *nome, int linha, const char *esperado, const char *obtido) {
    printf("FALHA %s (linha %d)\n  esperado: [%s]\n  obtido:   [%s]\n", nome, linha, esperado, obtido);
    falhas++;
}

/* Compara uma linha do fonte: esperado termina em '\n' ou no fim da string. */
static void roda_tabela(const struct caso *c) {
    zhl_estado e;
    const char *src = c->src, *exp = c->esperado;
    int num = 1;
    char got[1024];
    zhl_span sp[MAX_SPANS];

    zhl_inicia(&e, c->lang);
    for (;;) {
        size_t n = strcspn(src, "\n");
        size_t m = strcspn(exp, "\n");
        int k = zhl_linha(&e, src, n, sp, MAX_SPANS);
        renderiza(sp, k, got, sizeof got);
        if (m != strlen(got) || memcmp(exp, got, m) != 0) {
            char esp[512];
            size_t tam = m < sizeof esp - 1 ? m : sizeof esp - 1;
            memcpy(esp, exp, tam);
            esp[tam] = '\0';
            falha(c->nome, num, esp, got);
            return;
        }
        if (src[n] == '\0') {
            if (exp[m] != '\0') falha(c->nome, num, exp, "(linhas a mais no esperado)");
            return;
        }
        if (exp[m] == '\0') {
            falha(c->nome, num, "(acabou o esperado)", "(linha a mais)");
            return;
        }
        src += n + 1;
        exp += m + 1;
        num++;
    }
}

/* Ferramenta: roda uma linha so, com o estado dado. */
static int linha(zhl_estado *e, const char *s, size_t n, zhl_span *out, int max) {
    return zhl_linha(e, s, n, out, max);
}

static void testa_max(void) {
    zhl_estado e;
    zhl_span sp[8];
    const char *s = "def f(): # c";
    size_t n = strlen(s);
    int k;

    /* max=0: nao escreve nada e devolve 0 (out pode ser NULL) */
    zhl_inicia(&e, ZHL_PY);
    k = linha(&e, s, n, NULL, 0);
    if (k != 0) falha("max=0 devolve 0", __LINE__, "0", "algo");

    /* max=1: so o primeiro span, sem tocar em out[1] */
    zhl_inicia(&e, ZHL_PY);
    sp[1].ini = 999; sp[1].fim = 999; sp[1].classe = ZHL_TEXTO;
    k = linha(&e, s, n, sp, 1);
    if (k != 1 || sp[0].ini != 0 || sp[0].fim != 3 || sp[0].classe != ZHL_PALAVRA)
        falha("max=1 grava so o primeiro", __LINE__, "1 P0-3", "outro");
    if (sp[1].ini != 999) falha("max=1 nao escreve alem", __LINE__, "999", "escreveu");

    /* max negativo nao escreve */
    zhl_inicia(&e, ZHL_PY);
    k = linha(&e, s, n, sp, -3);
    if (k != 0) falha("max<0 devolve 0", __LINE__, "0", "algo");
}

static void testa_estado_com_max(void) {
    /* Multilinha com max pequeno: o estado tem de continuar correto */
    zhl_estado e;
    zhl_span sp[2];
    int k;

    zhl_inicia(&e, ZHL_PY);
    k = linha(&e, "x = \"\"\"a # b", 12, sp, 0);
    (void)k;
    k = linha(&e, "fim\"\"\" + 1", 10, sp, 2);
    if (k != 2 || sp[0].classe != ZHL_STRING || sp[0].fim != 6 || sp[1].classe != ZHL_NUMERO)
        falha("estado continua com max=0 na linha anterior", __LINE__, "S0-6 N9-10", "outro");
}

static void testa_nul_e_utf8(void) {
    zhl_estado e;
    zhl_span sp[8];
    int k;

    /* NUL e tratado como texto: nao vira regex nem quebra o if */
    zhl_inicia(&e, ZHL_JS);
    k = linha(&e, "x\0if", 4, sp, 8);
    if (k != 1 || sp[0].ini != 2 || sp[0].fim != 4 || sp[0].classe != ZHL_PALAVRA)
        falha("NUL no meio da linha", __LINE__, "P2-4", "outro");

    zhl_inicia(&e, ZHL_JS);
    k = linha(&e, "\0/x/", 4, sp, 8);
    if (k != 0) falha("NUL antes de / nao habilita regex", __LINE__, "0", "algo");
}

static void testa_linha_longa(void) {
    enum { N = 100000 };
    zhl_estado e;
    zhl_span sp[4];
    char *s = malloc(N);
    size_t i;
    int k;

    if (!s) { falha("malloc", __LINE__, "ok", "NULL"); return; }

    /* 100 KB de identificadores: nenhum span */
    memset(s, 'a', N);
    zhl_inicia(&e, ZHL_JS);
    k = linha(&e, s, N, sp, 4);
    if (k != 0) falha("100 KB de identificador", __LINE__, "0", "algo");

    /* 100 KB de comentario Python: um span que cobre a linha */
    s[0] = '#';
    zhl_inicia(&e, ZHL_PY);
    k = linha(&e, s, N, sp, 4);
    if (k != 1 || sp[0].ini != 0 || sp[0].fim != N || sp[0].classe != ZHL_COMENTARIO)
        falha("100 KB de comentario", __LINE__, "C0-100000", "outro");

    /* 100 KB de string Python sem fechar */
    s[0] = '"';
    zhl_inicia(&e, ZHL_PY);
    k = linha(&e, s, N, sp, 4);
    if (k != 1 || sp[0].fim != N || sp[0].classe != ZHL_STRING)
        falha("100 KB de string sem fechar", __LINE__, "S0-100000", "outro");

    /* Muitas barras que nunca fecham regex: nao pode ser quadratico */
    for (i = 0; i + 2 < N; i += 3) { s[i] = '='; s[i+1] = '/'; s[i+2] = '['; }
    zhl_inicia(&e, ZHL_JS);
    k = linha(&e, s, N, sp, 4);
    if (k < 0) falha("regex sem fecho em 100 KB", __LINE__, ">=0", "negativo");

    free(s);
}

/* Fuzz deterministico: 20000 linhas aleatorias, estado atravessando.
 * Invariantes: spans ordenados, sem sobreposicao, dentro de [0,n], nunca alem de max,
 * prefixo com max pequeno igual ao prefixo com max grande, e estado igual nos dois. */
static void testa_fuzz(void) {
    static const unsigned char ALFA[] =
        "abcdefxyz_$ 0123456789.+-*/()[]{}<>=!&|?:;,'\"`#@\\\r\t\x80\xc3\xa7\0 ";
    const size_t NALFA = sizeof ALFA - 1;
    static const int MAXES[] = {0, 1, 2, 3, 8, 1000};
    enum { LINHAS = 20000 };
    zhl_lang langs[3] = {ZHL_PY, ZHL_JS, ZHL_TS};
    zhl_estado e1, e2;
    int it;

    srand(12345);
    zhl_inicia(&e1, ZHL_PY);
    zhl_inicia(&e2, ZHL_PY);
    for (it = 0; it < LINHAS; it++) {
        size_t len = (size_t)(rand() % 120);
        int max = MAXES[rand() % 6];
        size_t j;
        int k1, k2, p;
        unsigned char *buf = malloc(len ? len : 1);
        zhl_span *big = malloc((len + 1) * sizeof *big);
        zhl_span *small = max > 0 ? malloc((size_t)max * sizeof *small) : NULL;

        if (!buf || !big || (max > 0 && !small)) { falha("malloc fuzz", __LINE__, "ok", "NULL"); exit(2); }

        if (it % 300 == 0) {
            zhl_lang l = langs[(it / 300) % 3];
            zhl_inicia(&e1, l);
            zhl_inicia(&e2, l);
        }
        for (j = 0; j < len; j++) buf[j] = ALFA[(size_t)rand() % NALFA];

        k1 = zhl_linha(&e1, (const char *)buf, len, big, (int)len + 1);
        k2 = zhl_linha(&e2, (const char *)buf, len, small, max);

        for (p = 0; p < k1; p++) {
            if (big[p].ini > big[p].fim || big[p].fim > len || big[p].fim == big[p].ini
                || big[p].classe < ZHL_PALAVRA || big[p].classe > ZHL_CONSTANTE) {
                falha("fuzz: span invalido", it, "ini<fim<=n", "invalido");
                exit(1);
            }
            if (p > 0 && big[p].ini < big[p-1].fim) {
                falha("fuzz: spans sobrepostos ou fora de ordem", it, "ordenados", "fora");
                exit(1);
            }
        }
        if (k2 != (k1 < max ? k1 : max) || k2 > max) {
            falha("fuzz: contagem com max", it, "min(k1,max)", "outra");
            exit(1);
        }
        for (p = 0; p < k2; p++) {
            if (small[p].ini != big[p].ini || small[p].fim != big[p].fim || small[p].classe != big[p].classe) {
                falha("fuzz: prefixo com max diferente", it, "igual", "diferente");
                exit(1);
            }
        }
        if (memcmp(&e1, &e2, sizeof e1) != 0) {
            falha("fuzz: estado depende de max", it, "igual", "diferente");
            exit(1);
        }
        free(buf);
        free(big);
        free(small);
    }
}

static void testa_linguagem(void) {
    if (zhl_lang_de_nome("py") != ZHL_PY || zhl_lang_de_nome("python") != ZHL_PY) falha("nome py", __LINE__, "PY", "outro");
    if (zhl_lang_de_nome("js") != ZHL_JS || zhl_lang_de_nome("mjs") != ZHL_JS || zhl_lang_de_nome("cjs") != ZHL_JS
        || zhl_lang_de_nome("jsx") != ZHL_JS || zhl_lang_de_nome("javascript") != ZHL_JS)
        falha("nomes js", __LINE__, "JS", "outro");
    if (zhl_lang_de_nome("ts") != ZHL_TS || zhl_lang_de_nome("tsx") != ZHL_TS || zhl_lang_de_nome("mts") != ZHL_TS
        || zhl_lang_de_nome("cts") != ZHL_TS || zhl_lang_de_nome("typescript") != ZHL_TS)
        falha("nomes ts", __LINE__, "TS", "outro");
    if (zhl_lang_de_nome("c") != ZHL_NENHUMA || zhl_lang_de_nome("") != ZHL_NENHUMA || zhl_lang_de_nome(NULL) != ZHL_NENHUMA)
        falha("nome desconhecido", __LINE__, "NENHUMA", "outro");

    if (zhl_lang_de_arquivo("a/b/x.py", NULL) != ZHL_PY) falha("ext py", __LINE__, "PY", "outro");
    if (zhl_lang_de_arquivo("x.tsx", NULL) != ZHL_TS) falha("ext tsx", __LINE__, "TS", "outro");
    if (zhl_lang_de_arquivo("x.jsx", NULL) != ZHL_JS) falha("ext jsx", __LINE__, "JS", "outro");
    if (zhl_lang_de_arquivo("x.py", "#!/usr/bin/node") != ZHL_PY) falha("extensao antes do shebang", __LINE__, "PY", "outro");
    if (zhl_lang_de_arquivo("arquivo", "#!/usr/bin/env python3") != ZHL_PY) falha("shebang env python3", __LINE__, "PY", "outro");
    if (zhl_lang_de_arquivo("arquivo", "#!/usr/bin/python3.11 -u") != ZHL_PY) falha("shebang python3.11", __LINE__, "PY", "outro");
    if (zhl_lang_de_arquivo("arquivo", "#!/usr/bin/env -S deno run --allow-all") != ZHL_TS) falha("shebang deno", __LINE__, "TS", "outro");
    if (zhl_lang_de_arquivo("arquivo", "#!/usr/bin/node") != ZHL_JS) falha("shebang node", __LINE__, "JS", "outro");
    if (zhl_lang_de_arquivo("arquivo", "#!/usr/bin/env tsx") != ZHL_TS) falha("shebang tsx", __LINE__, "TS", "outro");
    if (zhl_lang_de_arquivo("x.txt", "#!/usr/bin/python3") != ZHL_PY) falha("ext desconhecida cai no shebang", __LINE__, "PY", "outro");
    if (zhl_lang_de_arquivo(NULL, "#!/usr/bin/python") != ZHL_PY) falha("sem caminho usa shebang", __LINE__, "PY", "outro");
    if (zhl_lang_de_arquivo("arquivo", "#!/usr/bin/pythonista") != ZHL_NENHUMA) falha("pythonista nao e python", __LINE__, "NENHUMA", "outro");
    if (zhl_lang_de_arquivo("arquivo", "#!/bin/sh python") != ZHL_NENHUMA) falha("sh com python no texto", __LINE__, "NENHUMA", "outro");
    if (zhl_lang_de_arquivo("arquivo", "# nao e shebang python") != ZHL_NENHUMA) falha("comentario comum", __LINE__, "NENHUMA", "outro");
    if (zhl_lang_de_arquivo(".py", NULL) != ZHL_NENHUMA) falha("arquivo oculto .py", __LINE__, "NENHUMA", "outro");
    if (zhl_lang_de_arquivo("dir.v2/arquivo", NULL) != ZHL_NENHUMA) falha("ponto no diretorio", __LINE__, "NENHUMA", "outro");
    if (zhl_lang_de_arquivo("arquivo", NULL) != ZHL_NENHUMA) falha("sem pista", __LINE__, "NENHUMA", "outro");
}

int main(void) {
    size_t i;
    for (i = 0; i < sizeof CASOS / sizeof CASOS[0]; i++) roda_tabela(&CASOS[i]);
    testa_max();
    testa_estado_com_max();
    testa_nul_e_utf8();
    testa_linha_longa();
    testa_fuzz();
    testa_linguagem();

    if (falhas) {
        printf("%d falha(s)\n", falhas);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
