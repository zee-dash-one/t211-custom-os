/* Teste do nucleo zpingate (sem aparelho): E/S do PIN falsa com a semantica do zpin.
 * Cada caso confere valores literais. Mutacoes: ver o relatorio da tarefa 4. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "zpingate.h"
#include "zpin.h"

static int falhas;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); falhas++; } } while (0)

/* ---- PIN falso (semantica do zpin_check/zpin_set/state/lock/fails) ---- */
static struct {
    int st;                 /* 0 ok, 1 sem PIN, 2 corrompido, 3 bloqueado */
    char pin[13];
    int fails, left;
    int check_nowrite;      /* 1: zpin_check devolve -2 */
    int set_fail;           /* 1: zpin_set falha */
    int calls_set, calls_check;
    char ultimo[13];        /* ultimo PIN enviado a check/set (so o teste ve) */
} F;

static int f_check(void *c, const char *p)
{
    (void)c;
    F.calls_check++;
    snprintf(F.ultimo, sizeof F.ultimo, "%s", p);
    if (F.check_nowrite) return -2;
    if (F.st == 3) return 3;
    if (F.st == 1 || F.st == 2) return F.st;
    if (strcmp(p, F.pin) == 0) { F.fails = 0; return 0; }
    F.fails++;
    if (F.fails >= 5) { F.st = 3; F.left = 30; }
    return -1;
}
static int f_set(void *c, const char *p)
{
    (void)c;
    F.calls_set++;
    if (F.set_fail) return -1;
    snprintf(F.pin, sizeof F.pin, "%s", p);
    F.st = 0;
    F.fails = 0;
    return 0;
}
static int f_state(void *c) { (void)c; return F.st; }
static int f_left(void *c) { (void)c; return F.st == 3 ? F.left : 0; }
static int f_fails(void *c) { (void)c; return F.fails; }

static const zpg_pin_ops OPS = {f_check, f_set, f_state, f_left, f_fails, NULL};

static void reset_fake(int st, const char *pin)
{
    memset(&F, 0, sizeof F);
    F.st = st;
    if (pin) snprintf(F.pin, sizeof F.pin, "%s", pin);
}

/* ---- teclas ---- */
static zkey dig(char c)
{
    zkey k;
    memset(&k, 0, sizeof k);
    k.cp = (unsigned char)c;
    return k;
}
static zkey spec(int sp)
{
    zkey k;
    memset(&k, 0, sizeof k);
    k.special = sp;
    return k;
}
static void digita(zpg_st *s, const char *t)
{
    for (; *t; t++) { zkey k = dig(*t); zpg_tecla(s, &k); }
}
static void enter(zpg_st *s) { zkey k = spec(ZS_ENTER); zpg_tecla(s, &k); }

static zpingate_cfg cfg_base(zpg_modo m, int pode)
{
    zpingate_cfg c;
    memset(&c, 0, sizeof c);
    c.modo = m;
    c.pode_criar = pode;
    return c;
}

static void t_desbloquear_ok(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    reset_fake(0, "1234");
    zpg_init(&s, &c, &OPS);
    CHECK(!zpg_fim(&s));
    digita(&s, "123");
    enter(&s);                        /* 3 digitos: recado, limpa, sem enviar */
    CHECK(!zpg_fim(&s));
    CHECK(F.calls_check == 0);
    CHECK(s.len == 0);
    digita(&s, "1234");
    enter(&s);
    CHECK(zpg_fim(&s));
    CHECK(s.res == ZPG_OK);
    CHECK(F.calls_check == 1);
    CHECK(strcmp(F.ultimo, "1234") == 0);
    CHECK(F.calls_set == 0);
}

