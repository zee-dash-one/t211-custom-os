#include <math.h>
#include <stdio.h>
#include <string.h>
#include "zcalc.h"

static int n_ok;

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #e); return 1; } n_ok++; } while (0)
#define NEAR(a, b) (fabs((a) - (b)) < 1e-9)

static int ev(const char *e, double ans, double *v)
{
    char err[64];
    return zcalc_eval(e, ans, v, err, sizeof err);
}

static int err_is(const char *e, const char *msg)
{
    char err[64];
    double v;
    return zcalc_eval(e, 0, &v, err, sizeof err) != 0 && strcmp(err, msg) == 0;
}

static int run(void)
{
    double v;
    char buf[64], big[600];
    int i;

    CHECK(ev("(12+3)*4", 0, &v) == 0 && NEAR(v, 60));
    CHECK(ev("200+10%", 0, &v) == 0 && NEAR(v, 220));
    CHECK(ev("200-10%", 0, &v) == 0 && NEAR(v, 180));
    CHECK(ev("200*10%", 0, &v) == 0 && NEAR(v, 20));
    CHECK(ev("50%", 0, &v) == 0 && NEAR(v, 0.5));
    CHECK(ev("2^10", 0, &v) == 0 && NEAR(v, 1024));
    CHECK(ev("2^3^2", 0, &v) == 0 && NEAR(v, 512));
    CHECK(ev("-2^2", 0, &v) == 0 && NEAR(v, -4));
    CHECK(ev("√144", 0, &v) == 0 && NEAR(v, 12));
    CHECK(ev("2×3÷4", 0, &v) == 0 && NEAR(v, 1.5));
    CHECK(ev("5−2", 0, &v) == 0 && NEAR(v, 3));
    CHECK(ev("0.1+0.2", 0, &v) == 0 && NEAR(v, 0.3));
    CHECK(ev("ans*2", 21, &v) == 0 && NEAR(v, 42));
    CHECK(ev("(2+3", 0, &v) == 0 && NEAR(v, 5));
    CHECK(ev("2+3)", 0, &v) != 0);

    CHECK(err_is("1/0", "divisão por zero"));
    CHECK(err_is("9^999", "estouro"));
    CHECK(err_is("2..3", "número inválido"));
    CHECK(err_is("", "expressão incompleta"));
    CHECK(err_is("2+", "expressão incompleta"));
    CHECK(err_is("2 3", "caractere inválido"));
    CHECK(err_is("√(-4)", "raiz de número negativo"));
    CHECK(err_is("(-8)^(1/3)", "resultado indefinido"));

    /* entrada de 500 caracteres: sem estouro de buffer */
    for (i = 0; i < 250; i++) { big[2 * i] = '1'; big[2 * i + 1] = '+'; }
    big[500] = '1';
    big[501] = '\0';
    CHECK(ev(big, 0, &v) == 0 && NEAR(v, 251));
    for (i = 0; i < 500; i++) big[i] = '(';
    big[500] = '\0';
    CHECK(ev(big, 0, &v) != 0);
    for (i = 0; i < 500; i++) big[i] = '9';
    big[500] = '\0';
    CHECK(err_is(big, "estouro"));

    /* buffer de erro pequeno: truncado, sem overflow */
    {
        char tiny[4];
        CHECK(zcalc_eval("1/0", 0, &v, tiny, sizeof tiny) != 0);
        CHECK(strlen(tiny) < sizeof tiny);
    }

    zcalc_format(1234567.891, ZF_ISO, buf, sizeof buf);
    CHECK(strcmp(buf, "1234567.891") == 0);
    zcalc_format(1234567.891, ZF_PTBR, buf, sizeof buf);
    CHECK(strcmp(buf, "1.234.567,891") == 0);
    zcalc_format(0.1 + 0.2, ZF_ISO, buf, sizeof buf);
    CHECK(strcmp(buf, "0.3") == 0);
    zcalc_format(-0.00000000001, ZF_ISO, buf, sizeof buf);
    CHECK(strcmp(buf, "0") == 0);
    zcalc_format(100, ZF_ISO, buf, sizeof buf);
    CHECK(strcmp(buf, "100") == 0);

    /* numeros grandes e mais de 10 casas: zeros inteiros nao podem sumir */
    zcalc_format(1e14, ZF_ISO, buf, sizeof buf);
    CHECK(strcmp(buf, "100000000000000") == 0);
    zcalc_format(1e15, ZF_ISO, buf, sizeof buf);
    CHECK(strcmp(buf, "1000000000000000") == 0);
    zcalc_format(1e16, ZF_ISO, buf, sizeof buf);
    CHECK(strcmp(buf, "10000000000000000") == 0);
    zcalc_format(1e15, ZF_PTBR, buf, sizeof buf);
    CHECK(strcmp(buf, "1.000.000.000.000.000") == 0);
    CHECK(ev("10^15", 0, &v) == 0);
    zcalc_format(v, ZF_ISO, buf, sizeof buf);
    CHECK(strcmp(buf, "1000000000000000") == 0);
    CHECK(ev("1000000*1000000000", 0, &v) == 0);
    zcalc_format(v, ZF_ISO, buf, sizeof buf);
    CHECK(strcmp(buf, "1000000000000000") == 0);
    zcalc_format(1.0 / 3, ZF_ISO, buf, sizeof buf);
    CHECK(strcmp(buf, "0.3333333333") == 0);
    zcalc_format(1.0 / 3, ZF_PTBR, buf, sizeof buf);
    CHECK(strcmp(buf, "0,3333333333") == 0);

    zcalc_group_typing("1234", ZF_PTBR, buf, sizeof buf);
    CHECK(strcmp(buf, "1.234") == 0);
    zcalc_group_typing("-1234567,5", ZF_PTBR, buf, sizeof buf);
    CHECK(strcmp(buf, "-1.234.567,5") == 0);
    zcalc_group_typing("1234", ZF_ISO, buf, sizeof buf);
    CHECK(strcmp(buf, "1234") == 0);

    return 0;
}

int main(void)
{
    if (run() != 0) return 1;
    printf("test_zcalc: %d checagens ok\n", n_ok);
    return 0;
}
