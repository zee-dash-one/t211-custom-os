/* Lexer de realce: uma linha por chamada, com estado entre linhas. Ver zhl.h. */
#include <string.h>
#include "zhl.h"

/* Quadros da pilha de template */
#define QUADRO_TEXTO 0   /* texto de template literal: STRING ate ` ou ${ */
#define QUADRO_CODIGO 1  /* codigo dentro de ${ }: conta as chaves */

/* Contexto de uma chamada. So o zhl_estado sobrevive a linha. */
typedef struct {
    zhl_estado *e;
    const unsigned char *s;
    size_t n, i;
    zhl_span *out;
    int max, cnt;
    int regex_ok;     /* a proxima barra e regex (inicio de linha, depois de ( , = ...) */
    int ponto;        /* o ultimo token foi '.' (JS/TS: o nome seguinte nao e palavra-chave) */
    int espera;       /* 1: proximo nome e de funcao (aceita qualquer); 2: nome de classe */
    int primeiro;     /* ainda nao houve token significativo na linha */
    int regex_morta;  /* uma tentativa de regex falhou nesta linha: nao tentar de novo */
} Lx;

/* Palavras-chave e constantes. Listas fechadas, por linguagem. */
static const char *const PY_PALAVRAS[] = {
    "and", "as", "assert", "async", "await", "break", "class", "continue", "def", "del",
    "elif", "else", "except", "finally", "for", "from", "global", "if", "import", "in",
    "is", "lambda", "nonlocal", "not", "or", "pass", "raise", "return", "try", "while",
    "with", "yield", NULL};
static const char *const PY_CONSTANTES[] = {"False", "None", "True", NULL};
static const char *const JS_PALAVRAS[] = {
    "break", "case", "catch", "class", "const", "continue", "debugger", "default", "delete", "do",
    "else", "export", "extends", "finally", "for", "function", "if", "import", "in", "instanceof",
    "let", "new", "of", "return", "super", "switch", "this", "throw", "try", "typeof",
    "var", "void", "while", "with", "yield", "async", "await", "static", "get", "set",
    "from", "as", NULL};
static const char *const JS_CONSTANTES[] = {"true", "false", "null", "undefined", "NaN", "Infinity", NULL};
static const char *const TS_PALAVRAS[] = {
    "interface", "type", "enum", "namespace", "declare", "abstract", "implements", "readonly",
    "keyof", "infer", "is", "as", "satisfies", "private", "protected", "public", "override",
    "unique", "never", "unknown", "any", NULL};

/* Nomes aceitos por zhl_lang_de_nome; a extensao de arquivo usa a mesma tabela. */
static const struct { const char *nome; zhl_lang lang; } NOMES[] = {
    {"py", ZHL_PY}, {"python", ZHL_PY},
    {"js", ZHL_JS}, {"mjs", ZHL_JS}, {"cjs", ZHL_JS}, {"jsx", ZHL_JS}, {"javascript", ZHL_JS},
    {"ts", ZHL_TS}, {"tsx", ZHL_TS}, {"mts", ZHL_TS}, {"cts", ZHL_TS}, {"typescript", ZHL_TS},
    {NULL, ZHL_NENHUMA}};

static int ehpy(const Lx *x) { return x->e->lang == ZHL_PY; }
static int ehjs(const Lx *x) { return x->e->lang == ZHL_JS || x->e->lang == ZHL_TS; }

static int eh_digito(unsigned char c) { return c >= '0' && c <= '9'; }

