/* zver: leitor de codigo colorido (Python, JavaScript, TypeScript). Spec: docs/superpowers/specs/2026-12-22-zver-design.md.
 * Sem terminal, ou texto que cabe na tela: imprime tudo (filtro). Com terminal e texto maior que a tela: leitor de
 * pagina na tela alternativa. Lexer em zhl.c; parte pura (largura, quebra, cores) em zvermodelo.c. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include "zhl.h"
#include "zvermodelo.h"

#define LIMITE_ARQUIVO ((size_t)8 * 1024 * 1024)
#define AMOSTRA_BINARIO 4096
#define MAX_SPANS 65536
#define PASSO_LINHAS 256            /* um ponto de reinicio do lexer a cada 256 linhas... */
#define PASSO_BYTES (32u * 1024u)   /* ...ou a cada 32 KB, o que vier antes */
#define COL_PADRAO 80
#define LIN_PADRAO 24
#define LOTE_SAIDA (64u * 1024u)
#define CORTE_LINHA 16384           /* bytes de uma linha logica visiveis; o resto vira marcador */
#define TELA_ALT "\x1b[?1049h"
#define TELA_NORMAL "\x1b[?1049l"
#define RESET "\x1b[0m"
/* Texto do documento como bytes sem sinal (zvm_buf guarda char *). */
#define TXT(d) ((const unsigned char *)(d)->texto.p)

/* Teclas que nao sao bytes: acima de 255 para nao colidir com caracteres. */
enum { K_NADA = 256, K_EOF, K_ESC, K_CIMA, K_BAIXO, K_PGUP, K_PGDN, K_INICIO, K_FIM };

typedef struct { const char *nome; zhl_lang lang; size_t cab, conteudo; } Arq;

/* Ponto de reinicio: estado do lexer ANTES da linha `linha`, que comeca em `off`. Tambem serve de cursor. */
typedef struct { size_t linha, off; zhl_estado e; } Ponto;

typedef struct {
    zvm_buf texto;          /* linhas terminadas em \n; com varios arquivos, cada um vem depois de um cabecalho */
    Arq *arqs;
    size_t narqs, caparqs;
    int cabecalhos;         /* 1: ha mais de um arquivo, cada um com cabecalho "==> nome <==" */
    Ponto *pts;
    size_t npts, cappts;
    size_t linhas;
} Doc;

/* Topo da tela: linha logica e inicio (offset absoluto) da linha visual do topo. */
typedef struct { size_t linha, seg; } Topo;

/* Medidas da tela: lin = linhas do terminal (a ultima e a barra), R = linhas de texto, W = colunas do texto. */
typedef struct { size_t cols, lin, R, gw, W; int numeros; } Vista;

typedef struct {
    Doc *d;
    Vista v;
    Topo t;
    size_t ult;             /* inicio da ultima ocorrencia achada, para n */
    int ult_ok;
    char busca[256];        /* texto sendo digitado depois de / */
    size_t nbusca;
    int digitando;
    char ult_txt[256];      /* ultimo texto buscado, para n */
    size_t nult;
    char aviso[300];        /* mensagem da barra (nao encontrado...), vazia se nenhuma */
} Leitor;

static zhl_span SP[MAX_SPANS];
static int opt_numeros = 1, opt_cor = 0, opt_lang_dada = 0, cores = 0;
static zhl_lang opt_lang = ZHL_NENHUMA;
static int keyfd = -1;
static int keyfd_aberto = 0;

static volatile sig_atomic_t redesenha = 0;
static volatile sig_atomic_t em_tela = 0, em_cru = 0;
static struct termios original;
static sigset_t mascara_espera;
static unsigned char kbuf[64];
static size_t kn = 0, kpos = 0;

/* ---------- saida e terminal ---------- */

/* Usada tambem pelo tratador de sinal: so write(). */
static void escreve_bruto(const char *p, size_t n)
{
    while (n > 0) {
        ssize_t w = write(STDOUT_FILENO, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return;
        }
        p += w;
        n -= (size_t)w;
    }
}

static void restaura(void)
{
    if (em_tela) {
        em_tela = 0;
        escreve_bruto(RESET TELA_NORMAL, strlen(RESET TELA_NORMAL));
    }
    if (em_cru) {
        em_cru = 0;
        tcsetattr(keyfd, TCSANOW, &original);
    }
}

static void sinal_fatal(int sig)
{
    restaura();
    signal(sig, SIG_DFL);
    raise(sig);
}

static void sinal_tamanho(int sig)
{
    (void)sig;
    redesenha = 1;
}

static void descarrega(zvm_buf *b)
{
    escreve_bruto(b->p, b->n);
    b->n = 0;
}

