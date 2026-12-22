/* zpingate: ver zpingate.h. Nucleo (zpg_*) sem I/O proprio: so chama zpg_pin_ops. Mensagens e regras
 * de criar/trocar/bloquear seguem o gate que estava no zterm (ruling 36/37/38). */
#define _POSIX_C_SOURCE 200809L
#include <fcntl.h>
#include <sys/select.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "zpingate.h"
#include "zinput.h"
#include "zui.h"
#include "zpin.h"
#include "zkbd.h"

#define PG_MIND 4
#define PG_FG 0x55f0a0u
#define PG_BG 0x070a08u
#define PG_TXT 0xb0adbfu
#define PG_ERR 0xd93526u
#define PG_FB_W 1024
#define PG_FB_H 600

static void wipe(void *p, size_t n)
{
    volatile unsigned char *q = p;
    while (n--) *q++ = 0;
}

static void limpa(zpg_st *s)
{
    wipe(s->buf, sizeof s->buf);
    s->len = 0;
}

void zpg_apaga(zpg_st *s)
{
    limpa(s);
    wipe(s->first, sizeof s->first);
    s->first_len = 0;
}

static const char *motivo_txt(int res)
{
    switch (res) {
    case ZPG_IO: return "Falha de toque: nada aberto";
    case ZPG_GRAVAR: return "Nao gravei o PIN em /etc/zterm: nada aberto";
    case ZPG_SEMESCRITA: return "Sem escrita em /etc/zterm: nada aberto";
    case ZPG_FECHA: return "PIN apagado ou corrompido: fechado";
    case ZPG_LEITURA: return "Nao consegui ler o PIN: fechado";
    default: return NULL;
    }
}

const char *zpg_motivo(int res) { return motivo_txt(res); }

/* unica saida com resultado: apaga o digitado (qualquer saida) e grava o motivo de erro */
static void fecha(zpg_st *s, int res)
{
    const char *m = motivo_txt(res);
    zpg_apaga(s);
    s->res = res;
    s->fim = 1;
    if (m) snprintf(s->msg, sizeof s->msg, "%s", m);
}

/* criacao (sem PIN ou corrompido, com pode_criar): comeca limpa, pede o PIN duas vezes */
static void cria(zpg_st *s, const char *m)
{
    limpa(s);
    wipe(s->first, sizeof s->first);
    s->first_len = 0;
    s->confirm = 0;
    s->tela = ZPG_T_CRIAR;
    snprintf(s->msg, sizeof s->msg, "%s", m);
}

/* estado do zpin -> tela. Sem pode_criar nunca vira criacao: fecha. Erro de leitura nunca oferece criar */
static void entra(zpg_st *s, int st)
{
    limpa(s);
    wipe(s->first, sizeof s->first);
    s->first_len = 0;
    s->confirm = 0;
    s->msg[0] = 0;
    if (st == 0) {
        s->tela = ZPG_T_PEDIR;
    } else if (st == 1 || st == 2) {
        if (!s->pode_criar) { fecha(s, ZPG_FECHA); return; }
        cria(s, st == 1 ? "Nenhum PIN criado: crie um agora" : "PIN corrompido: crie um novo");
    } else if (st == 4) {
        fecha(s, ZPG_LEITURA);
    } else {
        s->tela = ZPG_T_BLOQUEADO;
        s->left = s->ops->lock_left(s->ops->ctx);
    }
}

