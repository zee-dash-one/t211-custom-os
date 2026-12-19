/* zpin: veja zpin.h. Gravacao atomica: <nome>.tmp criado com O_EXCL 0600, fsync, rename, fsync do diretorio. */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include "zpin.h"

#ifndef CLOCK_BOOTTIME
#define CLOCK_BOOTTIME 7
#endif

#define ITER_NEW   20000u      /* iteracoes ao gravar */
#define ITER_MIN   10000u      /* abaixo disso o arquivo e ruim (downgrade) */
#define ITER_MAX   1000000u    /* acima disso o arquivo e ruim (DoS na checagem) */
#define MAXFAILS   5
#define LOCK_MS    30000LL
#define PIN_MIN    4
#define PIN_MAX    12
#define SALT_LEN   16
#define PATH_CAP   240

static char dir_path[PATH_CAP] = "/etc/zterm";
static int fault_write, fault_clear;          /* so testes: falha ao gravar / ao zerar o contador */
static int fault_pin_n, fault_pin_ret, pin_calls;   /* so testes: a n-esima leitura do PIN devolve ret */
static long long (*clock_fn)(void);
static const char *(*boot_fn)(void);

static long long clock_default(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_BOOTTIME, &ts) != 0) return 0;
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static const char *boot_default(void)
{
    static char b[64];
    FILE *f = fopen("/proc/sys/kernel/random/boot_id", "r");
    size_t i, n;
    if (!f) return "nobootid";
    n = fread(b, 1, sizeof b - 1, f);
    fclose(f);
    b[n] = 0;
    for (i = 0; i < n; i++) if (b[i] == '\n') b[i] = 0;
    return b[0] ? b : "nobootid";
}

static long long now_ms(void) { return clock_fn ? clock_fn() : clock_default(); }
static const char *boot_now(void) { return boot_fn ? boot_fn() : boot_default(); }

int zpin_init(const char *dir)
{
    size_t n = dir ? strlen(dir) : 0;
    if (!dir) { strcpy(dir_path, "/etc/zterm"); return 0; }
    if (n == 0 || n > PATH_CAP - 24) return -1;
    memcpy(dir_path, dir, n + 1);
    return 0;
}

void zpin_test_pin_fault(int n, int ret)
{
    fault_pin_n = n;
    fault_pin_ret = ret;
    pin_calls = 0;
}

void zpin_test_faults(int write_fail, int clear_fail)
{
    fault_write = write_fail;
    fault_clear = clear_fail;
}

void zpin_hooks(long long (*clk)(void), const char *(*bid)(void))
{
    clock_fn = clk;
    boot_fn = bid;
}

/* ---- SHA-256 ---- */
static const uint32_t K[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};

