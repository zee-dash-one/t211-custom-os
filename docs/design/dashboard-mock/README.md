# Z-Watcher — mockup do dashboard (fiel ao zui)

Protótipo visual do painel de toque do T211, no design system do z-cockpit (zui).
É só para ver/decidir a cara; o aparelho não tem navegador — a app final reproduz
isto no framebuffer (arte pré-renderizada + rasterizador de fonte).

Servir para revisão na LAN:
    cd docs/design/dashboard-mock && python3 -m http.server 8789 --bind 0.0.0.0
Abrir em http://<ip-do-servidor>:8789/ (1024×600, paisagem).

## Telas (swipe / botões de baixo)
- **Dispositivo** — CPU · RAM · DISCO · BATERIA (bateria com cor invertida: cheia = verde) + rede/swap/temp/tailnet.
- **Servidor** — CPU · RAM · DISCO em cima; os 3 discos (sistema/dados/backup) na linha de baixo.
- **Projetos** — por projeto: concluídas/total do dia + 2 luzes (Local / Produção). Dados do cockpit.
- **Agentes** — velocímetro por agente; cada um conta limite do seu jeito (tokens por janela, req/dia, ou desconhecido) + tarefa/idle + reset.
- **Terminal** — BT: tela cheia menos a barra de atalhos/macros; toque: o teclado virtual sobe e empurra o terminal.
- **Configuração** (engrenagem no topo) — **Diagnóstico** (testes de hardware) + **Ajustes** (brilho, carga 80/60, limiares, PIN, data/hora, energia).

## Diagnóstico — o que o aparelho tem (sondado no SO, 16/12)
Prontos (sem reflash, só userspace): **touch** (event0), **tela** (framebuffer), **botões** (power/volume/home), **vibração** (`/sys/class/timed_output/vibrator`), **sensores** (acelerômetro bma2x2, bússola bmm050, proximidade, luz, grip — via /dev/input), **Wi-Fi** (`wpa_cli`), **bateria** (fuel gauge).
Requer adicionar no rootfs: **som** e **microfone** (placa ALSA `emei-dkb-hifi` existe com playback+captura, falta `aplay/arecord` — alsa-utils ou tinyalsa) e **Bluetooth** (falta bluez). Sem LED de notificação no hardware.

## Pendente (próxima leva)
- Implementar os **testes de verdade** (começar pelos "prontos", sem reflash).
- Tela de **Bluetooth** (buscar/parear) ao tocar no ícone BT do topo — requer bluez.
- Tela de **Wi-Fi** (listar/conectar redes) ao tocar no ícone Wi-Fi.

## Regra do zui que vale aqui
Lavanda = identidade/interação (nunca saúde). Saúde = verde/âmbar/vermelho **sempre com palavra + símbolo** (✓ △ ×).
