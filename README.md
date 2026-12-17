# t211-custom-os

SO Linux mínimo, feito do zero, para um **Samsung Galaxy Tab 3 7.0 SM-T211** (codinome `lt023g`, SoC Marvell PXA988, Android 4.4.2 de fábrica) que estava parado numa gaveta. Objetivo: reaproveitar o tablet como **ponte/painel 24/7** ligado ao cockpit do z-server-01.

> Status em **17/12/2026**: 🟢 **O SO próprio está no ar e é usável.** Boota pelo combo da recovery (o Android segue intacto no boot normal) e sobe com Wi-Fi, SSH por chave, Tailscale, carga 80/60, painel na tela com botão CONFIG, tela de Configurações › Diagnóstico, e Bluetooth (bluez 5 sobre o kernel #4) tocando áudio num fone. Falta: som/microfone do próprio tablet, Ajustes, terminal na tela, dashboard com dados reais e o WOL.

## O que já funciona (validado no aparelho)
| Parte | Estado | Onde ler |
|---|---|---|
| Boot do nosso SO (kernel + initramfs + rootfs em loop no /data) | ✅ | `docs/04-testes.md` |
| Wi-Fi 2,4/5 GHz, SSH por chave (dropbear), Tailscale | ✅ | `docs/04-testes.md` |
| Carga 80/60 (patch no driver + `chargectl`) | ✅ | `overlay/etc/init.d/S70chargectl` |
| Abertura animada + painel de status no framebuffer | ✅ | `tools/splash`, `tools/fbui` |
| Power desliga (sem cair no Android) | ✅ | `overlay/etc/init.d/S80powerkey` |
| Testes de hardware: touch (calibrado), tela, botões, vibração, sensores | ✅ | `tools/ztest/README.md` |
| Bluetooth: kernel #4 + backports 4.4, bluez 5.79, fone A2DP tocando | ✅ | `docs/bluetooth.md`, `patches/backports/` |
| Configurações › Diagnóstico no aparelho (CONFIG ou Home) | ✅ testado por toque simulado; falta o Hil testar com o dedo | `tools/ztest/README.md` |
| Som e microfone do próprio tablet | ⏳ precisa copiar a config de áudio do Android | `docs/05-pendencias.md` |

**Limite de hardware descoberto:** o chip Bluetooth é **3.0, sem BLE**. Sensores BLE e teclados/mouses só-BLE não funcionam com ele (o teclado e o mouse do Hil não aparecem em nenhuma busca).

## Escopo (decidido com o Hil)
- **Painel framebuffer** (sem X11/Wayland) + caixinha headless por rede, bem enxuto.
- **Bluetooth completo** via BlueZ: HID (teclado/mouse/controle), **A2DP** (áudio). ~~BLE (sensores)~~ — o chip não tem BLE.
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
| `docs/04-testes.md` | Estágios de boot (stage-1/2/3) e os boot tests |
| `docs/05-pendencias.md` | O que falta, em ordem |
| `docs/bluetooth.md` | Por que o bluez 5 não falava com o BT da Samsung e como foi resolvido |
| `docs/design/dashboard-mock/` | Mockup zui das telas do Z-Watcher (referência visual) |
| `docs/superpowers/specs/` | Notas de design aprovadas (terminal, Config/Diagnóstico) |
| `kernel/` | Fragmento de config e patches do kernel (bateria, cmac) |
| `patches/backports/` | Patch do Bluetooth do backports 4.4.2 (btmrvl sem 0x911B, sem power-save) |
| `overlay/` | Tudo que vai por cima do rootfs: `init-stage3`, `etc/init.d/S*`, configs |
| `tools/bootimg.py` | (Des)empacotador de Android boot image — provado byte-a-byte |
| `tools/fbui/` | `fbtext`, o painel de status (com o botão `[corner]` CONFIG) |
| `tools/splash/` | Tela de abertura Z-WATCHER |
| `tools/ztest/` | Testes de hardware e a tela de Configurações (`zfb.h`, `zhw`, `ztouch`, `zcfg`, `zgate`, `ztap`) |
| `tools/pty_ssh2.py` | Entrar no Android pelo SimpleSSHD (senha de uso único) |
| `firmware/mrvl/` | Firmware Marvell extraído DESTE aparelho (calibração específica) |
| `data/` | Partições, fatos de hardware, checksums de todos os artefatos |

**Segredos ficam fora do git:** senha do Wi-Fi (`wpa_supplicant.conf`), `authorized_keys`, MAC real (no repo é `${WIFI_MAC}`), nomes das redes.

## Artefatos binários (fora do git, duráveis)
Grandes demais p/ versionar; checksums em `data/checksums.txt`.
- `~/t211-backup/` — `zImage`, `modules/` (kernel #3), `modules-bt4/` (kernel #4 + Bluetooth do backports), imagens de recovery (`stage1`, `stage2`, `stage3`, **`stage3-v2.img` = volta**, **`stage3-v4bt.img` = em uso**), `overlay-bin/` e `overlay-share/` (binários e telas), `firmware/`, `backup-t211/` (EFS/PARAM/RECOVERY/KERNEL).
- `/data/t211-build/` — fonte do kernel #3 (`lt02/`) e #4 (`lt02-bt/`), `backports/`, toolchain (`arm-eabi-4.8/`), `buildroot/`, `overlay/` (o rootfs real, com segredos) e `stage3/`.

## Reconstruir (resumo; detalhes em `docs/02-build.md`)
```sh
# Kernel #4, o que esta em uso (em /data/t211-build/lt02-bt; o #3 fica em lt02)
export ARCH=arm CROSS_COMPILE=/data/t211-build/arm-eabi-4.8/bin/arm-eabi-
make -j4 zImage modules            # -> arch/arm/boot/zImage + *.ko
# Rootfs (em /data/t211-build/buildroot)
make                               # -> output/images/rootfs.{tar,ext2}
# Bluetooth (backports 4.4.2; patch em patches/backports/)
cd /data/t211-build/backports/src-4.4.2/backports-4.4.2-1
make KLIB=/data/t211-build/lt02-bt KLIB_BUILD=/data/t211-build/lt02-bt defconfig-t211-bt && make
# Telas e testes (tools/ztest/README.md): musl estatico do Buildroot
```

## Operação do dia a dia
- **Ligar no nosso SO:** desligado → Vol-CIMA + Home + Power. Boot normal (só Power) = Android.
- **Entrar por SSH:** `t211` no z-server-01 (em `melchior-commands`), ou Tailscale `100.64.0.12`.
- **Desligar:** um toque no Power. ⚠️ Não usar `reboot`: ele cai no Android.
- **Desligar o Bluetooth sem regravar nada** (se travar o boot): criar `/data/T211_STAGE3/nobt` pelo Android.
- **Voltar pra imagem anterior:** gravar `stage3-v2.img` na RECOVERY (`docs/03-flash-e-boot.md`; nunca KERNEL nem MISC).
