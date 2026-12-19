/* Teste de host da coleta do sistema (zsys) e dos limiares (zlimiar). Le uma pasta falsa com a mesma
 * estrutura do aparelho (/proc, /sys) e confere valores literais; sem dado vira -1 / SEM_DADO. */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "zsys.h"

static int falhas = 0;
#define CHECK(c) do { if (!(c)) { falhas++; fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static char raiz[256];

static void escreve(const char *rel, const char *s)
{
    char p[512];
    FILE *f;
    snprintf(p, sizeof p, "%s%s", raiz, rel);
    f = fopen(p, "w");
    if (!f) { perror(p); exit(1); }
    fputs(s, f);
    fclose(f);
}

static void pasta(const char *rel)
{
    char p[512];
    snprintf(p, sizeof p, "%s%s", raiz, rel);
    mkdir(p, 0755);
}

static void apaga(const char *rel)
{
    char p[512];
    snprintf(p, sizeof p, "%s%s", raiz, rel);
    unlink(p);
}

static void prepara(void)
{
    char tmpl[] = "/tmp/zsys_test_XXXXXX";
    char *d = mkdtemp(tmpl);
    if (!d) { perror("mkdtemp"); exit(1); }
    snprintf(raiz, sizeof raiz, "%s", d);
    pasta("/proc");
    pasta("/proc/net");
    pasta("/sys");
    pasta("/sys/class");
    pasta("/sys/class/power_supply");
    pasta("/sys/class/power_supply/battery");
    pasta("/sys/class/power_supply/ac");
    pasta("/etc");
}

static void limpa(void)
{
    apaga("/proc/stat");
    apaga("/proc/meminfo");
    apaga("/proc/net/dev");
    apaga("/proc/mounts");
    apaga("/sys/class/power_supply/battery/capacity");
    apaga("/sys/class/power_supply/battery/status");
    apaga("/sys/class/power_supply/battery/temp");
    apaga("/sys/class/power_supply/ac/online");
    apaga("/etc/zwatcher.conf");
    {
        char p[512];
        const char *dirs[] = {"/proc/net", "/proc", "/sys/class/power_supply/battery",
                              "/sys/class/power_supply/ac", "/sys/class/power_supply", "/sys/class",
                              "/sys", "/etc"};
        size_t i;
        for (i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
            snprintf(p, sizeof p, "%s%s", raiz, dirs[i]);
            rmdir(p);
        }
        rmdir(raiz);
    }
}

static zlimiar lim_padrao(void)
{
    zlimiar l;
    zlimiar_carrega(&l, "/nao/existe/zwatcher.conf");
    return l;
}

