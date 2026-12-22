/* zhl: lexer de realce para Python, JavaScript e TypeScript.
 * Puro: sem malloc e sem dependencias fora da libc. O chamador guarda os spans.
 * O estado atravessa as linhas (strings triplas, comentarios de bloco, templates). */
#ifndef ZHL_H
#define ZHL_H

#include <stddef.h>

typedef enum { ZHL_NENHUMA, ZHL_PY, ZHL_JS, ZHL_TS } zhl_lang;

typedef enum {
    ZHL_TEXTO,
    ZHL_PALAVRA,
    ZHL_STRING,
    ZHL_NUMERO,
    ZHL_COMENTARIO,
    ZHL_DEFINICAO,
    ZHL_DECORADOR,
    ZHL_CONSTANTE
} zhl_classe;

/* [ini,fim) em bytes da linha */
typedef struct { size_t ini, fim; zhl_classe classe; } zhl_span;

/* Quadros da pilha de template (texto e codigo se alternam). No ultimo quadro, o texto
 * de template nao abre mais ${}: o resto do template vira STRING ate a crase. */
#define ZHL_PROFUNDIDADE 5

typedef struct zhl_estado zhl_estado;

struct zhl_estado {
    zhl_lang lang;
    unsigned char aspas3;                       /* aspa de string tripla Python aberta, ou 0 */
    unsigned char bloco;                        /* comentario de bloco JS aberto */
    unsigned char prof;                         /* profundidade da pilha de template */
    unsigned char tipo[ZHL_PROFUNDIDADE];       /* texto de template ou codigo de ${} */
    unsigned int chaves[ZHL_PROFUNDIDADE];      /* chaves abertas dentro de cada ${} */
};

void zhl_inicia(zhl_estado *e, zhl_lang l);

/* Devolve quantos spans foram gravados (no maximo max). Estado avanca mesmo se estourar max. */
int zhl_linha(zhl_estado *e, const char *linha, size_t n, zhl_span *out, int max);

zhl_lang zhl_lang_de_nome(const char *nome_ou_extensao);
zhl_lang zhl_lang_de_arquivo(const char *caminho, const char *primeira_linha);

#endif
