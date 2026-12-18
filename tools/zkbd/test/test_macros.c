/* Teste de host do painel de macros (Tarefa 10): parser, lista de seguranca, arquivo, paginas, toque, envio
   e geometria. ASan/UBSan. Valores literais.
   Uso: test_macros <arquivo temporario> <diretorio> */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zmacros.h"

static int fails_n;
#define CHECK(c) do { if (!(c)) { fails_n++; fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static const char *TMP;
static const char *DIR;

static int parse(const char *s, zmac *o) { return zmac_parse_line(s, strlen(s), o); }

static void write_file(const char *path, const char *data, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) { fails_n++; fprintf(stderr, "FALHOU: nao abriu %s\n", path); return; }
    fwrite(data, 1, n, f);
    fclose(f);
}

static void test_parse(void)
{
    zmac e;
    CHECK(parse("Disco | df -h / | 0", &e) == 0);
    CHECK(strcmp(e.name, "Disco") == 0 && strcmp(e.cmd, "df -h /") == 0 && e.danger == 0);
    /* divide pelo PRIMEIRO e pelo ULTIMO |: o comando guarda os pipes do meio */
    CHECK(parse("Logs | dmesg | tail -30 | 0", &e) == 0);
    CHECK(strcmp(e.name, "Logs") == 0 && strcmp(e.cmd, "dmesg | tail -30") == 0 && e.danger == 0);
    CHECK(parse("Procs | ps | grep x | 0", &e) == 0 && strcmp(e.cmd, "ps | grep x") == 0);
    CHECK(parse("Nome | x | 0 | 0", &e) == 0 && strcmp(e.cmd, "x | 0") == 0 && e.danger == 0);
    /* flag 1 = perigoso mesmo fora da lista */
    CHECK(parse("Painel | S90panel restart | 1", &e) == 0 && e.danger == 1);
    CHECK(parse("Desligar | poweroff | 0", &e) == 0 && e.danger == 1);
    CHECK(parse("Limpar | clear | 1", &e) == 0 && e.danger == 1);
    /* CRLF e espacos */
    CHECK(parse("Disco | df -h / | 0\r", &e) == 0 && strcmp(e.cmd, "df -h /") == 0);
    CHECK(parse("   Hora   |   date   |   0   ", &e) == 0 && strcmp(e.name, "Hora") == 0 && strcmp(e.cmd, "date") == 0);
    /* UTF-8 valido no nome */
    CHECK(parse("Relógio | date | 0", &e) == 0 && strcmp(e.name, "Relógio") == 0);
    /* comentario so com # ou // no inicio da linha; no meio nao */
    CHECK(parse("# Disco | df | 0", &e) == 1);
    CHECK(parse("   // Disco | df | 0", &e) == 1);
    CHECK(parse("   ", &e) == 1);
    CHECK(parse("", &e) == 1);
    CHECK(parse("echo | echo a#b | 0", &e) == 0 && strcmp(e.cmd, "echo a#b") == 0);
    CHECK(parse("web | curl http://x/y | 0", &e) == 0 && strcmp(e.cmd, "curl http://x/y") == 0);
    /* malformadas: -1 */
    CHECK(parse("x | y | 2", &e) == -1);
    CHECK(parse("x | y | 01", &e) == -1);
    CHECK(parse("x | y |", &e) == -1);
    CHECK(parse("x | y | 1 extra", &e) == -1);
    CHECK(parse("x | y", &e) == -1);
    CHECK(parse("x y | 0", &e) == -1);
    CHECK(parse("| df | 0", &e) == -1);
    CHECK(parse("Nome | | 0", &e) == -1);
    CHECK(parse("Nome |   | 0", &e) == -1);
    /* controles (ESC, tab) e nao ASCII no comando: -1 */
    CHECK(parse("a\x1b | ls | 0", &e) == -1);
    CHECK(parse("a\tb | ls | 0", &e) == -1);
    CHECK(parse("a | ls\x1b[2J | 0", &e) == -1);
    CHECK(parse("a | echo é | 0", &e) == -1);
    CHECK(parse("\xc3( | ls | 0", &e) == -1);
    /* limite do nome (24) */
    CHECK(parse("abcdefghijklmnopqrstuvwx | ls | 0", &e) == 0);
    CHECK(parse("abcdefghijklmnopqrstuvwxy | ls | 0", &e) == -1);
    /* limite do comando (120): 120 entra, 121 e rejeitada inteira */
    {
        char a[256], b[256];
        size_t i;
        strcpy(a, "a | ");
        for (i = 0; i < 120; i++) a[4 + i] = 'c';
        strcpy(a + 124, " | 0");
        CHECK(parse(a, &e) == 0 && strlen(e.cmd) == 120);
        strcpy(b, "a | ");
        for (i = 0; i < 121; i++) b[4 + i] = 'c';
        strcpy(b + 125, " | 0");
        CHECK(parse(b, &e) == -1);
    }
}