/* Enter no campo: confere (desbloquear/trocar) ou compara e grava (criar) */
static void envia(zpg_st *s)
{
    const zpg_pin_ops *o = s->ops;
    int r;
    if (s->tela == ZPG_T_PEDIR) {
        if (s->len < PG_MIND) {
            snprintf(s->msg, sizeof s->msg, "O PIN tem de 4 a 12 digitos");
            limpa(s);
            return;
        }
        r = o->check(o->ctx, s->buf);
        limpa(s);
        s->fails = o->fails(o->ctx);
        if (r == 0) {
            if (s->modo != ZPG_TROCAR) { fecha(s, ZPG_OK); return; }
            cria(s, "PIN atual certo: digite o novo");   /* troca: PIN atual certo -> pede o novo */
            return;
        }
        if (r == -2) { fecha(s, ZPG_SEMESCRITA); return; }
        if (r == -1) {
            snprintf(s->msg, sizeof s->msg, "PIN errado");
            if (o->state(o->ctx) == 3) entra(s, 3);
            return;
        }
        entra(s, r);
        return;
    }
    if (s->tela == ZPG_T_CRIAR) {
        if (s->len < PG_MIND) {
            snprintf(s->msg, sizeof s->msg, "O PIN tem de 4 a 12 digitos");
            limpa(s);
            return;
        }
        if (!s->confirm) {
            memcpy(s->first, s->buf, (size_t)s->len + 1);
            s->first_len = s->len;
            s->confirm = 1;
            s->msg[0] = 0;
            limpa(s);
            return;
        }
        if (s->len != s->first_len || memcmp(s->buf, s->first, (size_t)s->len) != 0) {
            snprintf(s->msg, sizeof s->msg, "Nao confere: comece de novo");
            wipe(s->first, sizeof s->first);
            s->first_len = 0;
            s->confirm = 0;
            limpa(s);
            return;
        }
        r = o->set(o->ctx, s->buf);
        if (r == 0) { fecha(s, ZPG_OK); return; }
        fecha(s, ZPG_GRAVAR);
        return;
    }
    /* bloqueado: ignora o campo */
}

void zpg_init(zpg_st *s, const zpingate_cfg *c, const zpg_pin_ops *ops)
{
    memset(s, 0, sizeof *s);
    s->modo = c->modo;
    s->pode_criar = c->pode_criar ? 1 : 0;
    s->esc_sai = c->esc_sai;
    s->alerta = c->alerta;
    s->ops = ops;
    s->ignora = c->ignora_ate_soltar;
    s->res = ZPG_CANCEL;
    entra(s, ops->state(ops->ctx));
    s->fails = ops->fails(ops->ctx);
}

/* dedo ja na tela ao abrir: ignorado ate o soltar. Tique sem dedo (down -1) libera e passa */
int zpg_filtra_toque(zpg_st *s, int down)
{
    if (!s->ignora) return 0;
    if (down == 1) return 1;
    s->ignora = 0;
    return down == 0 ? 1 : 0;
}

void zpg_teclado_pin(zkbd_state *k)
{
    zkbd_set_layer(k, 1);          /* 123: digitos */
    zkbd_set_popups(k, 0);         /* PIN: sem popup nem arrasto */
}

void zpg_tecla(zpg_st *s, const zkey *k)
{
    if (s->fim) return;
    if (k->special == ZS_ESC) {
        if (s->modo == ZPG_TROCAR || s->esc_sai) fecha(s, ZPG_CANCEL);
        return;                     /* no desbloquear ESC nao sai: nada atras do bloqueio */
    }
    if (k->special == ZS_ENTER || k->special == ZS_OK) { envia(s); return; }   /* ✓ OK = Enter */
    if (k->special == ZS_BKSP) {
        if (s->tela != ZPG_T_BLOQUEADO && s->len > 0) { s->buf[--s->len] = 0; }
        return;
    }
    if (!k->special && k->cp >= '0' && k->cp <= '9' && s->tela != ZPG_T_BLOQUEADO && s->len < ZPG_PIN_MAX) {
        s->buf[s->len++] = (char)k->cp;
        s->buf[s->len] = 0;
    }
}

void zpg_tique(zpg_st *s)
{
    int left;
    if (s->fim) return;
    if (s->tela != ZPG_T_BLOQUEADO) return;
    left = s->ops->lock_left(s->ops->ctx);
    if (left == 0) {                                        /* acabou o bloqueio: volta a pedir */
        s->fails = s->ops->fails(s->ops->ctx);
        entra(s, s->ops->state(s->ops->ctx));
    } else {
        s->left = left;
    }
}

void zpg_sinal(zpg_st *s, int sinal)
{
    if (s->fim) return;
    switch (sinal) {
    case ZPG_SINAL_OCIOSO: fecha(s, ZPG_OCIOSO); break;
    case ZPG_SINAL_LIMITE: fecha(s, ZPG_CANCEL); break;
    case ZPG_SINAL_EXTERNO: fecha(s, ZPG_INTERROMPIDO); break;
    case ZPG_SINAL_IO: fecha(s, ZPG_IO); break;
    default: break;
    }
}