static void t_erros_e_bloqueio(void)
{
    zpg_st s;
    zpg_view v;
    int i;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    reset_fake(0, "1234");
    zpg_init(&s, &c, &OPS);
    for (i = 0; i < 4; i++) { digita(&s, "0000"); enter(&s); }
    CHECK(!zpg_fim(&s));
    zpg_ver(&s, &v);
    CHECK(strcmp(v.linha, "Erros: 4 de 5") == 0);
    CHECK(strcmp(v.msg, "PIN errado") == 0);
    digita(&s, "0000"); enter(&s);     /* 5o erro: bloqueia */
    CHECK(!zpg_fim(&s));
    zpg_ver(&s, &v);
    CHECK(v.bloqueado == 1);
    CHECK(strcmp(v.linha, "Bloqueado: aguarde 30 s") == 0);
    digita(&s, "1234"); enter(&s);     /* bloqueado: o campo nao aceita nada */
    CHECK(s.len == 0);
    CHECK(F.calls_check == 5);
    F.left = 0;                        /* acabou o bloqueio: volta a pedir (com o PIN certo) */
    F.st = 0;
    zpg_tique(&s);
    zpg_ver(&s, &v);
    CHECK(v.bloqueado == 0);
    CHECK(strcmp(v.titulo, "Digite o PIN") == 0);
    digita(&s, "1234"); enter(&s);
    CHECK(zpg_fim(&s) && s.res == ZPG_OK);
}

static void t_sem_pin_sem_criar(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    reset_fake(1, NULL);
    zpg_init(&s, &c, &OPS);
    CHECK(zpg_fim(&s));
    CHECK(s.res == ZPG_FECHA);
    CHECK(F.calls_set == 0);
    CHECK(zpg_motivo(s.res) != NULL);
}

/* PIN apagado com a tela de desbloquear aberta: nunca vira criacao (sem pode_criar) */
static void t_apagado_no_envio_fecha(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    reset_fake(0, "1234");
    zpg_init(&s, &c, &OPS);
    F.st = 1;                          /* o arquivo sumiu */
    digita(&s, "1234"); enter(&s);
    CHECK(zpg_fim(&s));
    CHECK(s.res == ZPG_FECHA);
    CHECK(F.calls_set == 0);
    CHECK(s.tela != ZPG_T_CRIAR);
}

/* mesmo caso, mas com o bloqueio expirando e o PIN corrompido */
static void t_apagado_no_bloqueio_fecha(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    reset_fake(3, "1234");
    F.left = 1;
    zpg_init(&s, &c, &OPS);
    CHECK(!zpg_fim(&s));
    F.left = 0;
    F.st = 2;                          /* corrompido quando o bloqueio acaba */
    zpg_tique(&s);
    CHECK(zpg_fim(&s));
    CHECK(s.res == ZPG_FECHA);
    CHECK(F.calls_set == 0);
}

static void t_boot_sem_pin_cria(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 1);
    reset_fake(1, NULL);
    zpg_init(&s, &c, &OPS);
    CHECK(!zpg_fim(&s));
    CHECK(s.tela == ZPG_T_CRIAR);
    digita(&s, "5678"); enter(&s);
    CHECK(!zpg_fim(&s));
    digita(&s, "5678"); enter(&s);
    CHECK(zpg_fim(&s) && s.res == ZPG_OK);
    CHECK(F.calls_set == 1);
    CHECK(strcmp(F.pin, "5678") == 0);
}

static void t_criar_confere_e_refaz(void)
{
    zpg_st s;
    zpg_view v;
    zpingate_cfg c = cfg_base(ZPG_CRIAR, 1);
    reset_fake(1, NULL);
    zpg_init(&s, &c, &OPS);
    digita(&s, "1111"); enter(&s);
    zpg_ver(&s, &v);
    CHECK(strcmp(v.titulo, "Repita o PIN") == 0);
    digita(&s, "1112"); enter(&s);
    CHECK(!zpg_fim(&s));
    CHECK(F.calls_set == 0);
    zpg_ver(&s, &v);
    CHECK(strcmp(v.msg, "Nao confere: comece de novo") == 0);
    CHECK(strcmp(v.titulo, "Crie um PIN") == 0);
    digita(&s, "2222"); enter(&s);
    digita(&s, "2222"); enter(&s);
    CHECK(s.res == ZPG_OK);
    CHECK(strcmp(F.pin, "2222") == 0);
}