static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void compress(uint32_t h[8], const unsigned char *b)
{
    uint32_t w[64], a, bb, c, d, e, f, g, hh, t1, t2;
    int i;
    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)b[4*i] << 24) | ((uint32_t)b[4*i+1] << 16) | ((uint32_t)b[4*i+2] << 8) | b[4*i+3];
    for (i = 16; i < 64; i++) {
        uint32_t s0 = rotr(w[i-15], 7) ^ rotr(w[i-15], 18) ^ (w[i-15] >> 3);
        uint32_t s1 = rotr(w[i-2], 17) ^ rotr(w[i-2], 19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    a = h[0]; bb = h[1]; c = h[2]; d = h[3]; e = h[4]; f = h[5]; g = h[6]; hh = h[7];
    for (i = 0; i < 64; i++) {
        uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t S0, maj;
        t1 = hh + S1 + ch + K[i] + w[i];
        S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        maj = (a & bb) ^ (a & c) ^ (bb & c);
        t2 = S0 + maj;
        hh = g; g = f; f = e; e = d + t1;
        d = c; c = bb; bb = a; a = t1 + t2;
    }
    h[0] += a; h[1] += bb; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

void zpin_sha256(const unsigned char *data, size_t n, unsigned char out[32])
{
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    unsigned char blk[64];
    uint64_t bits = (uint64_t)n * 8;
    size_t off = 0, rem;
    int i;
    while (n - off >= 64) { compress(h, data + off); off += 64; }
    rem = n - off;
    memset(blk, 0, sizeof blk);
    memcpy(blk, data + off, rem);
    blk[rem] = 0x80;
    if (rem >= 56) { compress(h, blk); memset(blk, 0, sizeof blk); }
    for (i = 0; i < 8; i++) blk[56 + i] = (unsigned char)(bits >> (56 - 8 * i));
    compress(h, blk);
    for (i = 0; i < 8; i++) {
        out[4*i]   = (unsigned char)(h[i] >> 24);
        out[4*i+1] = (unsigned char)(h[i] >> 16);
        out[4*i+2] = (unsigned char)(h[i] >> 8);
        out[4*i+3] = (unsigned char)h[i];
    }
}

static void wipe(void *p, size_t n) { volatile unsigned char *q = p; while (n--) *q++ = 0; }

/* hash = SHA256(salt||pin), depois iter-1 vezes SHA256(hash||salt) */
static void pin_hash(const unsigned char *salt, const char *pin, size_t plen, unsigned iter, unsigned char out[32])
{
    unsigned char buf[SALT_LEN + PIN_MAX];
    unsigned char t[32 + SALT_LEN];
    unsigned i;
    memcpy(buf, salt, SALT_LEN);
    memcpy(buf + SALT_LEN, pin, plen);
    zpin_sha256(buf, SALT_LEN + plen, out);
    for (i = 1; i < iter; i++) {
        memcpy(t, out, 32);
        memcpy(t + 32, salt, SALT_LEN);
        zpin_sha256(t, sizeof t, out);
    }
    wipe(buf, sizeof buf);
    wipe(t, sizeof t);
}

/* ---- util ---- */

static int ct_eq(const unsigned char *a, const unsigned char *b, size_t n)
{
    unsigned char acc = 0;
    size_t i;
    for (i = 0; i < n; i++) acc |= (unsigned char)(a[i] ^ b[i]);
    return acc == 0;
}

static int valid_pin(const char *pin)
{
    size_t i, n = 0;
    if (!pin) return 0;
    for (i = 0; pin[i]; i++) {
        if (i >= PIN_MAX) return 0;
        if (pin[i] < '0' || pin[i] > '9') return 0;
        n++;
    }
    return n >= PIN_MIN;
}

static int mkpath(char *out, size_t cap, const char *name)
{
    int r = snprintf(out, cap, "%s/%s", dir_path, name);
    return (r < 0 || (size_t)r >= cap) ? -1 : 0;
}

static int read_all(const char *path, char *buf, size_t cap, size_t *len)
{
    int fd = open(path, O_RDONLY);
    size_t n = 0;
    if (fd < 0) return errno == ENOENT ? 1 : 3;
    while (n < cap) {
        ssize_t r = read(fd, buf + n, cap - n);
        if (r < 0) { if (errno == EINTR) continue; close(fd); return 3; }
        if (r == 0) break;
        n += (size_t)r;
    }
    close(fd);
    *len = n;
    return 0;
}

/* grava path via <name>.tmp; 0 ok; nada fica para tras em erro */
static int write_atomic(const char *name, const char *data, size_t len)
{
    char fin[PATH_CAP + 16], tmp[PATH_CAP + 16];
    int fd, dfd;
    size_t off = 0;
    if (mkpath(fin, sizeof fin, name) || snprintf(tmp, sizeof tmp, "%s.tmp", fin) >= (int)sizeof tmp) return -1;
    if (fault_write) return -1;
    unlink(tmp);
    fd = open(tmp, O_CREAT | O_EXCL | O_WRONLY, 0600);
    if (fd < 0) return -1;
    if (fchmod(fd, 0600) != 0) goto fail;
    while (off < len) {
        ssize_t w = write(fd, data + off, len - off);
        if (w < 0) { if (errno == EINTR) continue; goto fail; }
        off += (size_t)w;
    }
    if (fsync(fd) != 0) goto fail;
    if (close(fd) != 0) { unlink(tmp); return -1; }
    if (rename(tmp, fin) != 0) { unlink(tmp); return -1; }
    dfd = open(dir_path, O_RDONLY);
    if (dfd >= 0) { fsync(dfd); close(dfd); }
    return 0;
fail:
    close(fd);
    unlink(tmp);
    return -1;
}

/* ---- arquivo do PIN: "ZPIN1 <iter> <salt 32 hex> <hash 64 hex>\n" ---- */
struct pinrec { unsigned iter; unsigned char salt[SALT_LEN]; unsigned char hash[32]; };

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static int parse_hex(const char *p, size_t n, unsigned char *out)
{
    size_t i;
    for (i = 0; i < n; i++) {
        int v = hexval(p[i]);
        if (v < 0) return -1;
        if (i % 2 == 0) out[i/2] = (unsigned char)(v << 4);
        else out[i/2] |= (unsigned char)v;
    }
    return 0;
}

/* le um inteiro decimal de no maximo maxd digitos; devolve ponteiro depois dos digitos ou NULL */
static const char *parse_dec(const char *p, int maxd, long long *v)
{
    long long r = 0;
    int nd = 0;
    while (*p >= '0' && *p <= '9') {
        if (++nd > maxd) return NULL;
        r = r * 10 + (*p - '0');
        p++;
    }
    if (nd == 0) return NULL;
    *v = r;
    return p;
}


/* 0 ok (formato valido); 1 ausente; 2 ruim (formato, versao, faixa de iteracoes); 3 erro de leitura (open/read, nao ENOENT) */
static int pin_load(struct pinrec *R)
{
    char buf[160];
    size_t len = 0;
    const char *p;
    long long it;
    char path[PATH_CAP + 16];
    int r;
    if (fault_pin_n && ++pin_calls == fault_pin_n) return fault_pin_ret;
    if (mkpath(path, sizeof path, "pin")) return 3;
    r = read_all(path, buf, sizeof buf - 1, &len);
    if (r == 1) return 1;
    if (r != 0) return 3;
    buf[len] = 0;
    /* linha exata: "ZPIN1 <iter> <32 hex> <64 hex>\n" e nada depois */
    if (len < 7 || memcmp(buf, "ZPIN1 ", 6) != 0) return 2;
    p = buf + 6;
    p = parse_dec(p, 7, &it);
    if (!p || *p != ' ' || it < ITER_MIN || it > ITER_MAX) return 2;
    R->iter = (unsigned)it;
    p++;
    if ((size_t)(p - buf) + 32 + 1 + 64 + 1 != len) return 2;
    if (parse_hex(p, 32, R->salt)) return 2;
    p += 32;
    if (*p != ' ') return 2;
    p++;
    if (parse_hex(p, 64, R->hash)) return 2;
    p += 64;
    if (*p != '\n' || (size_t)(p + 1 - buf) != len) return 2;
    return 0;
}

/* ---- arquivo de bloqueio: "ZLOCK1 <falhas 0..5> <ate_ms> <boot>\n" ---- */
struct lockrec { int fails; long long until; char boot[64]; };

/* 0 ok; 1 ausente; 2 ruim */
static int lock_read(struct lockrec *L)
{
    char buf[160];
    size_t len = 0, bl;
    const char *p;
    long long f, u;
    char path[PATH_CAP + 16];
    int r;
    if (mkpath(path, sizeof path, "pin.lock")) return 2;
    r = read_all(path, buf, sizeof buf - 1, &len);
    if (r == 1) return 1;
    if (r != 0) return 2;
    buf[len] = 0;
    if (len < 8 || memcmp(buf, "ZLOCK1 ", 7) != 0) return 2;
    p = parse_dec(buf + 7, 1, &f);
    if (!p || *p != ' ' || f > MAXFAILS) return 2;
    p++;
    p = parse_dec(p, 15, &u);
    if (!p || *p != ' ') return 2;
    p++;
    bl = 0;
    while (p[bl] && p[bl] != '\n') {
        char c = p[bl];
        if (c <= ' ' || c >= 127) return 2;   /* boot id: caracteres imprimíveis sem espaco */
        bl++;
    }
    if (bl == 0 || bl >= sizeof L->boot || p[bl] != '\n' || (size_t)(p + bl + 1 - buf) != len) return 2;
    L->fails = (int)f;
    L->until = u;
    memcpy(L->boot, p, bl);
    L->boot[bl] = 0;
    return 0;
}

static int lock_write(const struct lockrec *L)
{
    char buf[160];
    int n = snprintf(buf, sizeof buf, "ZLOCK1 %d %lld %s\n", L->fails, L->until, L->boot);
    if (n < 0 || (size_t)n >= sizeof buf) return -1;
    return write_atomic("pin.lock", buf, (size_t)n);
}

static int lock_clear(void)
{
    char path[PATH_CAP + 16];
    if (fault_clear) return -1;
    if (mkpath(path, sizeof path, "pin.lock")) return -1;
    if (unlink(path) == 0 || errno == ENOENT) return 0;
    return -1;
}

/* Bloqueio: 1 = bloqueado (left_ms preenchido); 0 = livre. Corrige o arquivo quando preciso. */
static int lock_refresh(long long *left_ms)
{
    struct lockrec L;
    long long now = now_ms();
    const char *bid = boot_now();
    int r = lock_read(&L);
    *left_ms = 0;
    if (r == 1) return 0;
    if (r == 2) {                              /* corrompido: bloqueia 30 s (fecha) */
        L.fails = MAXFAILS;
        L.until = now + LOCK_MS;
        strncpy(L.boot, bid, sizeof L.boot - 1);
        L.boot[sizeof L.boot - 1] = 0;
        lock_write(&L);
        *left_ms = LOCK_MS;
        return 1;
    }
    if (strcmp(L.boot, bid) != 0) {            /* outro boot: o relogio nao e comparavel */
        if (L.fails >= MAXFAILS) L.until = now + LOCK_MS;
        strncpy(L.boot, bid, sizeof L.boot - 1);
        L.boot[sizeof L.boot - 1] = 0;
        lock_write(&L);
    }
    if (L.until > now + LOCK_MS) {             /* valor absurdo: encurta para 30 s */
        L.until = now + LOCK_MS;
        lock_write(&L);
    }
    if (L.fails >= MAXFAILS) {
        if (L.until > now) { *left_ms = L.until - now; return 1; }
        lock_clear();                          /* expirou: contador volta a zero */
    }
    return 0;
}

static int lock_fails(void)
{
    struct lockrec L;
    if (lock_read(&L) != 0) return 0;
    return L.fails;
}

int zpin_state(void)
{
    struct pinrec R;
    long long left = 0;
    int p = pin_load(&R);
    wipe(&R, sizeof R);
    if (p == 1) return 1;
    if (p == 2) return 2;
    if (p == 3) return 4;
    return lock_refresh(&left) ? 3 : 0;
}

int zpin_fails(void)
{
    return lock_fails();
}

int zpin_lock_left(void)
{
    struct pinrec R;
    long long left = 0;
    int p = pin_load(&R);
    wipe(&R, sizeof R);
    if (p != 0) return 0;
    if (!lock_refresh(&left)) return 0;
    return (int)((left + 999) / 1000);
}

int zpin_check(const char *pin)
{
    struct pinrec R;
    struct lockrec L;
    unsigned char h[32];
    int st, ok, fails;
    int p;

    st = zpin_state();
    if (st) return st;
    p = pin_load(&R);
    if (p == 3) { wipe(&R, sizeof R); return 4; }     /* erro de leitura: nunca corrompido */
    if (p == 1) { wipe(&R, sizeof R); return 1; }     /* sumiu entre as leituras: ausente */
    if (p != 0) { wipe(&R, sizeof R); return 2; }
    /* sem escrita no diretorio o contador nao persiste: nunca abre, nem o PIN certo (fecha) */
    if (access(dir_path, W_OK) != 0) { wipe(&R, sizeof R); return -2; }
    ok = valid_pin(pin);
    if (ok) {
        pin_hash(R.salt, pin, strlen(pin), R.iter, h);
        ok = ct_eq(h, R.hash, 32);
        wipe(h, sizeof h);
    }
    wipe(&R, sizeof R);
    if (ok) {
        if (lock_clear() != 0) return -2;      /* nao conseguiu zerar o contador: nao abre */
        return 0;
    }
    /* errado: conta e grava antes de responder, para o erro nao sumir se o processo morrer */
    fails = lock_fails() + 1;
    memset(&L, 0, sizeof L);
    L.fails = fails;
    L.until = fails >= MAXFAILS ? now_ms() + LOCK_MS : 0;
    strncpy(L.boot, boot_now(), sizeof L.boot - 1);
    if (lock_write(&L) != 0) return -2;        /* sem gravar o erro: nao conta, nao abre */
    return -1;
}

int zpin_set(const char *pin)
{
    unsigned char out[32];
    char line[160];
    int n, i;
    unsigned char rnd[SALT_LEN];
    int fd;
    size_t off = 0;

    if (!valid_pin(pin)) return -1;
    fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) return -1;
    for (off = 0; off < SALT_LEN;) {
        ssize_t r = read(fd, rnd + off, SALT_LEN - off);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) { close(fd); wipe(rnd, sizeof rnd); return -1; }
        off += (size_t)r;
    }
    close(fd);
    pin_hash(rnd, pin, strlen(pin), ITER_NEW, out);
    n = snprintf(line, sizeof line, "ZPIN1 %u ", ITER_NEW);
    for (i = 0; i < SALT_LEN; i++) n += sprintf(line + n, "%02x", rnd[i]);
    line[n++] = ' ';
    for (i = 0; i < 32; i++) n += sprintf(line + n, "%02x", out[i]);
    line[n++] = '\n';
    line[n] = 0;
    if (write_atomic("pin", line, (size_t)n) != 0) {
        wipe(out, sizeof out); wipe(rnd, sizeof rnd); wipe(line, sizeof line);
        return -1;
    }
    lock_clear();
    wipe(out, sizeof out); wipe(rnd, sizeof rnd); wipe(line, sizeof line);
    return 0;
}

int zpin_fim_gate(int trocar, int r)
{
    if (!trocar)
        return r == ZG_OK ? -1 : 1;
    return r;
}