static void tamanho(size_t *cols, size_t *lin)
{
    struct winsize w;
    int ok;
    memset(&w, 0, sizeof w);
    ok = ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0;
    if (!ok && keyfd >= 0) ok = ioctl(keyfd, TIOCGWINSZ, &w) == 0;
    *cols = COL_PADRAO;
    *lin = LIN_PADRAO;
    if (ok && w.ws_col > 0 && w.ws_row > 0) {
        *cols = w.ws_col;
        *lin = w.ws_row;
    }
}

static void vista_atual(Vista *v, size_t linhas)
{
    size_t cols, lin;
    tamanho(&cols, &lin);
    v->cols = cols;
    v->lin = lin < 3 ? 3 : lin;
    v->R = v->lin - 1;
    /* o numero (e o espaco depois) so entra se couber: senao some e o texto usa a largura toda */
    v->gw = opt_numeros ? zvm_digitos(linhas) + 1 : 0;
    v->numeros = v->gw > 0 && v->gw < cols;
    if (!v->numeros) v->gw = 0;
    v->W = cols > v->gw ? cols - v->gw : 1;
}

/* ---------- leitura dos arquivos ---------- */

static const char *msg_erro(int e)
{
    switch (e) {
    case ENOENT: return "arquivo inexistente";
    case EACCES: return "sem permissão";
    case EISDIR: return "é um diretório";
    default: return "erro de leitura";
    }
}

static size_t conta_nl(const unsigned char *p, size_t n)
{
    size_t c = 0;
    const unsigned char *q;
    while (n > 0 && (q = memchr(p, '\n', n)) != NULL) {
        c++;
        n -= (size_t)(q - p) + 1;
        p = q + 1;
    }
    return c;
}

static void acrescenta_arq(Doc *d, Arq a)
{
    if (d->narqs == d->caparqs) {
        size_t cap = d->caparqs ? d->caparqs * 2 : 4;
        Arq *p = realloc(d->arqs, cap * sizeof *p);
        if (!p) {
            fprintf(stderr, "zver: memória insuficiente\n");
            exit(1);
        }
        d->arqs = p;
        d->caparqs = cap;
    }
    d->arqs[d->narqs++] = a;
}

/* Le um arquivo para o fim do documento. Em erro, desfaz o que entrou e avisa no stderr (em portugues). */
static int adiciona(Doc *d, const char *nome, const char *caminho, int fd)
{
    size_t base = d->texto.n, linhas0 = d->linhas, cont, tam;
    const char *erro = NULL;
    char tmp[65536];
    char primeira[256];
    size_t k = 0;
    Arq a;

    if (d->cabecalhos) {
        zvm_buf_str(&d->texto, "==> ");
        zvm_buf_str(&d->texto, nome);
        zvm_buf_str(&d->texto, " <==\n");
        d->linhas++;
    }
    cont = d->texto.n;
    for (;;) {
        ssize_t r = read(fd, tmp, sizeof tmp);
        if (r < 0) {
            if (errno == EINTR) continue;
            erro = msg_erro(errno);
            goto falha;
        }
        if (r == 0) break;
        if (d->texto.n - cont + (size_t)r > LIMITE_ARQUIVO) {
            erro = "arquivo grande demais (limite 8 MB)";
            goto falha;
        }
        zvm_buf_add(&d->texto, tmp, (size_t)r);
    }
    if (d->texto.falhou) {
        fprintf(stderr, "zver: memória insuficiente\n");
        exit(1);
    }
    tam = d->texto.n - cont;
    if (tam > 0 && memchr(TXT(d) + cont, 0, tam < AMOSTRA_BINARIO ? tam : AMOSTRA_BINARIO)) {
        erro = "arquivo binário, não exibido";
        goto falha;
    }
    if (tam > 0 && TXT(d)[d->texto.n - 1] != '\n') zvm_buf_add(&d->texto, "\n", 1);
    tam = d->texto.n - cont;

    while (k < sizeof primeira - 1 && cont + k < d->texto.n && TXT(d)[cont + k] != '\n') {
        primeira[k] = (char)TXT(d)[cont + k];
        k++;
    }
    primeira[k] = '\0';

    a.nome = nome;
    a.lang = opt_lang_dada ? opt_lang : zhl_lang_de_arquivo(caminho, primeira);
    a.cab = d->cabecalhos ? linhas0 : 0;
    a.conteudo = d->cabecalhos ? linhas0 + 1 : 0;
    acrescenta_arq(d, a);
    d->linhas += conta_nl(TXT(d) + cont, tam);
    return 0;

falha:
    d->texto.n = base;
    d->linhas = linhas0;
    fprintf(stderr, "zver: %s: %s\n", nome, erro);
    return 1;
}

