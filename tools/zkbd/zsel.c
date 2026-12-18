/* zsel: veja zsel.h. Sem alocacao dinamica; historico em memoria (5 x 4096) espelhado no arquivo. */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include "zsel.h"

/* ---- UTF-8 ---- */
int zsel_utf8_dec(const unsigned char *s, size_t n, uint32_t *cp)
{
    uint32_t v;
    int len, i;
    if (n == 0) return 0;
    if (s[0] < 0x80) { *cp = s[0]; return 1; }
    if (s[0] >= 0xC2 && s[0] <= 0xDF) { len = 2; v = s[0] & 0x1F; }
    else if (s[0] >= 0xE0 && s[0] <= 0xEF) { len = 3; v = s[0] & 0x0F; }
    else if (s[0] >= 0xF0 && s[0] <= 0xF4) { len = 4; v = s[0] & 0x07; }
    else return 0;
    if ((size_t)len > n) return 0;
    for (i = 1; i < len; i++) {
        if ((s[i] & 0xC0) != 0x80) return 0;
        v = (v << 6) | (s[i] & 0x3F);
    }
    if (len == 3 && (v < 0x800 || (v >= 0xD800 && v <= 0xDFFF))) return 0;
    if (len == 4 && (v < 0x10000 || v > 0x10FFFF)) return 0;
    *cp = v;
    return len;
}

/* escreve n bytes em out (w = posicao); 0 se nao cabe (nada e escrito) */
static int put(char *out, size_t cap, size_t *w, const char *s, size_t n)
{
    if (*w + n + 1 > cap) return 0;
    memcpy(out + *w, s, n);
    *w += n;
    return 1;
}

