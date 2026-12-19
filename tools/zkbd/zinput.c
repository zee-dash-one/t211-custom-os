#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <linux/input.h>
#include "zinput.h"

#define TICK_MS 100L
#define DEV "/dev/input/event0"
#ifdef ZTERM_TEST
/* costura de teste (so builds ZTERM_TEST): aparelho e calibracao trocaveis por env, para provar o grab exigido */
#include <stdlib.h>
static const char *caminho(const char *var, const char *padrao) { const char *v = getenv(var); return v ? v : padrao; }
#define DEV_PATH caminho("ZTERM_TESTE_DEV", DEV)
#define TOUCH_PATH caminho("ZTERM_TESTE_TOUCH", "/etc/touch.conf")
#else
#define DEV_PATH DEV
#define TOUCH_PATH "/etc/touch.conf"
#endif

static struct {
    int fd;
    zin_state z;
    long next_tick;
    ztouch q[2];
    int qn, qi;
    int voltar_on, back;        /* KEY_BACK: modo ligado e tecla pendente */
} g = { .fd = -1 };

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* Decide se o tique de tempo sai antes de ler o toque. Com eventos ja na fila do kernel, o tique
   NAO pode sair: a reconciliacao (alive=0) leria o slot ja solto e soltaria um toque que ainda nao
   foi lido (toque perdido quando o zterm esta ocupado, p. ex. redesenhando). Testado no host. */
int zin_tick_due(long now, long next_tick, int touch_ready)
{
    return now >= next_tick && !touch_ready;
}

void zin_init(zin_state *s, const double a[3], const double b[3])
{
    int i;
    memset(s, 0, sizeof *s);
    memcpy(s->a, a, sizeof s->a);
    memcpy(s->b, b, sizeof s->b);
    s->tracked = -1;
    for (i = 0; i < 10; i++)
        s->id[i] = -1;
}

static void put(ztouch *o, int down, int x, int y, long ms)
{
    o->down = down;
    o->x = x;
    o->y = y;
    o->ms = ms;
}

/* posicao crua do slot rastreado -> tela, com clamp no retangulo da tela */
static void screen_of(const zin_state *s, int *x, int *y)
{
    double rx = s->rx[s->tracked], ry = s->ry[s->tracked];
    double fx = s->a[0] * rx + s->a[1] * ry + s->a[2];
    double fy = s->b[0] * rx + s->b[1] * ry + s->b[2];

    *x = clampi((int)(fx < 0 ? fx - 0.5 : fx + 0.5), 0, ZIN_W - 1);
    *y = clampi((int)(fy < 0 ? fy - 0.5 : fy + 0.5), 0, ZIN_H - 1);
}

static void release(zin_state *s, long ms, ztouch *o)
{
    put(o, 0, s->lx, s->ly, ms);
    s->tracked = -1;
    s->ended = 0;
    s->restart = 0;
    s->changed = 0;
}

static void press(zin_state *s, long ms, ztouch *o)
{
    screen_of(s, &s->lx, &s->ly);
    put(o, 1, s->lx, s->ly, ms);
    s->changed = 0;
}

int zin_feed(zin_state *s, int type, int code, int value, long ms, ztouch *out)
{
    if (type == EV_SYN && code == SYN_DROPPED) {
        s->need_sync = 1;
        return 0;
    }
    if (type == EV_ABS) {
        if (code == ABS_MT_SLOT) {
            s->cur = clampi(value, 0, 9);
        } else if (code == ABS_MT_TRACKING_ID) {
            if (value >= 0) {
                if (s->tracked == s->cur && s->id[s->cur] >= 0 && s->id[s->cur] != value) {
                    s->restart = 1;             /* o soltar do toque antigo se perdeu */
                    s->changed = 1;
                } else if (s->tracked < 0) {
                    s->tracked = s->cur;
                    s->changed = 1;
                }
                s->id[s->cur] = value;
            } else {
                s->id[s->cur] = -1;
                if (s->tracked == s->cur) {
                    s->ended = 1;
                    s->changed = 1;
                }
            }
        } else if (code == ABS_MT_POSITION_X) {
            s->rx[s->cur] = value;
            if (s->cur == s->tracked) s->changed = 1;
        } else if (code == ABS_MT_POSITION_Y) {
            s->ry[s->cur] = value;
            if (s->cur == s->tracked) s->changed = 1;
        }
        return 0;
    }
    if (type == EV_SYN && code == SYN_REPORT && s->changed && s->tracked >= 0) {
        if (s->ended) {
            release(s, ms, &out[0]);
            return 1;
        }
        if (s->restart) {                   /* soltar o antigo (ainda rastreado) e tocar de novo */
            put(&out[0], 0, s->lx, s->ly, ms);
            s->restart = 0;
            press(s, ms, &out[1]);
            return 2;
        }
        press(s, ms, &out[0]);
        return 1;
    }
    if (type == EV_SYN && code == SYN_REPORT)
        s->changed = 0;
    return 0;
}