/* ---------- indice de pontos de reinicio ---------- */

static void ponto_add(Doc *d, Ponto p)
{
    if (d->npts == d->cappts) {
        size_t cap = d->cappts ? d->cappts * 2 : 64;
        Ponto *q = realloc(d->pts, cap * sizeof *q);
        if (!q) {
            fprintf(stderr, "zver: memória insuficiente\n");
            exit(1);
        }
        d->pts = q;
        d->cappts = cap;
    }
    d->pts[d->npts++] = p;
}

static const Arq *arq_de(const Doc *d, size_t L)
{
    size_t i = d->narqs;
    while (i-- > 1)
        if (d->arqs[i].cab <= L) break;
    return &d->arqs[i];
}

/* Lexa a linha c->linha com o estado c->e, guarda os spans em SP e avanca o cursor para a proxima linha.
 * Devolve quantos spans. ini/fim: conteudo da linha sem \n e sem \r final. */
/* Fim do conteudo da linha [ini,nl): sem o \r final. */
static size_t fim_conteudo(const unsigned char *p, size_t ini, size_t nl)
{
    if (nl > ini && p[nl - 1] == '\r') return nl - 1;
    return nl;
}

/* Fim visivel: o conteudo cortado em CORTE_LINHA bytes, numa fronteira de caractere UTF-8. */
static size_t fim_visivel(const unsigned char *p, size_t ini, size_t nl)
{
    size_t fim = fim_conteudo(p, ini, nl);
    if (fim - ini > CORTE_LINHA) {
        fim = ini + CORTE_LINHA;
        while (fim > ini && (p[fim] & 0xc0) == 0x80) fim--;
    }
    return fim;
}

/* Lexa a linha c->linha com o estado c->e, guarda os spans em SP e avanca o cursor para a linha seguinte.
 * completa=1 (indexa): lexa a linha inteira, para o estado seguir certo. completa=0 (desenho): so o trecho
 * visivel; a linha depois de uma longa e sempre um ponto de reinicio, entao ninguem precisa do estado dela.
 * ini/fim: conteudo visivel. oculto: bytes cortados por CORTE_LINHA. */
static int le_linha(const Doc *d, Ponto *c, size_t *ini, size_t *fim, int completa, size_t *oculto)
{
    const unsigned char *p = TXT(d);
    const unsigned char *q = memchr(p + c->off, '\n', d->texto.n - c->off);
    size_t nl = q ? (size_t)(q - p) : d->texto.n;
    const Arq *a = arq_de(d, c->linha);
    size_t conteudo = fim_conteudo(p, c->off, nl);
    int nsp = 0;

    *ini = c->off;
    *fim = completa ? conteudo : fim_visivel(p, c->off, nl);
    *oculto = conteudo - *fim;
    if (!(d->cabecalhos && c->linha == a->cab)) {
        if (c->linha == a->conteudo) zhl_inicia(&c->e, a->lang);
        nsp = zhl_linha(&c->e, (const char *)p + c->off, *fim - c->off, SP, MAX_SPANS);
    }
    c->linha++;
    c->off = nl + 1;
    return nsp;
}

static void indexa(Doc *d)
{
    Ponto c;
    Ponto ult;
    size_t ini, fim, oculto;

    memset(&c, 0, sizeof c);
    zhl_inicia(&c.e, ZHL_NENHUMA);
    d->npts = 0;
    ponto_add(d, c);
    ult = c;
    while (c.off < d->texto.n) {
        if (c.linha - ult.linha >= PASSO_LINHAS || c.off - ult.off >= PASSO_BYTES) {
            ponto_add(d, c);
            ult = c;
        }
        le_linha(d, &c, &ini, &fim, 1, &oculto);
        if (fim - ini > CORTE_LINHA) {  /* a linha seguinte vira ponto de reinicio: o desenho nao relexa a longa */
            ponto_add(d, c);
            ult = c;
        }
    }
    d->linhas = c.linha;
}

/* Ponto de reinicio de maior linha <= L (ou de maior off <= o). Os pontos estao em ordem. */
static const Ponto *ponto_de_linha(const Doc *d, size_t L)
{
    size_t lo = 0, hi = d->npts - 1;
    while (lo < hi) {
        size_t mid = (lo + hi + 1) / 2;
        if (d->pts[mid].linha <= L) lo = mid;
        else hi = mid - 1;
    }
    return &d->pts[lo];
}

static const Ponto *ponto_de_off(const Doc *d, size_t o)
{
    size_t lo = 0, hi = d->npts - 1;
    while (lo < hi) {
        size_t mid = (lo + hi + 1) / 2;
        if (d->pts[mid].off <= o) lo = mid;
        else hi = mid - 1;
    }
    return &d->pts[lo];
}