static size_t enc(uint32_t cp, char *o)
{
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) { o[0] = (char)cp; return 1; }
    if (cp < 0x800) { o[0] = (char)(0xC0 | (cp >> 6)); o[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000) {
        o[0] = (char)(0xE0 | (cp >> 12)); o[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        o[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    o[0] = (char)(0xF0 | (cp >> 18)); o[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    o[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); o[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

int zsel_toast_w(int text_w, int fbw)
{
    int w = text_w + 32;
    if (w > fbw - 8) w = fbw - 8;
    if (w < 60) w = 60;
    return w;
}

int zsel_paste_fits(size_t cut_n, size_t n, size_t cap, int br, size_t room)
{
    size_t need;
    if (n == 0 || n >= cap) return 0;
    need = cut_n + n + (br ? 12 : 0);
    return need <= room;
}

size_t zsel_paste_clean(const char *in, size_t n, char *out, size_t cap, int bracketed)
{
    const unsigned char *s = (const unsigned char *)in;
    size_t i = 0, w = 0;
    while (i < n) {
        unsigned char c = s[i];
        uint32_t cp;
        int k;
        if (c == '\n' || c == '\r') {                 /* uma sequencia de quebras (\r, \n, \r\n) = um so */
            while (i < n && (s[i] == '\n' || s[i] == '\r')) i++;
            if (w + 1 < cap) out[w] = bracketed ? '\r' : ' ';
            w++;
            continue;
        }
        if (c == '\t') { if (w + 1 < cap) out[w] = '\t'; w++; i++; continue; }
        if (c < 0x20 || c == 0x7F) { i++; continue; }        /* ESC e demais controles */
        k = zsel_utf8_dec(s + i, n - i, &cp);
        if (k == 0) { i++; continue; }                       /* UTF-8 invalido */
        if (cp >= 0x80 && cp <= 0x9F) { i += (size_t)k; continue; }   /* C1 (U+009B = CSI) */
        if (w + (size_t)k < cap) memcpy(out + w, s + i, (size_t)k);
        w += (size_t)k;
        i += (size_t)k;
    }
    if (cap) out[w < cap ? w : cap - 1] = 0;
    return w;
}

/* ---- classes e grade ---- */
static uint32_t cell(zsel_cell_fn f, void *u, int rows, int cols, int r, int c)
{
    if (!f || r < 0 || c < 0 || r >= rows || c >= cols) return 0;
    return f(u, r, c);
}

/* 0 espaco/vazio, 1 palavra (letra, digito, _ e qualquer nao ASCII), 2 pontuacao; continuacao = palavra */
static int cls(uint32_t cp)
{
    if (cp == 0 || cp == ' ' || cp == '\t' || cp == 0xA0) return 0;
    if (cp == ZSEL_CONT) return 1;
    if (cp < 0x80) {
        if ((cp >= '0' && cp <= '9') || (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || cp == '_') return 1;
        return 2;
    }
    return 1;
}

static int pos_ok(zspos p, int rows, int cols)
{
    return p.r >= 0 && p.c >= 0 && p.r < rows && p.c < cols;
}

static int pcmp(zspos a, zspos b)
{
    if (a.r != b.r) return a.r < b.r ? -1 : 1;
    if (a.c != b.c) return a.c < b.c ? -1 : 1;
    return 0;
}

/* ---- selecao ---- */
void zsel_clear(zsel *s) { s->on = 0; s->anc.r = s->anc.c = s->end.r = s->end.c = 0; }

void zsel_start(zsel *s, zspos p) { s->on = 1; s->anc = p; s->end = p; }

void zsel_range(const zsel *s, zspos *a, zspos *b)
{
    if (pcmp(s->anc, s->end) <= 0) { *a = s->anc; *b = s->end; }
    else { *a = s->end; *b = s->anc; }
}

void zsel_drag(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int handle, zspos p)
{
    zspos a, b;
    if (pos_ok(p, rows, cols) && cell(f, u, rows, cols, p.r, p.c) == ZSEL_CONT && p.c > 0) p.c--;   /* largo: a letra */
    zsel_range(s, &a, &b);
    if (handle == 0) { if (pcmp(p, b) >= 0) return; a = p; }     /* a alca do inicio nao passa do fim */
    else { if (pcmp(p, a) <= 0) return; b = p; }                 /* a alca do fim nao volta antes do inicio */
    s->on = 1;
    s->anc = a;
    s->end = b;
}

void zsel_extend(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int dir, int word)
{
    int total = rows * cols;
    int pos = s->end.r * cols + s->end.c;
    int step = dir == 0 ? -1 : dir == 1 ? 1 : dir == 2 ? -cols : cols;
    if (rows <= 0 || cols <= 0) return;
    if (!s->on) zsel_start(s, s->end);
    if (word && (dir == 0 || dir == 1)) {
        /* palavra: esquerda = inicio da anterior; direita = fim da seguinte (cruza linhas) */
        if (dir == 0) {
            while (pos > 0 && cls(cell(f, u, rows, cols, (pos - 1) / cols, (pos - 1) % cols)) == 0) pos--;
            while (pos > 0 && cls(cell(f, u, rows, cols, (pos - 1) / cols, (pos - 1) % cols)) != 0) pos--;
        } else {
            while (pos < total - 1 && cls(cell(f, u, rows, cols, (pos + 1) / cols, (pos + 1) % cols)) == 0) pos++;
            while (pos < total - 1 && cls(cell(f, u, rows, cols, (pos + 1) / cols, (pos + 1) % cols)) != 0) pos++;
        }
    } else {
        pos += step;
    }
    if (pos < 0) pos = 0;
    if (pos >= total) pos = total - 1;
    s->end.r = pos / cols;
    s->end.c = pos % cols;
}

void zsel_all(zsel *s, int rows, int cols)
{
    s->on = 1;
    s->anc.r = 0; s->anc.c = 0;
    s->end.r = rows > 0 ? rows - 1 : 0;
    s->end.c = cols > 0 ? cols - 1 : 0;
}

int zsel_word_at(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int r, int c)
{
    int a, b, k;
    if (rows <= 0 || cols <= 0 || r < 0 || c < 0 || r >= rows || c >= cols) return 0;
    if (cell(f, u, rows, cols, r, c) == ZSEL_CONT && c > 0) c--;   /* continuacao: a letra da esquerda */
    k = cls(cell(f, u, rows, cols, r, c));
    a = b = c;
    if (k == 2) { /* pontuacao isolada */
    } else {
        while (a > 0 && cls(cell(f, u, rows, cols, r, a - 1)) == k) a--;
        while (b < cols - 1 && cls(cell(f, u, rows, cols, r, b + 1)) == k) b++;
    }
    s->on = 1;
    s->anc.r = r; s->anc.c = a;
    s->end.r = r; s->end.c = b;
    return 1;
}

size_t zsel_text(const zsel *s, zsel_cell_fn f, void *u, int rows, int cols, char *out, size_t cap)
{
    zspos a, b;
    size_t w = 0;
    int r;
    if (!cap) return 0;
    out[0] = 0;
    if (!s->on) return 0;
    zsel_range(s, &a, &b);
    for (r = a.r; r <= b.r && r < rows; r++) {
        int c0 = r == a.r ? a.c : 0;
        int c1 = r == b.r ? b.c : cols - 1;
        size_t keep = w;                 /* ate o ultimo caractere que nao e espaco */
        int c;
        for (c = c0; c <= c1 && c < cols; c++) {
            uint32_t cp = cell(f, u, rows, cols, r, c);
            char e[4];
            size_t k;
            if (cp == ZSEL_CONT) continue;
            if (cp == 0) cp = ' ';
            k = enc(cp, e);
            if (!put(out, cap, &w, e, k)) { w = keep; goto fim; }
            if (cp != ' ') keep = w;
        }
        w = keep;
        if (r < b.r) {
            if (!put(out, cap, &w, "\n", 1)) goto fim;
        }
    }
fim:
    out[w] = 0;
    return w;
}

int zsel_prompt_end(zsel_cell_fn f, void *u, int rows, int cols, int row, int before)
{
    int c, pe = -1;
    for (c = 0; c + 1 < before; c++) {
        uint32_t p = cell(f, u, rows, cols, row, c), q = cell(f, u, rows, cols, row, c + 1);
        if ((p == '#' || p == '$' || p == '%' || p == '>') && q == ' ') pe = c + 2;
    }
    return pe;
}

int zsel_last_col(zsel_cell_fn f, void *u, int rows, int cols, int row)
{
    int c;
    for (c = cols - 1; c >= 0; c--)
        if (cell(f, u, rows, cols, row, c) != 0) return c;
    return -1;
}

int zsel_cut_ok(const zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int cur_r, int cur_c, int alt, int cont)
{
    zspos a, b;
    int c;
    (void)cur_c;                         /* o fim da selecao pode estar antes ou depois do cursor */
    if (alt || cont || !s->on) return 0;
    zsel_range(s, &a, &b);
    if (a.r != b.r || a.r != cur_r || !pos_ok(a, rows, cols) || !pos_ok(b, rows, cols)) return 0;
    if (zsel_prompt_end(f, u, rows, cols, cur_r, a.c) < 0) return 0;   /* sem inicio de entrada conhecido */
    if (zsel_last_col(f, u, rows, cols, cur_r) < 0) return 0;
    if (cur_r > 0) {                     /* linha de cima termina em '\\' = comando de varias linhas */
        for (c = cols - 1; c >= 0 && cell(f, u, rows, cols, cur_r - 1, c) == 0; c--) ;
        if (c >= 0 && cell(f, u, rows, cols, cur_r - 1, c) == '\\') return 0;
    }
    return 1;
}

int zsel_prompt_input(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int cur_r, int cur_c)
{
    int pe, last;
    pe = zsel_prompt_end(f, u, rows, cols, cur_r, cur_c);
    if (pe < 0) return 0;
    last = zsel_last_col(f, u, rows, cols, cur_r);
    if (last < pe) return 0;
    s->on = 1;
    s->anc.r = cur_r; s->anc.c = pe;
    s->end.r = cur_r; s->end.c = last;
    return 1;
}

int zsel_edge_col(int x, int cw, int cols, int is_end)
{
    int c;
    if (cw < 1) cw = 1;
    c = (x + cw / 2) / cw;
    if (x < 0) c = 0;
    if (is_end) c -= 1;
    if (c < 0) c = 0;
    if (c > cols - 1) c = cols - 1;
    return c;
}

int zsel_prompt_all(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int cur_r)
{
    zspos a, b;
    int pe, last;
    if (!s->on) return 0;
    zsel_range(s, &a, &b);
    if (a.r != cur_r) return 0;
    pe = zsel_prompt_end(f, u, rows, cols, cur_r, a.c);
    if (pe < 0) return 0;
    last = zsel_last_col(f, u, rows, cols, cur_r);
    if (last < pe) last = pe;
    s->anc.r = cur_r; s->anc.c = pe;
    s->end.r = cur_r; s->end.c = last;
    return 1;
}

size_t zsel_cut_bytes(const zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int cur_c, char *out, size_t cap)
{
    zspos a, b;
    int c, eff = -1, n = 0, target, k, moves = 0, row, total;
    size_t w = 0;
    if (!s->on) return 0;
    zsel_range(s, &a, &b);
    row = a.r;
    for (c = a.c; c <= b.c && c < cols; c++)
        if (cell(f, u, rows, cols, row, c) != 0) eff = c;      /* ultimo com texto da selecao */
    if (eff < 0) return 0;
    for (c = a.c; c <= eff; c++) {
        uint32_t cp = cell(f, u, rows, cols, row, c);
        if (cp != 0 && cp != ZSEL_CONT) n++;
    }
    target = eff + 1;
    if (target > cur_c) {
        for (c = cur_c; c < target; c++) { uint32_t cp = cell(f, u, rows, cols, row, c); if (cp != 0 && cp != ZSEL_CONT) moves++; }
        k = 0;
        total = moves * 3 + n;
        if ((size_t)total + 1 > cap) return 0;
        for (k = 0; k < moves; k++) { memcpy(out + w, "\x1b[C", 3); w += 3; }
    } else {
        for (c = target; c < cur_c; c++) { uint32_t cp = cell(f, u, rows, cols, row, c); if (cp != 0 && cp != ZSEL_CONT) moves++; }
        total = moves * 3 + n;
        if ((size_t)total + 1 > cap) return 0;
        for (k = 0; k < moves; k++) { memcpy(out + w, "\x1b[D", 3); w += 3; }
    }
    for (k = 0; k < n; k++) out[w++] = '\x7f';
    return w;
}

int zsel_key_action(const zkey *k, const zkctx *c, int *dir, int *word)
{
    int ctrl = (k->mods & ZM_CTRL) != 0, alt = (k->mods & ZM_ALT) != 0, shift = (k->mods & ZM_SHIFT) != 0;
    int d = -1;
    uint32_t lc;
    if (c->alt_screen || k->str[0]) return ZA_PASS;
    if (k->special == ZS_LEFT) d = 0;
    else if (k->special == ZS_RIGHT) d = 1;
    else if (k->special == ZS_UP) d = 2;
    else if (k->special == ZS_DOWN) d = 3;
    if (d >= 0 && shift && !alt) {
        *dir = d;
        *word = ctrl;
        return ZA_EXTEND;
    }
    if (!k->special && ctrl && !alt) {
        lc = k->cp;
        if (lc >= 'A' && lc <= 'Z') lc += 32;
        if (lc == 'a' && c->sel_on) return ZA_ALL;
        if (lc == 'c' && c->sel_on) return ZA_COPY;
        if (lc == 'x' && c->sel_on) return c->cut_ok ? ZA_CUT : ZA_EAT;   /* fora do prompt: nada (como o mockup) */
        if (lc == 'v') return c->paste_ok ? ZA_PASTE : ZA_EAT;
    }
    if (c->sel_on) {
        if (k->special == ZS_BKSP || k->special == ZS_DEL) return ZA_DROP_EAT;
        if (!k->special && !ctrl && !alt && k->cp >= 0x20) return ZA_DROP_PASS;
        return ZA_CLEAR_PASS;
    }
    return ZA_PASS;
}

/* ---- historico de copias ---- */
static char clip_file[256] = ZCLIP_DEFAULT;
static char items[ZCLIP_N][ZCLIP_MAX + 1];
static size_t ilen[ZCLIP_N];
static int nitems;

/* corta s em no maximo ZCLIP_MAX bytes sem partir um caractere UTF-8 */
static size_t clip_cut(const char *s, size_t n)
{
    size_t i;
    if (n <= ZCLIP_MAX) return n;
    n = ZCLIP_MAX;
    i = n;
    while (i > 0 && (((unsigned char)s[i]) & 0xC0) == 0x80) i--;   /* acha o inicio do caractere */
    if (i < n) {                                                     /* caractere que passa do corte: fora */
        unsigned char l = (unsigned char)s[i];
        size_t len = l >= 0xF0 ? 4 : l >= 0xE0 ? 3 : l >= 0xC0 ? 2 : 1;
        if (i + len > n) n = i;
    }
    return n;
}

static void clip_store(int i, const char *s, size_t n)
{
    memcpy(items[i], s, n);
    items[i][n] = 0;
    ilen[i] = n;
}

static int clip_save(void)
{
    char tmp[sizeof clip_file + 8];
    char hdr[24];
    int fd, i, ok = 0;
    snprintf(tmp, sizeof tmp, "%s.tmp", clip_file);
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) return -1;
    fchmod(fd, 0600);
    ok = 1;
    for (i = 0; i < nitems && ok; i++) {
        int hl = snprintf(hdr, sizeof hdr, "%lu\n", (unsigned long)ilen[i]);
        if (write(fd, hdr, (size_t)hl) != hl || write(fd, items[i], ilen[i]) != (ssize_t)ilen[i]
            || write(fd, "\n", 1) != 1)
            ok = 0;
    }
    if (ok && fsync(fd) != 0) ok = 0;
    if (close(fd) != 0) ok = 0;
    if (!ok || rename(tmp, clip_file) != 0) { unlink(tmp); return -1; }
    {                                    /* o rename so e duravel com fsync do diretorio */
        char dir[sizeof clip_file];
        char *sl;
        int dfd;
        snprintf(dir, sizeof dir, "%s", clip_file);
        sl = strrchr(dir, '/');
        if (sl) { if (sl == dir) dir[1] = 0; else *sl = 0; }
        dfd = open(dir, O_RDONLY | O_CLOEXEC);
        if (dfd >= 0) { fsync(dfd); close(dfd); }
    }
    return 0;
}

static void clip_load(void)
{
    static char buf[ZCLIP_N * (ZCLIP_MAX + 16) + 64];
    size_t n = 0, p = 0;
    int fd = open(clip_file, O_RDONLY | O_CLOEXEC);
    nitems = 0;
    if (fd < 0) return;
    for (;;) {
        ssize_t r = read(fd, buf + n, sizeof buf - n);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        n += (size_t)r;
        if (n >= sizeof buf) break;
    }
    close(fd);
    while (nitems < ZCLIP_N && p < n) {
        size_t len = 0, q = p;
        int digits = 0;
        while (q < n && buf[q] >= '0' && buf[q] <= '9' && digits < 5) {
            len = len * 10 + (size_t)(buf[q] - '0');
            q++; digits++;
        }
        if (!digits || q >= n || buf[q] != '\n' || len > ZCLIP_MAX) break;   /* cabecalho ruim: para */
        q++;
        if (q + len + 1 > n || buf[q + len] != '\n') break;                   /* corpo/fim ruim: para */
        clip_store(nitems, buf + q, clip_cut(buf + q, len));
        nitems++;
        p = q + len + 1;
    }
}

int zclip_init(const char *file)
{
    char dir[256];
    char *slash;
    snprintf(clip_file, sizeof clip_file, "%s", file ? file : ZCLIP_DEFAULT);
    snprintf(dir, sizeof dir, "%s", clip_file);
    slash = strrchr(dir, '/');
    if (slash && slash != dir) {
        *slash = 0;
        if (mkdir(dir, 0700) != 0 && errno != EEXIST) { /* sem diretorio: segue so em memoria */ }
    }
    nitems = 0;
    clip_load();
    return 0;
}

int zclip_push(const char *s)
{
    size_t n = s ? strlen(s) : 0, i;
    int k;
    char tmp[ZCLIP_MAX + 1];
    if (!n) return 0;
    n = clip_cut(s, n);
    memcpy(tmp, s, n);
    tmp[n] = 0;
    if (nitems > 0 && ilen[0] == n && memcmp(items[0], tmp, n) == 0) return 0;   /* sem duplicar o topo */
    k = nitems < ZCLIP_N ? nitems : ZCLIP_N - 1;
    for (i = (size_t)k; i > 0; i--) {
        memcpy(items[i], items[i - 1], ilen[i - 1] + 1);
        ilen[i] = ilen[i - 1];
    }
    clip_store(0, tmp, n);
    nitems = k + 1;
    clip_save();
    return 1;
}

const char *zclip_get(int i)
{
    if (i < 0 || i >= nitems) return NULL;
    return items[i];
}

int zclip_count(void) { return nitems; }

void zclip_clear(void)
{
    nitems = 0;
    clip_save();
}