static void t_criar_com_pin_nao_sobrescreve(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_CRIAR, 1);
    reset_fake(0, "1234");
    zpg_init(&s, &c, &OPS);
    CHECK(s.tela == ZPG_T_PEDIR);      /* criar com PIN existente: pede o atual, nao grava */
    CHECK(F.calls_set == 0);
}

static void t_gravar_falha(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_CRIAR, 1);
    reset_fake(1, NULL);
    F.set_fail = 1;
    zpg_init(&s, &c, &OPS);
    digita(&s, "3333"); enter(&s);
    digita(&s, "3333"); enter(&s);
    CHECK(zpg_fim(&s) && s.res == ZPG_GRAVAR);
    CHECK(zpg_motivo(s.res) != NULL);
}

static void t_sem_escrita(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    reset_fake(0, "1234");
    F.check_nowrite = 1;
    zpg_init(&s, &c, &OPS);
    digita(&s, "1234"); enter(&s);
    CHECK(zpg_fim(&s) && s.res == ZPG_SEMESCRITA);
}

static void t_esc(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    zkey esc = spec(ZS_ESC);
    reset_fake(0, "1234");
    zpg_init(&s, &c, &OPS);
    zpg_tecla(&s, &esc);
    CHECK(!zpg_fim(&s));               /* desbloquear: ESC nao sai */
    c.esc_sai = 1;
    zpg_init(&s, &c, &OPS);
    zpg_tecla(&s, &esc);
    CHECK(zpg_fim(&s) && s.res == ZPG_CANCEL);
    c = cfg_base(ZPG_TROCAR, 1);
    zpg_init(&s, &c, &OPS);
    zpg_tecla(&s, &esc);
    CHECK(zpg_fim(&s) && s.res == ZPG_CANCEL);
    CHECK(strcmp(F.pin, "1234") == 0 && F.calls_set == 0);
}

static void t_trocar(void)
{
    zpg_st s;
    zpg_view v;
    zpingate_cfg c = cfg_base(ZPG_TROCAR, 1);
    reset_fake(0, "1234");
    zpg_init(&s, &c, &OPS);
    digita(&s, "0000"); enter(&s);     /* PIN atual errado: segue na tela */
    CHECK(!zpg_fim(&s) && F.calls_set == 0);
    digita(&s, "1234"); enter(&s);     /* certo: pede o novo */
    zpg_ver(&s, &v);
    CHECK(strcmp(v.msg, "PIN atual certo: digite o novo") == 0);
    CHECK(s.tela == ZPG_T_CRIAR);
    digita(&s, "7777"); enter(&s);
    digita(&s, "7777"); enter(&s);
    CHECK(zpg_fim(&s) && s.res == ZPG_OK);
    CHECK(strcmp(F.pin, "7777") == 0);
}

static void t_trocar_cancelar_mantem(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_TROCAR, 1);
    reset_fake(0, "1234");
    zpg_init(&s, &c, &OPS);
    digita(&s, "1234"); enter(&s);
    digita(&s, "9999"); enter(&s);     /* novo gravado so depois de repetir */
    CHECK(!zpg_fim(&s) && F.calls_set == 0);
    zpg_sinal(&s, ZPG_SINAL_OCIOSO);
    CHECK(zpg_fim(&s) && s.res == ZPG_OCIOSO);
    CHECK(strcmp(F.pin, "1234") == 0);
}

static void t_teclas(void)
{
    zpg_st s;
    zpg_view v;
    zkey ok = spec(ZS_OK), bk = spec(ZS_BKSP), a = dig('a');
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    int i;
    reset_fake(0, "1234");
    zpg_init(&s, &c, &OPS);
    zpg_tecla(&s, &a);                 /* letra: nada */
    CHECK(s.len == 0);
    digita(&s, "12");
    zpg_tecla(&s, &bk);                /* "1" */
    CHECK(s.len == 1);
    digita(&s, "234");                 /* "1234" */
    zpg_ver(&s, &v);
    CHECK(v.pontos == 4);
    zpg_tecla(&s, &ok);                /* ✓ OK = Enter */
    CHECK(zpg_fim(&s) && s.res == ZPG_OK);
    reset_fake(0, "123456789012");
    zpg_init(&s, &c, &OPS);
    for (i = 0; i < 20; i++) { zkey k = dig('1'); zpg_tecla(&s, &k); }
    zpg_ver(&s, &v);
    CHECK(v.pontos == ZPG_PIN_MAX);    /* 12 digitos no maximo */
}

