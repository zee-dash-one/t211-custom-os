/* zsel: modelo de selecao sobre a grade visivel do terminal, alcas/extensao e historico de copias (Tarefa 8).
   Parte pura (sem libvterm): a grade entra por zsel_cell_fn. Historico: arquivo com registros de tamanho
   (tmp + rename, modo 0600, no maximo ZCLIP_N itens, leitura tolerante). */
#ifndef ZSEL_H
#define ZSEL_H
#include <stddef.h>
#include <stdint.h>
#include "zkbd.h"          /* zkey (teclado) */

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
/* a posicao e levada a celula inicial de caractere largo (continuacao -> celula da esquerda) */
void zsel_drag(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int handle, zspos p);
/* move a ponta movel uma celula (dir 0 esq, 1 dir, 2 cima, 3 baixo); word = 1 pula uma palavra (esq/dir) */
void zsel_extend(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int dir, int word);
void zsel_all(zsel *s, int rows, int cols);
/* palavra, espaco ou pontuacao sob (r,c), dentro da linha; 0 se fora da grade */
int zsel_word_at(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int r, int c);
/* caracteres digitados na selecao (celulas sem continuacao) */
/* texto da selecao: linhas com espaco do fim cortado, juntadas com \n; devolve bytes (NUL no cap-1) */
size_t zsel_text(const zsel *s, zsel_cell_fn f, void *u, int rows, int cols, char *out, size_t cap);
/* Recortar so vale na linha do cursor: 1 se a selecao e inteira nessa linha, depois do prompt
   (ultimo '# ', '$ ', '% ' ou '> ' antes do inicio), sem tela cheia (alt), sem linha continuada (cont=1
   quando a linha do cursor ou a de baixo e continuacao), e a linha de cima nao termina em '\'. */
int zsel_cut_ok(const zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int cur_r, int cur_c, int alt, int cont);
/* ultimo marcador de prompt ('# ', '$ ', '% ', '> ') inteiramente antes de 'before' na linha: devolve a coluna
   logo depois do espaco (inicio da entrada) ou -1 se nao ha marcador */
int zsel_prompt_end(zsel_cell_fn f, void *u, int rows, int cols, int row, int before);
/* ultima coluna com caractere na linha (-1 se a linha esta vazia) */
int zsel_last_col(zsel_cell_fn f, void *u, int rows, int cols, int row);
/* Selecionar tudo no prompt: se a selecao comeca na entrada do prompt da linha cur_r, seleciona da entrada ate o
   fim da linha; devolve 0 se nao se aplica (quem chama faz a selecao da grade inteira) */
int zsel_prompt_all(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int cur_r);
/* Selecionar tudo sem selecao: a entrada do prompt da linha do cursor (do marcador ate o ultimo caractere).
   Devolve 0 se nao ha marcador antes do cursor ou se a entrada esta vazia (nada e selecionado). */
int zsel_prompt_input(zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int cur_r, int cur_c);
/* coluna da alca sobre a grade: x em pixels; is_end = 1 para a alca do fim (fica na borda direita da celula).
   Arredonda para a borda mais proxima e limita a 0..cols-1 */
int zsel_edge_col(int x, int cw, int cols, int is_end);
/* bytes para Recortar na linha do cursor: ← ou → ate o fim do ultimo caractere da selecao, depois \x7f por
   caractere (so celulas com texto; continuacao nao conta). Devolve o tamanho ou 0 (sem o que apagar / sem
   espaco em cap). */
size_t zsel_cut_bytes(const zsel *s, zsel_cell_fn f, void *u, int rows, int cols, int cur_c, char *out, size_t cap);

/* decisao do teclado com selecao (puro). Acoes: */
enum { ZA_PASS, ZA_EAT, ZA_ALL, ZA_COPY, ZA_CUT, ZA_PASTE, ZA_EXTEND, ZA_DROP_PASS, ZA_DROP_EAT, ZA_CLEAR_PASS };
typedef struct { int sel_on, alt_screen, cut_ok, paste_ok; } zkctx;
/* k = tecla do zkbd. Devolve a ZA_*; em ZA_EXTEND, *dir (0 esq 1 dir 2 cima 3 baixo) e *word (Ctrl).
   Tela cheia: sempre ZA_PASS. Sem selecao: so Ctrl+V (ZA_PASTE/ZA_EAT) e Shift+setas (ZA_EXTEND) sao tratados;
   ^C, ^A e ^X passam ao shell. Com selecao: Ctrl+A/C seleciona/copia; Ctrl+X recorta se cut_ok, senao passa ^X;
   digitar e ⌫/Del apagam (⌫/Del engolidos; digitar passa depois de apagar); o resto limpa a selecao e passa. */
int zsel_key_action(const zkey *k, const zkctx *c, int *dir, int *word);

/* decodifica um caractere UTF-8 em s[0..n): devolve o tamanho (1..4) ou 0 se invalido */
int zsel_utf8_dec(const unsigned char *s, size_t n, uint32_t *cp);
/* colar: tira ESC, controles C0 (exceto \t), DEL, C1 e UTF-8 invalido; \n e \r viram \r. Devolve bytes */
/* colar limpo. Sem bracketed paste (bracketed = 0): cada sequencia de \r/\n/\r\n vira UM espaco (nada de quebra
   de linha que execute comando). Com bracketed paste: cada sequencia vira UM \r. ESC e controles saem; UTF-8 invalido
   sai; C1 sai. Devolve o tamanho NECESSARIO (sem o NUL); escreve so o que cabe em cap-1 e termina em NUL. */
size_t zsel_paste_clean(const char *in, size_t n, char *out, size_t cap, int bracketed);
/* 1 se o colar cabe: n > 0 (texto limpo nao vazio), n < cap (coube no buffer de colar), e cut_n + n + (br ? 12 : 0)
   <= room (espaco livre na fila). Tudo ou nada: se 0, nada e enfileirado. */
/* largura do aviso: texto medido + 32 px de margem, entre 60 px e a tela (fbw) menos 8 */
int zsel_toast_w(int text_w, int fbw);
int zsel_paste_fits(size_t cut_n, size_t n, size_t cap, int br, size_t room);

/* historico de copias (arquivo, so as funcoes abaixo mexem nele) */
int zclip_init(const char *file);          /* NULL = ZCLIP_DEFAULT; cria o diretorio (0700) e carrega */
int zclip_push(const char *s);             /* 1 = item novo no topo; 0 = vazio ou igual ao topo */
const char *zclip_get(int i);              /* 0 = topo; NULL se nao existe */
int zclip_count(void);
void zclip_clear(void);                    /* limpar: esvazia o historico (e o arquivo) */

#endif