typedef struct { const char *cmd; int want; } dcase;

static void test_danger(void)
{
    static const dcase cs[] = {
        {"poweroff", 1}, {"/sbin/poweroff", 1}, {"uptime; poweroff", 1}, {"echo poweroff > /tmp/zmac/marca2", 1},
        {"poweroff2", 0}, {"halt", 1}, {"shalt", 0}, {"reboot", 1}, {"S90panel restart", 1},
        {"/etc/init.d/S90panel restart", 1}, {"S90panel status", 0}, {"docker stop web", 1}, {"docker ps", 0},
        {"dd if=/dev/zero of=x", 1}, {"add", 0}, {"odd", 0}, {"ddrescue x", 0}, {"mkfs.ext4 /dev/x", 1},
        {"mkfs", 1}, {"rm -rf /tmp/x", 1}, {"rm -fr x", 1}, {"rm -Rf x", 1}, {"rm -r x", 1}, {"rm -f -r x", 1},
        {"rm --recursive x", 1}, {"rm --force x", 0},
        {"docker container stop x", 1}, {"docker  stop x", 1}, {"docker kill x", 1}, {"docker container kill x", 1},
        {"S90panel  restart", 1}, {"S90panel stop", 1}, {"shutdown -h now", 1}, {"init 0", 1}, {"init 6", 1},
        {"init 3", 0}, {"sh -c 'reboot'", 1}, {"sh -c \"rm -rf /x\"", 1}, {"\\rm -rf /x", 1}, {"rm '-rf' /x", 1},
        {"rm \"-rf\" /x", 1}, {"rm -R x", 1}, {"rm -f -R x", 1}, {"ls /dev/mmcblk0", 1}, {"dd of=/dev/mmcblk0", 1},
        {"ls /dev", 0}, {"echo formatar", 0}, {"ps | grep x", 0}, {"/usr/bin/rm -rf x", 1}, {"rm x", 0}, {"rm -f x", 0}, {"rmdir x", 0},
        {"rm -- -x", 0}, {"rm", 0}, {"tail -30; rm -f x", 0}, {"df -h /", 0}, {"dmesg | tail -30", 0},
        {"uptime; free -m", 0}, {"ls -la", 0}, {"top -bn1 | head -15", 0}, {"ip -4 a", 0},
        {"cat /sys/class/power_supply/battery/capacity", 0}, {"wpa_cli status", 0}, {"tailscale status", 0},
        {"zhw sensores", 0}, {"clear", 0}, {"date", 0}, {"uname -a", 0}, {"bluetoothctl show", 0}, {"ps | grep x", 0}
    };
    size_t i;
    for (i = 0; i < sizeof cs / sizeof cs[0]; i++) {
        int got = zmac_danger(cs[i].cmd);
        if (got != cs[i].want) {
            fails_n++;
            fprintf(stderr, "FALHOU danger(\"%s\") = %d, esperado %d\n", cs[i].cmd, got, cs[i].want);
        }
    }
}

