# ztest — testes de hardware do Z-Watcher (Config › Diagnóstico)

## Touch (`ztouch`) — validado no aparelho em 16/12/2026
Primeira fatia do motor de UI no framebuffer: arte pré-renderizada (zui, chanfro com
anti-aliasing) + desenho em C (discos/linhas suavizados) + toque multitoque tipo B.

- `ztest-touch [calib|draw]` — pausa o `S90panel`, roda, devolve o painel. Log em `/var/log/ztouch.log`.
- Calibra pelos 4 alvos com ajuste afim (mínimos quadrados) e grava `/etc/touch.conf`.
- Resultado no T211: **tela_x ≈ toque_y**, **tela_y ≈ 603 − toque_x** (painel em retrato,
  tela em paisagem: eixos trocados + Y invertido). Erro máximo 5,2 px. Multitoque até 5 dedos.
- Botões LIMPAR / SAIR; sai sozinho após 90 s sem toque (calibração: 180 s por alvo).

## Vibração, Botões, Tela (`zhw`) — validados no aparelho em 16/12/2026
`ztest vibra botoes tela` roda em sequência (pausa/devolve o painel; log `/var/log/ztest.log`).
Todos os testes fazem `EVIOCGRAB` nos teclados → **o Power fica desarmado** enquanto rodam.

- **Vibração:** `/sys/class/timed_output/vibrator/enable` (ms). Curto 100, longo 600, pulsos 3×150 — ok.
- **Botões: 6/6.** Mapa real descoberto:

  | Botão | Dispositivo | Código |
  |---|---|---|
  | Power | event1 (88pm80x_on) | 116 KEY_POWER |
  | Vol + | event8 (gpio-keys) | 115 KEY_VOLUMEUP |
  | Vol − | event8 (gpio-keys) | 114 KEY_VOLUMEDOWN |
  | Home | event8 (gpio-keys) | 172 KEY_HOMEPAGE |
  | Menu (toque) | event0 (sec_touchscreen) | 139 KEY_MENU |
  | Voltar (toque) | event0 (sec_touchscreen) | 158 KEY_BACK |

  Obs.: as teclas de toque também emitem às vezes o código **251** junto com o Menu (sem uso).
  O event2 (88pm800_hook_vol) não emitiu nada — volume vem pelo gpio-keys.
- **Tela:** vermelho, verde, azul, branco, preto, degradê e xadrez (casas de 40 px; a versão de
  1 px virava cinza liso nessa densidade). Sem pixel morto relatado.

## Gerar as telas
    # renderiza screens.html#calib e #draw em 1024x600 (chromium/playwright) -> PNG
    python3 -I png2raw.py calib.png touch_calib.raw   # PNG -> BGRX cru do fb
Instalar: `/usr/bin/ztouch`, `/usr/bin/ztest-touch`, `/usr/share/ztest/touch_{calib,draw}.raw`.

## Compilar
    arm-buildroot-linux-musleabi-gcc -O2 -static ztouch.c -o ztouch -lm