static void t_toque_ignorado(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    reset_fake(0, "1234");
    c.ignora_ate_soltar = 1;                 /* dedo ja estava na tela ao abrir */
    zpg_init(&s, &c, &OPS);
    CHECK(zpg_filtra_toque(&s, 1) == 1);   /* ainda preso: ignora */
    CHECK(zpg_filtra_toque(&s, 1) == 1);
    CHECK(zpg_filtra_toque(&s, 0) == 1);   /* soltou: engole o soltar e libera */
    CHECK(zpg_filtra_toque(&s, 1) == 0);   /* toque novo passa */
    CHECK(zpg_filtra_toque(&s, 0) == 0);
    /* sem dedo na tela ao abrir: o primeiro toque real nao e engolido */
    zpg_init(&s, &c, &OPS);
    CHECK(zpg_filtra_toque(&s, -1) == 0);  /* tique sem dedo libera */
    CHECK(zpg_filtra_toque(&s, 1) == 0);   /* primeiro toque passa */
    c.ignora_ate_soltar = 0;
    zpg_init(&s, &c, &OPS);
    CHECK(zpg_filtra_toque(&s, 1) == 0);
}

static void t_sinais(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    reset_fake(0, "1234");
    zpg_init(&s, &c, &OPS);
    zpg_sinal(&s, ZPG_SINAL_EXTERNO);
    CHECK(zpg_fim(&s) && s.res == ZPG_INTERROMPIDO);
    zpg_init(&s, &c, &OPS);
    zpg_sinal(&s, ZPG_SINAL_IO);
    CHECK(zpg_fim(&s) && s.res == ZPG_IO);
    CHECK(zpg_motivo(s.res) != NULL);
    zpg_init(&s, &c, &OPS);
    zpg_sinal(&s, ZPG_SINAL_LIMITE);
    CHECK(zpg_fim(&s) && s.res == ZPG_CANCEL);
}

static void t_redesenha_so_mudanca(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    zkey k = dig('5');
    reset_fake(0, "1234");
    zpg_init(&s, &c, &OPS);
    CHECK(zpg_mudou(&s, 0) == 1);      /* primeira tela */
    CHECK(zpg_mudou(&s, 0) == 0);      /* nada mudou */
    zpg_tique(&s);
    CHECK(zpg_mudou(&s, 0) == 0);
    zpg_tecla(&s, &k);
    CHECK(zpg_mudou(&s, 0) == 1);      /* um digito a mais */
    CHECK(zpg_mudou(&s, 0) == 0);
    CHECK(zpg_mudou(&s, 1) == 1);      /* teclado (layer/popup) mudou */
    CHECK(zpg_mudou(&s, 0) == 0);
    digita(&s, "234"); enter(&s);      /* 4 digitos: envia, errado */
    CHECK(zpg_mudou(&s, 0) == 1);
}

static void t_bloqueio_redesenha(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    reset_fake(3, "1234");
    F.left = 30;
    zpg_init(&s, &c, &OPS);
    CHECK(zpg_mudou(&s, 0) == 1);
    F.left = 29;
    zpg_tique(&s);
    CHECK(zpg_mudou(&s, 0) == 1);      /* o contador mudou: redesenha */
    zpg_tique(&s);
    CHECK(zpg_mudou(&s, 0) == 0);
}

static void t_alerta(void)
{
    zpg_st s;
    zpg_view v;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    reset_fake(0, "1234");
    c.alerta = "Bateria baixa";
    zpg_init(&s, &c, &OPS);
    zpg_ver(&s, &v);
    CHECK(v.alerta != NULL && strcmp(v.alerta, "Bateria baixa") == 0);
    CHECK(strcmp(v.titulo, "Digite o PIN") == 0);
}

