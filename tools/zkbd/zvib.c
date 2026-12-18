/* Vibracao das teclas: destino trocavel (ver zvib.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zvib.h"

#define VIB_SYSFS "/sys/class/timed_output/vibrator/enable"

static zvib_sink sink;
static int enabled = 1;

void zvib_set_sink(zvib_sink f) { sink = f; }
void zvib_enable(int on) { enabled = on != 0; }
void zvib_pulse(int ms) { if (enabled && sink) sink(ms); }

void zvib_sysfs(int ms)
{
    FILE *f = fopen(VIB_SYSFS, "w");
    if (f) {
        fprintf(f, "%d", ms);
        fclose(f);
    }
}

int zvib_conf_load(const char *path)
{
    FILE *f = fopen(path, "r");
    char buf[256];
    int val = 1;

    if (!f) {
        enabled = 1;
        return 1;
    }
    while (fgets(buf, sizeof buf, f)) {
        char *p = buf, *eq, *v;
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '#' || (p[0] == '/' && p[1] == '/'))
            continue;
        eq = strchr(p, '=');
        if (!eq)
            continue;
        v = eq + 1;
        *eq = '\0';
        while (eq > p && (eq[-1] == ' ' || eq[-1] == '\t'))
            *--eq = '\0';
        if (strcmp(p, "vibrar") == 0) {
            /* so "0" desliga e "1" liga (espacos nas pontas ignorados); qualquer outro valor mantem o padrao */
            while (*v == ' ' || *v == '\t')
                v++;
            while (*v && strchr(" \t\r\n", v[strlen(v) - 1]))
                v[strlen(v) - 1] = '\0';
            if (strcmp(v, "0") == 0)
                val = 0;
            else if (strcmp(v, "1") == 0)
                val = 1;
            else
                val = 1;
        }
    }
    fclose(f);
    enabled = val;
    return val;
}
