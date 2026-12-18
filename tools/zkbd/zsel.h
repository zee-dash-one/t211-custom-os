/* zsel: modelo de selecao sobre a grade visivel do terminal, alcas/extensao e historico de copias (Tarefa 8).
   Parte pura (sem libvterm): a grade entra por zsel_cell_fn. Historico: arquivo com registros de tamanho
   (tmp + rename, modo 0600, no maximo ZCLIP_N itens, leitura tolerante). */
#ifndef ZSEL_H
#define ZSEL_H
#include <stddef.h>
#include <stdint.h>

#define ZSEL_CONT 0xFFFFFFFEu     /* celula de continuacao de caractere largo (nao gera texto) */
#define ZCLIP_N 5                 /* itens no historico de copias */
#define ZCLIP_MAX 4096            /* bytes por item (truncado sem cortar UTF-8) */
#define ZCLIP_DEFAULT "/var/lib/zterm/clip"

typedef struct { int r, c; } zspos;
typedef struct { int on; zspos anc, end; } zsel;   /* selecao = entre anc e end (inclusive); end e a ponta movel */
/* codepoint da celula (r,c): 0 = vazia, ZSEL_CONT = continuacao */
typedef uint32_t (*zsel_cell_fn)(void *u, int r, int c);

void zsel_clear(zsel *s);
void zsel_start(zsel *s, zspos p);
/* a = inicio (menor), b = fim (maior) em ordem de leitura */
void zsel_range(const zsel *s, zspos *a, zspos *b);
/* arrasta a alca 0 (inicio) ou 1 (fim) para p */
void zsel_drag(zsel *s, int handle, zspos p);
/* move a ponta movel uma celula (dir 0 esq, 1 dir, 2 cima, 3 baixo); word = 1 pula uma palavra (esq/dir) */
void zsel_extend(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int dir, int word);
void zsel_all(zsel *s, int rows, int cols);
/* palavra, espaco ou pontuacao sob (r,c), dentro da linha; 0 se fora da grade */
int zsel_word_at(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int r, int c);
/* caracteres digitados na selecao (celulas sem continuacao) */
int zsel_count(const zsel *s, zsel_cell_fn f, void *u, int rows, int cols);
/* texto da selecao: linhas com espaco do fim cortado, juntadas com \n; devolve bytes (NUL no cap-1) */
size_t zsel_text(const zsel *s, zsel_cell_fn f, void *u, int rows, int cols, char *out, size_t cap);
/* Recortar so vale na linha do cursor: 1 se a selecao e inteira nessa linha, depois do prompt
   (ultimo '# ', '$ ', '% ' ou '> ' antes do inicio), sem tela cheia (alt), sem linha continuada (cont=1
   quando a linha do cursor ou a de baixo e continuacao), e a linha de cima nao termina em '\'. */
int zsel_cut_ok(const zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int cur_r, int cur_c, int alt, int cont);
/* decodifica um caractere UTF-8 em s[0..n): devolve o tamanho (1..4) ou 0 se invalido */
int zsel_utf8_dec(const unsigned char *s, size_t n, uint32_t *cp);
/* colar: tira ESC, controles C0 (exceto \t), DEL, C1 e UTF-8 invalido; \n e \r viram \r. Devolve bytes */
size_t zsel_paste_clean(const char *in, size_t n, char *out, size_t cap);

/* historico de copias (arquivo, so as funcoes abaixo mexem nele) */
int zclip_init(const char *file);          /* NULL = ZCLIP_DEFAULT; cria o diretorio (0700) e carrega */
int zclip_push(const char *s);             /* 1 = item novo no topo; 0 = vazio ou igual ao topo */
const char *zclip_get(int i);              /* 0 = topo; NULL se nao existe */
int zclip_count(void);

#endif