/* linha de n bytes: base + espacos (espaco no fim depois da flag e valido) */
static size_t pad_line(char *out, size_t n, const char *base)
{
    size_t bl = strlen(base), i;
    memcpy(out, base, bl);
    for (i = bl; i < n; i++) out[i] = ' ';
    out[n] = '\n';
    return n + 1;
}

static void test_load(void)
{
    zmac_panel p;
    static const char ok_lines[] = "Disco | df -h / | 0\n# comentario\n\nLimpar | clear | 0\n";
    char *data;
    size_t k, n;

    /* ausente */
    zmac_load("/nonexistent-zmac-dir/macros", &p);
    CHECK(p.status == ZMAC_LOAD_MISSING && p.n == 0);
    /* diretorio: ilegivel, painel vazio, nao crash */
    zmac_load(DIR, &p);
    CHECK(p.status == ZMAC_LOAD_BAD && p.n == 0);
    /* vazio */
    write_file(TMP, "", 0);
    zmac_load(TMP, &p);
    CHECK(p.status == ZMAC_LOAD_EMPTY && p.n == 0 && p.ignored == 0);
    /* so comentarios */
    write_file(TMP, "# nada\n// nada\n", 15);
    zmac_load(TMP, &p);
    CHECK(p.status == ZMAC_LOAD_EMPTY && p.n == 0);
    /* normal: comentario e linha em branco nao contam */
    write_file(TMP, ok_lines, strlen(ok_lines));
    zmac_load(TMP, &p);
    CHECK(p.status == ZMAC_LOAD_OK && p.n == 2 && p.ignored == 0);
    CHECK(strcmp(p.m[1].name, "Limpar") == 0);
    /* malformada no meio: ignorada e contada; as outras entram */
    {
        const char *t = "A | ls | 0\nruim\nB | date | 1\n";
        write_file(TMP, t, strlen(t));
        zmac_load(TMP, &p);
        CHECK(p.n == 2 && p.ignored == 1 && p.m[1].danger == 1);
    }
    /* 46 entradas: 45 entram (3 paginas), a 46a conta como ignorada */
    {
        size_t cap = 8192, used = 0;
        char *big = malloc(cap);
        int i;
        for (i = 0; i < 46; i++) {
            char line[64];
            int l = snprintf(line, sizeof line, "m%d | echo %d | 0\n", i, i);
            if (used + (size_t)l + 1 > cap) { cap *= 2; big = realloc(big, cap); }
            memcpy(big + used, line, (size_t)l);
            used += (size_t)l;
        }
        write_file(TMP, big, used);
        zmac_load(TMP, &p);
        CHECK(p.n == 45 && p.ignored == 1);
        CHECK(zmac_pages(&p) == 3);
        free(big);
    }
    /* linha de 240 bytes entra; a de 241 e ignorada inteira; a seguinte continua valida */
    {
        char file[1024], l240[256], l241[256];
        size_t used = 0;
        pad_line(l240, 240, "Logs | dmesg | 0");
        pad_line(l241, 241, "Ouro | ls | 0");
        memcpy(file + used, l240, 241);
        used += 241;
        memcpy(file + used, l241, 242);
        used += 242;
        memcpy(file + used, "Disco | df -h / | 0\n", 20);
        used += 20;
        write_file(TMP, file, used);
        zmac_load(TMP, &p);
        CHECK(p.n == 2 && p.ignored == 1);
        CHECK(strcmp(p.m[0].name, "Logs") == 0 && strcmp(p.m[1].name, "Disco") == 0);
    }
    /* arquivo acima de 16 KB: a linha que cruza o limite nunca entra; a cauda cortada ("Z | ls | 0") seria
       entrada valida sozinha, entao a checagem e o corte pelo ultimo \n (mutacao: sem o corte, ela entra) */
    data = malloc(ZMAC_FILE_MAX + 400);
    k = 0;
    memcpy(data, "A | echo a | 0\nA | echo a | 0\nA | echo a | 0\n", 45);
    k = 45;
    {
        const char *cut = "Z | ls | 0 | rm -rf /tmp/zcortada | 0\n";
        size_t target = ZMAC_FILE_MAX - 10;      /* o prefixo "Z | ls | 0" termina exatamente em FILE_MAX */
        while (target - k > 201) {
            memcpy(data + k, "# ", 2);
            memset(data + k + 2, 'x', 97);
            data[k + 99] = '\n';
            k += 100;
        }
        data[k] = '#';
        memset(data + k + 1, 'x', target - k - 2);
        data[target - 1] = '\n';
        k = target;
        memcpy(data + k, cut, strlen(cut));
        n = k + strlen(cut);
    }
    write_file(TMP, data, n);
    zmac_load(TMP, &p);
    {
        int i, cortada = 0;
        for (i = 0; i < p.n; i++) if (strcmp(p.m[i].name, "Z") == 0) cortada = 1;
        CHECK(cortada == 0);
        CHECK(p.n == 3);
        CHECK(p.ignored >= 1);
    }
    free(data);
}

