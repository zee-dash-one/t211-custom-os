/* zwatcher: dono da tela do T211 (Tela Dispositivo). PIN ao ligar, tela inicial, Power (curto apaga/acende,
 * 2 s desliga), Voltar, tela apagada, alertas graves, terminal (zterm --filho) e Config (zcfg) como filhos.
 * A logica fica em zestado (maquina de estados) e zwpuro; aqui so E/S. Spec:
 * docs/superpowers/specs/2026-12-18-tela-dispositivo-design.md.
 *
 * Produto: sem argumentos, caminhos fixos. Build de teste (-DZWATCHER_TEST, zwatcher-test): opcoes para PIN em
 * outro diretorio, raiz falsa da coleta, comando de desligar inofensivo etc. O PIN nunca e logado nem impresso.
 *
 * Tela sempre ligada (tela_ligada no conf, relido ao sair da Config): o ocioso tranca na tela Dispositivo em vez de
 * apagar (zestado, ZE_TRANCADO). SIGTERM chega por um auto-pipe, que tambem interrompe a tela de PIN.
 *
 * Seguranca: falha fecha. Erro lendo o PIN fica na tela de PIN. Se o zwatcher cair, o zterm ve EOF no pipe de
 * comando, pinta a tela de preto e encerra; a Config morre junto (PDEATHSIG). O S90zwatcher religa. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "zestado.h"
#include "zfilho.h"
#include "zfont.h"
#include "zhome.h"
#include "zinput.h"
#include "zpingate.h"
#include "zsys.h"
#include "zui.h"
#include "zvib.h"
#include "zwpuro.h"

#define FB_W 1024
#define FB_H 600
#define KEY_PWR 116

static const char *const FONTES[] = {
    "/usr/share/fonts/ztw/DejaVuSans.ttf",
    "/usr/share/fonts/ztw/FreeSans.ttf",
    "/usr/share/fonts/ztw/DejaVuMathTeXGyre.ttf",
};

/* caminhos (o build de teste pode trocar) */
static const char *pin_dir = NULL;                   /* NULL = /etc/zterm */
static const char *raiz = "";
static const char *conf_path = "/etc/zwatcher.conf";
static const char *zterm_bin = "/usr/bin/zterm";
static const char *zcfg_bin = "/usr/bin/zcfg";
static const char *log_path = "/var/log/zwatcher.log";
static const char *desliga_cmd = NULL;               /* NULL = /sbin/poweroff */
static const char *ev1_path = "/dev/input/event1";
static const char *brilho_path = "/sys/class/backlight/panel/brightness";
static const char *brilho_max_path = "/sys/class/backlight/panel/max_brightness";
static const char *brilho_guarda = "/run/zwatcher.brilho";
static const char *fb_blank_path = "/sys/class/graphics/fb0/blank";   /* 4 = desliga o painel (lcd_power off), 0 = religa */

static zestado E;
static zsys Z;
static zlimiar L;
static zhome_extra X;
static int tela_min = 5;
static int tela_ligada;              /* 1 = o ocioso tranca a tela (monitor) em vez de apagar */
static int ja_desbloqueou;           /* depois do 1o PIN certo, PIN sumido nunca vira criacao */
static int input_on;
static int ev1 = -1, epfd = -1;
static int pin_ep = -1;              /* so Power e sinal: o que interrompe a tela de PIN */
static int sig_r = -1, sig_w = -1;   /* auto-pipe: SIGTERM acorda quem espera (tela de PIN inclusive) */
static int brilho_salvo = -1;
static volatile sig_atomic_t parar;

/* terminal */
static pid_t tpid;
static int tcmd = -1, tevt = -1;
static int t_fim;                    /* 1 = esta instancia ja mandou TERM_SAIDA ou foi morta: ignora o resto */
/* config */
static pid_t cpid;
/* coletor dos extras (BT, Wi-Fi, tailnet) */
static pid_t kpid;
static int kfd = -1;
static long long k_ms;
static char kbuf[256];
static int klen;
#define K_PRAZO_MS 8000LL

static long long prox_coleta, prox_extra;

/* fila de eventos gerados ao executar acoes (ex.: CFG_SAIU depois de matar a Config) */
static ze_tipo fila[16];
static int nfila;