/* Cursor no inicio da linha L: parte do ponto de reinicio e lexa as anteriores. */
static Ponto cursor_em(const Doc *d, size_t L)
{
    Ponto c = *ponto_de_linha(d, L);
    size_t ini, fim, oculto;
    while (c.linha < L) le_linha(d, &c, &ini, &fim, 0, &oculto);
    return c;
}

/* Inicio e fim (conteudo) da linha L, e o inicio da seguinte. Varre so desde um ponto de reinicio. */
static void limites(const Doc *d, size_t L, size_t *ini, size_t *fim, size_t *prox)
{
    const Ponto *c = ponto_de_linha(d, L);
    const unsigned char *p = TXT(d);
    size_t off = c->off, l = c->linha, nl;
    const unsigned char *q;
    while (l < L) {
        q = memchr(p + off, '\n', d->texto.n - off);
        off = (size_t)(q - p) + 1;
        l++;
    }
    q = memchr(p + off, '\n', d->texto.n - off);
    nl = (size_t)(q - p);
    *ini = off;
    *fim = fim_visivel(p, off, nl);
    *prox = nl + 1;
}

/* Numero da linha que contem o offset o. */
static size_t linha_de(const Doc *d, size_t o)
{
    const Ponto *c = ponto_de_off(d, o);
    size_t L = c->linha, off = c->off;
    const unsigned char *q;
    while (off < o && (q = memchr(TXT(d) + off, '\n', o - off)) != NULL) {
        L++;
        off = (size_t)(q - TXT(d)) + 1;
    }
    return L;
}

/* ---------- desenho ---------- */

/* Fim (exclusivo) da linha visual que comeca em seg, dentro da linha [ini,fim). */
static size_t fim_linha_visual(const Doc *d, size_t ini, size_t fim, size_t seg, const Vista *v)
{
    size_t cols;
    return ini + zvm_quebra(TXT(d) + ini, fim - ini, seg - ini, v->W, &cols);
}

static void numero_da_linha(zvm_buf *b, const Vista *v, int mostra, size_t L)
{
    char tmp[32];
    size_t i;
    if (!v->numeros) return;
    if (mostra) {
        int n = snprintf(tmp, sizeof tmp, "%*zu", (int)(v->gw - 1), L + 1);
        if (cores) zvm_buf_str(b, "\x1b[38;5;240m");
        zvm_buf_add(b, tmp, (size_t)n);
        if (cores) zvm_buf_str(b, RESET);
        zvm_buf_str(b, " ");
    } else {
        for (i = 0; i < v->gw; i++) zvm_buf_str(b, " ");
    }
}

static size_t corta(zvm_buf *b, const char *s, size_t n, size_t cols);

/* Marcador no fim da ultima linha visual de uma linha cortada: "…[+N bytes]" em cinza, no que sobra da largura. */
static void marcador(zvm_buf *b, const Vista *v, size_t usadas, size_t oculto)
{
    char txt[64];
    int n = snprintf(txt, sizeof txt, "\xe2\x80\xa6[+%zu bytes]", oculto);
    if (usadas >= v->W) return;
    if (cores) zvm_buf_str(b, "\x1b[38;5;244m");
    corta(b, txt, (size_t)n, v->W - usadas);
    if (cores) zvm_buf_str(b, RESET);
}

/* Escreve linhas visuais a partir do topo: no maximo max_rows. tela: posiciona cada uma (leitor);
 * senao, uma por linha com \n (filtro). Devolve quantas escreveu. */
static size_t desenha(zvm_buf *b, const Doc *d, Topo t, const Vista *v, size_t max_rows, int tela)
{
    Ponto c = cursor_em(d, t.linha);
    size_t L = t.linha, feitas = 0;

    while (feitas < max_rows && L < d->linhas) {
        size_t ini, fim, nsp, cur = 0, seg, oculto;
        const Arq *a = arq_de(d, L);
        int cab = d->cabecalhos && L == a->cab;
        const unsigned char *base;

        nsp = (size_t)le_linha(d, &c, &ini, &fim, 0, &oculto);
        base = TXT(d) + ini;
        if (!cores) nsp = 0;
        seg = (L == t.linha) ? t.seg : ini;
        do {
            size_t cols, rel;
            if (feitas >= max_rows) break;
            rel = zvm_quebra(base, fim - ini, seg - ini, v->W, &cols);
            if (tela) {
                char pos[48];
                snprintf(pos, sizeof pos, "\x1b[%zu;1H\x1b[2K", feitas + 1);
                zvm_buf_str(b, pos);
            }
            numero_da_linha(b, v, seg == ini && !cab, L);
            zvm_pinta(b, base, fim - ini, seg - ini, rel, SP, nsp, &cur);
            if (oculto > 0 && ini + rel >= fim) marcador(b, v, cols, oculto);
            if (!tela) zvm_buf_str(b, "\n");
            feitas++;
            seg = ini + rel;
        } while (seg < fim);
        if (oculto > 0) c = cursor_em(d, L + 1);
        L++;
        if (!tela && b->n >= LOTE_SAIDA) descarrega(b);
    }
    return feitas;
}

