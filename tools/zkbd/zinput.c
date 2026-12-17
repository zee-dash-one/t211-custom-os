#define _POSIX_C_SOURCE 200809L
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

static struct {
    int fd;
    zin_state z;
    long next_tick;
} g = { .fd = -1 };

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

static int emit(zin_state *s, long ms, ztouch *out)
{
    double x = s->a[0] * s->rx[s->tracked] + s->a[1] * s->ry[s->tracked] + s->a[2];
    double y = s->b[0] * s->rx[s->tracked] + s->b[1] * s->ry[s->tracked] + s->b[2];

    out->down = s->ended ? 0 : 1;
    out->x = (int)(x + (x < 0 ? -0.5 : 0.5));
    out->y = (int)(y + (y < 0 ? -0.5 : 0.5));
    out->ms = ms;
    if (s->ended) {
        s->tracked = -1;
        s->ended = 0;
    }
    s->changed = 0;
    return 1;
}

int zin_feed(zin_state *s, int type, int code, int value, long ms, ztouch *out)
{
    if (type == EV_ABS) {
        if (code == ABS_MT_SLOT) {
            s->cur = value < 0 ? 0 : (value > 9 ? 9 : value);
        } else if (code == ABS_MT_TRACKING_ID) {
            if (value >= 0) {
                s->id[s->cur] = value;
                if (s->tracked < 0) {
                    s->tracked = s->cur;
                    s->changed = 1;
                }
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
    if (type == EV_SYN && code == SYN_REPORT && s->changed && s->tracked >= 0)
        return emit(s, ms, out);
    return 0;
}

void zin_tick(zin_state *s, long ms, int alive, ztouch *out)
{
    if (s->tracked >= 0 && !alive) {
        s->ended = 1;
        emit(s, ms, out);
        return;
    }
    if (s->tracked >= 0) {
        s->changed = 1;     /* batida: sempre tem posicao */
        s->ended = 0;
        emit(s, ms, out);
        s->changed = 0;
        return;
    }
    out->down = -1;
    out->x = out->y = 0;
    out->ms = ms;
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
    FILE *f = fopen("/etc/touch.conf", "r");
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

int zinput_open(int grab)
{
    double a[3], b[3];

    if (loadcal(a, b))
        return -1;
    g.fd = open(DEV, O_RDONLY | O_NONBLOCK);
    if (g.fd < 0)
        return -1;
    if (grab)
        ioctl(g.fd, EVIOCGRAB, 1);
    zin_init(&g.z, a, b);
    g.next_tick = zinput_now_ms();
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

static int slot_alive(void)
{
    int v[11];

    v[0] = ABS_MT_TRACKING_ID;
    if (g.z.tracked < 0 || ioctl(g.fd, EVIOCGMTSLOTS(sizeof v), v) < 0)
        return 0;
    return v[1 + g.z.tracked] >= 0;
}

void zinput_next(ztouch *out)
{
    for (;;) {
        long now = zinput_now_ms();
        fd_set rs;
        struct timeval tv;
        struct input_event ev;

        if (now >= g.next_tick) {
            g.next_tick = now + TICK_MS;
            zin_tick(&g.z, now, slot_alive(), out);
            return;
        }
        FD_ZERO(&rs);
        FD_SET(g.fd, &rs);
        tv.tv_sec = 0;
        tv.tv_usec = (g.next_tick - now) * 1000L;
        if (select(g.fd + 1, &rs, NULL, NULL, &tv) > 0 && read(g.fd, &ev, sizeof ev) == sizeof ev) {
            if (zin_feed(&g.z, ev.type, ev.code, ev.value, zinput_now_ms(), out))
                return;
        }
    }
}
