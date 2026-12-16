# 05 — Pendências e decisões

## Decisão em aberto (precisa do Hil)
- **Onde hospedar o rootfs de 200MB** (ver `04-testes.md` stage-3): cartão SD (formata) vs arquivo loop no /data (reversível). O cartão tem algo a preservar?

## Próximos passos técnicos (ordem)
1. **Stage-2**: construir initramfs BusyBox mínimo + nosso init; gravar na RECOVERY; bootar pelo combo; confirmar marcador em /data (nosso userspace roda).
2. **Stage-3**: colocar `rootfs.ext4` no destino escolhido; initramfs faz `switch_root`; subir o SO completo.
3. **Rede**: Wi-Fi em `wlan0`/nl80211 (wpa_supplicant.conf com a rede do Hil); dropbear; **Tailscale** `--tun=userspace-networking` na tailnet existente.
4. **Bluetooth**: carregar `btmrvl`+`btmrvl_sdio` (hci0), subir `bluetoothd`; testar HID, A2DP (bluez-alsa), BLE. Verificar se `hci0` aparece de fato ao vivo.
5. **Carga 80/60**: lógica no driver de bateria ou daemon lendo `sec-charger` (SMB358, i2c 2-006a); parar em 80%, voltar em 60%.
6. **UI framebuffer**: painel leve direto no `/dev/fb0` puxando dados do cockpit (sem X11).
7. **Ponte de energia**: script no tablet que dispara **WOL** pro servidor (ligar) e `ssh … shutdown` (desligar).
8. **Limpeza**: tirar os 14 módulos de telefonia do kernel (não vamos usar rádio celular).

## Riscos/incógnitas ainda não validados ao vivo
- `btmrvl_sdio` realmente registra `hci0` neste aparelho (o device-id casa no fonte; falta ver rodando).
- bluez5 (mgmt API) ↔ BT do kernel 3.4 — possíveis ioctls novos; validar no boot real.
- Loop-mount do rootfs a partir do /data/SD + `switch_root` no initramfs.

## Feito (para não repetir)
- Kernel boota + fb + touch (stage-1). Ferramenta de boot.img provada. Firmware extraído. musl 1.2.5 roda no 3.4. Backups de partição feitos e restauráveis. Caminho de resgate validado.
