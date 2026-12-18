/* Teste de host do ztrava (Ruling 38): travar_min so inteiro 0..120 (resto = 5), prazo com relogio de
 * 64 bits, so toque real conta como atividade e estado do PIN com o shell vivo falha fechado. */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "ztrava.h"

static int fails_n = 0, checks_n = 0;
#define CHECK(c) do { checks_n++; if (!(c)) { fails_n++; fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static char dir[256];

static int conf_com(const char *txt)
{
    char p[300];
    FILE *f;
    snprintf(p, sizeof p, "%s/zterm.conf", dir);
    f = fopen(p, "w");
    if (!f) return -99;
    fputs(txt, f);
    fclose(f);
    return ztrava_conf_load(p);
}

static void test_min_de(void)
{
    CHECK(ztrava_min_de("0") == 0);
    CHECK(ztrava_min_de("1") == 1);
    CHECK(ztrava_min_de("5") == 5);
    CHECK(ztrava_min_de("7") == 7);
    CHECK(ztrava_min_de("119") == 119);
    CHECK(ztrava_min_de("120") == 120);
    CHECK(ztrava_min_de("007") == 7);
    CHECK(ztrava_min_de("121") == 5);
    CHECK(ztrava_min_de("999") == 5);
    CHECK(ztrava_min_de("1000") == 5);
    CHECK(ztrava_min_de("0120") == 5);          /* 4 digitos: fora */
    CHECK(ztrava_min_de("99999999999999999999") == 5);
    CHECK(ztrava_min_de("") == 5);
    CHECK(ztrava_min_de(NULL) == 5);
    CHECK(ztrava_min_de("-1") == 5);
    CHECK(ztrava_min_de("+3") == 5);
    CHECK(ztrava_min_de("3x") == 5);
    CHECK(ztrava_min_de("x3") == 5);
    CHECK(ztrava_min_de("1:") == 5);
    CHECK(ztrava_min_de("/") == 5);
    CHECK(ztrava_min_de("3 ") == 5);
    CHECK(ztrava_min_de("3 // dez") == 5);
    CHECK(ztrava_min_de("2.5") == 5);
    CHECK(ztrava_min_de("1e2") == 5);
    CHECK(ztrava_min_de("0x10") == 5);
}

static void test_conf(void)
{
    char p[300];
    snprintf(p, sizeof p, "%s/nao_existe.conf", dir);
    CHECK(ztrava_conf_load(p) == 5);
    CHECK(ztrava_conf_load(NULL) == 5);
    CHECK(conf_com("vibrar=1\nnumfmt=iso\n") == 5);
    CHECK(conf_com("travar_min=10\n") == 10);
    CHECK(conf_com("// travar_min=10\nvibrar=0\n") == 5);
    CHECK(conf_com("# travar_min=10\n") == 5);
    CHECK(conf_com("  travar_min = 0  \n") == 0);
    CHECK(conf_com("travar_min=0") == 0);         /* sem \n no fim */
    CHECK(conf_com("travar_min=3\ntravar_min=8\n") == 8);    /* a ultima vale */
    CHECK(conf_com("travar_min=8\ntravar_min=abc\n") == 5);  /* a ultima vale, mesmo invalida */
    CHECK(conf_com("travar_min=121\n") == 5);
    CHECK(conf_com("travar_min=\n") == 5);
    CHECK(conf_com("travar_minutos=9\n") == 5);
    CHECK(conf_com("xtravar_min=9\n") == 5);
    CHECK(conf_com("travar_min=1\r\n") == 1);
}

static void test_vence(void)
{
    long long base = 5000000000LL;               /* > 2^32 ms: o long de 32 bits ja teria voltado */
    CHECK(ztrava_vence(base, base, 5) == 0);
    CHECK(ztrava_vence(base + 299999, base, 5) == 0);
    CHECK(ztrava_vence(base + 300000, base, 5) == 1);
    CHECK(ztrava_vence(base + 300001, base, 5) == 1);
    CHECK(ztrava_vence(base + 59999, base, 1) == 0);
    CHECK(ztrava_vence(base + 60000, base, 1) == 1);
    CHECK(ztrava_vence(base + 7199999, base, 120) == 0);
    CHECK(ztrava_vence(base + 7200000, base, 120) == 1);
    CHECK(ztrava_vence(base + 1000000000LL, base, 0) == 0);   /* 0 desliga */
    CHECK(ztrava_vence(base + 1000000000LL, base, -3) == 0);
    CHECK(ztrava_vence(base - 1, base, 5) == 1);              /* relogio para tras: trava */
    CHECK(ztrava_vence(base - 1, base, 0) == 0);              /* desligada continua desligada */
    CHECK(ztrava_vence(1000, 0, 5) == 0);
}

static void test_atividade(void)
{
    CHECK(ztrava_atividade(0, 1) == 1);      /* dedo na tela (descida, movimento, parado) */
    CHECK(ztrava_atividade(0, 0) == 1);      /* soltou */
    CHECK(ztrava_atividade(0, -1) == 0);     /* tique de tempo */
    CHECK(ztrava_atividade(1, 1) == 0);      /* so o pty pronto (saida do shell) */
    CHECK(ztrava_atividade(1, -1) == 0);
    CHECK(ztrava_atividade(-1, 1) == 0);     /* erro de leitura */
}

static void test_estado(void)
{
    CHECK(ztrava_estado(0) == ZT_SEGUE);
    CHECK(ztrava_estado(3) == ZT_SEGUE);
    CHECK(ztrava_estado(1) == ZT_FECHA);     /* PIN apagado */
    CHECK(ztrava_estado(2) == ZT_FECHA);     /* PIN corrompido */
    CHECK(ztrava_estado(-1) == ZT_FECHA);
    CHECK(ztrava_estado(-2) == ZT_FECHA);
    CHECK(ztrava_estado(4) == ZT_FECHA);
    CHECK(ZT_SEGUE != ZT_FECHA);
}

static void test_agora(void)
{
    long long a = ztrava_agora_ms(), b;
    usleep(20000);
    b = ztrava_agora_ms();
    CHECK(a > 0);
    CHECK(b - a >= 15 && b - a < 2000);
}

int main(void)
{
    char tmpl[] = "/tmp/ztrava_test_XXXXXX";
    char *d = mkdtemp(tmpl), p[300];
    if (!d) { perror("mkdtemp"); return 1; }
    snprintf(dir, sizeof dir, "%s", d);
    test_min_de();
    test_conf();
    test_vence();
    test_atividade();
    test_estado();
    test_agora();
    snprintf(p, sizeof p, "%s/zterm.conf", dir);
    unlink(p);
    rmdir(dir);
    if (fails_n) { fprintf(stderr, "test_ztrava: %d de %d falharam\n", fails_n, checks_n); return 1; }
    printf("test_ztrava: %d checagens ok\n", checks_n);
    return 0;
}