static long long agora(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static void zlog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void zlog(const char *fmt, ...)
{
    char b[256];
    int n, fd;
    va_list ap;
    n = snprintf(b, sizeof b, "%ld zwatcher: ", (long)time(NULL));
    va_start(ap, fmt);
    n += vsnprintf(b + n, sizeof b - n, fmt, ap);
    va_end(ap);
    if (n >= (int)sizeof b - 1) n = sizeof b - 2;
    b[n++] = '\n';
    fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (fd < 0) return;
    if (write(fd, b, n) < 0) { /* so log */ }
    close(fd);
}

static void empurra(ze_tipo t)
{
    if (nfila < (int)(sizeof fila / sizeof fila[0])) fila[nfila++] = t;
    else zlog("fila cheia: evento %d perdido", (int)t);
}

static int le_int(const char *p)
{
    char s[32] = {0};
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    ssize_t n;
    if (fd < 0) return -1;
    n = read(fd, s, sizeof s - 1);
    close(fd);
    if (n <= 0) return -1;
    return atoi(s);
}

static void escreve_int(const char *p, int v)
{
    char s[16];
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    int n = snprintf(s, sizeof s, "%d\n", v);
    if (fd < 0) return;
    if (write(fd, s, n) < 0) { /* sysfs: nada a fazer */ }
    close(fd);
}

/* ---- tela e brilho ---- */
static void apaga_painel(void)
{
    int b = le_int(brilho_path);
    if (b > 0) {
        brilho_salvo = b;
        escreve_int(brilho_guarda, b);    /* sobrevive a uma queda com a tela apagada */
    }
    escreve_int(brilho_path, 0);
    escreve_int(fb_blank_path, 4);   /* brilho 0 sozinho deixa o painel visivel; isso o desliga de verdade */
}

/* quadro preto: antes de acender sem desenho proprio, o fb nao mostra o quadro antigo */
static void pinta_preto(void)
{
    zui_fill((zrect){0, 0, FB_W, FB_H}, 0x000000u);
    zui_flush((zrect){0, 0, FB_W, FB_H});
}

static void acende_painel(void)
{
    escreve_int(fb_blank_path, 0);   /* religa o painel antes do brilho (o fb ja foi pintado de preto, se preciso) */
    escreve_int(brilho_path, zw_brilho_acende(brilho_salvo, le_int(brilho_max_path)));
}

static void input_abre(void)
{
    if (input_on) return;
    if (zinput_open2(1, 0) == 0) input_on = 1;
    else zlog("toque nao abriu (event0/touch.conf)");
}

/* o toque passa a outro programa (ou a tela apaga): o dedo deixa de ser nosso */
static void input_fecha(void)
{
    if (input_on) zinput_close();
    input_on = 0;
    ze_evento(&E, ZV_TOQUE_SOBE, agora());
}

static void extra_relogio(void)
{
    time_t t = time(NULL);
    struct tm tm;
    struct sysinfo si;
    localtime_r(&t, &tm);
    X.hora_ok = zw_hora_ok(tm.tm_year + 1900);
    X.hora = tm.tm_hour;
    X.minuto = tm.tm_min;
    X.dia_semana = tm.tm_wday;
    X.dia = tm.tm_mday;
    X.mes = tm.tm_mon + 1;
    X.ligado_s = sysinfo(&si) == 0 ? (long long)si.uptime : -1;
}

static void desenha_inicio(int tudo)
{
    long long t0 = agora();
    zhome_trancado(ze_atual(&E) == ZE_TRANCADO);
    extra_relogio();
    zhome_extra_set(&X);
    zhome_desenha(&Z, &L, tudo);
    if (tudo) zlog("desenho da tela inicial: %lld ms", agora() - t0);
}

/* quadro da tela de PIN antes de acender (o zpingate redesenha o mesmo por cima ao comecar) */
static void desenha_bloqueio(void)
{
    const char *al = zw_alerta_titulo(ze_alerta_titulo(&E));
    zui_fill((zrect){0, 0, FB_W, FB_H}, 0x070a08u);
    zui_text(40, 60, 40, 0x55f0a0u, "Digite o PIN");
    if (al) zui_text(24, 60, 160, 0xd93526u, al);
    zui_flush((zrect){0, 0, FB_W, FB_H});
}

/* /etc/zwatcher.conf: na partida e ao sair da Config (que grava tela_ligada) */
static void le_conf(void)
{
    zlimiar_carrega(&L, conf_path);
    tela_min = zw_tela_min(conf_path);
    tela_ligada = zw_tela_ligada(conf_path);
}

static void rele_conf(void)
{
    le_conf();
    ze_ajusta(&E, tela_min, tela_ligada);
    zlog("conf relida: tela_min=%d tela_ligada=%d", tela_min, tela_ligada);
}

/* ---- filhos ---- */
static void fecha_fd(int *fd)
{
    if (*fd >= 0) {
        if (epfd >= 0) epoll_ctl(epfd, EPOLL_CTL_DEL, *fd, NULL);
        close(*fd);
    }
    *fd = -1;
}

static void ep_add(int fd)
{
    struct epoll_event ev;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN;
    ev.data.fd = fd;
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev) < 0) zlog("epoll add %d: %s", fd, strerror(errno));
}