int zpg_fim(const zpg_st *s) { return s->fim; }

void zpg_ver(const zpg_st *s, zpg_view *v)
{
    if (s->tela == ZPG_T_BLOQUEADO) v->titulo = "Terminal bloqueado";
    else if (s->tela == ZPG_T_CRIAR) v->titulo = s->confirm ? "Repita o PIN" : "Crie um PIN";
    else v->titulo = "Digite o PIN";
    v->alerta = s->tela == ZPG_T_CRIAR ? NULL : s->alerta;
    v->pontos = s->len;
    v->bloqueado = s->tela == ZPG_T_BLOQUEADO;
    if (v->bloqueado) snprintf(v->linha, sizeof v->linha, "Bloqueado: aguarde %d s", s->left);
    else snprintf(v->linha, sizeof v->linha, "Erros: %d de 5", s->fails);
    v->msg = s->msg;
}

int zpg_mudou(zpg_st *s, int teclado_mudou)
{
    int left = s->tela == ZPG_T_BLOQUEADO ? s->left : 0;
    int fails = s->tela != ZPG_T_BLOQUEADO ? s->fails : 0;
    int mudou = !s->v_ok || teclado_mudou || s->tela != s->v_tela || s->confirm != s->v_confirm
        || s->len != s->v_len || left != s->v_left || fails != s->v_fails || strcmp(s->msg, s->v_msg) != 0;
    if (!mudou) return 0;
    s->v_ok = 1;
    s->v_tela = s->tela;
    s->v_confirm = s->confirm;
    s->v_len = s->len;
    s->v_left = left;
    s->v_fails = fails;
    snprintf(s->v_msg, sizeof s->v_msg, "%s", s->msg);
    return 1;
}

void zpg_cfg_zterm(zpingate_cfg *c, int trocar, int retrava)
{
    memset(c, 0, sizeof *c);
    c->modo = trocar ? ZPG_TROCAR : ZPG_DESBLOQUEAR;
    c->pode_criar = trocar ? 1 : !retrava;   /* boot: sem PIN cria; trava com shell vivo: nunca */
    c->esc_sai = 1;                          /* ESC sai sem shell (ruling 36) */
    c->ext_fd_on = 0;
}

int zpg_codigo_zterm(int res)
{
    if (res == ZPG_FECHA) return ZPG_COD_TRAVA_FECHA;
    if (res == ZPG_LEITURA) return ZPG_COD_LEITURA;
    return res;
}

int zpg_fd_externo(const zpingate_cfg *c) { return c->ext_fd_on ? c->ext_fd : -1; }

int zpg_dir(const char *dir) { return zpin_init(dir) == 0 ? 0 : ZPG_LEITURA; }

/* ---- E/S ---- */

static int zp_check(void *c, const char *p) { (void)c; return zpin_check(p); }
static int zp_set(void *c, const char *p) { (void)c; return zpin_set(p); }
static int zp_state(void *c) { (void)c; return zpin_state(); }
static int zp_left(void *c) { (void)c; return zpin_lock_left(); }
static int zp_fails(void *c) { (void)c; return zpin_fails(); }

const zpg_pin_ops zpg_ops_zpin = {zp_check, zp_set, zp_state, zp_left, zp_fails, NULL};

/* so o motivo (sem PIN): /var/log/zterm.log ou cfg->log. Sem o arquivo, so o log some */
static void log_motivo(const zpingate_cfg *c, const char *m)
{
    char b[160];
    int fd = open(c->log ? c->log : "/var/log/zterm.log", O_WRONLY | O_CREAT | O_APPEND, 0600);
    if (fd < 0) return;
    snprintf(b, sizeof b, "%ld zpingate: %s\n", (long)time(NULL), m);
    if (write(fd, b, strlen(b)) < 0) { /* so log */ }
    close(fd);
}