/* Quantas linhas visuais o documento ocupa na largura atual. */
static size_t conta_linhas(const Doc *d, const Vista *v, size_t max)
{
    size_t total = 0, L;
    for (L = 0; L < d->linhas && total <= max; L++) {
        size_t ini, fim, prox, seg;
        limites(d, L, &ini, &fim, &prox);
        seg = ini;
        do {
            seg = fim_linha_visual(d, ini, fim, seg, v);
            total++;
        } while (seg < fim && total <= max);
    }
    return total;
}

/* Corta s em cols colunas (sem cortar UTF-8). Devolve as colunas usadas. */
static size_t corta(zvm_buf *b, const char *s, size_t n, size_t cols)
{
    size_t i = 0, usado = 0;
    while (i < n) {
        char out[4];
        size_t nout, c, bytes = zvm_char((const unsigned char *)s, n, i, out, &nout, &c);
        if (usado + c > cols) break;
        zvm_buf_add(b, out, nout);
        usado += c;
        i += bytes;
    }
    return usado;
}

static void quadro(const Leitor *ld)
{
    zvm_buf f = {0, 0, 0, 0};
    size_t feitas, r, usado = 0, cols = ld->v.cols;
    char pos[48];
    const Arq *a = arq_de(ld->d, ld->t.linha);

    feitas = desenha(&f, ld->d, ld->t, &ld->v, ld->v.R, 1);
    for (r = feitas; r < ld->v.R; r++) {
        snprintf(pos, sizeof pos, "\x1b[%zu;1H\x1b[2K", r + 1);
        zvm_buf_str(&f, pos);
    }

    snprintf(pos, sizeof pos, "\x1b[%zu;1H\x1b[2K\x1b[7m", ld->v.lin);
    zvm_buf_str(&f, pos);
    if (ld->digitando) {
        zvm_buf_str(&f, "/");
        usado = 1 + corta(&f, ld->busca, ld->nbusca, cols > 2 ? cols - 2 : 0);
    } else {
        /* a mensagem vai na frente do nome: se o caminho for longo, o corte pega o fim, nao o aviso */
        zvm_buf rot = {0, 0, 0, 0};
        if (ld->aviso[0]) {
            zvm_buf_str(&rot, ld->aviso);
            zvm_buf_str(&rot, "  ");
        }
        zvm_buf_str(&rot, a->nome);
        zvm_buf_add(&rot, "", 1);
        usado = zvm_barra(&f, rot.p, ld->t.linha + 1, ld->d->linhas, zvm_nome_lingua(a->lang), cols - 1);
        zvm_buf_libera(&rot);
    }
    for (; usado + 1 < cols; usado++) zvm_buf_str(&f, " ");
    zvm_buf_str(&f, RESET);
    escreve_bruto(f.p, f.n);
    zvm_buf_libera(&f);
}

/* ---------- movimento ---------- */

/* Uma linha visual abaixo. 0 se ja esta no fim. */
static int desce1(Leitor *ld)
{
    const Doc *d = ld->d;
    size_t ini, fim, prox;
    size_t depois;

    limites(d, ld->t.linha, &ini, &fim, &prox);
    depois = fim_linha_visual(d, ini, fim, ld->t.seg, &ld->v);
    if (depois < fim) {
        ld->t.seg = depois;
        return 1;
    }
    if (ld->t.linha + 1 < d->linhas) {
        ld->t.linha++;
        ld->t.seg = prox;
        return 1;
    }
    return 0;
}

/* Uma linha visual acima. 0 se ja esta no inicio. */
static int sobe1(Leitor *ld)
{
    const Doc *d = ld->d;
    size_t ini, fim, prox, r;

    limites(d, ld->t.linha, &ini, &fim, &prox);
    if (ld->t.seg > ini) {
        r = ini;
        while (fim_linha_visual(d, ini, fim, r, &ld->v) < ld->t.seg)
            r = fim_linha_visual(d, ini, fim, r, &ld->v);
        ld->t.seg = r;
        return 1;
    }
    if (ld->t.linha == 0) return 0;
    ld->t.linha--;
    limites(d, ld->t.linha, &ini, &fim, &prox);
    r = ini;
    for (;;) {
        size_t nx = fim_linha_visual(d, ini, fim, r, &ld->v);
        if (nx >= fim) break;
        r = nx;
    }
    ld->t.seg = r;
    return 1;
}

