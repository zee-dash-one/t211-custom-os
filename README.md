# t211-custom-os

SO Linux mínimo, feito do zero, para um **Samsung Galaxy Tab 3 7.0 SM-T211** (codinome `lt023g`, SoC Marvell PXA988, Android 4.4.2 de fábrica) que estava parado numa gaveta. Objetivo: reaproveitar o tablet como **ponte/painel 24/7** ligado ao cockpit do z-server-01.

> Status em **16/12/2026**: 🟢 **O maior risco passou** — kernel próprio **boota em hardware real, com tela (framebuffer) e toque funcionando** (stage-1 validado via TWRP rodando sobre nosso kernel). Falta subir o *nosso* userspace (stage-2/3) e os extras (carga 80/60, UI, WOL).

## Escopo (decidido com o Hil)
- **Painel framebuffer** (sem X11/Wayland) + caixinha headless por rede, bem enxuto.
- **Bluetooth completo** via BlueZ: HID (teclado/mouse/controle), **A2DP** (áudio), BLE (sensores).
- **Carga controlada**: parar em 80%, voltar em 60% (via driver/`sec-charger`).
- **Ponte Tailscale**: liga o servidor de longe por **Wake-on-LAN** (WOL confirmado), desliga por SSH. Entra na tailnet existente.
- **24/7 na tomada.**

## Restrições de hardware (ver `data/device-facts.md`)
- **USB sem dados** → todo acesso é por **rede/SSH** (SimpleSSHD, senha de uso único na tela).
- **O aparelho já vinha modificado**: root (`su` sem prompt), BusyBox e **TWRP 2.7.1.0** na recovery.
- Chip Wi-Fi/BT: **Marvell 8787** (SDIO). Wi-Fi = `wlan0`/nl80211. BT = `hci0` via `btmrvl_sdio`.

## Estrutura deste repositório
| Caminho | Conteúdo |
|---|---|
| `docs/01-hardware.md` | Aparelho, chips, partições (resumo; dados crus em `data/`) |
| `docs/02-build.md` | Como o kernel e o rootfs (Buildroot) são construídos |
| `docs/03-flash-e-boot.md` | Acesso SSH, ferramenta de boot.img, procedimento de `dd`, segurança |
| `docs/04-testes.md` | Pré-teste de resgate, **stage-1 (PASSOU)**, plano stage-2/3 |
| `docs/05-pendencias.md` | O que falta + decisões em aberto |
| `tools/bootimg.py` | (Des)empacotador de Android boot image v0 — provado byte-a-byte |
| `kernel/config-fragment.txt` | As 4 mudanças de config do kernel |
| `overlay/etc/init.d/S30hw` | Init de hardware (mdev+firmware, insmod wifi/bt) |
| `firmware/mrvl/` | Firmware Marvell extraído DESTE aparelho (calibração específica) |
| `data/` | Partições, fatos de hardware, checksums de todos os artefatos |

## Artefatos binários (fora do git, duráveis)
Grandes demais p/ versionar; checksums em `data/checksums.txt`.
- `~/t211-backup/` — `zImage`, `modules/` (19 `.ko`), `stage1_recovery.img`, `firmware/`, `backup-t211/` (EFS/PARAM/RECOVERY/KERNEL), `bootimg.py`.
- `/data/t211-build/` — fonte do kernel (`lt02/`), toolchain (`arm-eabi-4.8/`), `buildroot/` e `overlay/`.

## Reconstruir (resumo; detalhes em `docs/02-build.md`)
```sh
# Kernel (em /data/t211-build/lt02)
export ARCH=arm CROSS_COMPILE=/data/t211-build/arm-eabi-4.8/bin/arm-eabi-
make -j4 zImage modules            # -> arch/arm/boot/zImage + *.ko
# Rootfs (em /data/t211-build/buildroot)
make                               # -> output/images/rootfs.{tar,ext2}
```
