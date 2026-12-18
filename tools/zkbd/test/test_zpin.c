/* Teste de host do zpin (ASan/UBSan). PIN de teste "4711" so existe aqui. Relogio e boot falsos. */
#define _DEFAULT_SOURCE
#include <dirent.h>
#include <errno.h>
#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "zpin.h"

static int fails_n = 0;
#define CHECK(c) do { if (!(c)) { fails_n++; fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static long long fake_now = 1000000;
static const char *fake_boot = "boot-a";
static long long clk(void) { return fake_now; }
static const char *bid(void) { return fake_boot; }

static char dir[256];

static void setup(void)
{
    char tmpl[] = "/tmp/zpin_test_XXXXXX";
    char *d = mkdtemp(tmpl);
    if (!d) { perror("mkdtemp"); exit(1); }
    snprintf(dir, sizeof dir, "%s", d);
    fake_now = 1000000;
    fake_boot = "boot-a";
    zpin_hooks(clk, bid);
    zpin_init(dir);
}

static void wipe_dir(void)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char p[600];
    if (!d) return;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        unlink(p);
    }
    closedir(d);
    rmdir(dir);
}

static void put(const char *name, const char *content)
{
    char p[600];
    FILE *f;
    snprintf(p, sizeof p, "%s/%s", dir, name);
    f = fopen(p, "wb");
    if (!f) { perror("fopen"); exit(1); }
    fwrite(content, 1, strlen(content), f);
    fclose(f);
}

static int count_entries(void)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int n = 0;
    if (!d) return -1;
    while ((e = readdir(d))) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++;
    closedir(d);
    return n;
}

static void test_sha256(void)
{
    unsigned char o[32];
    static const unsigned char abc_want[32] = {
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
    static const unsigned char empty_want[32] = {
        0xe3,0xb0,0xc4,0x42,0x98,0xfc,0x1c,0x14,0x9a,0xfb,0xf4,0xc8,0x99,0x6f,0xb9,0x24,
        0x27,0xae,0x41,0xe4,0x64,0x9b,0x93,0x4c,0xa4,0x95,0x99,0x1b,0x78,0x52,0xb8,0x55};
    static const unsigned char two_want[32] = {
        0x24,0x8d,0x6a,0x61,0xd2,0x06,0x38,0xb8,0xe5,0xc0,0x26,0x93,0x0c,0x3e,0x60,0x39,
        0xa3,0x3c,0xe4,0x59,0x64,0xff,0x21,0x67,0xf6,0xec,0xed,0xd4,0x19,0xdb,0x06,0xc1};
    const char *two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    const char *abc = "abc";
    zpin_sha256((const unsigned char *)"", 0, o);
    CHECK(memcmp(o, empty_want, 32) == 0);
    zpin_sha256((const unsigned char *)abc, 3, o);
    CHECK(memcmp(o, abc_want, 32) == 0);
    zpin_sha256((const unsigned char *)two, strlen(two), o);
    CHECK(memcmp(o, two_want, 32) == 0);
}

static void test_no_file(void)
{
    setup();
    CHECK(zpin_state() == 1);
    CHECK(zpin_check("4711") == 1);
    wipe_dir();
}

static void test_set_and_check(void)
{
    setup();
    CHECK(zpin_set("4711") == 0);
    CHECK(zpin_state() == 0);
    CHECK(zpin_check("4711") == 0);
    CHECK(zpin_check("4712") == -1);
    CHECK(zpin_check("4711") == 0);
    CHECK(zpin_state() == 0);
    wipe_dir();
}

static void test_garbage_is_state2(void)
{
    static const char *bad[] = {
        "",
        "ZPIN1",
        "ZPIN1 20000 ",
        "ZPIN2 20000 00112233445566778899aabbccddeeff 0000000000000000000000000000000000000000000000000000000000000000\n",
        "ZPIN1 20000 zz112233445566778899aabbccddeeff 0000000000000000000000000000000000000000000000000000000000000000\n",
        "ZPIN1 5 00112233445566778899aabbccddeeff 0000000000000000000000000000000000000000000000000000000000000000\n",
        "ZPIN1 20000 00112233445566778899aabbccddeeff 00\n",
        "ZPIN1 20000 00112233445566778899aabbccddeeff 0000000000000000000000000000000000000000000000000000000000000000\nlixo\n",
        "ZPIN1 20000 00112233445566778899aabbccddeeff 0000000000000000000000000000000000000000000000000000000000000000",
        "4711\n",
        "ZPIN1 99999999999999999999 00112233445566778899aabbccddeeff 0000000000000000000000000000000000000000000000000000000000000000\n",
    };
    size_t i;
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        setup();
        put("pin", bad[i]);
        CHECK(zpin_state() == 2);
        CHECK(zpin_check("4711") == 2);
        CHECK(zpin_check("0000") == 2);
        wipe_dir();
    }
}

