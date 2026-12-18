#include <stdio.h>
#include <string.h>
#include "zvar.h"

static int n_ok;

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #e); return 1; } n_ok++; } while (0)

static int run(const char *path)
{
    zvarrow r;

    CHECK(zvar_load(path) == 0);
    CHECK(zvar_load("/nao/existe/variants.conf") == -1);

    CHECK(zvar_lookup("e", &r) == 1);
    CHECK(r.nsp == 5 && strcmp(r.sp[0], "ⓔ") == 0 && strcmp(r.sp[4], "&") == 0);
    CHECK(r.nac == 9 && strcmp(r.ac[0], "é") == 0 && strcmp(r.ac[8], "ẹ") == 0);
    CHECK(r.nipa == 3 && strcmp(r.ipa[0], "ɛ") == 0 && strcmp(r.ipa[2], "ɜ") == 0);

    CHECK(zvar_lookup("b", &r) == 1);
    CHECK(r.nac == 0);

    CHECK(zvar_lookup("/", &r) == 1);
    CHECK(r.nsp == 3 && strcmp(r.sp[1], "|") == 0 && strcmp(r.sp[2], "÷") == 0);

    CHECK(zvar_lookup("=", &r) == 1);
    CHECK(r.nsp == 5 && strcmp(r.sp[0], "≠") == 0);

    CHECK(zvar_lookup("ç", &r) == 1);
    CHECK(r.nsp == 3 && r.nac == 0);

    CHECK(zvar_lookup("#", &r) == 1);
    CHECK(r.nsp == 2 && strcmp(r.sp[0], "№") == 0 && strcmp(r.sp[1], "♯") == 0);

    CHECK(zvar_lookup("pad:$", &r) == 1);
    CHECK(r.nsp == 8 && strcmp(r.sp[0], "€") == 0 && strcmp(r.sp[7], "₩") == 0);
    CHECK(r.nac == 8 && strcmp(r.ac[0], "₪") == 0 && strcmp(r.ac[7], "CHF") == 0);

    CHECK(zvar_lookup("pad:(", &r) == 1);
    CHECK(r.nsp == 5 && strcmp(r.sp[0], "<") == 0);

    CHECK(zvar_lookup("¤", &r) == 0);
    CHECK(zvar_lookup("1", &r) == 1 && r.nsp == 5);
    return 0;
}

static int run_comment(const char *path)
{
    zvarrow r;
    FILE *f = fopen(path, "w");

    if (!f)
        return 1;
    fputs("// k = a | | \n", f);
    fputs("k2 = b | | \n", f);
    fclose(f);
    CHECK(zvar_load(path) == 0);
    CHECK(zvar_lookup("// k", &r) == 0);
    CHECK(zvar_lookup("k2", &r) == 1 && strcmp(r.sp[0], "b") == 0);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "uso: %s variants.conf arquivo_tmp.conf\n", argv[0]);
        return 1;
    }
    if (run(argv[1]) != 0) return 1;
    if (run_comment(argv[2]) != 0) return 1;
    printf("test_zvar: %d checagens ok\n", n_ok);
    return 0;
}