static int eh_hex(unsigned char c) {
    return eh_digito(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/* Bytes >= 0x80 fazem parte do identificador (UTF-8 nunca quebra no meio). */
static int eh_inicio(const Lx *x, unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80
        || (c == '$' && ehjs(x));
}

static int eh_id(const Lx *x, unsigned char c) { return eh_inicio(x, c) || eh_digito(c); }

static unsigned char minuscula(unsigned char c) {
    return (c >= 'A' && c <= 'Z') ? (unsigned char)(c + ('a' - 'A')) : c;
}

static int igual(const char *w, size_t n, const char *k) {
    return strlen(k) == n && memcmp(w, k, n) == 0;
}

static int em_lista(const char *const *lista, const char *w, size_t n) {
    for (; *lista; lista++)
        if (igual(w, n, *lista)) return 1;
    return 0;
}

/* 2 constante, 1 palavra-chave, 0 nenhuma */
static int classifica(const Lx *x, const char *w, size_t n) {
    if (ehpy(x)) {
        if (em_lista(PY_CONSTANTES, w, n)) return 2;
        return em_lista(PY_PALAVRAS, w, n) ? 1 : 0;
    }
    if (em_lista(JS_CONSTANTES, w, n)) return 2;
    if (em_lista(JS_PALAVRAS, w, n)) return 1;
    if (x->e->lang == ZHL_TS && em_lista(TS_PALAVRAS, w, n)) return 1;
    return 0;
}

/* Emite [ini,fim) como classe c. Junta com o span anterior se for contiguo e da mesma classe.
 * Nunca escreve alem de max; o estado nao depende de max. */
static void emite(Lx *x, zhl_classe c, size_t ini, size_t fim) {
    if (fim <= ini) return;
    if (x->cnt > 0 && x->out[x->cnt - 1].classe == c && x->out[x->cnt - 1].fim == ini) {
        x->out[x->cnt - 1].fim = fim;
        return;
    }
    if (x->cnt >= x->max) return;
    x->out[x->cnt].ini = ini;
    x->out[x->cnt].fim = fim;
    x->out[x->cnt].classe = c;
    x->cnt++;
}

static void avanca(Lx *x, size_t k) {
    x->i += k;
    if (x->i > x->n) x->i = x->n;
}

static void empilha(zhl_estado *e, unsigned char tipo) {
    e->tipo[e->prof] = tipo;
    e->chaves[e->prof] = 0;
    e->prof++;
}

static void comentario_linha(Lx *x, size_t ini) {
    emite(x, ZHL_COMENTARIO, ini, x->n);
    x->i = x->n;
}

/* Procura "*\/" a partir de 'de'. Sem fecho na linha, o comentario continua na proxima. */
static void comentario_bloco(Lx *x, size_t ini, size_t de) {
    size_t j = de;
    while (j + 1 < x->n) {
        if (x->s[j] == '*' && x->s[j + 1] == '/') {
            x->e->bloco = 0;
            j += 2;
            emite(x, ZHL_COMENTARIO, ini, j);
            x->i = j;
            return;
        }
        j++;
    }
    x->e->bloco = 1;
    emite(x, ZHL_COMENTARIO, ini, x->n);
    x->i = x->n;
}

/* Texto de template (quadro de topo QUADRO_TEXTO): para no ` (fecha) ou ${ (abre codigo) */
static void texto_template(Lx *x) {
    zhl_estado *e = x->e;
    size_t ini = x->i;
    while (x->i < x->n) {
        unsigned char c = x->s[x->i];
        if (c == '\\') {
            avanca(x, 2);
        } else if (c == '`') {
            x->i++;
            emite(x, ZHL_STRING, ini, x->i);
            e->prof--;
            x->regex_ok = 0;
            return;
        } else if (c == '$' && x->i + 1 < x->n && x->s[x->i + 1] == '{' && e->prof < ZHL_PROFUNDIDADE) {
            x->i += 2;
            emite(x, ZHL_STRING, ini, x->i);
            empilha(e, QUADRO_CODIGO);
            x->regex_ok = 1;
            return;
        } else {
            x->i++;
        }
    }
    emite(x, ZHL_STRING, ini, x->n);
}

/* String simples: x->i aponta para a aspa; termina na aspa igual ou no fim da linha */
static void string_simples(Lx *x, size_t ini) {
    unsigned char q = x->s[x->i];
    size_t j = x->i + 1;
    while (j < x->n) {
        unsigned char c = x->s[j];
        if (c == '\\') {
            j += 2;
        } else if (c == q) {
            j++;
            break;
        } else {
            j++;
        }
    }
    if (j > x->n) j = x->n;
    emite(x, ZHL_STRING, ini, j);
    x->i = j;
}

/* String tripla Python aberta (e->aspas3): continua a partir de x->i */
static void string_tripla(Lx *x, size_t ini) {
    unsigned char q = x->e->aspas3;
    size_t j = x->i;
    while (j < x->n) {
        unsigned char c = x->s[j];
        if (c == '\\') {
            j += 2;
        } else if (c == q && j + 2 < x->n && x->s[j + 1] == q && x->s[j + 2] == q) {
            j += 3;
            x->e->aspas3 = 0;
            break;
        } else {
            j++;
        }
    }
    if (j > x->n) j = x->n;
    emite(x, ZHL_STRING, ini, j);
    x->i = j;
}

/* x->i aponta para a aspa de abertura; ini e o comeco do span (pode incluir prefixo) */
static void abre_string(Lx *x, size_t ini) {
    unsigned char q = x->s[x->i];
    if (ehpy(x) && x->i + 2 < x->n && x->s[x->i + 1] == q && x->s[x->i + 2] == q) {
        x->e->aspas3 = q;
        x->i += 3;
        string_tripla(x, ini);
    } else {
        string_simples(x, ini);
    }
}

/* Regex JS: x->i aponta para a barra. Fecha na mesma linha ou falha (vira divisao). */
static int regex(Lx *x) {
    const unsigned char *s = x->s;
    size_t j = x->i + 1;
    int classe = 0;
    while (j < x->n) {
        unsigned char c = s[j];
        if (c == '\\') {
            j += 2;
            continue;
        }
        if (classe) {
            if (c == ']') classe = 0;
        } else if (c == '[') {
            classe = 1;
        } else if (c == '/') {
            j++;
            while (j < x->n && eh_id(x, s[j])) j++;
            emite(x, ZHL_STRING, x->i, j);
            x->i = j;
            x->regex_ok = 0;
            return 1;
        }
        j++;
    }
    x->regex_morta = 1;
    return 0;
}

static int digito_da_base(unsigned char base, unsigned char c) {
    if (base == 'x') return eh_hex(c);
    if (base == 'b') return c == '0' || c == '1';
    return c >= '0' && c <= '7';
}

/* Numero a partir de ini (digito, ou '.' seguido de digito) */
static void numero(Lx *x, size_t ini) {
    const unsigned char *s = x->s;
    size_t n = x->n, i = ini;
    if (s[i] == '0' && i + 1 < n && ((s[i + 1] | 0x20) == 'x' || (s[i + 1] | 0x20) == 'b' || (s[i + 1] | 0x20) == 'o')) {
        unsigned char base = (unsigned char)(s[i + 1] | 0x20);
        i += 2;
        while (i < n && (digito_da_base(base, s[i]) || s[i] == '_')) i++;
    } else {
        while (i < n && (eh_digito(s[i]) || s[i] == '_')) i++;
        if (i + 1 < n && s[i] == '.' && eh_digito(s[i + 1])) {
            i++;
            while (i < n && (eh_digito(s[i]) || s[i] == '_')) i++;
        }
        if (i < n && (s[i] == 'e' || s[i] == 'E')) {
            size_t j = i + 1;
            if (j < n && (s[j] == '+' || s[j] == '-')) j++;
            if (j < n && eh_digito(s[j])) {
                i = j;
                while (i < n && (eh_digito(s[i]) || s[i] == '_')) i++;
            }
        }
    }
    if (i < n && ehjs(x) && s[i] == 'n') i++;
    else if (i < n && ehpy(x) && (s[i] == 'j' || s[i] == 'J')) i++;
    emite(x, ZHL_NUMERO, ini, i);
    x->i = i;
}

/* Prefixo de string Python: r u b f rb br fr rf (sem diferenciar maiusculas) */
static int prefixo_py(const unsigned char *w, size_t n) {
    unsigned char a, b;
    if (n == 1) {
        a = minuscula(w[0]);
        return a == 'r' || a == 'u' || a == 'b' || a == 'f';
    }
    if (n != 2) return 0;
    a = minuscula(w[0]);
    b = minuscula(w[1]);
    return (a == 'r' && (b == 'b' || b == 'f')) || (a == 'b' && b == 'r') || (a == 'f' && b == 'r');
}

/* Identificador ou palavra. x->i aponta para o primeiro byte. pt: depois de '.', esp: espera nome. */
static void identificador(Lx *x, size_t ini, int pt, int esp) {
    const unsigned char *s = x->s;
    size_t j = ini, n = x->n;
    int kw;
    while (j < n && eh_id(x, s[j])) j++;
    if (ehpy(x) && j < n && (s[j] == '"' || s[j] == '\'') && prefixo_py(s + ini, j - ini)) {
        x->i = j;
        abre_string(x, ini);
        x->regex_ok = 0;
        return;
    }
    x->i = j;
    {
        const char *w = (const char *)s + ini;
        size_t len = j - ini;

        if (esp && !(esp == 2 && (igual(w, len, "extends") || igual(w, len, "implements")))) {
            emite(x, ZHL_DEFINICAO, ini, j);
            x->regex_ok = 0;
            return;
        }
        kw = (ehjs(x) && pt) ? 0 : classifica(x, w, len);
        if (kw == 2) {
            emite(x, ZHL_CONSTANTE, ini, j);
            x->regex_ok = 0;
        } else if (kw == 1) {
            emite(x, ZHL_PALAVRA, ini, j);
            x->regex_ok = igual(w, len, "return") || igual(w, len, "typeof");
            if (igual(w, len, "class")) x->espera = 2;
            else if (igual(w, len, ehpy(x) ? "def" : "function")) x->espera = 1;
        } else {
            x->regex_ok = 0;
        }
    }
}

/* Decorador: x->i aponta para '@' (inicio ja verificado). Nome pontuado: @a.b.c */
static void decorador(Lx *x, size_t ini) {
    const unsigned char *s = x->s;
    size_t j = ini + 1, n = x->n;
    for (;;) {
        while (j < n && eh_id(x, s[j])) j++;
        if (j + 1 < n && s[j] == '.' && eh_inicio(x, s[j + 1])) {
            j++;
            continue;
        }
        break;
    }
    emite(x, ZHL_DECORADOR, ini, j);
    x->i = j;
    x->regex_ok = 0;
}

/* Um token de codigo (ou um espaco). Todo ramo avanca x->i. */
static void token_codigo(Lx *x) {
    zhl_estado *e = x->e;
    const unsigned char *s = x->s;
    size_t n = x->n, ini = x->i;
    unsigned char c = s[ini];
    int pt = x->ponto, esp = x->espera, prim = x->primeiro;
    int py = ehpy(x);

    if (c == ' ' || c == '\t' || c == '\v' || c == '\f' || c == '\r') {
        x->i++;
        return;
    }
    /* #nome depois de ponto (campo privado JS) continua sendo nome de membro */
    x->ponto = (!py && c == '#' && pt);
    x->espera = 0;
    x->primeiro = 0;

    if (py && c == '#') {
        comentario_linha(x, ini);
        return;
    }
    if (!py && c == '#' && ini == 0 && n > 1 && s[1] == '!') {
        comentario_linha(x, ini);
        return;
    }
    if (!py && c == '/') {
        if (ini + 1 < n && s[ini + 1] == '/') {
            comentario_linha(x, ini);
            return;
        }
        if (ini + 1 < n && s[ini + 1] == '*') {
            comentario_bloco(x, ini, ini + 2);
            return;
        }
        if (x->regex_ok && !x->regex_morta && regex(x)) return;
        x->i++;
        x->regex_ok = 0;
        return;
    }
    if (c == '"' || c == '\'') {
        abre_string(x, ini);
        x->regex_ok = 0;
        return;
    }
    if (!py && c == '`') {
        /* no codigo, a pilha tem no maximo ZHL_PROFUNDIDADE - 1 quadros: sempre cabe */
        x->i++;
        emite(x, ZHL_STRING, ini, x->i);
        empilha(e, QUADRO_TEXTO);
        x->regex_ok = 0;
        return;
    }
    if (eh_digito(c) || (c == '.' && ini + 1 < n && eh_digito(s[ini + 1]))) {
        numero(x, ini);
        x->regex_ok = 0;
        return;
    }
    if (eh_inicio(x, c)) {
        identificador(x, ini, pt, esp);
        return;
    }
    if (c == '@' && ini + 1 < n && eh_inicio(x, s[ini + 1]) && (!py || prim)) {
        decorador(x, ini);
        return;
    }
    if (!py && c == '.' && ini + 2 < n && s[ini + 1] == '.' && s[ini + 2] == '.') {
        x->i += 3;  /* espalhamento: nao conta como ponto */
        x->regex_ok = 1;
        return;
    }

    x->i++;
    switch (c) {
    case '.':
        x->ponto = !py;
        x->regex_ok = 0;
        break;
    case '{':
        if (e->prof) e->chaves[e->prof - 1]++;
        x->regex_ok = 1;
        break;
    case '}':
        if (e->prof && e->chaves[e->prof - 1] == 0) {
            e->prof--;
            emite(x, ZHL_STRING, ini, x->i);
            x->regex_ok = 0;
        } else {
            if (e->prof) e->chaves[e->prof - 1]--;
            x->regex_ok = 1;
        }
        break;
    case '(': case ',': case '=': case ':': case '[': case '!':
    case '&': case '|': case '?': case ';':
        x->regex_ok = 1;
        break;
    case '*':
        if (esp == 1) x->espera = 1;  /* function* nome */
        x->regex_ok = 0;
        break;
    default:
        x->regex_ok = 0;
        break;
    }
}

void zhl_inicia(zhl_estado *e, zhl_lang l) {
    memset(e, 0, sizeof *e);
    e->lang = l;
}

int zhl_linha(zhl_estado *e, const char *linha, size_t n, zhl_span *out, int max) {
    Lx x;
    if (e->lang == ZHL_NENHUMA) return 0;
    if (n > 0 && linha[n - 1] == '\r') n--;

    x.e = e;
    x.s = (const unsigned char *)linha;
    x.n = n;
    x.i = 0;
    x.out = out;
    x.max = max;
    x.cnt = 0;
    x.regex_ok = 1;
    x.ponto = 0;
    x.espera = 0;
    x.primeiro = 1;
    x.regex_morta = 0;

    while (x.i < n) {
        if (e->bloco) {
            comentario_bloco(&x, x.i, x.i);
        } else if (e->aspas3) {
            string_tripla(&x, x.i);
        } else if (e->prof && e->tipo[e->prof - 1] == QUADRO_TEXTO) {
            texto_template(&x);
        } else {
            token_codigo(&x);
        }
    }
    return x.cnt;
}

zhl_lang zhl_lang_de_nome(const char *nome_ou_extensao) {
    size_t i;
    if (!nome_ou_extensao) return ZHL_NENHUMA;
    for (i = 0; NOMES[i].nome; i++) {
        const char *a = NOMES[i].nome, *b = nome_ou_extensao;
        while (*a && *b && minuscula((unsigned char)*b) == (unsigned char)*a) { a++; b++; }
        if (!*a && !*b) return NOMES[i].lang;
    }
    return ZHL_NENHUMA;
}

/* Nome-base da proxima palavra de *p (depois de '/'), copiado para dst. 0 se acabou. */
static int proxima_palavra(const char **p, char *dst, size_t cap) {
    const char *ini, *base, *q;
    size_t k = 0;
    while (**p == ' ' || **p == '\t') (*p)++;
    if (**p == '\0' || **p == '\r' || **p == '\n') return 0;
    ini = *p;
    base = ini;
    for (q = ini; *q && *q != ' ' && *q != '\t' && *q != '\r' && *q != '\n'; q++)
        if (*q == '/') base = q + 1;
    for (q = base; *q && *q != ' ' && *q != '\t' && *q != '\r' && *q != '\n' && k + 1 < cap; q++)
        dst[k++] = *q;
    dst[k] = '\0';
    while (**p && **p != ' ' && **p != '\t' && **p != '\r' && **p != '\n') (*p)++;
    return 1;
}

static zhl_lang de_interprete(const char *nome) {
    const char *r;
    if (igual(nome, strlen(nome), "node")) return ZHL_JS;
    if (igual(nome, strlen(nome), "deno") || igual(nome, strlen(nome), "tsx")) return ZHL_TS;
    if (strncmp(nome, "python", 6) != 0) return ZHL_NENHUMA;
    for (r = nome + 6; *r; r++)
        if (!eh_digito((unsigned char)*r) && *r != '.') return ZHL_NENHUMA;
    return ZHL_PY;
}

static zhl_lang de_shebang(const char *l) {
    char nome[32];
    const char *p;
    int ok;
    if (!l || l[0] != '#' || l[1] != '!') return ZHL_NENHUMA;
    p = l + 2;
    if (!proxima_palavra(&p, nome, sizeof nome)) return ZHL_NENHUMA;
    if (igual(nome, strlen(nome), "env")) {
        /* pula opcoes (-S) e atribuicoes VAR=valor */
        do ok = proxima_palavra(&p, nome, sizeof nome);
        while (ok && (nome[0] == '-' || strchr(nome, '=')));
        if (!ok) return ZHL_NENHUMA;
    }
    return de_interprete(nome);
}

zhl_lang zhl_lang_de_arquivo(const char *caminho, const char *primeira_linha) {
    if (caminho) {
        const char *base = caminho, *p, *ponto = NULL;
        for (p = caminho; *p; p++)
            if (*p == '/') base = p + 1;
        for (p = base; *p; p++)
            if (*p == '.') ponto = p;
        if (ponto && ponto > base) {
            zhl_lang l = zhl_lang_de_nome(ponto + 1);
            if (l != ZHL_NENHUMA) return l;
        }
    }
    return de_shebang(primeira_linha);
}
