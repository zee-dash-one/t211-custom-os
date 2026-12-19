/* Testes do protocolo do zterm --filho (zfilho.c): puro, sem E/S. */
#include <stdio.h>
#include <stdlib.h>
#include "../zfilho.h"

static int falhas;
#define CHECA(c) do { if (!(c)) { fprintf(stderr, "FALHA %s:%d: %s\n", __FILE__, __LINE__, #c); falhas++; } } while (0)

static void t_nasce_oculto(void)
{
    zf_st s;
    zf_init(&s);
    CHECA(s.visivel == 0);
    CHECA(zf_toque_passa(&s, 1) == 0);          /* oculto: nenhum toque chega */
    CHECA(zf_atividade(&s, 5000) == 0);         /* oculto: nenhuma atividade */
    CHECA(zf_voltar(&s) == 0);                  /* oculto: Voltar nao faz nada */
}

static void t_O_sempre_responde_o(void)
{
    zf_st s;
    zf_init(&s);
    CHECA(zf_cmd(&s, 'O') == ZF_A_O);           /* ja oculto: so 'o' */
    CHECA(zf_cmd(&s, 'O') == ZF_A_O);           /* dois 'O' seguidos: dois 'o' (um por pedido) */
    zf_mostrou(&s, 0);
    CHECA(zf_cmd(&s, 'O') == (ZF_A_OCULTA | ZF_A_O));   /* visivel: para tudo e responde */
    CHECA(zf_cmd(&s, 'O') == ZF_A_O);
}

static void t_M_mostra_uma_vez(void)
{
    zf_st s;
    zf_init(&s);
    CHECA(zf_cmd(&s, 'M') == ZF_A_MOSTRA);
    CHECA(s.visivel == 0);                       /* quem confirma e o zterm (zf_mostrou/zf_falhou) */
    zf_mostrou(&s, 0);
    CHECA(s.visivel == 1);
    CHECA(zf_cmd(&s, 'M') == 0);                 /* ja visivel: nada */
    zf_falhou(&s);
    CHECA(s.visivel == 0);                       /* sem toque: segue oculto */
}

static void t_byte_desconhecido(void)
{
    zf_st s;
    zf_init(&s);
    CHECA(zf_cmd(&s, 'X') == 0);
    CHECA(zf_cmd(&s, 'o') == 0);                 /* 'o' nao e comando: so o zterm manda 'o' */
    CHECA(zf_cmd(&s, 0) == 0);
    CHECA(zf_cmd(&s, 'v') == 0);
    CHECA(s.visivel == 0);
}

static void t_voltar(void)
{
    zf_st s;
    zf_init(&s);
    zf_mostrou(&s, 0);
    CHECA(zf_voltar(&s) == (ZF_A_OCULTA | ZF_A_V));   /* visivel: oculta, depois manda 'v' */
    CHECA(s.visivel == 0);
    CHECA(zf_voltar(&s) == 0);                   /* ja oculto: nao manda 'v' de novo */
    CHECA(zf_cmd(&s, 'O') == ZF_A_O);            /* o 'O' que chega depois ainda gera 'o' */
}

static void t_voltar_e_O_pendente(void)
{
    /* contrato: Voltar -> 'v'; o zwatcher manda 'O' (de um pedido anterior) e o zterm responde 'o' */
    zf_st s;
    zf_init(&s);
    zf_mostrou(&s, 0);
    CHECA(zf_voltar(&s) == (ZF_A_OCULTA | ZF_A_V));
    CHECA(zf_cmd(&s, 'O') == ZF_A_O);
}

static void t_atividade_1_por_segundo(void)
{
    zf_st s;
    zf_init(&s);
    zf_mostrou(&s, 0);
    CHECA(zf_atividade(&s, 10000) == ZF_A_ATIV); /* o primeiro sai ja */
    CHECA(zf_atividade(&s, 10500) == 0);         /* 500 ms depois: nao */
    CHECA(zf_atividade(&s, 10999) == 0);         /* 999 ms: nao */
    CHECA(zf_atividade(&s, 11000) == ZF_A_ATIV); /* 1000 ms: sai */
    CHECA(zf_atividade(&s, 11001) == 0);
}

