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

## Boot test 1 (16/12/2026) — travou na abertura
`btmrvl_sdio` do backports casou também com a função **AMP 0x911B** do 8787; o firmware não respondeu
("FW failed to be active in time") e o barramento SDIO, dividido com o Wi-Fi, travou
(`__mmc_claim_host` em sd8xxx e btmrvl). Correções (`0001-t211-btmrvl-e-compat.patch`):
- 0x911B fora da tabela (o driver 3.4 só tinha 0x911A);
- sem power-save/host-sleep do BT em `btmrvl_setup` (o driver 3.4 não ligava);
- `S30hw` carrega o BT em segundo plano e pula se existir `/data/T211_STAGE3/nobt`.

## Boot test 2 (16/12/2026) — PASSOU
Kernel #4 + btmrvl corrigido: painel abriu, Wi-Fi ok (ping 17 ms), `btmrvl_sdio` só na função 0x911A,
sem erro de firmware e sem trava de SDIO. `bluetoothd` 5.79 **sem patch** conversa com o mgmt 1.10
(61 comandos), adaptador `Powered: yes`, busca (`scan on`) funciona. Nome no ar: **Z-Watcher**.
Bateria 80/60 continua ativa no kernel #4.
- `S40bluetoothd` roda antes do BT terminar de carregar (agora em segundo plano) → o `S30hw`
  reinicia o daemon no fim do carregamento.