static void t_pin_fora_do_texto(void)
{
    zpg_st s;
    zpg_view v;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    reset_fake(0, "1234");
    zpg_init(&s, &c, &OPS);
    digita(&s, "9876"); enter(&s);     /* errado */
    zpg_ver(&s, &v);
    CHECK(strstr(v.msg, "9876") == NULL);
    CHECK(strstr(v.linha, "9876") == NULL);
    CHECK(strstr(s.msg, "9876") == NULL);
}


/* ---- PIN real (zpin) em diretorio de teste: /etc/zterm nunca e tocado ---- */
static long long fake_now = 1000000;
static const char *fake_boot = "boot-zpg-teste";
static long long clk_fake(void) { return fake_now; }
static const char *bid_fake(void) { return fake_boot; }

static void t_zpin_real(void)
{
    const char *dir = "build/zpg_pin";
    zpg_st s;
    zpg_view v;
    zpingate_cfg c;
    mkdir("build", 0700);
    mkdir(dir, 0700);
    unlink("build/zpg_pin/pin");
    unlink("build/zpg_pin/pin.lock");
    CHECK(zpin_init(dir) == 0);
    zpin_hooks(clk_fake, bid_fake);
    zpin_test_faults(0, 0);
    CHECK(zpin_set("1234") == 0);
    c = cfg_base(ZPG_DESBLOQUEAR, 0);
    zpg_init(&s, &c, &zpg_ops_zpin);
    CHECK(s.tela == ZPG_T_PEDIR);
    /* o PIN do dono continua valendo: certo abre */
    digita(&s, "0000"); enter(&s);
    CHECK(zpin_fails() == 1);
    zpg_ver(&s, &v);
    CHECK(strcmp(v.linha, "Erros: 1 de 5") == 0);
    digita(&s, "1111"); enter(&s); digita(&s, "2222"); enter(&s);
    digita(&s, "3333"); enter(&s); digita(&s, "4444"); enter(&s);
    CHECK(s.tela == ZPG_T_BLOQUEADO);
    zpg_ver(&s, &v);
    CHECK(strcmp(v.linha, "Bloqueado: aguarde 30 s") == 0);
    CHECK(zpin_fails() == 5);
    fake_now += 29999;
    zpg_tique(&s);
    zpg_ver(&s, &v);
    CHECK(s.tela == ZPG_T_BLOQUEADO);
    CHECK(strcmp(v.linha, "Bloqueado: aguarde 1 s") == 0);
    fake_now += 1;
    zpg_tique(&s);
    zpg_ver(&s, &v);
    CHECK(s.tela == ZPG_T_PEDIR);
    CHECK(strcmp(v.titulo, "Digite o PIN") == 0);
    digita(&s, "1234"); enter(&s);
    CHECK(zpg_fim(&s) && s.res == ZPG_OK);
    /* falha de E/S real: contador nao zera -> SEMESCRITA; nada abre */
    zpg_init(&s, &c, &zpg_ops_zpin);
    zpin_test_faults(0, 1);
    digita(&s, "1234"); enter(&s);
    CHECK(zpg_fim(&s) && s.res == ZPG_SEMESCRITA);
    zpin_test_faults(0, 0);
    /* sem PIN e sem pode_criar: fecha, nunca cria */
    unlink("build/zpg_pin/pin");
    zpg_init(&s, &c, &zpg_ops_zpin);
    CHECK(zpg_fim(&s) && s.res == ZPG_FECHA);
    /* criar: gravar falha -> GRAVAR; depois grava de verdade */
    c = cfg_base(ZPG_DESBLOQUEAR, 1);
    zpin_test_faults(1, 0);
    zpg_init(&s, &c, &zpg_ops_zpin);
    CHECK(s.tela == ZPG_T_CRIAR);
    digita(&s, "2468"); enter(&s); digita(&s, "2468"); enter(&s);
    CHECK(zpg_fim(&s) && s.res == ZPG_GRAVAR);
    zpin_test_faults(0, 0);
    zpg_init(&s, &c, &zpg_ops_zpin);
    digita(&s, "2468"); enter(&s); digita(&s, "2468"); enter(&s);
    CHECK(zpg_fim(&s) && s.res == ZPG_OK);
    CHECK(zpin_check("2468") == 0);
}

