# 04 — Testes (staging)

Estratégia (do advisor): validar em etapas, do menor risco ao maior, sempre na partição **RECOVERY** para o boot normal continuar Android stock.

## Pré-teste — caminho de resgate (PASSOU, 16/12)
Objetivo: garantir que não existe trava sticky que cause boot-loop sem USB.
- `setprop sys.powerctl reboot,recovery` → entrou na recovery (TWRP) → ciclo de energia → **voltou ao Android sozinho**. Sem loop.
- Bônus: confirmou que a **tela funciona em modo recovery**.

## Stage-1 — nosso kernel + ramdisk existente (✅ PASSOU, 16/12)
Imagem: `stage1_recovery.img` = **nosso `zImage`** (3.4.113, DEVTMPFS+btmrvl) + o **ramdisk que estava na RECOVERY** (que acabou sendo **TWRP 2.7.1.0**). Gravada em mmcblk0p10 por `dd` (leitura-de-volta com sha idêntico). Boot pelo combo Vol-CIMA+Home+Power.
- **Resultado: TWRP subiu gráfico e por toque.** Prova que **nosso kernel boota em hardware real** e que **framebuffer + touch + MMC funcionam**. Era o maior risco do projeto.
- Depois, timeout do TWRP reiniciou no Android normal → boot normal intacto.

## Stage-2 — nosso initramfs mínimo (A FAZER)
Imagem: nosso `zImage` + um **initramfs BusyBox** pequeno (cabe nos 12MB da RECOVERY) que monta `/proc`,`/sys`,devtmpfs, grava um **marcador em /data** e/ou mostra algo na tela/console. Prova que **o NOSSO init** roda no nosso kernel (TWRP provou "um" userspace; isto prova "o nosso").

## Stage-3 — rootfs completo (A FAZER)
O `rootfs.ext2` (200MB) não cabe na RECOVERY. Desenho: RECOVERY leva `zImage` + initramfs que **monta o rootfs grande guardado em outro lugar** e faz `switch_root`.
Decisão em aberto (envolve dados do Hil) — onde hospedar os 200MB:
- **(A) Cartão microSD** (mmcblk1): isola 100% a memória interna, mas formatar apaga o cartão.
- **(B) Arquivo loop-mount no /data** (USER/mmcblk0p17): não formata nada, só um arquivo de 200MB, reversível.
`CONFIG_BLK_DEV_LOOP=y` e `EXT4_FS=y` já estão no kernel → loop-mount de `rootfs.ext4` viável.
Tailscale deve rodar com `--tun=userspace-networking` (3.4 não tem nf_tables).