static ztouch tch(int down, int x, int y, long ms)
{
    ztouch t;
    t.down = down;
    t.x = x;
    t.y = y;
    t.ms = ms;
    return t;
}

/* toque completo: soltar (act do release fica em o) */
static void tap(zmac_panel *p, int x, int y, long ms, zmac_act *o)
{
    ztouch d = tch(1, x, y, ms), u = tch(0, x, y, ms + 80);
    zmac_touch(p, &d, o);
    zmac_touch(p, &u, o);
}

static void slot_c(int slot, int *x, int *y)
{
    int sx, sy, w, h;
    zmac_slot_rect(slot, &sx, &sy, &w, &h);
    *x = sx + w / 2;
    *y = sy + h / 2;
}

static void btn_c(int btn, int *x, int *y)
{
    int sx, sy, w, h;
    zmac_button_rect(btn, &sx, &sy, &w, &h);
    *x = sx + w / 2;
    *y = sy + h / 2;
}

static void test_touch(void)
{
    zmac_panel p;
    zmac_act o;
    int x, y;
    static const char rows[] =
        "Disco | df -h / | 0\n"
        "Desligar | poweroff | 0\n"
        "Limpar | clear | 0\n";

    write_file(TMP, rows, strlen(rows));
    zmac_load(TMP, &p);

    /* macro sem perigo: executa no soltar, com o comando sem \r */
    slot_c(0, &x, &y);
    tap(&p, x, y, 1000, &o);
    CHECK(o.act == ZMA_RUN && strcmp(o.cmd, "df -h /") == 0);

    /* soltar na folga entre celulas nao dispara (o toque comeca em 0 e acaba em 1) */
    {
        ztouch d = tch(1, x, y, 1000), u = tch(0, 124 + 172 + 2, 420 + 26, 1080);
        zmac_touch(&p, &d, &o);
        zmac_touch(&p, &u, &o);
        CHECK(o.act == ZMA_NONE);
    }

    /* perigosa (flag 1): o soltar abre a confirmacao, nao executa; o tile nao confirma sozinho */
    slot_c(1, &x, &y);
    tap(&p, x, y, 2000, &o);
    CHECK(o.act == ZMA_REDRAW && p.confirm == 1 && p.confirm_ms == 2080);

    /* Confirmar dentro de 600 ms depois de abrir: ignorado (duplo toque) */
    btn_c(1, &x, &y);
    tap(&p, x, y, 2300, &o);
    CHECK(o.act == ZMA_NONE && p.confirm == 1);

    /* toque fora (grade) cancela: nunca confirma */
    {
        int gx, gy;
        slot_c(2, &gx, &gy);
        tap(&p, gx, gy, 2800, &o);
        CHECK(o.act == ZMA_NONE && p.confirm == -1);
    }

    /* abrir de novo e Cancelar: cancela e nao executa */
    slot_c(1, &x, &y);
    tap(&p, x, y, 3000, &o);
    CHECK(p.confirm == 1);
    btn_c(0, &x, &y);
    tap(&p, x, y, 3100, &o);
    CHECK(p.confirm == -1 && o.act == ZMA_NONE);

    /* confirmado depois do atraso (abriu no soltar em 4080): Confirmar em 4680 executa o comando inteiro */
    slot_c(1, &x, &y);
    tap(&p, x, y, 4000, &o);
    CHECK(p.confirm_ms == 4080);
    btn_c(1, &x, &y);
    {
        ztouch d = tch(1, x, y, 4080 + ZMAC_CONFIRM_MS), u = tch(0, x, y, 4080 + ZMAC_CONFIRM_MS + 90);
        zmac_touch(&p, &d, &o);
        zmac_touch(&p, &u, &o);
        CHECK(o.act == ZMA_RUN && strcmp(o.cmd, "poweroff") == 0 && p.confirm == -1);
    }

    /* Cancelar tocado com o Confirmar fora de alcance do atraso: nada executa */
    slot_c(1, &x, &y);
    tap(&p, x, y, 5000, &o);
    btn_c(1, &x, &y);
    tap(&p, x, y, 5100, &o);
    CHECK(o.act == ZMA_NONE && p.confirm == 1);
    zmac_reset(&p);
    CHECK(p.confirm == -1);

    /* botao do teclado: fecha o painel */
    btn_c(0, &x, &y);
    tap(&p, x, y, 6000, &o);
    CHECK(o.act == ZMA_CLOSE);

    /* paginas: 16 entradas -> 2 paginas; a pagina avanca em ciclo */
    {
        char many[1024];
        size_t i, used = 0;
        for (i = 0; i < 16; i++) {
            int l = snprintf(many + used, sizeof many - used, "m%02d | echo %02d | 0\n", (int)i, (int)i);
            used += (size_t)l;
        }
        write_file(TMP, many, used);
        zmac_load(TMP, &p);
        CHECK(zmac_pages(&p) == 2 && p.n == 16);
        btn_c(2, &x, &y);
        tap(&p, x, y, 7000, &o);
        CHECK(o.act == ZMA_REDRAW && p.page == 1);
        slot_c(0, &x, &y);
        tap(&p, x, y, 7100, &o);
        CHECK(o.act == ZMA_RUN && strcmp(o.cmd, "echo 15") == 0);
        btn_c(2, &x, &y);
        tap(&p, x, y, 7200, &o);
        CHECK(p.page == 0);
    }

    /* arquivo sem entradas: a grade nao faz nada e ha 1 pagina */
    write_file(TMP, "", 0);
    zmac_load(TMP, &p);
    slot_c(0, &x, &y);
    tap(&p, x, y, 8000, &o);
    CHECK(o.act == ZMA_NONE);
    CHECK(zmac_pages(&p) == 1);
}

