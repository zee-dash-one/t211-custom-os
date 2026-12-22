/* Render de revisao da Config no host (sem aparelho): fb em memoria (ZFB_HOST), fundos de SHARE.
 * Uso: zcfg_shot DIR_SAIDA CONF. Grava cfg_apaga.raw, cfg_ligada.raw (depois do toque no botao TELA) e
 * cfg_falha.raw (gravacao impossivel: aviso em vermelho). PNG: tools/zkbd/test/fb2png.py. */
#define main zcfg_main
#include "zcfg.c"
#undef main

static void grava(const char *dir, const char *nome)
{
    char p[512];
    FILE *f;
    snprintf(p, sizeof p, "%s/%s.raw", dir, nome);
    f = fopen(p, "wb");
    if (!f) { perror(p); exit(1); }
    fwrite(fb, 1, (size_t)stride * SH, f);
    fclose(f);
}

int main(int argc, char **argv)
{
    char falso[600];
    if (argc < 3) { fprintf(stderr, "uso: zcfg_shot DIR CONF\n"); return 2; }
    setenv("ZCFG_ZWCONF", argv[2], 1);
    if (fb_open()) return 1;
    gm = loada8("mono22.a8", (95 + 19) * MW * MH);
    if (!gm) return 1;
    {
        FILE *f = fopen(SHARE "cfg_badges.raw", "rb");
        if (f) { badges = malloc(5 * 26 * 156 * 4); if (fread(badges, 1, 5 * 26 * 156 * 4, f) != 5 * 26 * 156 * 4) { free(badges); badges = 0; } fclose(f); }
    }
    kb_reload();
    tela_reload();
    draw_main();
    grava(argv[1], "cfg_apaga");
    tela_tap();                                  /* toque no botao TELA */
    grava(argv[1], "cfg_ligada");
    printf("depois do toque: tela_ligada=%d\n", zw_tela_ligada(argv[2]));
    snprintf(falso, sizeof falso, "%s/nao_existe/zwatcher.conf", argv[1]);
    setenv("ZCFG_ZWCONF", falso, 1);
    tela_reload();
    tela_tap();
    grava(argv[1], "cfg_falha");
    return 0;
}