static void test_wrong_then_lock(void)
{
    int i;
    setup();
    CHECK(zpin_set("4711") == 0);
    for (i = 0; i < 4; i++) CHECK(zpin_check("0000") == -1);
    CHECK(zpin_state() == 0);
    CHECK(zpin_check("0000") == -1);       /* 5 erradas */
    CHECK(zpin_state() == 3);
    CHECK(zpin_lock_left() == 30);
    CHECK(zpin_check("4711") == 3);        /* certo, mas bloqueado: nada e comparado */
    fake_now += 29999;
    CHECK(zpin_state() == 3);
    CHECK(zpin_check("4711") == 3);
    fake_now += 1;
    CHECK(zpin_state() == 0);
    CHECK(zpin_check("4711") == 0);        /* contador volta a zero com acerto */
    CHECK(zpin_check("0000") == -1);
    CHECK(zpin_state() == 0);
    wipe_dir();
}

static void test_counter_persists(void)
{
    setup();
    CHECK(zpin_set("4711") == 0);
    CHECK(zpin_check("0000") == -1);
    CHECK(zpin_check("0000") == -1);
    CHECK(zpin_check("0000") == -1);
    zpin_init(dir);                       /* "processo novo": so o arquivo guarda o estado */
    CHECK(zpin_state() == 0);
    CHECK(zpin_check("0000") == -1);      /* 4a */
    zpin_init(dir);
    CHECK(zpin_state() == 0);
    CHECK(zpin_check("0000") == -1);      /* 5a: bloqueio */
    zpin_init(dir);
    CHECK(zpin_state() == 3);
    CHECK(zpin_check("4711") == 3);
    wipe_dir();
}

static void test_lock_corrupt_is_30s(void)
{
    setup();
    CHECK(zpin_set("4711") == 0);
    put("pin.lock", "lixo lixo\n");
    CHECK(zpin_state() == 3);
    CHECK(zpin_lock_left() == 30);
    CHECK(zpin_check("4711") == 3);
    fake_now += 30000;
    CHECK(zpin_state() == 0);
    CHECK(zpin_check("4711") == 0);
    wipe_dir();
}

static void test_reboot_relocks(void)
{
    int i;
    setup();
    CHECK(zpin_set("4711") == 0);
    for (i = 0; i < 5; i++) zpin_check("0000");
    CHECK(zpin_state() == 3);
    fake_boot = "boot-b";              /* reinicio: o relogio nao e comparavel, bloqueia 30 s de novo */
    fake_now = 5;
    CHECK(zpin_state() == 3);
    CHECK(zpin_lock_left() == 30);
    wipe_dir();
}

static void test_two_sets_differ_and_mode(void)
{
    char a[512], b[512];
    FILE *f;
    size_t na, nb;
    char p[600];
    struct stat st;
    setup();
    CHECK(zpin_set("4711") == 0);
    snprintf(p, sizeof p, "%s/pin", dir);
    f = fopen(p, "rb"); CHECK(f != NULL); na = f ? fread(a, 1, sizeof a - 1, f) : 0; if (f) fclose(f);
    CHECK(zpin_set("4711") == 0);
    f = fopen(p, "rb"); CHECK(f != NULL); nb = f ? fread(b, 1, sizeof b - 1, f) : 0; if (f) fclose(f);
    a[na] = 0; b[nb] = 0;
    CHECK(strcmp(a, b) != 0);             /* sal novo: arquivos diferentes */
    CHECK(stat(p, &st) == 0);
    CHECK((st.st_mode & 0777) == 0600);
    CHECK(count_entries() == 1);          /* so "pin": nada de .tmp sobrando */
    wipe_dir();
}

