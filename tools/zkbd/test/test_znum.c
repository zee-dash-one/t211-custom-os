/* Testes do estado do painel numerico (Tarefa 9): modos, contas, Enviar, popup e numfmt. Uso: test_znum CONF_TMP */
#include <stdio.h>
#include <string.h>
#include "../znumst.h"

static int n_ok;
#define CHECK(e) do { if (!(e)) { fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #e); return 1; } n_ok++; } while (0)

static void tok_do(znum *z, const char *tok)
{
    if (strcmp(tok, "=") == 0) znum_eval(z);
    else if (strcmp(tok, "<") == 0) znum_back(z);
    else if (strcmp(tok, "C") == 0) znum_clear(z);
    else if (strcmp(tok, "\xc2\xb1") == 0) znum_sign(z);
    else if (strcmp(tok, "x2") == 0) znum_sq(z);
    else if (strcmp(tok, "1/x") == 0) znum_inv(z);
    else if (strcmp(tok, "Ans") == 0) znum_ans(z);
    else znum_ins(z, tok);
}

/* digita tokens separados por espaco ("=" avalia, "<" apaga, "C" limpa) */
static void calc(znum *z, const char *keys)
{
    char buf[512];
    char *p, *q;
    snprintf(buf, sizeof buf, "%s", keys);
    p = buf;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        q = strchr(p, ' ');
        if (q) *q++ = '\0';
        tok_do(z, p);
        p = q ? q : p + strlen(p);
    }
}

static int test_calc(void)
{
    znum z;
    char o[128];
    double v;

    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "( 12 + 3 ) * 4 =");
    CHECK(z.err == 0 && z.evald && z.res == 60);
    CHECK(znum_send_text(&z, o, sizeof o) == 0 && strcmp(o, "60") == 0);

    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "2 0 0 + 1 0 % =");
    CHECK(z.err == 0 && z.res > 219.999 && z.res < 220.001);
    CHECK(znum_send_text(&z, o, sizeof o) == 0 && strcmp(o, "220") == 0);

    /* erros: nao envia nada */
    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "1 / 0 =");
    CHECK(z.err == 1 && z.evald == 0);
    strcpy(o, "intacto");
    CHECK(znum_send_text(&z, o, sizeof o) == -1 && strcmp(o, "intacto") == 0);

    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "9 ^ 9 9 9 =");
    CHECK(z.err == 1 && znum_send_text(&z, o, sizeof o) == -1);

    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "2 . . 3 =");
    CHECK(z.err == 1 && znum_send_text(&z, o, sizeof o) == -1);

    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "=");
    CHECK(z.err == 0 && znum_send_text(&z, o, sizeof o) == -1);

    /* 500 caracteres: erro, nada cortado em silencio */
    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    {
        int i, ok = 1;
        for (i = 0; i < 500; i++)
            if (!znum_ins(&z, "1")) { ok = 0; break; }
        CHECK(!ok && z.err == 1 && z.nraw <= ZN_EXPR_MAX);
        CHECK(znum_send_text(&z, o, sizeof o) == -1);
    }

    /* ans e continuacao do resultado */
    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "1 2 + 3 =");
    CHECK(z.res == 15);
    calc(&z, "* Ans =");
    CHECK(z.err == 0 && z.res == 225);

    /* digitar depois do = comeca conta nova; operador continua do resultado */
    calc(&z, "7 =");
    CHECK(z.res == 7);
    calc(&z, "+ 1 =");
    CHECK(z.res == 8);

    /* ±, 1/x, x^2, C e apagar um UTF-8 inteiro */
    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "5 ±");
    CHECK(strcmp(z.raw, "-5") == 0);
    calc(&z, "C 2 + 3 ±");
    CHECK(strcmp(z.raw, "2+(-3)") == 0);
    calc(&z, "=");
    CHECK(z.res == -1);
    calc(&z, "C 4 1/x =");
    CHECK(z.res == 0.25);
    calc(&z, "C 1 2 x2 =");
    CHECK(z.res == 144);
    calc(&z, "C √ 1 4 4 =");
    CHECK(z.res == 12);
    calc(&z, "C √ 1 4 <");
    CHECK(strcmp(z.raw, "√1") == 0);
    (void)v;
    return 0;
}