static void testa_cpu(void)
{
    zsys z;
    memset(&z, 0, sizeof z);
    memset(&z, 0, sizeof z);
    /* 1a leitura nao tem base: sem dado */
    escreve("/proc/stat", "cpu  100 0 100 800 0 0 0 0 0 0\n");
    zsys_le(&z, raiz);
    CHECK(z.cpu == -1);
    /* delta: total 1000->2000, ocioso 800->1600: 200 de 1000 = 20 % */
    escreve("/proc/stat", "cpu  200 0 200 1600 0 0 0 0 0 0\n");
    zsys_le(&z, raiz);
    CHECK(z.cpu == 20);

    /* iowait conta como ocioso: total 1000->2200, ocioso 800->1000, 200 de 1200 = 16 % */
    escreve("/proc/stat", "cpu  100 0 100 700 100 0 0 0 0 0\n");
    zsys_le(&z, raiz);
    escreve("/proc/stat", "cpu  200 0 200 1500 300 0 0 0 0 0\n");
    zsys_le(&z, raiz);
    CHECK(z.cpu == 16);

    /* campos guest (9 e 10) nao entram na conta: ja vem em user */
    memset(&z, 0, sizeof z);
    escreve("/proc/stat", "cpu  100 0 100 800 0 0 0 0 0 0\n");
    zsys_le(&z, raiz);
    escreve("/proc/stat", "cpu  200 0 200 1600 0 0 0 0 500 400\n");
    zsys_le(&z, raiz);
    CHECK(z.cpu == 20);
    memset(&z, 0, sizeof z);

    /* contadores de 64 bits: total 1.8e19 -> 1.8e19+2000, ocioso +1000 = 50 % */
    memset(&z, 0, sizeof z);
    escreve("/proc/stat", "cpu  9000000000000000000 0 0 9000000000000000000 0 0 0 0 0 0\n");
    zsys_le(&z, raiz);
    CHECK(z.cpu == -1);
    escreve("/proc/stat", "cpu  9000000000000001000 0 0 9000000000000001000 0 0 0 0 0 0\n");
    zsys_le(&z, raiz);
    CHECK(z.cpu == 50);

    /* soma que estoura 64 bits: sem dado, nunca trava */
    escreve("/proc/stat", "cpu  18446744073709551615 1 0 0\n");
    zsys_le(&z, raiz);
    CHECK(z.cpu == -1);

    /* /proc/stat truncado (sem o fim da linha ou com poucos campos): sem dado */
    escreve("/proc/stat", "cpu  300 0 300");
    zsys_le(&z, raiz);
    CHECK(z.cpu == -1);
    escreve("/proc/stat", "cpu  300 0 300\n");
    zsys_le(&z, raiz);
    CHECK(z.cpu == -1);
    escreve("/proc/stat", "intr 5\n");
    zsys_le(&z, raiz);
    CHECK(z.cpu == -1);
    apaga("/proc/stat");
    zsys_le(&z, raiz);
    CHECK(z.cpu == -1);
}

static void testa_ram(void)
{
    zsys z;
    memset(&z, 0, sizeof z);
    /* total 1000, livre 200, buffers 100, cache 300: usada = 1000-200-100-300 = 400 = 40 % */
    escreve("/proc/meminfo", "MemTotal:        1000 kB\nMemFree:          200 kB\nBuffers:          100 kB\nCached:           300 kB\n");
    zsys_le(&z, raiz);
    CHECK(z.ram == 40);
    escreve("/proc/meminfo", "MemTotal:        1000 kB\nMemFree:          200 kB\nBuffers:          100 kB\n");
    zsys_le(&z, raiz);
    CHECK(z.ram == -1);
    /* ultima linha sem \n = truncada: descartada */
    escreve("/proc/meminfo", "MemTotal:        1000 kB\nMemFree:          200 kB\nBuffers:          100 kB\nCached:           300");
    zsys_le(&z, raiz);
    CHECK(z.ram == -1);
    escreve("/proc/meminfo", "lixo\n");
    zsys_le(&z, raiz);
    CHECK(z.ram == -1);
    apaga("/proc/meminfo");
    zsys_le(&z, raiz);
    CHECK(z.ram == -1);
}

static void testa_disco(void)
{
    zsys z;
    memset(&z, 0, sizeof z);
    char outra[256];
    /* caminho que nao existe: sem dado para os dois discos */
    snprintf(outra, sizeof outra, "%s", raiz);
    snprintf(raiz, sizeof raiz, "/nao/existe/zsys");
    zsys_le(&z, raiz);
    CHECK(z.disco == -1);
    CHECK(z.disco_dados == -1);
    snprintf(raiz, sizeof raiz, "%s", outra);
    /* a pasta de teste existe: o percentual fica entre 0 e 100 */
    zsys_le(&z, raiz);
    CHECK(z.disco >= 0 && z.disco <= 100);
    /* /mnt/android-data sem linha em /proc/mounts: sem dado, nao repete a raiz */
    CHECK(z.disco_dados == -1);
    escreve("/proc/mounts", "rootfs / rootfs rw 0 0\n/dev/root / ext4 rw 0 0\n");
    pasta("/mnt");
    pasta("/mnt/android-data");
    zsys_le(&z, raiz);
    CHECK(z.disco_dados == -1);
    /* montado: linha com o ponto de montagem em /proc/mounts */
    escreve("/proc/mounts", "rootfs / rootfs rw 0 0\n/dev/block/mmcblk0p5 /mnt/android-data ext4 rw 0 0\n");
    zsys_le(&z, raiz);
    CHECK(z.disco_dados >= 0 && z.disco_dados <= 100);
    apaga("/proc/mounts");
}