int zin_tick(zin_state *s, long ms, int alive, ztouch *out)
{
    int rc = 0;

    if (s->tracked < 0) {
        s->fails = 0;
        put(out, -1, 0, 0, ms);
        return 0;
    }
    if (alive == -1) {
        /* erro do ioctl nao e "dedo sumiu": mantem o toque; so conta para o erro do aparelho */
        if (++s->fails >= ZIN_IOCTL_MAX_FAILS) rc = -1;
    } else {
        s->fails = 0;
    }
    if (alive == 0) {
        release(s, ms, out);
        return rc;
    }
    screen_of(s, &s->lx, &s->ly);
    put(out, 1, s->lx, s->ly, ms);
    return rc;
}

/* ---- aparelho ---- */

long zinput_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long)ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static int loadcal(double a[3], double b[3])
{
    FILE *f = fopen(TOUCH_PATH, "r");
    char l[160];
    int n = 0;

    if (!f)
        return -1;
    while (fgets(l, sizeof l, f)) {
        if (l[0] == 'A')
            n += sscanf(l + 1, "%lf %lf %lf", &a[0], &a[1], &a[2]);
        else if (l[0] == 'B')
            n += sscanf(l + 1, "%lf %lf %lf", &b[0], &b[1], &b[2]);
    }
    fclose(f);
    return n == 6 ? 0 : -1;
}

/* Posicao atual de cada slot segundo o kernel (EVIOCGMTSLOTS). Sem isso, um toque novo que nao
   reenvia o Y (igual ao ultimo toque, p. ex. o ENTER antes do terminal abrir) sairia com Y = 0.
   O id de rastreio tambem vem do kernel: um dedo ja posto nao gera TRACKING_ID novo no fd recem-aberto.
   O driver pode ter menos de 10 slots (BT532: 5): os que ele nao preenche ficam como estavam no vetor, por isso
   o vetor de ids comeca em -1 (zero seria um dedo falso no slot 5..9). */
/* ids de rastreio semeados: vals = n valores do kernel; slots que o driver nao preenche ficam -1 (parte pura, testada) */
void zin_seed_ids(zin_state *s, const int *vals, int n)
{
    int i;
    for (i = 0; i < 10; i++)
        s->id[i] = i < n ? vals[i] : -1;
}

/* buffer do EVIOCGMTSLOTS: v[0] = codigo, v[1..10] = slots. O kernel escreve so os slots que o driver tem
   (mtsize; BT532: 5); os outros ficam como preparados aqui: -1 para tracking id (sem dedo), 0 para posicao */
void zin_mt_prepara(int *v, int codigo)
{
    int i;
    v[0] = codigo;
    for (i = 1; i < 11; i++)
        v[i] = codigo == ABS_MT_TRACKING_ID ? -1 : 0;
}

static void seed_slots(void)
{
    static const int codes[3] = {ABS_MT_POSITION_X, ABS_MT_POSITION_Y, ABS_MT_TRACKING_ID};
    int k, i, v[11];

    for (k = 0; k < 3; k++) {
        zin_mt_prepara(v, codes[k]);
        if (ioctl(g.fd, EVIOCGMTSLOTS(sizeof v), v) < 0)
            return;                  /* sem o ioctl: fica como antes (zero) */
        if (k == 2) {
            zin_seed_ids(&g.z, v + 1, 10);
            continue;
        }
        for (i = 0; i < 10; i++) {
            if (k == 0) g.z.rx[i] = v[1 + i];
            else g.z.ry[i] = v[1 + i];
        }
    }
}

void zinput_voltar_on(int on)
{
    g.voltar_on = on ? 1 : 0;
    g.back = 0;
}

int zinput_back_tomou(void)
{
    int b = g.back;
    g.back = 0;
    return b;
}

int zinput_open(int grab)
{
    return zinput_open2(grab, 0);
}

int zinput_open2(int grab, int exige)
{
    double a[3], b[3];

    if (loadcal(a, b))
        return -1;
    g.fd = open(DEV_PATH, O_RDONLY | O_NONBLOCK);
    if (g.fd < 0)
        return -1;
    if (grab && ioctl(g.fd, EVIOCGRAB, 1) < 0 && exige) {   /* sem o grab o toque iria tambem ao outro programa */
        close(g.fd);
        g.fd = -1;
        return -1;
    }
    zin_init(&g.z, a, b);
    seed_slots();
    g.next_tick = zinput_now_ms();
    g.qn = g.qi = 0;
    return 0;
}

