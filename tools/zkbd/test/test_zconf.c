/* Teste de host do zconf_set: grava uma chave de zterm.conf preservando o resto (comentarios, linhas
 * desconhecidas, sem \n no fim), so aceita chave e valor literais, e mantem o modo do arquivo. */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "zconf.h"

static int fails_n = 0;
#define CHECK(c) do { if (!(c)) { fails_n++; fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static char dir[256];

static void setup(void)
{
    char tmpl[] = "/tmp/zconf_test_XXXXXX";
    char *d = mkdtemp(tmpl);
    if (!d) { perror("mkdtemp"); exit(1); }
    snprintf(dir, sizeof dir, "%s", d);
}

static void path_of(char *p, size_t n, const char *name) { snprintf(p, n, "%s/%s", dir, name); }

static int write_file(const char *p, const char *s)
{
    FILE *f = fopen(p, "w");
    if (!f) return 0;
    fputs(s, f);
    return fclose(f) == 0;
}

static int read_all(const char *p, char *b, size_t n)
{
    FILE *f = fopen(p, "r");
    size_t k;
    if (!f) return 0;
    k = fread(b, 1, n - 1, f);
    b[k] = 0;
    fclose(f);
    return 1;
}

static void test_absent_creates(void)
{
    char p[300], b[512];
    path_of(p, sizeof p, "novo.conf");
    CHECK(zconf_set(p, "vibrar", "0") == 0);
    CHECK(read_all(p, b, sizeof b) && strcmp(b, "vibrar=0\n") == 0);
}

static void test_keeps_other_lines(void)
{
    char p[300], b[512];
    path_of(p, sizeof p, "keep.conf");
    CHECK(write_file(p, "// do Hil\n# x\nfoo=bar\nnumfmt=ptbr\nvibrar=1\n"));
    CHECK(zconf_set(p, "vibrar", "0") == 0);
    CHECK(read_all(p, b, sizeof b) && strcmp(b, "// do Hil\n# x\nfoo=bar\nnumfmt=ptbr\nvibrar=0\n") == 0);
    CHECK(zconf_set(p, "numfmt", "iso") == 0);
    CHECK(read_all(p, b, sizeof b) && strcmp(b, "// do Hil\n# x\nfoo=bar\nnumfmt=iso\nvibrar=0\n") == 0);
}

static void test_appends_missing_key(void)
{
    char p[300], b[512];
    path_of(p, sizeof p, "app.conf");
    CHECK(write_file(p, "numfmt=iso"));                       /* sem \n no fim */
    CHECK(zconf_set(p, "vibrar", "1") == 0);
    CHECK(read_all(p, b, sizeof b) && strcmp(b, "numfmt=iso\nvibrar=1\n") == 0);
}

static void test_rejects_non_literal(void)
{
    char p[300], b[512];
    path_of(p, sizeof p, "lit.conf");
    CHECK(write_file(p, "vibrar=1\n"));
    CHECK(zconf_set(p, "vibrar", "1\nx=y") == -1);
    CHECK(zconf_set(p, "vibrar", "a b") == -1);
    CHECK(zconf_set(p, "vibrar", "") == -1);
    CHECK(zconf_set(p, "a=b", "1") == -1);
    CHECK(zconf_set(p, "", "1") == -1);
    CHECK(read_all(p, b, sizeof b) && strcmp(b, "vibrar=1\n") == 0);   /* arquivo nao mexido */
}

static void test_keeps_mode(void)
{
    char p[300], b[64];
    struct stat st;
    path_of(p, sizeof p, "modo.conf");
    CHECK(write_file(p, "vibrar=1\n"));
    CHECK(chmod(p, 0600) == 0);
    CHECK(zconf_set(p, "vibrar", "0") == 0);
    CHECK(stat(p, &st) == 0 && (st.st_mode & 0777) == 0600);
    (void)b;
}

static void test_unwritable_dir_fails(void)
{
    char p[300];
    snprintf(p, sizeof p, "%s/nao/existe/zterm.conf", dir);
    CHECK(zconf_set(p, "vibrar", "1") == -1);
}

/* leitura: a ultima linha com a chave vale; comentario e linha grande ficam de fora */
static void test_get(void)
{
    char p[512], v[64], big[1200];
    path_of(p, sizeof p, "get.conf");
    CHECK(write_file(p, "# tela_ligada=1\ntela_ligada = 0\nfoo=bar\ntela_ligada=1 \n"));
    CHECK(zconf_get(p, "tela_ligada", v, sizeof v) == 1 && strcmp(v, "1") == 0);
    CHECK(zconf_get(p, "foo", v, sizeof v) == 1 && strcmp(v, "bar") == 0);
    CHECK(zconf_get(p, "nada", v, sizeof v) == 0 && v[0] == 0);
    memset(big, 'x', sizeof big);
    memcpy(big, "foo=", 4);
    big[sizeof big - 2] = '\n';
    big[sizeof big - 1] = 0;
    CHECK(write_file(p, big));
    CHECK(zconf_get(p, "foo", v, sizeof v) == 0);          /* linha maior que ZCONF_LINE: ignorada inteira */
    CHECK(write_file(p, "foo=abcdefghij\n"));
    CHECK(zconf_get(p, "foo", v, 4) == 0);                 /* valor nao cabe: como ausente */
    path_of(p, sizeof p, "nao_existe.conf");
    CHECK(zconf_get(p, "foo", v, sizeof v) == 0);
}

int main(void)
{
    setup();
    test_absent_creates();
    test_keeps_other_lines();
    test_appends_missing_key();
    test_rejects_non_literal();
    test_keeps_mode();
    test_unwritable_dir_fails();
    test_get();
    if (fails_n) { fprintf(stderr, "test_zconf: %d falha(s)\n", fails_n); return 1; }
    printf("test_zconf ok\n");
    return 0;
}
