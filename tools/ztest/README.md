# ztest — testes de hardware do Z-Watcher (Config › Diagnóstico)

## Touch (`ztouch`) — validado no aparelho em 16/12/2026
Primeira fatia do motor de UI no framebuffer: arte pré-renderizada (zui, chanfro com
anti-aliasing) + desenho em C (discos/linhas suavizados) + toque multitoque tipo B.

- `ztest-touch [calib|draw]` — pausa o `S90panel`, roda, devolve o painel. Log em `/var/log/ztouch.log`.
- Calibra pelos 4 alvos com ajuste afim (mínimos quadrados) e grava `/etc/touch.conf`.
- Resultado no T211: **tela_x ≈ toque_y**, **tela_y ≈ 603 − toque_x** (painel em retrato,
  tela em paisagem: eixos trocados + Y invertido). Erro máximo 5,2 px. Multitoque até 5 dedos.
- Botões LIMPAR / SAIR; sai sozinho após 90 s sem toque (calibração: 180 s por alvo).

## Gerar as telas
    # renderiza screens.html#calib e #draw em 1024x600 (chromium/playwright) -> PNG
    python3 -I png2raw.py calib.png touch_calib.raw   # PNG -> BGRX cru do fb
Instalar: `/usr/bin/ztouch`, `/usr/bin/ztest-touch`, `/usr/share/ztest/touch_{calib,draw}.raw`.

## Compilar
    arm-buildroot-linux-musleabi-gcc -O2 -static ztouch.c -o ztouch -lm