/* fecha no filho tudo acima de 2 que nao esteja em keep (ate 2 fds) */
static void fecha_resto(int k1, int k2)
{
    int i;
    for (i = 3; i < 1024; i++)
        if (i != k1 && i != k2) close(i);
}

static void stdio_filho(const char *logf)
{
    int n = open("/dev/null", O_RDWR), l;
    if (n >= 0) { dup2(n, 0); dup2(n, 1); }
    l = logf ? open(logf, O_WRONLY | O_CREAT | O_APPEND, 0644) : -1;
    if (l >= 0) { dup2(l, 2); if (l > 2) close(l); }
    else if (n >= 0) dup2(n, 2);
    if (n > 2) close(n);
}

/* terminal morto (sem acao da maquina pendente): fecha pipes; quem chama faz o waitpid */
static void term_saida(void)
{
    fecha_fd(&tevt);
    fecha_fd(&tcmd);
    if (!t_fim) {
        t_fim = 1;
        empurra(ZV_TERM_SAIDA);
    }
}

static void term_abre(void)
{
    int c[2], e[2];
    char a[16], b[16];
    pid_t p;
    if (tpid > 0) return;
    if (pipe2(c, O_CLOEXEC) < 0) { zlog("pipe: %s", strerror(errno)); t_fim = 0; term_saida(); return; }
    if (pipe2(e, O_CLOEXEC) < 0) { close(c[0]); close(c[1]); zlog("pipe: %s", strerror(errno)); t_fim = 0; term_saida(); return; }
    p = fork();
    if (p < 0) {
        close(c[0]); close(c[1]); close(e[0]); close(e[1]);
        zlog("fork do zterm: %s", strerror(errno));
        t_fim = 0;
        term_saida();
        return;
    }
    if (p == 0) {
        sigset_t s;
        sigemptyset(&s);
        sigprocmask(SIG_SETMASK, &s, NULL);
        signal(SIGPIPE, SIG_DFL);
        setpgid(0, 0);
        stdio_filho("/var/log/zterm.log");
        fecha_resto(c[0], e[1]);
        fcntl(c[0], F_SETFD, 0);
        fcntl(e[1], F_SETFD, 0);
        snprintf(a, sizeof a, "%d", c[0]);
        snprintf(b, sizeof b, "%d", e[1]);
        execl(zterm_bin, "zterm", "--filho", a, b, (char *)NULL);
        _exit(127);
    }
    setpgid(p, p);
    close(c[0]);
    close(e[1]);
    tpid = p;
    tcmd = c[1];
    tevt = e[0];
    t_fim = 0;
    fcntl(tcmd, F_SETFL, O_NONBLOCK);
    fcntl(tevt, F_SETFL, O_NONBLOCK);
    ep_add(tevt);
    zlog("zterm %d aberto", (int)p);
}

static void term_cmd(char c)
{
    if (tcmd < 0 || write(tcmd, &c, 1) != 1) {
        zlog("comando '%c' ao zterm falhou", c);
        term_saida();
    }
}