/* ---- teclado do PIN com o zkbd real: sem popup; toque longo parado digita 1; arrasto sobre o digito cancela ---- */
static int conta_teclas(zkey *out, int n, int *nd, int *nout)
{
    int i;
    for (i = 0; i < n; i++) {
        if (out[i].special == 0 && out[i].cp == '5') (*nd)++;
        else (*nout)++;
    }
    return n;
}

static void teclado_gesto(int longo, int arrasto, int *nd, int *nout, int *popup)
{
    zkbd_state k;
    zkbd_view v;
    ztouch ev;
    zkey out[8];
    int i, n, t, x = 0, y = 0;
    *nd = 0;
    *nout = 0;
    for (i = 0; i < ZK_NKEYS; i++)
        if (ZK_KEYS[i].layer == 1 && !strcmp(ZK_KEYS[i].label, "5")) {
            x = ZK_KEYS[i].r.x + ZK_KEYS[i].r.w / 2;
            y = ZK_KEYS[i].r.y + ZK_KEYS[i].r.h / 2;
            break;
        }
    zkbd_init(&k);
    zpg_teclado_pin(&k);
    CHECK(k.popups == 0);
    ev.down = 1; ev.x = x; ev.y = y; ev.ms = 0;
    n = zkbd_touch(&k, &ev, out, 8);
    conta_teclas(out, n, nd, nout);
    if (longo)
        for (t = 100; t <= 1200; t += 100) {
            ev.down = -1; ev.x = x; ev.y = y; ev.ms = t;
            n = zkbd_touch(&k, &ev, out, 8);
            conta_teclas(out, n, nd, nout);
        }
    if (arrasto) {
        ev.down = 1; ev.x = x + arrasto; ev.y = y; ev.ms = 1300;
        n = zkbd_touch(&k, &ev, out, 8);
        conta_teclas(out, n, nd, nout);
    }
    ev.down = 0; ev.x = x + arrasto; ev.y = y; ev.ms = 1400;
    n = zkbd_touch(&k, &ev, out, 8);
    conta_teclas(out, n, nd, nout);
    zkbd_view_of(&k, &v);
    *popup = v.popup_open;
}

static void t_teclado_sem_popup(void)
{
    int nd, nout, popup;
    teclado_gesto(1, 0, &nd, &nout, &popup);     /* toque longo parado: um digito, sem popup */
    CHECK(popup == 0);
    CHECK(nd == 1);
    CHECK(nout == 0);
    teclado_gesto(0, 0, &nd, &nout, &popup);     /* toque curto */
    CHECK(popup == 0 && nd == 1 && nout == 0);
    teclado_gesto(1, 150, &nd, &nout, &popup);   /* toque longo e arrasto: cancela, sem popup nem outra tecla */
    CHECK(popup == 0);
    CHECK(nd == 0);
    CHECK(nout == 0);
}

/* ---- cfg zerado nunca cria; zterm: boot cria, trava nao, troca cria ---- */
static void t_cfg_zerado_nao_cria(void)
{
    zpg_st s;
    zpingate_cfg c;
    memset(&c, 0, sizeof c);
    c.modo = ZPG_DESBLOQUEAR;
    reset_fake(1, NULL);
    zpg_init(&s, &c, &OPS);
    CHECK(zpg_fim(&s) && s.res == ZPG_FECHA);
    c.modo = ZPG_TROCAR;
    reset_fake(2, NULL);
    zpg_init(&s, &c, &OPS);
    CHECK(zpg_fim(&s) && s.res == ZPG_FECHA);      /* troca sem PIN e sem pode_criar: erro */
    CHECK(F.calls_set == 0);
}

