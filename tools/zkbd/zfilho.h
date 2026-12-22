#ifndef ZFILHO_H
#define ZFILHO_H

/* Protocolo do zterm como filho do zwatcher (zterm --filho <fd_cmd> <fd_evt>). Parte PURA: sem E/S; o zterm
 * traduz as acoes em E/S. Nasce OCULTO: nada e desenhado nem lido do toque ate o primeiro 'M' (o zwatcher
 * controla quem desenha). Nesse modo nao ha PIN nem trava por inatividade (o zwatcher bloqueia o aparelho).
 *
 * Comandos (zwatcher -> zterm, 1 byte cada):
 *   'M'  mostrar: o zterm abre o toque e redesenha a tela inteira (ZF_A_MOSTRA). Confirma com zf_mostrou; se
 *        nao conseguiu abrir o toque, responde 'x' (zf_falhou) e segue oculto, sem desenhar.
 *   'O'  ocultar: SEMPRE responde 'o' (exatamente um por 'O'), mesmo ja oculto. Visivel: para de desenhar,
 *        solta o toque, fecha teclado/popup/selecao e pinta o fb de preto antes do 'o'.
 *   outro byte: ignorado.
 * Eventos (zterm -> zwatcher, 1 byte cada):
 *   'o'  ocultei (resposta ao 'O').
 *   'v'  Voltar (KEY_BACK no event0 enquanto visivel): o zterm ja se ocultou; so sai com 'v' (nunca 'o').
 *   'a'  atividade = SO toque (Ruling 8): toque aceito, no maximo 1 a cada ZF_ATIV_MS. Saida do shell nao e
 *        atividade e nao segura a tela.
 *   'x'  nao consegui mostrar (sem toque/grab): segue oculto. Resposta ao 'M' que falhou.
 * Fim: EOF no fd_cmd (o zwatcher caiu) = o zterm pinta a tela de preto (se estava visivel), encerra o shell e sai.
 * Toque que ja estava na tela ao mostrar: nao chega ao zterm (o aparelho entrega so eventos novos ao abrir). */

#define ZF_CMD_MOSTRA 'M'
#define ZF_CMD_OCULTA 'O'
#define ZF_EVT_OCULTO 'o'
#define ZF_EVT_VOLTAR 'v'
#define ZF_EVT_ATIV 'a'
#define ZF_EVT_NAO_MOSTROU 'x'
#define ZF_ATIV_MS 1000LL

/* acoes (bits) que o zterm executa, na ordem: OCULTA (para tudo), depois os eventos; MOSTRA abre o toque */
enum {
    ZF_A_OCULTA = 1,   /* para de desenhar, solta o toque, fecha teclado/popup/selecao e pinta o fb de preto */
    ZF_A_MOSTRA = 2,   /* abre o toque (grab), redesenha a tela inteira; zf_mostrou/zf_falhou confirma */
    ZF_A_O = 4,        /* envia 'o' */
    ZF_A_V = 8,        /* envia 'v' */
    ZF_A_ATIV = 16,    /* envia 'a' */
    ZF_A_X = 32        /* envia 'x' (nao consegui mostrar) */
};

typedef struct {
    int visivel;       /* 1 = mostrando (toque aberto, desenha) */
    int tem_ativ;      /* 1 = ja mandou 'a' alguma vez */
    long long ult_ativ;/* ms monotonico (64 bits) do ultimo 'a' */
} zf_st;

void zf_init(zf_st *s);                          /* oculto */
/* byte do zwatcher: 'M' e 'O' geram acoes; outro byte = 0. 'O' sempre gera ZF_A_O (mesmo oculto). */
int zf_cmd(zf_st *s, int c);
/* KEY_BACK no event0: visivel -> OCULTA|V e fica oculto; oculto -> 0 (o zwatcher nao espera 'v' de quem ja saiu). */
int zf_voltar(zf_st *s);
/* o zterm abriu o toque e redesenhou: passa a visivel */
void zf_mostrou(zf_st *s);
/* o zterm nao conseguiu abrir o toque ao mostrar: segue oculto. Devolve ZF_A_X (o zterm envia 'x'). */
int zf_falhou(zf_st *s);
/* ZF_A_ATIV se visivel e ja se passou ZF_ATIV_MS desde o ultimo 'a' (o primeiro sai ja). 0 caso contrario. */
int zf_atividade(zf_st *s, long long now_ms);
/* argumento de fd: so digitos (sem sinal, sem espaco, sem lixo no fim), 3..1023. 1 = ok, 0 = invalido. */
int zf_parse_fd(const char *s, int *fd);
/* os dois fds do --filho tem de ser diferentes (0/1/2 nunca: sao o terminal do zterm). */
int zf_fds_distintos(int fd_cmd, int fd_evt);

#endif