static void desce(Leitor *ld, size_t n)
{
    while (n-- > 0 && desce1(ld)) ;
}

static void sobe(Leitor *ld, size_t n)
{
    while (n-- > 0 && sobe1(ld)) ;
}

static void vai_ao_inicio(Leitor *ld)
{
    ld->t.linha = 0;
    ld->t.seg = 0;
}

static void vai_ao_fim(Leitor *ld)
{
    size_t ini, fim, prox, r;
    limites(ld->d, ld->d->linhas - 1, &ini, &fim, &prox);
    r = ini;
    for (;;) {
        size_t nx = fim_linha_visual(ld->d, ini, fim, r, &ld->v);
        if (nx >= fim) break;
        r = nx;
    }
    ld->t.linha = ld->d->linhas - 1;
    ld->t.seg = r;
    sobe(ld, ld->v.R - 1);
}

/* Procura a partir de de; se achar, o topo passa a ser a linha visual da ocorrencia. */
static int busca_a_partir(Leitor *ld, size_t de, const char *txt, size_t m)
{
    const Doc *d = ld->d;
    size_t o, L, ini, fim, prox, r;

    /* so acha o que esta visivel: ocorrencia alem do corte e pulada, e a busca segue na linha seguinte */
    for (;;) {
        o = zvm_busca(TXT(d), d->texto.n, de, txt, m);
        if (o == ZVM_NAO) return 0;
        L = linha_de(d, o);
        limites(d, L, &ini, &fim, &prox);
        if (o + m <= fim) break;
        if (prox > d->texto.n) return 0;
        de = prox;
    }
    r = ini;
    while (r < fim) {
        size_t nx = fim_linha_visual(d, ini, fim, r, &ld->v);
        if (nx > o) break;
        r = nx;
    }
    ld->t.linha = L;
    ld->t.seg = r;
    ld->ult = o;
    ld->ult_ok = 1;
    return 1;
}

/* ---------- teclas ---------- */

static int le_byte(int ms);

/* Espera uma tecla ou um sinal (SIGWINCH entra pelo pselect). 1 pronto, 0 tempo esgotado, -1 sinal. */
static int espera(int ms)
{
    fd_set r;
    struct timespec ts;
    int rc;

    FD_ZERO(&r);
    FD_SET(keyfd, &r);
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    rc = pselect(keyfd + 1, &r, NULL, NULL, ms < 0 ? NULL : &ts, &mascara_espera);
    if (rc < 0) return errno == EINTR ? -1 : 0;
    return rc == 0 ? 0 : 1;
}

/* Um byte: 0..255; -1 tempo esgotado; -2 fim da entrada; -3 sinal (redesenhar). */
static int le_byte(int ms)
{
    ssize_t n;
    int r;

    if (kpos < kn) return kbuf[kpos++];
    r = espera(ms);
    if (r == 0) return -1;
    if (r < 0) return -3;
    n = read(keyfd, kbuf, sizeof kbuf);
    if (n < 0) return errno == EINTR ? -3 : -2;
    if (n == 0) return -2;
    kn = (size_t)n;
    kpos = 1;
    return kbuf[0];
}

/* Proxima tecla. ESC sozinho sai depois de 50 ms sem mais bytes; sequencias ESC [ ... e ESC O ... sao lidas inteiras. */
static int proxima_tecla(void)
{
    int b = le_byte(-1), b2, c, fin = 0, n = 0;
    char par[16];

    if (b == -3) return K_NADA;
    if (b < 0) return K_EOF;
    if (b != 0x1b) return b;
    b2 = le_byte(50);
    if (b2 == -1) return K_ESC;
    if (b2 == -3) return K_NADA;
    if (b2 == -2) return K_EOF;
    if (b2 != '[' && b2 != 'O') {
        kpos--;             /* ESC sozinho: sai, e o byte seguinte vai para a leitura normal */
        return K_ESC;
    }
    for (;;) {
        c = le_byte(150);   /* o resto da sequencia pode chegar em pedacos */
        if (c == -2) return K_EOF;
        if (c < 0) return K_NADA;
        if (c >= 0x40 && c <= 0x7e) {
            fin = c;
            break;
        }
        if (n < (int)sizeof par - 1) par[n++] = (char)c;
    }
    par[n] = '\0';
    switch (fin) {
    case 'A': return K_CIMA;
    case 'B': return K_BAIXO;
    case 'H': return K_INICIO;
    case 'F': return K_FIM;
    case '~':
        if (!strcmp(par, "1") || !strcmp(par, "7")) return K_INICIO;
        if (!strcmp(par, "4") || !strcmp(par, "8")) return K_FIM;
        if (!strcmp(par, "5")) return K_PGUP;
        if (!strcmp(par, "6")) return K_PGDN;
        return K_NADA;
    default: return K_NADA;
    }
}