static void term_mata(void)
{
    int st;
    if (tpid > 0) {
        kill(tpid, SIGKILL);
        while (waitpid(tpid, &st, 0) < 0 && errno == EINTR) ;
        zlog("zterm %d morto (prazo)", (int)tpid);
    }
    tpid = 0;
    t_fim = 1;                       /* a maquina ja o considera saido: nada de TERM_SAIDA atrasado */
    fecha_fd(&tevt);
    fecha_fd(&tcmd);
}

static void cfg_abre(void)
{
    pid_t p = fork();
    if (p < 0) { zlog("fork do zcfg: %s", strerror(errno)); empurra(ZV_CFG_SAIU); return; }
    if (p == 0) {
        sigset_t s;
        sigemptyset(&s);
        sigprocmask(SIG_SETMASK, &s, NULL);
        signal(SIGPIPE, SIG_DFL);
        setpgid(0, 0);
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        stdio_filho("/var/log/ztest.log");
        fecha_resto(-1, -1);
#ifdef ZWATCHER_TEST
        setenv("ZCFG_ZWCONF", conf_path, 1);   /* teste: a Config grava o conf de teste, nunca o do aparelho */
#endif
        execl(zcfg_bin, "zcfg", (char *)NULL);
        _exit(127);
    }
    setpgid(p, p);
    cpid = p;
    zlog("zcfg %d aberto", (int)p);
}

static void cfg_mata(void)
{
    int st;
    if (cpid <= 0) return;
    kill(-cpid, SIGKILL);            /* grupo: zhw/ztouch de um teste em curso tambem saem da tela */
    kill(cpid, SIGKILL);
    while (waitpid(cpid, &st, 0) < 0 && errno == EINTR) ;
    zlog("zcfg %d morto", (int)cpid);
    cpid = 0;
    rele_conf();
    empurra(ZV_CFG_SAIU);
}

/* coletor: sh com prazo proprio; o IP nunca sai daqui (so 0/1) */
static const char COLETOR[] =
    "bt=-1; if [ -e /sys/class/bluetooth/hci0 ]; then bt=0; p=$(cat /var/run/bluetoothd.pid 2>/dev/null); "
    "if [ -n \"$p\" ] && kill -0 \"$p\" 2>/dev/null && bluetoothctl show 2>/dev/null | grep -q 'Powered: yes'; "
    "then bt=1; fi; fi; "
    "w='wifi=-1'; s=$(wpa_cli -i wlan0 status 2>/dev/null | sed -n 's/^wpa_state=//p'); "
    "if [ \"$s\" = COMPLETED ]; then r=$(wpa_cli -i wlan0 signal_poll 2>/dev/null | sed -n 's/^RSSI=//p'); "
    "w=\"rssi=${r:-0}\"; elif [ -n \"$s\" ]; then w='wifi=0'; fi; "
    "ts=0; t=$(tailscale --socket=/var/run/tailscale/tailscaled.sock ip -4 2>/dev/null | head -1); "
    "[ -n \"$t\" ] && ts=1; echo \"bt=$bt $w ts=$ts\"";

static void coletor_inicia(void)
{
    int f[2];
    pid_t p;
    if (kpid > 0) return;
    if (pipe2(f, O_CLOEXEC) < 0) return;
    p = fork();
    if (p < 0) { close(f[0]); close(f[1]); return; }
    if (p == 0) {
        sigset_t s;
        sigemptyset(&s);
        sigprocmask(SIG_SETMASK, &s, NULL);
        signal(SIGPIPE, SIG_DFL);
        setpgid(0, 0);
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        dup2(f[1], 1);
        stdio_filho(NULL);
        dup2(f[1], 1);
        fecha_resto(-1, -1);         /* nada do zwatcher (pipe do zterm!) fica preso num bluetoothctl pendurado */
        execl("/bin/sh", "sh", "-c", COLETOR, (char *)NULL);
        _exit(127);
    }
    setpgid(p, p);
    close(f[1]);
    kpid = p;
    kfd = f[0];
    fcntl(kfd, F_SETFL, O_NONBLOCK);
    ep_add(kfd);
    k_ms = agora();
    klen = 0;
}

