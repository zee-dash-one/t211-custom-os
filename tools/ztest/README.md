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

## Sensores (`zhw sensores`) — validado no aparelho em 16/12/2026
Valores ao vivo com **atlas de dígitos** (Space Grotesk pré-renderizada, alfa 8 bits:
`glyph44.a8` 30×52 e `glyph22.a8` 15×26, charset `0123456789-.° `) — a base de todo texto
dinâmico do motor. Gerado por `atlas.html` + `atlas2a8.py`.

- **Acelerômetro** (event3, bma2x2): 16384 ≈ 1 g. Bolha de nível sobe pro lado alto
  (a 1ª versão rolava pro lado baixo — invertido o sinal dos dois eixos). Verde quando nivelado.
- **Bússola** (event4, bmm050): rumo por atan2; calibração hard-iron automática (min/máx ao
  dar uma volta completa). Sem compensação de inclinação.
- **Luz** (event6, EV_REL code 9 = lux): barra em escala log até ~1000 lux.
- **Proximidade**: lida em `/sys/class/sensors/proximity_sensor/raw_data` (só emite evento ao
  mudar); acende quando `raw ≥ prox_thresh` (10). Funcionou.
- **Grip**: `/sys/class/sensors/grip_sensor/raw_data` (ligar com `onoff=1`); acende quando
  desvia >15% da base. Reage mais na **parte de cima** do aparelho (antena do sensor fica lá).
- Enable dos sensores em `/sys/devices/virtual/input/input3..7/enable` — o teste liga ao entrar
  e desliga ao sair. Sai por SAIR ou 5 min sem toque/mudança.

## Gerar as telas
    # renderiza screens.html#calib e #draw em 1024x600 (chromium/playwright) -> PNG
    python3 -I png2raw.py calib.png touch_calib.raw   # PNG -> BGRX cru do fb
Instalar: `/usr/bin/ztouch`, `/usr/bin/ztest-touch`, `/usr/share/ztest/touch_{calib,draw}.raw`.

## Compilar
    arm-buildroot-linux-musleabi-gcc -O2 -static ztouch.c -o ztouch -lm

## Configurações › Diagnóstico (zcfg)

Abre pelo botão **CONFIG** no canto do painel ou pela tecla **Home**.

- `zgate` (serviço `S91zgate`) vigia toque no canto (x ≥ 824, y < 100) e a tecla Home sem pegar a entrada
  pra si; ao disparar roda `zcfg-run`, que para o painel, abre o `zcfg` e religa o painel.
- `zcfg`: grade dos 10 testes com estado em palavra + forma (✓ ok, × falhou, ○ não testado, △ requer Android).
  - Testes em tela cheia (Touch, Tela, Botões, Vibração, Sensores) chamam `ztouch`/`zhw` direto; o zcfg solta a
    entrada antes e retoma depois, e pergunta "Funcionou?". A resposta vai pra `/var/lib/ztest/<teste>` com a data.
  - Bateria, Wi-Fi e Bluetooth abrem telas de valores ao vivo (atualizam a cada 2 s). A de Bluetooth tem
    **TOCAR BIP** (`zbt-bip`: conecta o 1º fone/caixa pareado e toca um tom) e depois pergunta.
  - Som e Microfone ficam travados até copiarmos a configuração de áudio do Android.
  - Volta ao painel em SAIR, Home ou 2 min sem toque. Power não é capturado (continua desligando).
- Bloco **TECLADO** (rodape da tela): **Vibrar** (liga/desliga, grava `vibrar=` em `/etc/zterm/zterm.conf`),
  **Formato** (ISO/PT-BR, grava `numfmt=`), **PIN** (troca: `zterm-run trocar-pin` confere o atual, pede o novo duas
  vezes e grava; o resultado aparece na Config por 3 s ou ate o proximo toque) e **Som** travado ("requer áudio").
  Escrita so no zterm.conf (preserva comentarios e linhas desconhecidas); falha de gravacao aparece na tela.
- `zfb.h`: base comum (fb, desenho, toque calibrado, dígitos e fonte mono com acentos) usada por zhw, zcfg, zgate, ztap.
- `ztap X Y` / `ztap key 172`: injeta toque ou tecla — serve pra testar as telas remotamente. `ztap key0 158` = Voltar (event0); `ztap key1 116 MS` = Power segurado MS ms (event1). Com o conjunto antigo de pé o Power injetado desliga o aparelho.
- Fundos e selos saem de `cfg.html` (render no chromium → `png2raw.py`); a fonte mono (`mono22.a8`) também.
- Lição: `bluetoothctl --timeout N` sempre espera N segundos; sem ele responde em ~30 ms. Só chamar com o
  bluetoothd de pé (conferir o pid antes), senão espera pra sempre.