static void testa_pct_disco(void)
{
    /* 1000 blocos, 600 livres, 300 disponiveis: usado 400 de 700 = 57 %; pelo livre seria 60 */
    CHECK(zsys_pct_disco(1000, 600, 300) == 57);
    CHECK(zsys_pct_disco(1000, 0, 0) == 100);
    CHECK(zsys_pct_disco(0, 0, 0) == -1);
}

static void testa_bateria(void)
{
    zsys z;
    memset(&z, 0, sizeof z);
    zlimiar l = lim_padrao();
    memset(&z, 0, sizeof z);

    escreve("/sys/class/power_supply/battery/capacity", "150\n");
    escreve("/sys/class/power_supply/battery/status", "Discharging\n");
    zsys_le(&z, raiz);
    CHECK(z.bateria == -1);
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_SEM_DADO);

    escreve("/sys/class/power_supply/battery/capacity", "-1\n");
    zsys_le(&z, raiz);
    CHECK(z.bateria == -1);
    escreve("/sys/class/power_supply/battery/capacity", "abc\n");
    zsys_le(&z, raiz);
    CHECK(z.bateria == -1);
    apaga("/sys/class/power_supply/battery/capacity");
    zsys_le(&z, raiz);
    CHECK(z.bateria == -1);

    /* sem carregador: 25 = atencao (menor e pior), 10 = perigo */
    escreve("/sys/class/power_supply/battery/capacity", "25\n");
    zsys_le(&z, raiz);
    CHECK(z.bateria == 25 && z.carregando == 0);
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_ATENCAO);
    escreve("/sys/class/power_supply/battery/capacity", "26\n");
    zsys_le(&z, raiz);
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_OK);
    escreve("/sys/class/power_supply/battery/capacity", "11\n");
    zsys_le(&z, raiz);
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_ATENCAO);
    escreve("/sys/class/power_supply/battery/capacity", "10\n");
    zsys_le(&z, raiz);
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_PERIGO);
    escreve("/sys/class/power_supply/battery/capacity", "0\n");
    zsys_le(&z, raiz);
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_PERIGO);

    /* carregando = status Charging ou Full. Cabo ligado descarregando (ac online) NAO e carregando */
    escreve("/sys/class/power_supply/battery/capacity", "5\n");
    escreve("/sys/class/power_supply/battery/status", "Charging\n");
    zsys_le(&z, raiz);
    CHECK(z.carregando == 1);
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_OK);
    escreve("/sys/class/power_supply/battery/status", "Full\n");
    zsys_le(&z, raiz);
    CHECK(z.carregando == 1);
    escreve("/sys/class/power_supply/battery/status", "Discharging\n");
    escreve("/sys/class/power_supply/ac/online", "1\n");
    zsys_le(&z, raiz);
    CHECK(z.na_tomada == 1);
    CHECK(z.carregando == 0);
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_PERIGO);
    escreve("/sys/class/power_supply/ac/online", "0\n");
    zsys_le(&z, raiz);
    CHECK(z.na_tomada == 0);
    CHECK(z.carregando == 0);
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_PERIGO);
    apaga("/sys/class/power_supply/ac/online");
}

static void testa_temp(void)
{
    zsys z;
    memset(&z, 0, sizeof z);
    zlimiar l = lim_padrao();
    memset(&z, 0, sizeof z);
    /* decimos de grau: 400 = 40,0 C = atencao; 450 = perigo */
    escreve("/sys/class/power_supply/battery/temp", "399\n");
    zsys_le(&z, raiz);
    CHECK(z.temp_bat == 399);
    CHECK(zsys_avalia(&z, &l, ZI_TEMP) == ZN_OK);
    escreve("/sys/class/power_supply/battery/temp", "400\n");
    zsys_le(&z, raiz);
    CHECK(zsys_avalia(&z, &l, ZI_TEMP) == ZN_ATENCAO);
    escreve("/sys/class/power_supply/battery/temp", "449\n");
    zsys_le(&z, raiz);
    CHECK(zsys_avalia(&z, &l, ZI_TEMP) == ZN_ATENCAO);
    escreve("/sys/class/power_supply/battery/temp", "450\n");
    zsys_le(&z, raiz);
    CHECK(zsys_avalia(&z, &l, ZI_TEMP) == ZN_PERIGO);
    /* valor absurdo ou ilegivel: sem dado */
    escreve("/sys/class/power_supply/battery/temp", "99999\n");
    zsys_le(&z, raiz);
    CHECK(z.temp_bat == -1);
    CHECK(zsys_avalia(&z, &l, ZI_TEMP) == ZN_SEM_DADO);
    escreve("/sys/class/power_supply/battery/temp", "quente\n");
    zsys_le(&z, raiz);
    CHECK(z.temp_bat == -1);
    apaga("/sys/class/power_supply/battery/temp");
}

