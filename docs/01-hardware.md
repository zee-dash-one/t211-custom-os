# 01 — Hardware

Resumo. Dados crus completos: [`../data/device-facts.md`](../data/device-facts.md) e [`../data/partitions.txt`](../data/partitions.txt).

- **Aparelho**: SM-T211 (Galaxy Tab 3 7.0 3G), `lt023g`, SoC **Marvell PXA986/PXA988** (ARMv7).
- **Software de fábrica**: Android 4.4.2, kernel 3.4.5. **Já modificado**: root, BusyBox, TWRP 2.7.1.0.
- **Wi-Fi/BT**: Marvell **8787** SDIO. Funções: `0x9119` Wi-Fi (`wlan0`), `0x911A` Bluetooth (`hci0` via `btmrvl_sdio`), `0x911b` extra.
- **Display**: framebuffer `CONFIG_FB_PXA168` (`/dev/fb0`) — **confirmado funcionando** com nosso kernel (TWRP gráfico + toque).
- **Carga**: `sec-charger` = chip **SMB358** (i2c `2-006a`), registradores graváveis em sysfs → base para a regra 80/60.
- **USB**: linhas de dados mortas → acesso só por rede.
- **Partições-chave**: `KERNEL`=mmcblk0p9 (boot normal, **não tocar**), `RECOVERY`=mmcblk0p10 (slot de teste), `MISC`=mmcblk0p11 (BCB, não tocar), `USER`=mmcblk0p17 (/data). SD externo = mmcblk1.
