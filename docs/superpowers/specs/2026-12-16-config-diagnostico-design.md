# Config + Diagnóstico — design (16/12/2026)

## Intenção
A tela de **Configuração** do Z-Watcher reúne **diagnóstico** (autotestes de hardware)
e **ajustes**. Roda no framebuffer do aparelho (sem navegador), aberta pela engrenagem
do topo. É o começo "de verdade" do painel de toque.

## Decisão de arquitetura
O **teste de touch é a primeira fatia do motor de UI** do framebuffer (desenho no fb,
leitura de toque por evdev, texto, troca de telas, chanfro com anti-aliasing) — **não**
10 binários soltos. Resolver fb+touch uma vez e reusar em todas as telas de toque.

## Fatos levantados no aparelho (SO ao vivo, 16/12)
- **Touch (`event0`, sec_touchscreen):** `ABS_MT_X` 0–598, `ABS_MT_Y` 0–1022 → painel em
  **retrato**, enquanto o fb é **1024×600 paisagem**. Ou seja, **eixos trocados**
  (X↔Y) e possivelmente invertidos. Multitouch tipo B, até **5 dedos** (SLOT 0–4).
  → o mapa exato (qual eixo inverte) sai do **teste dos 4 cantos** (passo físico).
- **Reboot:** `reboot("recovery")` grava PMIC reg `0xEF` bit0=1 → bootloader entra na
  recovery = **nosso SO**. Logo um botão "Reiniciar · Z-Watcher" é viável; reboot normal
  (bit limpo) cai no Android. (board-lt02.c:3008 `reboot_notifier_func`.)
- **Sensores (verificados emitindo):** acelerômetro `bma2x2` (event3), bússola `bmm050`
  (event4), luz (event6, ~86 lux). Proximidade (event5) e grip (event7) pelo mesmo
  mecanismo. Enable em `/sys/devices/virtual/input/inputN/enable` (e
  `/sys/class/sensors/*/enable`).
- **Vibração:** `/sys/class/timed_output/vibrator/enable` (escreve ms).
- **Botões:** power (event1), volume/hook (event2), gpio-keys/home (event8).
- **Tela:** framebuffer `/dev/fb0` 1024×600 BGRX (já dominado pelo painel/splash).
- **Som/Mic:** placa ALSA `emei-dkb-hifi` com playback+captura (pcmC0D0..3), **mas**
  falta o userspace (`aplay/arecord`) **e** o roteamento do codec (mixer). Risco real =
  roteamento, não o binário. Plano: colher o mixer do Android (`/system/etc`, próxima vez
  no Android) + compilar tinyalsa/alsa-utils no buildroot e **copiar pro rootfs ao vivo**
  (como o splash). **Não precisa reflash.**
- **Bluetooth:** falta bluez; mesma receita (buildroot + copiar ao vivo). Sem reflash.
- Sem LED de notificação no hardware.

## Plumbing (todo teste on-device)
- Parar o `S90panel` ao entrar (senão ele repinta o fb a cada 5s) e **religar ao sair**.
- `EVIOCGRAB` no dispositivo de toque enquanto o teste roda.
- Limiares/brilho/faixa de carga vêm de `/etc/*.conf` (do Hil), nunca fixos no código.

## Ordem de construção
1. **Touch** (fatia do motor + chanfro AA) — inclui o teste dos 4 cantos (físico).
2. **Vibração, Botões, Tela** (ganhos baratos, só userspace).
3. **Sensores** (ler ao vivo accel/bússola/luz/prox/grip).
4. **Som + Microfone** (depois de colher o mixer do Android).
5. **Bluetooth** (depois do bluez no rootfs).

## Resultado — Touch (validado 16/12/2026)
Calibração pelos 4 alvos: `tela_x ≈ 1,007·toque_y − 6`, `tela_y ≈ 603 − 1,004·toque_x`
(eixos trocados + Y invertido, como previsto). Erro máximo 5,2 px, gravado em
`/etc/touch.conf`. Desenho multitoque acompanhou o dedo; chanfros com anti-aliasing
aprovados pelo Hil na tela real. Painel pausa/volta sem resíduo. Código em `tools/ztest/`.

## Não-metas (por ora)
Rotação automática, calibração de sensores, gravação de áudio longa. O "Reiniciar" usa
`reboot("recovery")` (volta pro nosso SO); desligar continua `poweroff`.
