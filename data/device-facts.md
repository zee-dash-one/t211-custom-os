# Fatos de hardware coletados ao vivo (SM-T211 / lt023g)

Coletado por SSH como root, 15–16/12/2026. O aparelho já vinha **modificado** (root `su` sem prompt, BusyBox, TWRP na recovery) — provavelmente mod russo/chinês de época.

## Identidade
- Modelo: **SM-T211** (Galaxy Tab 3 7.0 3G), codinome **lt023g**
- SoC: **Marvell PXA986/PXA988** (ARMv7, `413fc090`), `ro.hardware=pxa988`
- Android stock: **4.4.2**, kernel stock **3.4.5-7079236** (build T211XXBPA2)
- Nosso kernel: **3.4.113-Entangled-V1.1** (fonte lt02)

## Wi-Fi + Bluetooth (combo Marvell 8787, SDIO)
- SDIO vendor Marvell = `0x02df`. Três funções:
  - `mmc2:0001:1` did=`0x9119` → Wi-Fi (driver `wlan_sdio` = sd8xxx/mlan)
  - `mmc2:0001:2` did=`0x911A` → **Bluetooth** (sem driver no stock)
  - `mmc2:0001:3` did=`0x911b` → (FM/extra)
- **Wi-Fi**: interface real **`wlan0`**, wpa_supplicant com **`-Dnl80211`** (NÃO mlan0/wext). `CONFIG_CFG80211=y`.
- **Bluetooth**: no stock usa o proprietário `mbt8xxx` (cria `/dev/mbtchar0`, inútil p/ BlueZ) e vem **desligado**. O fonte do kernel TEM o driver mainline `btmrvl_sdio` que casa com `0x911A` (btmrvl_sdio.c) → cria **`hci0`** p/ BlueZ. Firmware: `mrvl/sd8787_uapsta.bin`.
- rfkill0 (`sd8xxx-wlan`) e rfkill1 ligam energia de wifi/bt (`state=1` = ligado).

## Firmware (request_firmware no 3.4)
- `CONFIG_FW_LOADER=y` **sem** leitura direta do FS (isso só veio no 3.7) → precisa de **helper userspace** (mdev) respondendo ao uevent de firmware. Nosso init `S30hw` registra `/sbin/mdev` em `/proc/sys/kernel/hotplug`.
- Blobs em `/system/etc/firmware/mrvl/` (ver ../firmware/). Caminho no nosso rootfs: `/lib/firmware/mrvl/`.

## Bateria / carga (p/ regra 80/60)
- `/sys/class/power_supply/`: `battery`, `sec-charger`, `sec-fuelgauge`, `ac`, `usb`.
- Carregador: **`sec-charger`** (chip **SMB358** no i2c `2-006a`), com `reg`/`regs`/`data` **graváveis** em sysfs. Bateria SDI, lê voltage/current/capacity/temp. (Bateria estava 100% → corte não testado ao vivo.)

## USB
- **Linhas de dados mortas** (cabo e/ou conector): `android0/state=DISCONNECTED` mesmo plugado, servidor não enumera. Só carrega. → todo acesso é por **rede/SSH**. Modo Download existe (Vol-Baixo+Home+Power) mas inútil sem dados no USB.

## Recuperação / boot
- `/proc/last_kmsg` legível (~429K, `CONFIG_ANDROID_RAM_CONSOLE`) → log do boot anterior p/ depurar.
- Recovery (TWRP): combo **Vol-CIMA+Home+Power** (one-shot, não seta flag sticky).
- Pré-teste confirmou: após rodar na recovery, boot normal **volta ao Android** (sem loop).
