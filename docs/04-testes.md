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

## Stage-2 — nosso initramfs mínimo (✅ PASSOU, 16/12)
Imagem: `stage2.img` (5,1 MB, sha `b99b4eba…`) = **nosso `zImage`** + **initramfs BusyBox estático** nosso. Construção:
- BusyBox 1.37.0 **estático** (musl, armv7, sem INTERP). Gotcha: o defconfig liga `SHA1_HWACCEL`/`SHA256_HWACCEL` (código SHA-NI x86) que **não compila em ARM** → desligar os dois.
- cpio **`newc` via `gen_init_cpio`** (não `find|cpio`, pois como usuário comum não se cria `/dev/console`). Lista inclui `nod /dev/console 600 0 0 c 5 1`, `/bin/busybox` (755), `slink /bin/sh busybox`, `/init` (755). gzip (`CONFIG_RD_GZIP=y`).
- `/init` (ver `../overlay/init-stage2` / `/data/t211-build/stage2/initramfs/init`): monta proc/sys/**devtmpfs** (DEVTMPFS_MOUNT não monta em initramfs), liga backlight (`/sys/class/backlight/panel`), espera a partição (race do eMMC), monta CACHE e grava um **canal de debug**, pinta o framebuffer de branco, dorme 45s e `reboot -f`.

Flash por `dd` na RECOVERY (pré-verificação da região do stage-1 `5d2b2b3f…`, releitura `b99b4eba…`). Boot pelo combo Vol-CIMA+Home+Power.
- **Resultado: tela branca + reboot automático ao Android em ~45s.** O init rodou como **PID 1** (confirmado em `marker.txt`: `init=/init pid=1`). Prova que **o NOSSO userspace sobe no nosso kernel** (stage-1 provou "um" userspace/TWRP; este prova **o nosso**).
- Debug coletado em `/cache/STAGE2/` (cópia durável em `/data/t211-build/stage2/debug/`): kernel `3.4.113-Entangled-V1.1 #2 SMP`; filesystems incl. **ext4/vfat/exfat**; backlight=`panel`, graphics=`fb0`+`fb1`; **cartão SD presente** (`mmcblk1`+`mmcblk1p1`, ~1,84 GB **vfat com 1,1 GB usados**); `/dev/block/loop0` existe; `/proc/last_kmsg` capturou nosso boot (cita 3.4.113).

## Stage-3 — rootfs completo (A FAZER)
O `rootfs.ext2` (200MB) não cabe na RECOVERY. Desenho: RECOVERY leva `zImage` + initramfs que **monta o rootfs grande guardado em outro lugar** e faz `switch_root`.
Decisão em aberto (envolve dados do Hil) — onde hospedar os 200MB (stage-2 confirmou os dois viáveis):
- **(A) Cartão microSD** (mmcblk1p1, ~1,84 GB): isola 100% a memória interna, mas hoje é **vfat com 1,1 GB de dados do Hil** → formatar apaga.
- **(B) Arquivo loop-mount no /data** (USER/mmcblk0p17): não formata nada, só um arquivo `rootfs.ext4` de ~200 MB, reversível. `/dev/block/loop0` existe; `CONFIG_BLK_DEV_LOOP=y` e `EXT4_FS=y` no kernel → viável.
Tailscale deve rodar com `--tun=userspace-networking` (3.4 não tem nf_tables).
