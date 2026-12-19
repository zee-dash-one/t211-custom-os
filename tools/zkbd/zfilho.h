#ifndef ZFILHO_H
#define ZFILHO_H

/* Protocolo do zterm como filho do zwatcher (zterm --filho <fd_cmd> <fd_evt>). Parte PURA: sem E/S; o zterm
 * traduz as acoes em E/S. Nasce OCULTO: nada e desenhado nem lido do toque ate o primeiro 'M' (o zwatcher
 * controla quem desenha). Nesse modo nao ha PIN nem trava por inatividade (o zwatcher bloqueia o aparelho).
 *
 * Comandos (zwatcher -> zterm, 1 byte cada):
 *   'M'  mostrar: o zterm pega o toque, redesenha a tela inteira (acao ZF_A_MOSTRA; o zterm confirma com
 *        zf_mostrou, ou zf_falhou se nao conseguiu abrir o toque, e segue oculto).
 *   'O'  ocultar: SEMPRE responde 'o' (exatamente um por 'O'), mesmo ja oculto. Visivel: para de desenhar,
 *        solta o toque e fecha teclado/popup/selecao antes do 'o'.
 *   outro byte: ignorado.
 * Eventos (zterm -> zwatcher, 1 byte cada):
 *   'o'  ocultei (resposta ao 'O').
 *   'v'  Voltar (KEY_BACK no event0 enquanto visivel): o zterm ja se ocultou; so sai com 'v' (nunca 'o').
 *   'a'  atividade (toque aceito), no maximo 1 a cada ZF_ATIV_MS.
 * Toque que ja estava na tela ao mostrar: ignorado ate soltar (zf_mostrou com dedo=1). */

#define ZF_CMD_MOSTRA 'M'
#define ZF_CMD_OCULTA 'O'
#define ZF_EVT_OCULTO 'o'
#define ZF_EVT_VOLTAR 'v'
#define ZF_EVT_ATIV 'a'
#define ZF_ATIV_MS 1000LL

/* acoes (bits) que o zterm executa, na ordem: OCULTA (para tudo), depois os eventos; MOSTRA abre o toque */
enum {
    ZF_A_OCULTA = 1,   /* para de desenhar, solta o toque, fecha teclado/popup/selecao (sem flush) */
    ZF_A_MOSTRA = 2,   /* abre o toque (regrab), redesenha a tela inteira; so o zf_mostrou/zf_falhou confirma */
    ZF_A_O = 4,        /* envia 'o' */
    ZF_A_V = 8,        /* envia 'v' */
    ZF_A_ATIV = 16     /* envia 'a' */
};

typedef struct {
    int visivel;       /* 1 = mostrando (toque aberto, desenha) */
    int ignora;        /* 1 = toque que ja estava na tela: ignorado ate o soltar */
    int tem_ativ;      /* 1 = ja mandou 'a' alguma vez */
    long long ult_ativ;/* ms monotonico do ultimo 'a' */
} zf_st;

void zf_init(zf_st *s);                          /* oculto, sem ignora */
/* byte do zwatcher: 'M' e 'O' geram acoes; outro byte = 0. 'O' sempre gera ZF_A_O (mesmo oculto). */
int zf_cmd(zf_st *s, int c);
/* KEY_BACK no event0: visivel -> OCULTA|V e fica oculto; oculto -> 0 (o zwatcher nao espera 'v' de quem ja saiu). */
int zf_voltar(zf_st *s);
/* confirmacao do ZF_A_MOSTRA: dedo = 1 se ja havia toque na tela (fica ignorado ate soltar) */
void zf_mostrou(zf_st *s, int dedo);
/* o zterm nao conseguiu abrir o toque ao mostrar: segue oculto (sem 'o', o 'M' nao pede resposta) */
void zf_falhou(zf_st *s);
/* 1 = o toque chega a tela (visivel e nao ignorado). down 0 = soltou (encerra o ignora). */
int zf_toque_passa(zf_st *s, int down);
/* ZF_A_ATIV se visivel e ja se passou ZF_ATIV_MS desde o ultimo 'a' (o primeiro sai ja). 0 caso contrario. */
int zf_atividade(zf_st *s, long long now_ms);
/* argumento de fd: so digitos (sem sinal, sem espaco, sem lixo no fim), 3..1023. 1 = ok, 0 = invalido. */
int zf_parse_fd(const char *s, int *fd);
/* os dois fds do --filho tem de ser diferentes (0/1/2 nunca: sao o terminal do zterm). */
int zf_fds_distintos(int fd_cmd, int fd_evt);

#endif
