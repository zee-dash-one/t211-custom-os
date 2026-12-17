# Bluetooth via backports 4.4.2 (kernel #4)

- Kernel `lt02-bt`: `CONFIG_BT` desligado (sai a pilha Samsung mgmt 0.1), `CONFIG_MRVL_SD8XXX_BT` desligado
  (driver mbt antigo, não usado), `CONFIG_CRYPTO_CMAC=y` com `crypto/cmac.c` trazido do Linux 3.10
  (`kernel/patches/cmac.c-from-linux-3.10`; entrada no `crypto/Kconfig` e `crypto/Makefile`).
- backports-4.4.2-1 com `defconfigs/t211-bt` (abaixo), compilado contra esse kernel:
  `make KLIB=$K KLIB_BUILD=$K defconfig-t211-bt && make` (ARCH=arm, CROSS_COMPILE=arm-eabi-4.8).
- Correção: `compat/compat-3.6.c` exportava `clk_enable/clk_disable` duplicando o kernel
  (mach-mmp tem HAVE_CLK) → guarda trocada para `#if !defined(CONFIG_COMMON_CLK) && !defined(CONFIG_HAVE_CLK)`.
- Resultado: mgmt **1.10**, canal de controle 3 → bluez 5.79 sem patch.
- Módulos em `/lib/modules/<KR>/bt4/` (compat, bluetooth, btmrvl, btmrvl_sdio, hidp, rfcomm + mlan/sd8xxx
  recompilados). `S30hw` escolhe esse conjunto quando o kernel não tem BT embutido.
- Imagem: `stage3-v4bt.img` (sha256 e1ae8175…5655). Rollback: `stage3-v2.img` (9170adf6…a02f),
  as duas em `/data/t211/imgs/` no aparelho.