static void coletor_fim(int ok)
{
    int st;
    if (kpid > 0) {
        kill(-kpid, SIGKILL);
        kill(kpid, SIGKILL);
        while (waitpid(kpid, &st, 0) < 0 && errno == EINTR) ;
    }
    kpid = 0;
    fecha_fd(&kfd);
    if (ok) {
        kbuf[klen] = 0;
        if (zw_extra_parse(kbuf, &X) != 0) zlog("coletor: saida sem dados");
    } else {
        zlog("coletor: prazo estourado (bluetoothctl/wpa_cli/tailscale pendurado?)");
    }
    klen = 0;
}

static void coletor_le(void)
{
    ssize_t n;
    for (;;) {
        if (klen >= (int)sizeof kbuf - 1) { coletor_fim(1); return; }
        n = read(kfd, kbuf + klen, sizeof kbuf - 1 - klen);
        if (n > 0) { klen += (int)n; continue; }
        if (n == 0) { coletor_fim(1); return; }
        if (errno == EINTR) continue;
        return;   /* EAGAIN */
    }
}

/* ---- acoes da maquina ---- */
static void desliga(void)
{
    pid_t p;
    zlog("Power segurado: desligando (%s)", desliga_cmd ? desliga_cmd : "/sbin/poweroff");
    sync();
    p = fork();
    if (p == 0) {
        setsid();
        stdio_filho(NULL);
        fecha_resto(-1, -1);
        if (desliga_cmd) execl("/bin/sh", "sh", "-c", desliga_cmd, (char *)NULL);
        else execl("/sbin/poweroff", "poweroff", (char *)NULL);
        _exit(127);
    }
}

static void executa(ze_acoes r)
{
    int i;
    for (i = 0; i < r.n; i++) {
        switch (r.a[i]) {
        case ZW_OCULTA_TERMINAL: term_cmd(ZF_CMD_OCULTA); break;
        case ZW_MATA_TERMINAL: term_mata(); break;
        case ZW_MATA_CONFIG: cfg_mata(); break;
        case ZW_APAGA:
            input_fecha();
            apaga_painel();
            zlog("tela apagada");
            break;
        case ZW_DESENHA_INICIO:
        case ZW_DESENHA_TRANCADO:
            input_abre();
            desenha_inicio(1);
            prox_coleta = agora();   /* dados frescos logo */
            prox_extra = agora();
            break;
        case ZW_DESENHA_BLOQUEIO:
            input_abre();
            desenha_bloqueio();
            break;
        case ZW_ACENDE:
            acende_painel();
            zlog("tela acesa");
            break;
        case ZW_VIBRA: zvib_sysfs(400); break;
        case ZW_ABRE_TERMINAL:
            input_fecha();
            term_abre();
            if (tpid > 0) term_cmd(ZF_CMD_MOSTRA);
            break;
        case ZW_MOSTRA_TERMINAL:
            input_fecha();
            if (tpid > 0) term_cmd(ZF_CMD_MOSTRA);
            else { t_fim = 0; term_saida(); }
            break;
        case ZW_ABRE_CONFIG:
            input_fecha();
            cfg_abre();
            break;
        case ZW_DESLIGA: desliga(); break;
        }
    }
}

static void evento(ze_tipo t)
{
    executa(ze_evento(&E, t, agora()));
}

static void processa_fila(void)
{
    int guarda = 0;
    while (nfila > 0 && guarda++ < 64) {
        ze_tipo t = fila[0];
        memmove(fila, fila + 1, (size_t)(nfila - 1) * sizeof fila[0]);
        nfila--;
        evento(t);
    }
}

static void colhe(void)
{
    int st;
    pid_t p;
    while ((p = waitpid(-1, &st, WNOHANG)) > 0) {
        if (p == tpid) {
            tpid = 0;
            zlog("zterm %d saiu", (int)p);
            term_saida();
        } else if (p == cpid) {
            int code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
            cpid = 0;
            zlog("zcfg %d saiu (%d)", (int)p, code);
            rele_conf();
            if (code == 3) empurra(ZV_CFG_TROCA_PIN);
            empurra(ZV_CFG_SAIU);
        } else if (p == kpid) {
            if (kfd >= 0) coletor_le();
            kpid = 0;
            if (kfd >= 0) coletor_fim(1);
        }
    }
}