static void testa_avalia(void)
{
    zsys z;
    memset(&z, 0, sizeof z);
    zlimiar l = lim_padrao();
    memset(&z, 0, sizeof z);
    z.cpu = -1; z.ram = -1; z.disco = -1; z.bateria = -1; z.temp_bat = -1;
    CHECK(zsys_avalia(&z, &l, ZI_CPU) == ZN_SEM_DADO);
    CHECK(zsys_avalia(&z, &l, ZI_RAM) == ZN_SEM_DADO);
    CHECK(zsys_avalia(&z, &l, ZI_DISCO) == ZN_SEM_DADO);

    z.cpu = 69; CHECK(zsys_avalia(&z, &l, ZI_CPU) == ZN_OK);
    z.cpu = 70; CHECK(zsys_avalia(&z, &l, ZI_CPU) == ZN_ATENCAO);
    z.cpu = 89; CHECK(zsys_avalia(&z, &l, ZI_CPU) == ZN_ATENCAO);
    z.cpu = 90; CHECK(zsys_avalia(&z, &l, ZI_CPU) == ZN_PERIGO);

    z.ram = 74; CHECK(zsys_avalia(&z, &l, ZI_RAM) == ZN_OK);
    z.ram = 75; CHECK(zsys_avalia(&z, &l, ZI_RAM) == ZN_ATENCAO);
    z.ram = 90; CHECK(zsys_avalia(&z, &l, ZI_RAM) == ZN_PERIGO);

    z.disco = 79; CHECK(zsys_avalia(&z, &l, ZI_DISCO) == ZN_OK);
    z.disco = 80; CHECK(zsys_avalia(&z, &l, ZI_DISCO) == ZN_ATENCAO);
    z.disco = 94; CHECK(zsys_avalia(&z, &l, ZI_DISCO) == ZN_ATENCAO);
    z.disco = 95; CHECK(zsys_avalia(&z, &l, ZI_DISCO) == ZN_PERIGO);

    z.bateria = 5; z.carregando = 1;
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_OK);
    z.carregando = 0;
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_PERIGO);
    z.bateria = -1;
    CHECK(zsys_avalia(&z, &l, ZI_BATERIA) == ZN_SEM_DADO);

    CHECK(zsys_avalia(&z, &l, 99) == ZN_SEM_DADO);
}

static void testa_rede(void)
{
    zsys z;
    memset(&z, 0, sizeof z);
    memset(&z, 0, sizeof z);
    /* contadores no teto de 64 bits: rx = 2^64-1, tx = 2^64-2 */
    escreve("/proc/net/dev",
            "Inter-|   Receive\n face |bytes    packets\n"
            "    lo: 1 1 0 0 0 0 0 0 1 1 0 0 0 0 0 0\n"
            "  wlan0: 18446744073709551615 2 0 0 0 0 0 0 18446744073709551614 2 0 0 0 0 0 0\n");
    zsys_le(&z, raiz);
    CHECK(z.rede_ok == 1);
    CHECK(z.rx == 18446744073709551615ULL);
    CHECK(z.tx == 18446744073709551614ULL);

    escreve("/proc/net/dev", "  wlan0: 100 2 0\n");
    zsys_le(&z, raiz);
    CHECK(z.rede_ok == 0);
    escreve("/proc/net/dev", "    lo: 1 1 0 0 0 0 0 0 1 1 0 0 0 0 0 0\n");
    zsys_le(&z, raiz);
    CHECK(z.rede_ok == 0);
    apaga("/proc/net/dev");
    zsys_le(&z, raiz);
    CHECK(z.rede_ok == 0);

    /* contador que volta (driver reiniciou) conta de zero, sem negativo */
    CHECK(zsys_rede_delta(100, 150) == 50);
    CHECK(zsys_rede_delta(500, 20) == 20);
    CHECK(zsys_rede_delta(18446744073709551610ULL, 18446744073709551615ULL) == 5);
    CHECK(zsys_rede_delta(7, 7) == 0);
}