/* Trata uma tecla. 0 para sair. */
static int trata(Leitor *ld, int k)
{
    size_t R = ld->v.R;

    if (ld->digitando) {
        if (k == K_ESC) {
            ld->digitando = 0;
        } else if (k == '\r' || k == '\n') {
            size_t de = ld->t.seg;  /* / comeca na linha do topo; so n continua depois da ultima ocorrencia */
            ld->digitando = 0;
            if (ld->nbusca == 0) return 1;
            memcpy(ld->ult_txt, ld->busca, ld->nbusca);
            ld->nult = ld->nbusca;
            ld->aviso[0] = '\0';
            if (!busca_a_partir(ld, de, ld->busca, ld->nbusca))
                snprintf(ld->aviso, sizeof ld->aviso, "não encontrado: %.*s", (int)ld->nbusca, ld->busca);
        } else if (k == 0x7f || k == 0x08) {
            while (ld->nbusca > 0 && (ld->busca[ld->nbusca - 1] & 0xc0) == 0x80) ld->nbusca--;
            if (ld->nbusca > 0) ld->nbusca--;
        } else if (k >= 0x20 && k < 256 && k != 0x7f && ld->nbusca < sizeof ld->busca - 1) {
            ld->busca[ld->nbusca++] = (char)k;
        }
        return 1;
    }

    ld->aviso[0] = '\0';
    switch (k) {
    case 'q':
    case K_ESC:
        return 0;
    case ' ':
    case 'f':
    case K_PGDN:
        desce(ld, R);
        break;
    case 'b':
    case K_PGUP:
        sobe(ld, R);
        break;
    case 'j':
    case '\r':
    case '\n':
    case K_BAIXO:
        desce(ld, 1);
        break;
    case 'k':
    case K_CIMA:
        sobe(ld, 1);
        break;
    case 'g':
    case K_INICIO:
        vai_ao_inicio(ld);
        ld->ult_ok = 0;
        break;
    case 'G':
    case K_FIM:
        vai_ao_fim(ld);
        ld->ult_ok = 0;
        break;
    case '/':
        ld->digitando = 1;
        ld->nbusca = 0;
        break;
    case 'n':
        if (!ld->ult_ok) {
            snprintf(ld->aviso, sizeof ld->aviso, "nenhuma busca anterior");
        } else if (!busca_a_partir(ld, ld->ult + 1, ld->ult_txt, ld->nult)) {
            snprintf(ld->aviso, sizeof ld->aviso, "não encontrado: %.*s", (int)ld->nult, ld->ult_txt);
        }
        break;
    default:
        break;
    }
    return 1;
}

/* ---------- leitor ---------- */

static void atualiza_vista(Leitor *ld)
{
    vista_atual(&ld->v, ld->d->linhas);
}

static int abre_teclas(void)
{
    keyfd = open("/dev/tty", O_RDWR | O_NOCTTY);
    if (keyfd >= 0) {
        keyfd_aberto = 1;
        return 1;
    }
    if (isatty(STDIN_FILENO)) {
        keyfd = STDIN_FILENO;
        return 1;
    }
    return 0;
}

static int prepara_terminal(void)
{
    struct termios t;
    struct sigaction sa;
    sigset_t winch;
    /* falhas fatais tambem restauram o terminal antes de sair pelo mesmo sinal */
    int sinais[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT, SIGSEGV, SIGABRT, SIGBUS};
    size_t i;

    if (tcgetattr(keyfd, &original) < 0) return 0;

    sigemptyset(&winch);
    sigaddset(&winch, SIGWINCH);
    sigprocmask(SIG_BLOCK, &winch, &mascara_espera);
    sigdelset(&mascara_espera, SIGWINCH);

    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = sinal_fatal;
    for (i = 0; i < sizeof sinais / sizeof *sinais; i++) sigaction(sinais[i], &sa, NULL);
    sa.sa_handler = sinal_tamanho;
    sigaction(SIGWINCH, &sa, NULL);

    t = original;
    t.c_iflag &= ~(IXON | ICRNL);  /* XOFF nao para a saida; Enter chega como \r, e o leitor aceita \r e \n */
    t.c_lflag &= ~(ICANON | ECHO | IEXTEN);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    t.c_cc[VSUSP] = _POSIX_VDISABLE;
    em_cru = 1;
    tcsetattr(keyfd, TCSANOW, &t);
    return 1;
}