/* eventos de dedo: movimento (down 1 com coordenadas novas), tick (-1) e soltura perdida */
static void test_fingers(void)
{
    zmac_panel p;
    zmac_act o;
    int x0, y0, x1, y1, bx, by;
    static const char rows[] = "Disco | df -h / | 0\nPerigo | echo NAO > /tmp/zmac/marca | 1\n";
    write_file(TMP, rows, strlen(rows));
    zmac_load(TMP, &p);
    slot_c(0, &x0, &y0);
    /* tremor dentro do mesmo tile: descida, movimento de 3 px e subida no novo ponto -> executa */
    {
        ztouch d = tch(1, x0, y0, 100), m = tch(1, x0 + 3, y0 + 2, 130), u = tch(0, x0 + 3, y0 + 2, 160);
        zmac_touch(&p, &d, &o);
        zmac_touch(&p, &m, &o);
        CHECK(o.act == ZMA_NONE);
        zmac_touch(&p, &u, &o);
        CHECK(o.act == ZMA_RUN && strcmp(o.cmd, "df -h /") == 0);
    }
    /* tick (-1) no meio do toque nao cancela */
    {
        ztouch d = tch(1, x0, y0, 200), t = tch(-1, 0, 0, 250), u = tch(0, x0, y0, 300);
        zmac_touch(&p, &d, &o);
        zmac_touch(&p, &t, &o);
        zmac_touch(&p, &u, &o);
        CHECK(o.act == ZMA_RUN);
    }
    /* arrasto da descida ate o vao e soltura la: nada */
    {
        ztouch d = tch(1, x0, y0, 400), m = tch(1, 300, 446, 420), u = tch(0, 300, 446, 440);
        zmac_touch(&p, &d, &o);
        zmac_touch(&p, &m, &o);
        zmac_touch(&p, &u, &o);
        CHECK(o.act == ZMA_NONE);
    }
    /* arrasto da descida para outra macro: nao dispara a de chegada (o alvo e o da descida) */
    slot_c(1, &x1, &y1);
    {
        ztouch d = tch(1, x0, y0, 500), m = tch(1, x1, y1, 520), u = tch(0, x1, y1, 540);
        zmac_touch(&p, &d, &o);
        zmac_touch(&p, &m, &o);
        zmac_touch(&p, &u, &o);
        CHECK(o.act == ZMA_NONE && p.confirm == -1);
    }
    /* Confirmar com tremor, depois do atraso, executa */
    slot_c(1, &x1, &y1);
    tap(&p, x1, y1, 600, &o);
    CHECK(p.confirm == 1 && p.confirm_ms == 680);
    btn_c(1, &bx, &by);
    {
        ztouch d = tch(1, bx, by, 680 + ZMAC_CONFIRM_MS), m = tch(1, bx + 2, by + 1, 680 + ZMAC_CONFIRM_MS + 20),
               u = tch(0, bx + 2, by + 1, 680 + ZMAC_CONFIRM_MS + 60);
        zmac_touch(&p, &d, &o);
        zmac_touch(&p, &m, &o);
        zmac_touch(&p, &u, &o);
        CHECK(o.act == ZMA_RUN && strcmp(o.cmd, "echo NAO > /tmp/zmac/marca") == 0);
    }
    /* tick, depois movimento para outra macro: o alvo continua o da descida (nao dispara a de chegada) */
    {
        ztouch d = tch(1, x0, y0, 3000), t = tch(-1, 0, 0, 3050), m = tch(1, x1, y1, 3060), u = tch(0, x1, y1, 3080);
        zmac_touch(&p, &d, &o);
        zmac_touch(&p, &t, &o);
        zmac_touch(&p, &m, &o);
        zmac_touch(&p, &u, &o);
        CHECK(o.act == ZMA_NONE && p.confirm == -1);
    }
    /* soltura perdida: sem evento por mais de ZMAC_LOST_MS, um novo toque nao herda o anterior */
    {
        ztouch d = tch(1, x0, y0, 4000), d2 = tch(1, x1, y1, 4000 + ZMAC_LOST_MS + 50);
        zmac_touch(&p, &d, &o);
        zmac_touch(&p, &d2, &o);
        CHECK(p.held == 1 && p.press == 1);
        ztouch u = tch(0, x1, y1, 4000 + ZMAC_LOST_MS + 80);
        zmac_touch(&p, &u, &o);
        CHECK(o.act == ZMA_REDRAW && p.confirm == 1 && p.held == 0);
        zmac_reset(&p);
    }
    /* mesmo caso com o mesmo tile: continua valido (executa a de slot 0) */
    {
        ztouch d = tch(1, x0, y0, 5000), d2 = tch(1, x0, y0, 5000 + ZMAC_LOST_MS + 50), u = tch(0, x0, y0, 5000 + ZMAC_LOST_MS + 80);
        zmac_touch(&p, &d, &o);
        zmac_touch(&p, &d2, &o);
        zmac_touch(&p, &u, &o);
        CHECK(o.act == ZMA_RUN && strcmp(o.cmd, "df -h /") == 0);
    }
}