static void draw(const zpg_st *s, const zkbd_state *k)
{
    zpg_view v;
    zkbd_view kv;
    char dots[ZPG_PIN_MAX * 3 + 1];
    int i;
    zpg_ver(s, &v);
    zui_fill((zrect){0, 0, PG_FB_W, PG_FB_H}, PG_BG);
    zui_text(40, 60, 40, PG_FG, v.titulo);
    dots[0] = 0;
    for (i = 0; i < v.pontos; i++) strcat(dots, "\xe2\x80\xa2");   /* so pontos */
    zui_text(40, 60, 120, PG_FG, dots);
    if (v.alerta) zui_text(24, 60, 160, PG_ERR, v.alerta);
    zui_text(24, 60, 200, v.bloqueado ? PG_ERR : PG_TXT, v.linha);
    if (v.msg[0]) zui_text(24, 60, 260, PG_TXT, v.msg);
    zkbd_view_of(k, &kv);
    zkbd_draw(ZK_DRAWER, &kv);
    zui_flush((zrect){0, 0, PG_FB_W, PG_FB_H});
}

static int view_mudou(const zkbd_view *a, const zkbd_view *b)
{
    return a->layer != b->layer || a->mods_armed != b->mods_armed || a->mods_locked != b->mods_locked
        || a->fn != b->fn || a->caps != b->caps || a->popup_open != b->popup_open || a->popup_hl != b->popup_hl;
}

/* motivo na tela por 3 s; o fd externo (Power, sinal) encerra a espera antes: quem chama le o que chegou */
static void falha_tela(const zpingate_cfg *cfg, const char *m)
{
    int xfd = zpg_fd_externo(cfg);
    zui_fill((zrect){0, 0, PG_FB_W, PG_FB_H}, PG_BG);
    zui_text(40, 60, 40, PG_FG, "PIN nao confirmado");
    zui_text(24, 60, 200, PG_TXT, m);
    zui_flush((zrect){0, 0, PG_FB_W, PG_FB_H});
    if (xfd >= 0) {
        fd_set rs;
        struct timeval tv = {3, 0};
        FD_ZERO(&rs);
        FD_SET(xfd, &rs);
        select(xfd + 1, &rs, NULL, NULL, &tv);
    } else {
        sleep(3);
    }
}

int zpingate_run(const zpingate_cfg *cfg)
{
    zpg_st s;
    zkbd_state kst;
    zkbd_view va, vb;
    ztouch ev;
    zkey keys[8];
    long t0, ult, now;
    const char *m;
    int zr, n, i;

    if (zpg_dir(cfg->dir)) {
        log_motivo(cfg, zpg_motivo(ZPG_LEITURA));
        falha_tela(cfg, zpg_motivo(ZPG_LEITURA));
        return ZPG_LEITURA;
    }
    zpg_init(&s, cfg, &zpg_ops_zpin);
    zkbd_init(&kst);
    zpg_teclado_pin(&kst);
    if (!zpg_fim(&s)) { zpg_mudou(&s, 0); draw(&s, &kst); }
    t0 = zinput_now_ms();
    ult = t0;
    while (!zpg_fim(&s)) {
        now = zinput_now_ms();
        if (cfg->limite_s && now - t0 >= cfg->limite_s * 1000L) { zpg_sinal(&s, ZPG_SINAL_LIMITE); break; }
        if (cfg->ocioso_s && now - ult >= cfg->ocioso_s * 1000L) { zpg_sinal(&s, ZPG_SINAL_OCIOSO); break; }
        zpg_tique(&s);
        if (zpg_fim(&s)) break;
        if (zpg_mudou(&s, 0)) draw(&s, &kst);
        zr = zinput_wait(&ev, zpg_fd_externo(cfg));
        if (zr < 0) { zpg_sinal(&s, ZPG_SINAL_IO); break; }
        if (zr == 1) { zpg_sinal(&s, ZPG_SINAL_EXTERNO); break; }
        if (zpg_filtra_toque(&s, ev.down)) continue;
        zkbd_view_of(&kst, &vb);
        n = zkbd_touch(&kst, &ev, keys, 8);
        zkbd_view_of(&kst, &va);
        if (n > 0 || ev.down == 1) ult = zinput_now_ms();
        for (i = 0; i < n && !zpg_fim(&s); i++) zpg_tecla(&s, &keys[i]);
        if (zpg_mudou(&s, view_mudou(&vb, &va))) draw(&s, &kst);
    }
    zpg_apaga(&s);
    m = zpg_motivo(s.res);
    if (m) {
        log_motivo(cfg, m);
        falha_tela(cfg, m);
    }
    return s.res;
}