/* Leitor de pagina na tela alternativa. Retorna quando o usuario sai. */
static void pagina(Doc *d)
{
    Leitor ld;

    memset(&ld, 0, sizeof ld);
    ld.d = d;
    atualiza_vista(&ld);
    em_tela = 1;  /* antes do TELA_ALT: se um sinal chegar agora, a tela normal ainda e restaurada */
    escreve_bruto(TELA_ALT, strlen(TELA_ALT));
    quadro(&ld);
    for (;;) {
        int k = proxima_tecla();
        if (k == K_EOF) break;
        if (redesenha) {
            redesenha = 0;
            atualiza_vista(&ld);
        }
        if (k == K_NADA) {
            quadro(&ld);
            continue;
        }
        if (!trata(&ld, k)) break;
        quadro(&ld);
    }
}

static void imprime(const Doc *d, const Vista *v)
{
    zvm_buf b = {0, 0, 0, 0};
    Topo t;
    t.linha = 0;
    t.seg = 0;
    if (d->linhas > 0) desenha(&b, d, t, v, (size_t)-1, 0);
    descarrega(&b);
    zvm_buf_libera(&b);
}

static void uso(FILE *f)
{
    fprintf(f,
            "uso: zver [-l py|js|ts] [-n|-N] [-c] [arquivo ...]\n"
            "  -l LING  linguagem: py, js ou ts (senao, pela extensao ou pela primeira linha)\n"
            "  -n, -N   liga ou desliga os numeros de linha (padrao: ligado)\n"
            "  -c       cores mesmo sem terminal (NO_COLOR desliga)\n"
            "  -h       esta ajuda\n"
            "sem arquivo, le a entrada padrao. Num terminal, texto maior que a tela abre o leitor:\n"
            "  linhas com mais de 16 KB sao cortadas na tela (marcador ...[+N bytes]); a busca nao acha o texto cortado.\n"
            "  espaco/f/PgDn, b/PgUp, j/Enter/seta baixo, k/seta cima, g/Home, G/End,\n"
            "  /texto Enter procura, n repete a busca, q ou ESC sai.\n");
}

int main(int argc, char **argv)
{
    static const struct option longas[] = {{"ajuda", no_argument, NULL, 'h'}, {NULL, 0, NULL, 0}};
    Doc d;
    Vista v;
    int c, rc = 0, multi, i, nargs;

    opterr = 0;
    while ((c = getopt_long(argc, argv, "l:nNch", longas, NULL)) != -1) {
        switch (c) {
        case 'l':
            opt_lang = zhl_lang_de_nome(optarg);
            if (opt_lang == ZHL_NENHUMA) {
                fprintf(stderr, "zver: linguagem desconhecida: %s (use py, js ou ts)\n", optarg);
                return 2;
            }
            opt_lang_dada = 1;
            break;
        case 'n': opt_numeros = 1; break;
        case 'N': opt_numeros = 0; break;
        case 'c': opt_cor = 1; break;
        case 'h':
            uso(stdout);
            return 0;
        default:
            fprintf(stderr, "zver: opção inválida: %s\n", argv[optind - 1]);
            uso(stderr);
            return 2;
        }
    }
    nargs = argc - optind;
    multi = nargs > 1;
    cores = (getenv("NO_COLOR") == NULL || *getenv("NO_COLOR") == '\0')
            && (opt_cor || isatty(STDOUT_FILENO));

    memset(&d, 0, sizeof d);
    d.cabecalhos = multi;
    if (nargs == 0) rc |= adiciona(&d, "(entrada padrão)", NULL, STDIN_FILENO);
    for (i = optind; i < argc; i++) {
        const char *caminho = argv[i];
        int fd;
        if (!strcmp(caminho, "-")) {
            rc |= adiciona(&d, "(entrada padrão)", NULL, STDIN_FILENO);
            continue;
        }
        fd = open(caminho, O_RDONLY);
        if (fd < 0) {
            fprintf(stderr, "zver: %s: %s\n", caminho, msg_erro(errno));
            rc = 1;
            continue;
        }
        rc |= adiciona(&d, caminho, caminho, fd);
        close(fd);
    }

    indexa(&d);
    vista_atual(&v, d.linhas);
    if (d.linhas > 0 && isatty(STDOUT_FILENO) && conta_linhas(&d, &v, v.R) > v.R
        && abre_teclas() && prepara_terminal()) {
        pagina(&d);
        restaura();
    } else {
        imprime(&d, &v);
    }
    if (keyfd_aberto) close(keyfd);
    free(d.arqs);
    free(d.pts);
    zvm_buf_libera(&d.texto);
    return rc;
}