static void le_power(void)
{
    struct input_event ev;
    ssize_t n;
    if (ev1 < 0) return;
    while ((n = read(ev1, &ev, sizeof ev)) == (ssize_t)sizeof ev) {
        if (ev.type != EV_KEY || ev.code != KEY_PWR) continue;
        if (ev.value == 1) evento(ZV_POWER_APERTA);
        else if (ev.value == 0) evento(ZV_POWER_SOLTA);
    }
}

static void le_terminal(void)
{
    unsigned char b[32];
    ssize_t n;
    int i, t;
    for (;;) {
        if (tevt < 0) return;
        n = read(tevt, b, sizeof b);
        if (n > 0) {
            for (i = 0; i < n; i++) {
                if (t_fim) break;
                t = zw_evt_terminal(b[i]);
                if (b[i] == 'x') zlog("zterm nao conseguiu mostrar (sem toque): volta ao inicio");
                if (t >= 0) evento((ze_tipo)t);
            }
            continue;
        }
        if (n == 0) { term_saida(); return; }
        if (errno == EINTR) continue;
        return;
    }
}

static void trata_fds(void)
{
    struct epoll_event evs[8];
    int n, i;
    n = epoll_wait(epfd, evs, 8, 0);
    for (i = 0; i < n; i++) {
        int fd = evs[i].data.fd;
        if (fd == ev1) le_power();
        else if (fd == sig_r) { char b[16]; while (read(sig_r, b, sizeof b) > 0) ; }
        else if (fd == tevt && tevt >= 0) le_terminal();
        else if (fd == kfd && kfd >= 0) coletor_le();
    }
}

static void coleta(void)
{
    long long t = agora();
    ze_estado st = ze_atual(&E);
    long long ie;
    if (t >= prox_coleta) {
        zsys_le(&Z, raiz);
        static const int ITENS[3] = {ZI_BATERIA, ZI_TEMP, ZI_DISCO};
        int i;
        for (i = 0; i < 3; i++) {
            ze_acoes r = ze_alerta(&E, ITENS[i], zsys_avalia(&Z, &L, ITENS[i]), t);
            if (r.n > 0) zlog("alerta grave: %s", zw_alerta_titulo(ITENS[i]));
            executa(r);
        }
        st = ze_atual(&E);
        if ((st == ZE_INICIO || st == ZE_TRANCADO) && !E.espera) desenha_inicio(0);
        prox_coleta = t + zw_intervalo_coleta(st);
    }
    ie = zw_intervalo_extra(st);
    if (ie > 0 && t >= prox_extra && kpid == 0) {
        coletor_inicia();
        prox_extra = t + ie;
    }
    if (kpid > 0 && t - k_ms > K_PRAZO_MS) coletor_fim(0);
}

/* espera ate ms pelo Power, sinal, terminal ou coletor e trata o que chegou (tela de PIN sem toque ou com erro:
 * o Power continua valendo) */
static void espera_fds(int ms)
{
    struct pollfd pf;
    pf.fd = epfd;
    pf.events = POLLIN;
    if (poll(&pf, 1, ms) > 0) trata_fds();
}

/* tela de PIN (bloqueia ate um resultado). Coleta pausada aqui; Power e sinal interrompem (pin_ep). */
static void tela_pin(void)
{
    zpingate_cfg c;
    zw_pin_plano p;
    ze_tipo ev = ZV_TICK;
    int r, a;
    zw_pin_plano_de(&E, ja_desbloqueou, &p);
    memset(&c, 0, sizeof c);
    c.modo = p.troca ? ZPG_TROCAR : ZPG_DESBLOQUEAR;
    c.pode_criar = p.pode_criar;
    c.esc_sai = p.esc_sai;
    c.alerta = p.troca ? NULL : zw_alerta_titulo(ze_alerta_titulo(&E));
    c.ocioso_s = p.ocioso_s;
    c.ext_fd_on = pin_ep >= 0;
    c.ext_fd = pin_ep;
    c.dir = pin_dir;
    /* o toque passa a tela de PIN: a maquina solta o dedo (TOQUE_SOBE em input_fecha), senao o dedo que tocou
     * TERMINAL na trancada ficaria preso e engoliria o primeiro toque ao voltar. O dedo que ainda esta na tela e
     * ignorado pelo teclado do PIN ate sair. Reabrir descarta o toque acumulado (antes de apagar/acender). */
    c.ignora_ate_soltar = E.dedo;
    input_fecha();
    input_abre();
    if (!input_on) { espera_fds(1000); evento(ZV_TICK); return; }
    r = zpingate_run(&c);
    a = zw_pin_resultado(r, p.troca, p.pede, &ev);
    zlog("tela de PIN: resultado %d%s%s", r, p.troca ? " (troca)" : "", p.pede ? " (pedida da trancada)" : "");
    switch (a) {
    case ZW_PIN_EVENTO:
        if (ev == ZV_PIN_OK) ja_desbloqueou = 1;
        evento(ev);
        break;
    case ZW_PIN_POWER: trata_fds(); break;
    case ZW_PIN_OCIOSO: evento(ZV_TICK); break;
    default:
        /* erro (toque, leitura do PIN): fica bloqueado, mas le o Power e o sinal antes de pedir de novo */
        if (r == ZPG_IO) { zinput_close(); input_on = 0; }
        espera_fds(1000);
        evento(ZV_TICK);
        break;
    }
}