static void test_bad_pins_rejected(void)
{
    static const char *bad[] = {"", "1", "123", "1234567890123", "12a4", "abcd", "4711 ", " 4711", "-4711"};
    size_t i;
    char *big;
    setup();
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) CHECK(zpin_set(bad[i]) == -1);
    CHECK(zpin_set("123456789012") == 0);   /* 12 digitos: limite */
    CHECK(zpin_check("123456789012") == 0);
    CHECK(zpin_state() == 0);
    big = malloc(10001);
    CHECK(big != NULL);
    if (big) {
        memset(big, '1', 10000);
        big[10000] = 0;
        CHECK(zpin_set(big) == -1);
        CHECK(zpin_check(big) == -1);     /* conta como erro, sem overflow */
        free(big);
    }
    wipe_dir();
}

static void test_missing_dir_fails_closed(void)
{
    char nodir[600];
    snprintf(nodir, sizeof nodir, "%s/nao_existe", dir);
    setup();
    zpin_init(nodir);
    CHECK(zpin_state() == 1);
    CHECK(zpin_set("4711") == -1);        /* sem diretorio nao grava: nunca abre */
    CHECK(zpin_check("4711") == 1);
    zpin_init(dir);
    wipe_dir();
}

static void test_unwritable_fails_closed(void)
{
    setup();
    CHECK(zpin_set("4711") == 0);
    if (geteuid() == 0) { wipe_dir(); return; }   /* root ignora permissao: o teste nao se aplica */
    CHECK(chmod(dir, 0500) == 0);
    CHECK(zpin_check("0000") == -2);             /* sem escrita: erro, nunca conta de graca */
    CHECK(zpin_check("4711") == -2);             /* nem o PIN certo abre */
    CHECK(chmod(dir, 0700) == 0);
    wipe_dir();
}

static int file_has(const char *name, const char *needle)
{
    char p[600], b[1024];
    FILE *f;
    size_t n;
    snprintf(p, sizeof p, "%s/%s", dir, name);
    f = fopen(p, "rb");
    if (!f) return 0;
    n = fread(b, 1, sizeof b - 1, f);
    fclose(f);
    b[n] = 0;
    return strstr(b, needle) != NULL;
}

/* (a) contador nao grava: errado vira -2 e o certo tambem nao abre */
static void test_counter_write_fail(void)
{
    setup();
    CHECK(zpin_set("4711") == 0);
    zpin_test_faults(1, 1);
    CHECK(zpin_check("0000") == -2);
    CHECK(zpin_check("4711") == -2);
    zpin_test_faults(0, 0);
    CHECK(zpin_check("4711") == 0);
    wipe_dir();
}

/* (b) PIN certo, mas nao consegue zerar o contador: -2, nao abre */
static void test_clear_fail_no_open(void)
{
    setup();
    CHECK(zpin_set("4711") == 0);
    CHECK(zpin_check("0000") == -1);
    zpin_test_faults(0, 1);
    CHECK(zpin_check("4711") == -2);
    zpin_test_faults(0, 0);
    CHECK(zpin_check("4711") == 0);
    wipe_dir();
}

/* (c) zpin_set zera o contador de erros */
static void test_set_clears_counter(void)
{
    setup();
    CHECK(zpin_set("4711") == 0);
    CHECK(zpin_check("0000") == -1);
    CHECK(zpin_check("0000") == -1);
    CHECK(zpin_fails() == 2);
    CHECK(zpin_set("918273645091") == 0);
    CHECK(zpin_fails() == 0);
    CHECK(zpin_check("918273645091") == 0);
    wipe_dir();
}