static void testa_limiares(void)
{
    zlimiar l;
    char conf[512];
    snprintf(conf, sizeof conf, "%s/etc/zwatcher.conf", raiz);

    /* sem arquivo: padroes */
    zlimiar_carrega(&l, conf);
    CHECK(l.atencao[ZI_CPU] == 70 && l.perigo[ZI_CPU] == 90);
    CHECK(l.atencao[ZI_RAM] == 75 && l.perigo[ZI_RAM] == 90);
    CHECK(l.atencao[ZI_DISCO] == 80 && l.perigo[ZI_DISCO] == 95);
    CHECK(l.atencao[ZI_BATERIA] == 25 && l.perigo[ZI_BATERIA] == 10);
    CHECK(l.atencao[ZI_TEMP] == 40 && l.perigo[ZI_TEMP] == 45);

    /* valido, ultima linha vale, comentario ignora, invalido volta ao padrao da chave */
    escreve("/etc/zwatcher.conf",
            "# cpu_atencao=10\n// ram_atencao=10\n"
            "cpu_atencao=60\ncpu_atencao=65\n"
            "ram_perigo=101\n"
            "disco_atencao=abc\n"
            "temp_perigo=44\n"
            "bateria_perigo=30\n");
    zlimiar_carrega(&l, conf);
    CHECK(l.atencao[ZI_CPU] == 65 && l.perigo[ZI_CPU] == 90);
    CHECK(l.atencao[ZI_RAM] == 75 && l.perigo[ZI_RAM] == 90);
    CHECK(l.atencao[ZI_DISCO] == 80 && l.perigo[ZI_DISCO] == 95);
    CHECK(l.atencao[ZI_TEMP] == 40 && l.perigo[ZI_TEMP] == 44);
    /* bateria: perigo 30 mais brando que atencao 25 = par invalido, volta o par padrao */
    CHECK(l.atencao[ZI_BATERIA] == 25 && l.perigo[ZI_BATERIA] == 10);

    /* perigo menos grave que atencao: o par inteiro volta ao padrao */
    escreve("/etc/zwatcher.conf", "cpu_atencao=95\n");
    zlimiar_carrega(&l, conf);
    CHECK(l.atencao[ZI_CPU] == 70 && l.perigo[ZI_CPU] == 90);
    escreve("/etc/zwatcher.conf", "bateria_atencao=5\n");
    zlimiar_carrega(&l, conf);
    CHECK(l.atencao[ZI_BATERIA] == 25 && l.perigo[ZI_BATERIA] == 10);
    /* valores vazios ou fora de 0..100 */
    escreve("/etc/zwatcher.conf", "temp_atencao=\nram_atencao=-1\ncpu_perigo=1000\n");
    zlimiar_carrega(&l, conf);
    CHECK(l.atencao[ZI_TEMP] == 40);
    CHECK(l.atencao[ZI_RAM] == 75);
    CHECK(l.perigo[ZI_CPU] == 90);
    apaga("/etc/zwatcher.conf");
}

int main(void)
{
    prepara();
    testa_cpu();
    testa_ram();
    testa_disco();
    testa_pct_disco();
    testa_bateria();
    testa_temp();
    testa_avalia();
    testa_rede();
    testa_limiares();
    limpa();
    if (falhas) {
        fprintf(stderr, "%d falha(s)\n", falhas);
        return 1;
    }
    printf("test_zsys: ok\n");
    return 0;
}