static void t_atividade_relogio_longo(void)
{
    /* ms em 64 bits: passar de 2^31 nao estoura (o long do ARM tem 32 bits) */
    zf_st s;
    zf_init(&s);
    zf_mostrou(&s, 0);
    CHECA(zf_atividade(&s, 3000000000LL) == ZF_A_ATIV);
    CHECA(zf_atividade(&s, 3000000500LL) == 0);
    CHECA(zf_atividade(&s, 3000001000LL) == ZF_A_ATIV);
}

static void t_ignora_toque_que_ja_estava(void)
{
    /* dedo ja na tela ao mostrar: nada passa ate soltar; depois o toque e novo */
    zf_st s;
    zf_init(&s);
    zf_mostrou(&s, 1);
    CHECA(zf_toque_passa(&s, 1) == 0);           /* ainda o mesmo dedo */
    CHECA(zf_toque_passa(&s, 1) == 0);
    CHECA(zf_toque_passa(&s, 0) == 0);           /* soltou: ninguem passa */
    CHECA(zf_toque_passa(&s, 1) == 1);           /* toque novo passa */
    CHECA(zf_toque_passa(&s, 0) == 1);
}

static void t_sem_dedo_passa_direto(void)
{
    zf_st s;
    zf_init(&s);
    zf_mostrou(&s, 0);
    CHECA(zf_toque_passa(&s, 1) == 1);
    CHECA(zf_toque_passa(&s, 0) == 1);
}

static void t_ocultar_limpa_ignora(void)
{
    zf_st s;
    zf_init(&s);
    zf_mostrou(&s, 1);
    zf_cmd(&s, 'O');
    zf_mostrou(&s, 0);                           /* mostra de novo sem dedo: passa */
    CHECA(zf_toque_passa(&s, 1) == 1);
}

static void t_parse_fd(void)
{
    int fd = -7;
    CHECA(zf_parse_fd("3", &fd) == 1 && fd == 3);
    CHECA(zf_parse_fd("1023", &fd) == 1 && fd == 1023);
    CHECA(zf_parse_fd("1024", &fd) == 0);
    CHECA(zf_parse_fd("2", &fd) == 0);           /* 0/1/2 nunca */
    CHECA(zf_parse_fd("0", &fd) == 0);
    CHECA(zf_parse_fd("", &fd) == 0);
    CHECA(zf_parse_fd(NULL, &fd) == 0);
    CHECA(zf_parse_fd("-3", &fd) == 0);
    CHECA(zf_parse_fd("+3", &fd) == 0);
    CHECA(zf_parse_fd(" 3", &fd) == 0);
    CHECA(zf_parse_fd("3x", &fd) == 0);
    CHECA(zf_parse_fd("0x3", &fd) == 0);
    CHECA(zf_parse_fd("99999999999999999999", &fd) == 0);
}

static void t_fds_distintos(void)
{
    CHECA(zf_fds_distintos(3, 4) == 1);
    CHECA(zf_fds_distintos(3, 3) == 0);
    CHECA(zf_fds_distintos(2, 4) == 0);
    CHECA(zf_fds_distintos(4, 1) == 0);
}

int main(void)
{
    t_nasce_oculto();
    t_O_sempre_responde_o();
    t_M_mostra_uma_vez();
    t_byte_desconhecido();
    t_voltar();
    t_voltar_e_O_pendente();
    t_atividade_1_por_segundo();
    t_atividade_relogio_longo();
    t_ignora_toque_que_ja_estava();
    t_sem_dedo_passa_direto();
    t_ocultar_limpa_ignora();
    t_parse_fd();
    t_fds_distintos();
    if (falhas) { fprintf(stderr, "%d falha(s)\n", falhas); return 1; }
    printf("test_zfilho: ok\n");
    return 0;
}