/* (d) bloqueio expira em 30 s: o erro seguinte conta 1 de 5 (nao herda o bloqueio nem vira estado 2) */
static void test_expiry_counts_one(void)
{
    int i;
    setup();
    CHECK(zpin_set("4711") == 0);
    for (i = 0; i < 5; i++) zpin_check("0000");
    CHECK(zpin_state() == 3);
    fake_now += 30000;
    CHECK(zpin_check("0000") == -1);
    CHECK(zpin_fails() == 1);
    CHECK(zpin_state() == 0);
    CHECK(zpin_check("4711") == 0);
    wipe_dir();
}

/* (e) contagem de iteracoes absurda no arquivo: rejeitada na hora (estado 2), sem calcular */
static void test_iter_absurd(void)
{
    static const char *bad[] = {
        "ZPIN1 4000000000 00112233445566778899aabbccddeeff 0000000000000000000000000000000000000000000000000000000000000000\n",
        "ZPIN1 1000001 00112233445566778899aabbccddeeff 0000000000000000000000000000000000000000000000000000000000000000\n",
    };
    size_t i;
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        setup();
        put("pin", bad[i]);
        CHECK(zpin_state() == 2);
        CHECK(zpin_check("4711") == 2);
        wipe_dir();
    }
}

/* (f) o PIN em claro nao vai para pin nem pin.lock (nem com erros gravados) */
static void test_pin_not_in_files(void)
{
    setup();
    CHECK(zpin_set("918273645091") == 0);
    CHECK(zpin_check("918273645092") == -1);
    CHECK(zpin_check("918273645092") == -1);
    CHECK(file_has("pin.lock", "ZLOCK1"));
    CHECK(file_has("pin", "ZPIN1"));
    CHECK(!file_has("pin", "918273645091"));
    CHECK(!file_has("pin.lock", "918273645091"));
    CHECK(!file_has("pin", "918273645092"));
    CHECK(!file_has("pin.lock", "918273645092"));
    wipe_dir();
}

/* fim do gate (ruling 36/37): modo normal abre o pty so com r == ZG_OK; modo troca nunca abre o pty,
   sai com o proprio codigo (0 = trocado, ou o motivo da falha, que vai para o zcfg-run) */
static void test_fim_gate(void)
{
    CHECK(zpin_fim_gate(0, ZG_OK) == -1);                    /* abre o pty */
    CHECK(zpin_fim_gate(0, ZG_CANCEL) == 1);
    CHECK(zpin_fim_gate(0, ZG_OCIOSO) == 1);
    CHECK(zpin_fim_gate(0, ZG_GRAVAR) == 1);
    CHECK(zpin_fim_gate(0, ZG_SEMESCRITA) == 1);
    CHECK(zpin_fim_gate(1, ZG_OK) == ZG_OK);                 /* troca feita: sai 0, sem pty */
    CHECK(zpin_fim_gate(1, ZG_CANCEL) == ZG_CANCEL);
    CHECK(zpin_fim_gate(1, ZG_OCIOSO) == ZG_OCIOSO);
    CHECK(zpin_fim_gate(1, ZG_GRAVAR) == ZG_GRAVAR);
    CHECK(zpin_fim_gate(1, ZG_SEMESCRITA) == ZG_SEMESCRITA);
    for (int t = 0; t <= 1; t++)                             /* nenhum r abre o pty no modo troca */
        for (int r = 0; r <= 4; r++)
            CHECK(t == 0 || zpin_fim_gate(t, r) >= 0);
}

int main(void)
{
    test_sha256();
    test_no_file();
    test_set_and_check();
    test_garbage_is_state2();
    test_wrong_then_lock();
    test_counter_persists();
    test_lock_corrupt_is_30s();
    test_reboot_relocks();
    test_two_sets_differ_and_mode();
    test_bad_pins_rejected();
    test_missing_dir_fails_closed();
    test_unwritable_fails_closed();
    test_counter_write_fail();
    test_clear_fail_no_open();
    test_set_clears_counter();
    test_expiry_counts_one();
    test_iter_absurd();
    test_pin_not_in_files();
    test_fim_gate();
    if (fails_n) { fprintf(stderr, "test_zpin: %d falha(s)\n", fails_n); return 1; }
    printf("test_zpin ok\n");
    return 0;
}