static void on_sinal(int s)
{
    int e = errno;
    (void)s;
    parar = 1;
    if (sig_w >= 0 && write(sig_w, "s", 1) < 0) { /* pipe cheio: ja ha um aviso pendente */ }
    errno = e;
}

static void encerra(void)
{
    long long t0;
    int st;
    zlog("encerrando");
    if (tpid > 0) {
        fecha_fd(&tcmd);             /* EOF: o zterm pinta de preto e encerra o shell */
        t0 = agora();
        while (agora() - t0 < 1500 && waitpid(tpid, &st, WNOHANG) == 0) usleep(50000);
        if (waitpid(tpid, &st, WNOHANG) == 0) { kill(tpid, SIGKILL); waitpid(tpid, &st, 0); }
    }
    if (cpid > 0) { kill(-cpid, SIGKILL); kill(cpid, SIGKILL); waitpid(cpid, &st, 0); }
    if (kpid > 0) { kill(-kpid, SIGKILL); kill(kpid, SIGKILL); waitpid(kpid, &st, 0); }
    if (le_int(brilho_path) == 0) {                  /* nunca deixa a tela escura para quem vier depois, */
        pinta_preto();                               /* nem acende sobre o ultimo quadro */
        acende_painel();
    }
    if (input_on) zinput_close();
    zui_close();
    zfont_close();
}

static void uso(void)
{
#ifdef ZWATCHER_TEST
    fprintf(stderr, "uso: zwatcher-test [--pin-dir D] [--raiz R] [--conf F] [--zterm P] [--zcfg P] [--log F] [--desliga CMD]\n");
#else
    fprintf(stderr, "uso: zwatcher (sem argumentos)\n");
#endif
}