void zinput_close(void)
{
    if (g.fd < 0)
        return;
    ioctl(g.fd, EVIOCGRAB, 0);
    close(g.fd);
    g.fd = -1;
}

/* 1 = dedo vivo, 0 = sem dedo, -1 = o ioctl falhou. Pede so ate o slot rastreado. */
static int slot_alive(void)
{
    int v[12], slot = g.z.tracked;

    if (slot < 0)
        return 0;
    memset(v, 0, sizeof v);
    v[0] = ABS_MT_TRACKING_ID;
    if (ioctl(g.fd, EVIOCGMTSLOTS(sizeof(int) * (size_t)(slot + 2)), v) < 0)
        return -1;
    return v[1 + slot] >= 0;
}

static int tick_now(long now, ztouch *out)
{
    g.next_tick = now + TICK_MS;
    return zin_tick(&g.z, now, slot_alive(), out);
}

/* 1 se ha eventos do toque esperando a leitura (select com tempo zero; nao bloqueia) */
static int touch_ready(void)
{
    fd_set rs;
    struct timeval tv = {0, 0};
    if (g.fd < 0) return 0;
    FD_ZERO(&rs);
    FD_SET(g.fd, &rs);
    return select(g.fd + 1, &rs, NULL, NULL, &tv) > 0;
}

int zinput_wait(ztouch *out, int xfd)
{
    for (;;) {
        long now;
        fd_set rs;
        struct timeval tv;
        struct input_event ev;
        ztouch fila[2];
        int sel, n, k, top;

        if (g.qi < g.qn) {
            *out = g.q[g.qi++];
            if (g.qi == g.qn) g.qi = g.qn = 0;
            return 0;
        }
        now = zinput_now_ms();
        if (g.fd < 0) {                 /* sem aparelho (so teste de host): so o pty e o tique de 100 ms */
            fd_set xs;
            struct timeval t = {0, TICK_MS * 1000L};
            FD_ZERO(&xs);
            FD_SET(xfd, &xs);
            if (select(xfd + 1, &xs, NULL, NULL, &t) > 0) return 1;
            put(out, -1, 0, 0, zinput_now_ms());
            return 0;
        }
        if (zin_tick_due(now, g.next_tick, touch_ready()))
            return tick_now(now, out);
        FD_ZERO(&rs);
        FD_SET(g.fd, &rs);
        top = g.fd;
        if (xfd >= 0) {
            FD_SET(xfd, &rs);
            if (xfd > top) top = xfd;
        }
        tv.tv_sec = 0;
        /* prazo vencido com toque na fila: espera zero (tv negativo daria EINVAL no select) */
        tv.tv_usec = g.next_tick > now ? (g.next_tick - now) * 1000L : 0;
        sel = select(top + 1, &rs, NULL, NULL, &tv);
        if (sel < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (sel == 0)
            continue;
        if (!FD_ISSET(g.fd, &rs))      /* so o outro fd (pty) esta pronto: devolve sem toque */
            return 1;
        n = (int)read(g.fd, &ev, sizeof ev);
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
            continue;
        if (n != (int)sizeof ev)          /* 0 ou erro (ENODEV: o aparelho sumiu) */
            return -1;
        if (ev.type == EV_KEY && ev.code == KEY_BACK && ev.value == 1 && g.voltar_on) {
            g.back = 1;
            put(out, -1, 0, 0, zinput_now_ms());   /* tique: quem chama confere zinput_back_tomou() */
            return 0;
        }
        if (ev.type == EV_KEY) continue;        /* teclas do event0 que nao sao de toque */
        if (ev.type == EV_SYN && ev.code == SYN_DROPPED) {
            /* reconciliacao: o kernel perdeu eventos; pergunta o estado do slot agora */
            zin_feed(&g.z, ev.type, ev.code, ev.value, zinput_now_ms(), fila);
            return tick_now(zinput_now_ms(), out);
        }
        k = zin_feed(&g.z, ev.type, ev.code, ev.value, zinput_now_ms(), fila);
        if (k > 0) {
            g.q[0] = fila[0];
            g.q[1] = fila[1];
            g.qi = 0;
            g.qn = k;
        }
    }
}

int zinput_next(ztouch *out)
{
    return zinput_wait(out, -1) < 0 ? -1 : 0;
}

/* 1 se ha toque pronto para zinput_next (fila ou fd com dados); 0 se nao. Nao bloqueia. */
int zinput_pending(void)
{
    fd_set rs;
    struct timeval tv = {0, 0};
    if (g.qi < g.qn) return 1;
    if (g.fd < 0) return 0;
    FD_ZERO(&rs);
    FD_SET(g.fd, &rs);
    return select(g.fd + 1, &rs, NULL, NULL, &tv) > 0;
}