static void t_cfg_zterm(void)
{
    zpingate_cfg c;
    zpg_cfg_zterm(&c, 0, 0);                        /* boot */
    CHECK(c.modo == ZPG_DESBLOQUEAR && c.pode_criar == 1 && c.esc_sai == 1 && c.ext_fd_on == 0);
    zpg_cfg_zterm(&c, 0, 1);                        /* trava com shell vivo */
    CHECK(c.modo == ZPG_DESBLOQUEAR && c.pode_criar == 0);
    zpg_cfg_zterm(&c, 1, 0);                        /* --trocar-pin */
    CHECK(c.modo == ZPG_TROCAR && c.pode_criar == 1);
}

static void t_fd_externo(void)
{
    zpingate_cfg c;
    memset(&c, 0, sizeof c);
    CHECK(zpg_fd_externo(&c) == -1);                /* zerado: sem fd (nao e stdin) */
    c.ext_fd_on = 1;
    c.ext_fd = 7;
    CHECK(zpg_fd_externo(&c) == 7);
}

static void t_dir(void)
{
    char longo[400];
    memset(longo, 'a', sizeof longo - 1);
    longo[sizeof longo - 1] = 0;
    CHECK(zpg_dir(NULL) == 0);                      /* NULL volta a /etc/zterm: nao falha */
    CHECK(zpg_dir(longo) == ZPG_LEITURA);           /* caminho invalido: fecha com erro */
    CHECK(zpg_dir("build/zpg_pin") == 0);
}

/* apaga o que foi digitado em toda saida: cancelar, ocioso, limite, externo, erro */
static void t_apaga_em_toda_saida(void)
{
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_CRIAR, 1);
    zkey esc = spec(ZS_ESC);
    int caso;
    c.esc_sai = 1;
    for (caso = 0; caso < 5; caso++) {
        reset_fake(1, NULL);
        zpg_init(&s, &c, &OPS);
        digita(&s, "1111"); enter(&s);     /* 1a digitacao guardada em first */
        digita(&s, "22");                   /* campo com digitos */
        CHECK(s.first[0] != 0 && s.buf[0] != 0);
        if (caso == 0) zpg_tecla(&s, &esc);
        else if (caso == 1) zpg_sinal(&s, ZPG_SINAL_OCIOSO);
        else if (caso == 2) zpg_sinal(&s, ZPG_SINAL_LIMITE);
        else if (caso == 3) zpg_sinal(&s, ZPG_SINAL_EXTERNO);
        else zpg_sinal(&s, ZPG_SINAL_IO);
        CHECK(zpg_fim(&s));
        CHECK(s.buf[0] == 0 && s.first[0] == 0 && s.len == 0 && s.first_len == 0);
    }
}

/* leitura do PIN que falha (nao e ausente nem corrompido): ERRO proprio, nunca oferece criar */
static void t_leitura_real(void)
{
    const char *dir = "build/zpg_pin";
    zpg_st s;
    zpingate_cfg c = cfg_base(ZPG_DESBLOQUEAR, 0);
    unlink("build/zpg_pin/pin");
    rmdir("build/zpg_pin/pin");
    CHECK(zpg_dir(dir) == 0);
    zpin_hooks(clk_fake, bid_fake);
    if (geteuid() != 0) {                           /* open falhando com EACCES (root le tudo: pula) */
        FILE *f = fopen("build/zpg_pin/pin", "w");
        CHECK(f != NULL);
        if (f) { fputs("ZPIN1 x\n", f); fclose(f); }
        CHECK(chmod("build/zpg_pin/pin", 0) == 0);
        CHECK(zpin_state() == 4);
        CHECK(zpin_check("1234") == 4);
        c.pode_criar = 1;
        zpg_init(&s, &c, &zpg_ops_zpin);
        CHECK(zpg_fim(&s) && s.res == ZPG_LEITURA);
        chmod("build/zpg_pin/pin", 0600);
        unlink("build/zpg_pin/pin");
    }
    CHECK(mkdir("build/zpg_pin/pin", 0700) == 0);   /* ler um diretorio falha com EISDIR */
    CHECK(zpin_state() == 4);
    CHECK(zpin_check("1234") == 4);
    c.pode_criar = 1;                               /* mesmo podendo criar, nao cria */
    zpg_init(&s, &c, &zpg_ops_zpin);
    CHECK(zpg_fim(&s) && s.res == ZPG_LEITURA);
    CHECK(s.tela != ZPG_T_CRIAR);
    CHECK(zpg_motivo(s.res) != NULL);
    rmdir("build/zpg_pin/pin");
    /* conteudo invalido continua corrompido: cria so com pode_criar */
    {
        FILE *f = fopen("build/zpg_pin/pin", "w");
        CHECK(f != NULL);
        if (f) { fputs("lixo\n", f); fclose(f); }
    }
    CHECK(zpin_state() == 2);
    zpg_init(&s, &c, &zpg_ops_zpin);
    CHECK(!zpg_fim(&s) && s.tela == ZPG_T_CRIAR);
    c.pode_criar = 0;
    zpg_init(&s, &c, &zpg_ops_zpin);
    CHECK(zpg_fim(&s) && s.res == ZPG_FECHA);
    unlink("build/zpg_pin/pin");
    zpin_test_faults(0, 0);
}

