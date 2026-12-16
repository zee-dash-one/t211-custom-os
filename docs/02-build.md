# 02 — Build (kernel + rootfs)

Tudo é construído em **`/data/t211-build/`** (disco `sdb`, 458G). **Nunca** no `/tmp` (tmpfs, estourou cota) nem no root LV `/home` (encheu o disco raiz a 94%). Backups em `~/t211-backup/`.

## Kernel (Linux 3.4.113, árvore `lt02`)
- Fonte: `SamsungGalaxyTab3/android_kernel_samsung_lt02` → `/data/t211-build/lt02`.
- Toolchain: `arm-eabi-gcc 4.8` (`Mustaavalkosta/...arm-eabi-4.8`) → `/data/t211-build/arm-eabi-4.8`.
- Defconfig base: `pxa986_lt023g_SscSPs_defconfig`.
- Mudanças aplicadas: ver [`../kernel/config-fragment.txt`](../kernel/config-fragment.txt)
  (DEVTMPFS, DEVTMPFS_MOUNT, BT_MRVL=m, BT_MRVL_SDIO=m).

```sh
cd /data/t211-build/lt02
export ARCH=arm CROSS_COMPILE=/data/t211-build/arm-eabi-4.8/bin/arm-eabi-
./scripts/config --file .config --enable DEVTMPFS --enable DEVTMPFS_MOUNT \
                 --module BT_MRVL --module BT_MRVL_SDIO
yes "" | make oldconfig        # ATENÇÃO: 3.4 NÃO tem alvo `olddefconfig`
make -j4 zImage modules        # -> arch/arm/boot/zImage (~4.33MB) + 19 *.ko
```
Resultado: `zImage` 3.4.113-Entangled-V1.1 + módulos (incl. `btmrvl.ko`, `btmrvl_sdio.ko`, `sd8xxx.ko`, `mlan.ko`). Guardados em `~/t211-backup/zImage` e `~/t211-backup/modules/`.

> **Observação sobre `make &`**: lançar o build com `nohup ... &` retorna na hora; o `make` segue destacado. Não confunda o fim do lançador com o fim do build — vigie o PID real do `make`.

## Rootfs (Buildroot 2025.08, musl)
- `/data/t211-build/buildroot`, defconfig próprio `configs/lt023g_defconfig` (cortex-a9, musl, sem kernel).
- Pacotes: BusyBox, `wpa_supplicant`(nl80211), `bluez5_utils` (+**CLIENT**=bluetoothctl, +**PLUGINS_AUDIO**=A2DP/AVRCP), **bluez-alsa**, alsa, **dropbear**, **tailscale**, iptables, rng-tools. `/dev` dinâmico por **mdev**.
- Overlay `/data/t211-build/overlay`: firmware em `/lib/firmware/mrvl/`, módulos wifi/bt em `/lib/modules/3.4.113-Entangled-V1.1/`, init [`../overlay/etc/init.d/S30hw`](../overlay/etc/init.d/S30hw).

```sh
cd /data/t211-build/buildroot
make                 # -> output/images/rootfs.{tar(~57MB),ext2(200MB)}
```

### Gotchas resolvidos (importante)
1. **host-m4** não compila → trocado pelo `/usr/bin/m4` do sistema em `package/m4/m4.mk`.
2. **`make` não reconstrói pacote já compilado quando só muda sub-opção.** Ligar `BLUEZ5_UTILS_CLIENT` não trouxe `bluetoothctl` até rodar `make bluez5_utils-reconfigure`. Pacote novo entra sozinho; opção nova em pacote velho exige `<pkg>-reconfigure`.
3. **Headers 6.16 vs kernel 3.4 — RESOLVIDO empiricamente.** O toolchain usa headers do Linux 6.16 + **musl 1.2.5** (time_t 64-bit). Medo: syscalls `time64` inexistentes no 3.4. Teste real: binário estático compilado com o toolchain rodou no 3.4.5 do aparelho — `clock_gettime`/`gettimeofday`/`time()`/malloc OK, exit 0. O fallback do musl funciona. → **não precisa recompilar a libc**.