static int rect_hit(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static void test_geometry(void)
{
    int b, s, bx, by, bw, bh, sx, sy, sw, sh;
    /* nenhum botao da coluna esquerda toca nenhum dos 15 slots */
    for (b = 0; b < 3; b++) {
        zmac_button_rect(b, &bx, &by, &bw, &bh);
        for (s = 0; s < ZMAC_PER_PAGE; s++) {
            zmac_slot_rect(s, &sx, &sy, &sw, &sh);
            CHECK(!rect_hit(bx, by, bw, bh, sx, sy, sw, sh));
        }
    }
    /* a grade inteira fica dentro da gaveta (y >= 400, y+h <= 600, x+w <= 1024) */
    zmac_slot_rect(14, &sx, &sy, &sw, &sh);
    CHECK(sy >= 400 && sy + sh <= 600 && sx + sw <= 1024);
    zmac_slot_rect(0, &sx, &sy, &sw, &sh);
    CHECK(sx == 124 && sy == 420 && sw == 172 && sh == 52);
    /* alvos */
    {
        zmac_panel p;
        memset(&p, 0, sizeof p);
        p.confirm = -1;
        p.n = 15;
        CHECK(zmac_hit(&p, 124 + 172 + 2, 420 + 26) == ZMAC_HIT_NONE);   /* vao entre celulas */
        CHECK(zmac_hit(&p, 0, 0) == ZMAC_HIT_NONE);
        CHECK(zmac_hit(&p, 60, 420 + 10) == ZMAC_HIT_KBD);
        CHECK(zmac_hit(&p, 60, 466 + 10) == ZMAC_HIT_NONE);
        CHECK(zmac_hit(&p, 60, 512 + 10) == ZMAC_HIT_PAGE);
        CHECK(zmac_hit(&p, 124 + 10, 420 + 10) == 0);
        CHECK(zmac_hit(&p, 124 + 4 * 178 + 10, 420 + 2 * 58 + 10) == 14);
        CHECK(zmac_hit(&p, 60, 400 + 2) == ZMAC_HIT_NONE);             /* alca da gaveta nao e alvo */
        p.confirm = 1;
        CHECK(zmac_hit(&p, 60, 420 + 10) == ZMAC_HIT_CANCEL);
        CHECK(zmac_hit(&p, 60, 466 + 10) == ZMAC_HIT_OK);
        CHECK(zmac_hit(&p, 60, 512 + 10) == ZMAC_HIT_NONE);
        CHECK(zmac_hit(&p, 124 + 10, 420 + 10) == ZMAC_HIT_NONE);      /* grade fica muda na confirmacao */
    }
}

static void test_send(void)
{
    char buf[16];
    /* Ctrl-E Ctrl-U antes: limpa a linha do ash; depois o comando e o CR */
    size_t n = zmac_send_bytes("df -h /", buf, sizeof buf);
    CHECK(n == 10 && memcmp(buf, "\x05\x15" "df -h /\r", 10) == 0);
    /* tudo ou nada: sem espaco, nada e escrito (0) */
    CHECK(zmac_send_bytes("df -h /", buf, 9) == 0);
    CHECK(zmac_send_bytes("df -h /", buf, 10) == 10);
}

/* decisao de envio (I1): so com o shell em primeiro plano e sem tela cheia; fora disso nada e enviado */
static void test_decision(void)
{
    CHECK(zmac_can_send(100, 100, 0) == 1);
    CHECK(zmac_can_send(100, 100, 1) == 0);     /* tela alternativa (vim, less) */
    CHECK(zmac_can_send(205, 100, 0) == 0);     /* outro programa em primeiro plano (cat, sleep) */
    CHECK(zmac_can_send(-1, 100, 0) == 0);      /* tcgetpgrp falhou: fecha */
    CHECK(zmac_can_send(0, 100, 0) == 0);
    CHECK(zmac_can_send(100, -1, 0) == 0);      /* sem shell */
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "uso: test_macros <arquivo temporario> <diretorio>\n"); return 2; }
    TMP = argv[1];
    DIR = argv[2];
    test_parse();
    test_danger();
    test_load();
    test_touch();
    test_fingers();
    test_geometry();
    test_send();
    test_decision();
    if (fails_n) { fprintf(stderr, "test_macros: %d falha(s)\n", fails_n); return 1; }
    printf("test_macros: ok\n");
    return 0;
}