static int test_fmt_and_opts(void)
{
    znum z;
    char o[128];

    znum_init(&z, ZF_PTBR);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "1 2 3 4 5 6 7 . 8 9 1 =");
    CHECK(znum_send_text(&z, o, sizeof o) == 0 && strcmp(o, "1.234.567,891") == 0);
    znum_fmt_toggle(&z);
    CHECK(z.fmt == ZF_ISO && znum_send_text(&z, o, sizeof o) == 0 && strcmp(o, "1234567.891") == 0);

    /* popup do Enviar: 3 opcoes; numero puro = 2 */
    znum_init(&z, ZF_PTBR);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "( 1 2 + 3 ) * 4 =");
    CHECK(znum_nopts(&z) == 3);
    CHECK(znum_opt_kind(&z, 0) == ZN_OPT_RES && znum_opt_kind(&z, 1) == ZN_OPT_EXPR && znum_opt_kind(&z, 2) == ZN_OPT_RAW);
    CHECK(znum_opt_text(&z, ZN_OPT_RES, o, sizeof o) == 0 && strcmp(o, "60") == 0);
    CHECK(znum_opt_text(&z, ZN_OPT_EXPR, o, sizeof o) == 0 && strcmp(o, "(12+3)*4 = 60") == 0);
    CHECK(znum_opt_text(&z, ZN_OPT_RAW, o, sizeof o) == 0 && strcmp(o, "60") == 0);

    znum_init(&z, ZF_PTBR);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "1 2 3 4 5 6 7 . 8 9 1 =");
    CHECK(znum_nopts(&z) == 2);
    CHECK(znum_opt_kind(&z, 0) == ZN_OPT_RES && znum_opt_kind(&z, 1) == ZN_OPT_RAW);
    CHECK(znum_opt_text(&z, ZN_OPT_RAW, o, sizeof o) == 0 && strcmp(o, "1234567.891") == 0);
    CHECK(znum_opt_text(&z, ZN_OPT_RES, o, sizeof o) == 0 && strcmp(o, "1.234.567,891") == 0);

    /* numero puro (NUM e CALC) vai sempre em ISO cru */
    znum_init(&z, ZF_PTBR);
    znum_set_mode(&z, ZN_NUM);
    calc(&z, "1 2 . 5");
    CHECK(znum_nopts(&z) == 0 && znum_send_text(&z, o, sizeof o) == 0 && strcmp(o, "12.5") == 0);
    return 0;
}

static int test_numfmt(const char *path)
{
    FILE *f;
    char buf[512];
    int nread;

    CHECK(znum_fmt_parse("ptbr") == ZF_PTBR && znum_fmt_parse("iso") == ZF_ISO);
    CHECK(znum_fmt_parse("PTBR") == ZF_ISO && znum_fmt_parse("") == ZF_ISO && znum_fmt_parse("x") == ZF_ISO);

    remove(path);
    CHECK(znum_conf_fmt(path) == ZF_ISO);
    CHECK(znum_conf_save(path, ZF_PTBR) == 0 && znum_conf_fmt(path) == ZF_PTBR);
    f = fopen(path, "r"); CHECK(f != NULL);
    nread = (int)fread(buf, 1, sizeof buf - 1, f); buf[nread] = 0; fclose(f);
    CHECK(strcmp(buf, "numfmt=ptbr\n") == 0);

    f = fopen(path, "w"); CHECK(f != NULL);
    fputs("numfmt=ptbr // x\n", f);
    fclose(f);
    CHECK(znum_conf_fmt(path) == ZF_ISO);            /* ptbr com comentario no fim = iso (regra do vibrar=) */
    f = fopen(path, "w"); CHECK(f != NULL);
    fputs("numfmt=ptbr\nnumfmt=PTBR\n", f);
    fclose(f);
    CHECK(znum_conf_fmt(path) == ZF_ISO);            /* a ultima linha vence: PTBR nao e exato = iso */
    f = fopen(path, "w");
    CHECK(f != NULL);
    fputs("// zterm.conf do Hil\nvibrar=0\n# numfmt=ptbr\n  numfmt = iso // x\n", f);
    fclose(f);
    CHECK(znum_conf_fmt(path) == ZF_ISO);            /* valor com comentario = iso */
    CHECK(znum_conf_save(path, ZF_PTBR) == 0);
    f = fopen(path, "r"); CHECK(f != NULL);
    nread = (int)fread(buf, 1, sizeof buf - 1, f); buf[nread] = 0; fclose(f);
    CHECK(strcmp(buf, "// zterm.conf do Hil\nvibrar=0\n# numfmt=ptbr\nnumfmt=ptbr\n") == 0);
    CHECK(znum_conf_fmt(path) == ZF_PTBR);
    CHECK(znum_conf_save(path, ZF_ISO) == 0 && znum_conf_fmt(path) == ZF_ISO);
    f = fopen(path, "r"); CHECK(f != NULL);
    nread = (int)fread(buf, 1, sizeof buf - 1, f); buf[nread] = 0; fclose(f);
    CHECK(strcmp(buf, "// zterm.conf do Hil\nvibrar=0\n# numfmt=ptbr\nnumfmt=iso\n") == 0);
    remove(path);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "uso: test_znum CONF_TMP\n");
        return 2;
    }
    if (test_calc() != 0) return 1;
    if (test_fmt_and_opts() != 0) return 1;
    if (test_numfmt(argv[1]) != 0) return 1;
    printf("test_znum: %d checagens ok\n", n_ok);
    return 0;
}
