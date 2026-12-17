#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "zfont.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wsign-compare"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "vendor/stb_truetype.h"
#pragma GCC diagnostic pop

#define ZF_MAXF 8
#define ZF_CACHE 4096      /* tabela de dispersao (potencia de 2), sondagem linear */
#define ZF_CACHE_MAX 3072  /* ao atingir, esvazia tudo (libera os bitmaps): memoria limitada */

static struct { stbtt_fontinfo info; unsigned char *data; } fonts[ZF_MAXF];
static int nfonts;

typedef struct { uint32_t cp; int px, used, found, w, h, xo, yo, adv; unsigned char *bmp; } zglyph;
static zglyph cache[ZF_CACHE];
static int ncache;

static void cache_clear(void) {
    for (int i = 0; i < ZF_CACHE; i++)
        if (cache[i].used) stbtt_FreeBitmap(cache[i].bmp, NULL);
    memset(cache, 0, sizeof cache);
    ncache = 0;
}

static unsigned slot_of(uint32_t cp, int px) {
    uint32_t h = cp * 2654435761u ^ (uint32_t)px * 40503u;
    h ^= h >> 15;
    return h & (ZF_CACHE - 1);
}

void zfont_close(void) {
    cache_clear();
    for (int i = 0; i < nfonts; i++) free(fonts[i].data);
    nfonts = 0;
}

int zfont_cache_count(void) { return ncache; }

int zfont_init(const char *const *paths, int n) {
    cache_clear();
    for (int i = 0; i < nfonts; i++) free(fonts[i].data);
    nfonts = 0;
    for (int i = 0; i < n && nfonts < ZF_MAXF; i++) {
        FILE *f = fopen(paths[i], "rb");
        long len;
        unsigned char *data;
        if (!f) continue;
        if (fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); continue; }
        data = malloc((size_t)len);
        if (!data || fread(data, 1, (size_t)len, f) != (size_t)len) { free(data); fclose(f); continue; }
        fclose(f);
        if (!stbtt_InitFont(&fonts[nfonts].info, data, stbtt_GetFontOffsetForIndex(data, 0))) { free(data); continue; }
        fonts[nfonts].data = data;
        nfonts++;
    }
    return nfonts;
}

static int find_font(uint32_t cp) {
    for (int f = 0; f < nfonts; f++)
        if (stbtt_FindGlyphIndex(&fonts[f].info, (int)cp)) return f;
    return -1;
}

int zfont_has(uint32_t cp) { return find_font(cp) >= 0; }

int zutf8_next(const char *s, uint32_t *cp) {
    const unsigned char *p = (const unsigned char *)s;
    unsigned c = p[0];
    int n;
    uint32_t v, min;
    if (!c) { *cp = 0; return 0; }
    if (c < 0x80) { *cp = c; return 1; }
    if (c >= 0xC2 && c <= 0xDF) { n = 1; v = c & 0x1F; min = 0x80; }
    else if (c >= 0xE0 && c <= 0xEF) { n = 2; v = c & 0x0F; min = 0x800; }
    else if (c >= 0xF0 && c <= 0xF4) { n = 3; v = c & 0x07; min = 0x10000; }
    else { *cp = 0xFFFD; return 1; }
    for (int i = 1; i <= n; i++) {
        unsigned d = p[i];           /* NUL nao e continuacao: nunca le alem do fim */
        if ((d & 0xC0) != 0x80) { *cp = 0xFFFD; return 1; }
        v = (v << 6) | (d & 0x3F);
    }
    if (v < min || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF)) { *cp = 0xFFFD; return 1; }
    *cp = v;
    return n + 1;
}

static int tofu_adv(int px) { return px * 6 / 10 + 2; }

static zglyph *glyph(uint32_t cp, int px) {
    unsigned i = slot_of(cp, px);
    zglyph t;
    int fi;
    for (int n = 0; n < ZF_CACHE && cache[i].used; n++, i = (i + 1) & (ZF_CACHE - 1))
        if (cache[i].cp == cp && cache[i].px == px) return &cache[i];
    fi = find_font(cp);
    memset(&t, 0, sizeof t);
    t.cp = cp;
    t.px = px;
    t.used = 1;
    t.found = fi >= 0;
    if (fi >= 0) {
        stbtt_fontinfo *info = &fonts[fi].info;
        float sc = stbtt_ScaleForPixelHeight(info, (float)px);
        int adv, lsb;
        stbtt_GetCodepointHMetrics(info, (int)cp, &adv, &lsb);
        t.adv = (int)lroundf(adv * sc);
        t.bmp = stbtt_GetCodepointBitmap(info, 0, sc, (int)cp, &t.w, &t.h, &t.xo, &t.yo);
    } else {
        t.adv = tofu_adv(px);
    }
    if (ncache >= ZF_CACHE_MAX) cache_clear();
    i = slot_of(cp, px);
    while (cache[i].used) i = (i + 1) & (ZF_CACHE - 1);   /* ncache < ZF_CACHE: sempre ha vaga */
    cache[i] = t;
    ncache++;
    return &cache[i];
}

int zfont_get(uint32_t cp, int px, zfglyph *out) {
    zglyph *g = glyph(cp, px);
    out->bmp = g->bmp;
    out->w = g->w; out->h = g->h; out->xo = g->xo; out->yo = g->yo; out->adv = g->adv;
    return g->found;
}

int zfont_text_w(int px, const char *s) {
    int w = 0;
    uint32_t cp;
    int k;
    while ((k = zutf8_next(s, &cp)) > 0) {
        w += glyph(cp, px)->adv;
        s += k;
    }
    return w;
}

/* altura de linha (ascent - descent + lineGap) da primeira fonte, em pixels; tamanho da celula do terminal */
int zfont_line_h(int px) {
    float sc;
    int asc, desc, gap;
    if (!nfonts) return px * 12 / 10;
    stbtt_GetFontVMetrics(&fonts[0].info, &asc, &desc, &gap);
    sc = stbtt_ScaleForPixelHeight(&fonts[0].info, (float)px);
    return (int)lroundf((asc - desc + gap) * sc);
}

int zfont_ascent(int px) {
    float sc;
    int asc, desc, gap;
    if (!nfonts) return px * 8 / 10;
    stbtt_GetFontVMetrics(&fonts[0].info, &asc, &desc, &gap);
    sc = stbtt_ScaleForPixelHeight(&fonts[0].info, (float)px);
    return (int)lroundf(asc * sc);
}