/* segunda leitura do PIN dentro de zpin_check (a primeira e a de zpin_state): so ela falha */
static void t_zpin_segunda_leitura(void)
{
    mkdir("build", 0700);
    mkdir("build/zpg_pin", 0700);
    unlink("build/zpg_pin/pin");
    unlink("build/zpg_pin/pin.lock");
    CHECK(zpin_init("build/zpg_pin") == 0);
    zpin_hooks(clk_fake, bid_fake);
    zpin_test_faults(0, 0);
    CHECK(zpin_set("1234") == 0);
    zpin_test_pin_fault(2, 3);                 /* erro de leitura na 2a: nao e corrompido */
    CHECK(zpin_check("1234") == 4);
    zpin_test_pin_fault(2, 1);                 /* sumiu entre as duas leituras: sem PIN */
    CHECK(zpin_check("1234") == 1);
    zpin_test_pin_fault(0, 0);
    CHECK(zpin_check("1234") == 0);            /* o PIN do dono nao foi sobrescrito */
}

/* codigo de saida do zterm para cada resultado do gate (zcfg --aviso: 0..4 ja usados) */
static void t_codigo_zterm(void)
{
    CHECK(zpg_codigo_zterm(ZPG_OK) == 0);
    CHECK(zpg_codigo_zterm(ZPG_CANCEL) == 1);
    CHECK(zpg_codigo_zterm(ZPG_OCIOSO) == 2);
    CHECK(zpg_codigo_zterm(ZPG_GRAVAR) == 3);
    CHECK(zpg_codigo_zterm(ZPG_SEMESCRITA) == 4);
    CHECK(zpg_codigo_zterm(ZPG_FECHA) == 100);
    CHECK(zpg_codigo_zterm(ZPG_LEITURA) == 5);
    CHECK(ZPG_COD_LEITURA == 5 && ZPG_COD_TRAVA_FECHA == 100);
}

int main(void)
{
    t_desbloquear_ok();
    t_erros_e_bloqueio();
    t_sem_pin_sem_criar();
    t_apagado_no_envio_fecha();
    t_apagado_no_bloqueio_fecha();
    t_boot_sem_pin_cria();
    t_criar_confere_e_refaz();
    t_criar_com_pin_nao_sobrescreve();
    t_gravar_falha();
    t_sem_escrita();
    t_esc();
    t_trocar();
    t_trocar_cancelar_mantem();
    t_teclas();
    t_toque_ignorado();
    t_sinais();
    t_redesenha_so_mudanca();
    t_bloqueio_redesenha();
    t_alerta();
    t_pin_fora_do_texto();
    t_zpin_real();
    t_teclado_sem_popup();
    t_cfg_zerado_nao_cria();
    t_cfg_zterm();
    t_fd_externo();
    t_dir();
    t_apaga_em_toda_saida();
    t_leitura_real();
    t_zpin_segunda_leitura();
    t_codigo_zterm();
    if (falhas) { fprintf(stderr, "%d falha(s)\n", falhas); return 1; }
    printf("test_zpingate: ok\n");
    return 0;
}