int main(int argc, char **argv)
{
    struct sigaction sa;
    int i, b;
    ztouch tv;

#ifdef ZWATCHER_TEST
    for (i = 1; i < argc; i++) {
        if (i + 1 >= argc) { uso(); return 2; }
        if (!strcmp(argv[i], "--pin-dir")) pin_dir = argv[++i];
        else if (!strcmp(argv[i], "--raiz")) raiz = argv[++i];
        else if (!strcmp(argv[i], "--conf")) conf_path = argv[++i];
        else if (!strcmp(argv[i], "--zterm")) zterm_bin = argv[++i];
        else if (!strcmp(argv[i], "--zcfg")) zcfg_bin = argv[++i];
        else if (!strcmp(argv[i], "--log")) log_path = argv[++i];
        else if (!strcmp(argv[i], "--desliga")) desliga_cmd = argv[++i];
        else { uso(); return 2; }
    }
    /* teste nunca usa o PIN do Hil nem desliga o aparelho */
    if (!pin_dir || strncmp(pin_dir, "/tmp/", 5) != 0 || !desliga_cmd) {
        fprintf(stderr, "zwatcher-test: exige --pin-dir /tmp/... e --desliga CMD\n");
        return 2;
    }
#else
    (void)argv;
    if (argc > 1) { uso(); return 2; }
#endif
    /* 0/1/2 sempre abertos: os pipes do zterm nunca caem neles */
    for (i = 0; i < 3; i++)
        if (fcntl(i, F_GETFD) < 0) {
            int n = open("/dev/null", O_RDWR);
            if (n > 2) close(n);
        }
    {
        int sp[2];
        if (pipe2(sp, O_CLOEXEC | O_NONBLOCK) == 0) { sig_r = sp[0]; sig_w = sp[1]; }
    }
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_sinal;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    zlog("inicio (pid %d)", (int)getpid());
    /* a tela de abertura sai antes do primeiro desenho (como o S90panel fazia) */
    close(open("/run/splash.stop", O_WRONLY | O_CREAT | O_CLOEXEC, 0644));
    b = le_int("/var/run/splash.pid");
    if (b > 1) kill(b, SIGTERM);

    if (zfont_init(FONTES, 3) == 0) zlog("nenhuma fonte abriu (so tofu)");
    zui_open();
    le_conf();
    b = le_int(brilho_path);
    if (b > 0) brilho_salvo = b;
    else {
        brilho_salvo = le_int(brilho_guarda);   /* caiu com a tela apagada: volta acesa, sem o quadro antigo */
        pinta_preto();
        acende_painel();
    }
    memset(&X, 0, sizeof X);
    X.bt = X.wifi = X.tailnet = -1;
    X.ligado_s = -1;
    memset(&Z, 0, sizeof Z);
    zsys_le(&Z, raiz);                           /* base da CPU */

    epfd = epoll_create1(EPOLL_CLOEXEC);
    ev1 = open(ev1_path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (ev1 < 0) zlog("sem %s: Power nao funciona", ev1_path);
    else ep_add(ev1);
    if (sig_r >= 0) ep_add(sig_r);
    pin_ep = epoll_create1(EPOLL_CLOEXEC);
    if (pin_ep >= 0) {
        int fds[2] = {ev1, sig_r}, k;
        for (k = 0; k < 2; k++) {
            struct epoll_event pe;
            if (fds[k] < 0) continue;
            memset(&pe, 0, sizeof pe);
            pe.events = EPOLLIN;
            pe.data.fd = fds[k];
            if (epoll_ctl(pin_ep, EPOLL_CTL_ADD, fds[k], &pe) < 0) zlog("epoll do PIN: %s", strerror(errno));
        }
    }
    zlog("tela_min=%d tela_ligada=%d", tela_min, tela_ligada);

    executa(ze_init(&E, tela_min, agora()));
    ze_ajusta(&E, tela_min, tela_ligada);
    prox_coleta = agora() + 2000;
    while (!parar) {
        ze_estado st;
        processa_fila();
        colhe();
        processa_fila();
        coleta();
        processa_fila();
        st = ze_atual(&E);
        if ((st == ZE_INICIO || st == ZE_TRANCADO) && !E.espera && !input_on) input_abre();   /* toque caiu */
        if (st == ZE_BLOQUEADO && !E.espera && !E.apertado) {
            tela_pin();
            processa_fila();
            continue;
        }
        if (input_on && (st == ZE_INICIO || st == ZE_TRANCADO) && !E.espera) {
            int zr = zinput_wait(&tv, epfd);
            if (zr < 0) {
                zlog("erro de toque: reabrindo");
                zinput_close();
                input_on = 0;
                usleep(200000);
                input_abre();
            } else if (zr == 1) {
                trata_fds();
            } else if (tv.down == 1) {
                zhome_alvo alvo;
                evento(ZV_TOQUE_DESCE);
                if (!ze_toque_ignorado(&E) && (ze_atual(&E) == ZE_INICIO || ze_atual(&E) == ZE_TRANCADO)) {
                    alvo = zhome_toque(tv.x, tv.y);
                    if (alvo == ZH_TERMINAL) evento(ZV_BOTAO_TERMINAL);
                    else if (alvo == ZH_CONFIG) evento(ZV_BOTAO_CONFIG);
                }
            } else if (tv.down == 0) {
                evento(ZV_TOQUE_SOBE);
            }
        } else {
            struct pollfd pf;
            int ms = (st == ZE_APAGADO && !E.apertado && !E.espera) ? 1000 : 100;
            pf.fd = epfd;
            pf.events = POLLIN;
            if (poll(&pf, 1, ms) > 0) trata_fds();
        }
        evento(ZV_TICK);
    }
    encerra();
    return 0;
}
