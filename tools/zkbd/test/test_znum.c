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


static const char *path_conf_review;

/* ---- rodada 1 (revisao): envio sem truncar, buffers separados, pi, decimal sem expoente, visor ---- */
static int test_review(void)
{
    znum z;
    char o[128], big[600];
    int i;

    /* C1: 10^200 nao cabe em 40 caracteres: erro, nada enviado */
    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "1 0 ^ 2 0 0 =");
    CHECK(z.err == 1 && znum_send_text(&z, o, sizeof o) == -1);

    /* ruling 29: 10^50 tem 51 digitos (> 40): erro "muito grande" mesmo com buffer de 512 */
    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "1 0 ^ 5 0 =");
    CHECK(z.err == 1 && znum_send_text(&z, big, sizeof big) == -1);

    /* C1: 200 digitos em NUM nao cabem no buffer de 128: -1, nunca truncado */
    znum_init(&z, ZF_ISO);
    for (i = 0; i < 200; i++) znum_ins(&z, "7");
    CHECK(znum_send_text(&z, o, sizeof o) == -1);
    CHECK(znum_send_text(&z, big, sizeof big) == 0 && strlen(big) == 200);

    /* I3: sem expoente. 1/10^6 e continuado com +1 (antes %.15g -> "1e-06" e a conta quebrava) */
    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "1 / 1 0 0 0 0 0 0 =");
    CHECK(z.err == 0 && z.res > 0.0000009 && z.res < 0.0000011);
    calc(&z, "+ 1 =");
    CHECK(z.err == 0 && z.res > 1.0000009 && z.res < 1.0000011);

    /* I2: pi e uma tecla; 2*pi = 6.2831853072 (10 casas) */
    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "2 * π =");
    CHECK(z.err == 0 && z.res > 6.2831 && z.res < 6.2832);
    CHECK(znum_send_text(&z, o, sizeof o) == 0 && strcmp(o, "6.2831853072") == 0);

    /* I1: NUM e CALC tem buffers separados */
    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "2 + 2 =");
    znum_set_mode(&z, ZN_NUM);
    CHECK(z.nraw == 0);
    calc(&z, "5");
    znum_set_mode(&z, ZN_CALC);
    CHECK(z.evald == 1 && z.res == 4 && strcmp(z.raw, "2+2") == 0);
    calc(&z, "/ 4 =");
    CHECK(z.res == 1);
    /* erro do CALC nao trava o NUM */
    calc(&z, "1 / 0 =");
    CHECK(z.err == 1);
    znum_set_mode(&z, ZN_NUM);
    calc(&z, "7");
    CHECK(z.err == 0 && znum_send_text(&z, o, sizeof o) == 0 && strcmp(o, "57") == 0);   /* NUM ainda tinha 5: segue o proprio buffer */

    /* I5: visor/expressao em PT-BR agrupa milhar e usa virgula; ISO fica cru */
    znum_init(&z, ZF_PTBR);
    znum_set_mode(&z, ZN_CALC);
    calc(&z, "1 2 3 4 5 6 7 . 8 9 1 * 2 =");
    CHECK(znum_show(&z, 0, o, sizeof o) == 0 && strcmp(o, "1.234.567,891*2") == 0);
    CHECK(znum_show(&z, 1, o, sizeof o) == 0 && strcmp(o, "1.234.567,891\xc3\x97" "2") == 0);
    CHECK(znum_opt_text(&z, ZN_OPT_EXPR, o, sizeof o) == 0 && strcmp(o, "1.234.567,891*2 = 2.469.135,782") == 0);

    /* sq com erro de tamanho nao zera o erro e nao envia sem o quadrado */
    znum_init(&z, ZF_ISO);
    znum_set_mode(&z, ZN_CALC);
    for (i = 0; i < 256; i++) znum_ins(&z, "1");
    znum_sq(&z);
    CHECK(z.err == 1 && znum_send_text(&z, o, sizeof o) == -1);

    /* I6: conf com linha maior que o limite: nao le (sem chave fantasma) e nao grava */
    {
        FILE *f;
        char line[700];
        int k;
        for (k = 0; k < 600; k++) line[k] = ' ';
        line[600] = '\0';
        f = fopen(path_conf_review, "w");
        CHECK(f != NULL);
        fputs("numfmt=ptbr", f); fputs(line, f); fputs("\n", f);
        fclose(f);
        CHECK(znum_conf_fmt(path_conf_review) == ZF_ISO);
        CHECK(znum_conf_save(path_conf_review, ZF_ISO) == -1);
    }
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
    path_conf_review = argv[1];
    if (test_review() != 0) return 1;
    printf("test_znum: %d checagens ok\n", n_ok);
    return 0;
}
