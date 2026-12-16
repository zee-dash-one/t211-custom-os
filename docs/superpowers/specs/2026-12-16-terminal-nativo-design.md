# Terminal nativo na tela do T211 (zterm-fb) — design

Data: 2026-12-16 · Projeto: t211-custom-os (SO Z-Watcher) · Autor: Hil + Claude

## Intenção e porquê
Hoje só dá pra entrar no SO Z-Watcher por SSH remoto (`melchior-commands t211`).
O Hil quer **digitar no próprio tablet**, em dois modos que ele pediu juntos:
teclado **Bluetooth** e **toque na tela**, com um **terminal de tela cheia** e
**botões de facilitar** (Ctrl+C, setas, macros) — "com cara/funcionalidades do
z-terminal". O aparelho é de uso tipo-servidor (24/7, ponte tailnet), então um
terminal local serve pra mexer/depurar sem depender de outra máquina.

## Metas
- Terminal **tela cheia** no framebuffer, rodando o shell do SO via pty.
- Compatível o bastante pra `vim`, `htop`, `less`, `tmux` (cursor, cores, tela
  alternativa, regiões de rolagem) — via **libvterm**.
- **Entrada unificada**: a mesma app recebe teclas do **teclado BT** (evdev) e do
  **toque** (teclado virtual + barra de botões).
- **Barra de botões** estilo z-terminal: ESC, TAB, CTRL, ALT, setas, `^C`, `^D`,
  `^Z`, `^L`. CTRL/ALT **armam com um toque** (como no z-terminal).
- **Macros** em `/etc/zterm/macros` (formato de linha do z-terminal), com
  **confirmação pra comando perigoso** (reboot, rm -rf, docker stop, systemctl…).
- **PIN pra abrir** (decisão do Hil): tela de PIN antes de liberar o shell.
- **Tema fósforo** (verde/âmbar) com as cores do z-terminal.
- Convive com o resto: splash (S01), painel (S90). Entrar no terminal **para** o
  painel; sair **reinicia** o painel.

## Não-metas (ficam pra depois)
- Persistência com **tmux** (sessão que não cai). Fase 2.
- **F1–F12**, **editor de macros** na tela, **scanlines/curvatura**.
- **Console do kernel na tela** (fbcon) / log de boot / console de resgate.
- Reaproveitar a **casca web** do z-terminal (xterm.js) — ver Abordagens.
- Sincronizar macros com o servidor.

## Anti-metas (falha mesmo "funcionando")
- Travar o boot ou brigar com splash/painel pelo framebuffer.
- Deixar o teclado BT vazar teclas pro getty/VT/SysRq do kernel (reboot acidental).
- Um shell root aberto a quem pegar o aparelho (por isso o PIN).
- Parear BT de forma permanentemente "descobrível" (outro aparelho pareia como
  teclado e injeta teclas).

## Restrições (verificadas no aparelho, 2026-12-16)
- **pty ok** (`devpts` montado, `/dev/ptmx`). **terminfo** tem `xterm` e
  `xterm-256color` → dá pra setar `TERM=xterm-256color`.
- **Framebuffer** 1024×600, 32bpp **BGRX**, sem fbcon (`CONFIG_FRAMEBUFFER_CONSOLE`
  desligado). Já temos render de glifo (tools/fbui) e pipeline de captura.
- **Toque** = `/dev/input/event0` (`sec_touchscreen`). Faixas ABS e orientação a
  confirmar no build (o painel táctil pode reportar coordenadas em retrato).
- **Kernel BT ok**: `CONFIG_BT_HIDP=y`, `INPUT_EVDEV`, `HIDRAW`, `UHID`; `btmrvl`
  carrega. **Mas** `bluetoothd` **não está no rootfs** (só `dbus` roda) →
  pareamento exige **adicionar bluez ao rootfs** (rebuild do rootfs). Por isso o
  BT é fase posterior.
- `inittab`: `ctrlaltdel` de reboot está **comentado** (ok), mas há
  `console::respawn:/sbin/getty` → é obrigatório **EVIOCGRAB** no teclado BT.
- **ncurses** já no target; **tmux** e **kbd** existem como pacote buildroot;
  **libvterm não** → vendorizar o fonte.
- Toolchain userspace: `arm-buildroot-linux-musleabi-gcc` (estático).
- Teclado BT do Hil: meio-teclado genérico chinês com numérico, **tem ç**. Layout
  real desconhecido → **mapa levantado por captura** de scancodes no pareamento.

## Abordagens consideradas
1. **Casca web do z-terminal (xterm.js+ttyd) num navegador no tablet.** Rejeitada:
   o SO não tem navegador nem X/Wayland; um navegador capaz de xterm.js neste
   PXA988/kernel 3.4 seria pesadíssimo.
2. **Console cru do kernel (fbcon) + teclado BT.** Rejeitada: exige rebuild do
   kernel, não dá botões/toque/macros, e fbcon brigaria com splash/painel.
3. **App nativo de terminal no framebuffer (ESCOLHIDA).** libvterm como miolo +
   render próprio + pty; entrada de toque e BT na mesma app. Atende tela cheia +
   botões + macros + os dois modos de entrada, sem rebuild de kernel.

## Decisões de "como" (minhas, salvo onde diz Hil)
- **Miolo:** `libvterm` (interpreta escapes), vendorizado em `tools/zterm/` e
  compilado estático com o gcc musl. Eu renderizo as células com o código de glifo
  do fbui, **redesenhando só as regiões sujas** (damage) — sem flicker.
- **Fonte:** trocar a 8x16 CP437 por uma **Latin-1** (ex.: Terminus PSF convertido
  em header C) pra `ç/ã/õ`. `LANG=C.UTF-8`, `TERM=xterm-256color`.
- **Entrada unificada → um só caminho de escrita no pty master.** Toque, teclado
  virtual, barra de botões, macros e teclas BT: tudo vira bytes no pty.
- **EVIOCGRAB** no toque (event0) **e** no teclado BT enquanto a app está ativa —
  bloqueia getty/VT/SysRq e evita que um futuro watcher de toque do dashboard aja
  sobre os toques do terminal. **Nunca** fixar o número do `eventN` do teclado:
  varrer `/dev/input` e reconectar (o nó muda a cada reconexão BT).
- **Mapa do teclado:** base US, com o `ç` (e o que mais aparecer) **mapeado por
  captura** dos scancodes reais no pareamento. Gerado como tabela C.
- **PIN (Hil: sim):** tela de PIN (teclado numérico na tela; numpad do BT também
  serve) antes do shell. PIN guardado como **hash** em `/etc/zterm/pin` (não texto
  puro), definido pelo Hil. Trava ao sair e após inatividade.
- **Integração com o painel:** entrar no terminal roda `S90panel stop`; sair roda
  `S90panel start` (o `run()` zera `last` e repinta na hora).
- **Como abरir (default meu, refinável no design do Hil):** qualquer tecla do
  teclado BT abre o terminal; **toque longo num canto** abre com o teclado na tela;
  `exit` volta ao painel. (Entra junto do dashboard de toque mais pra frente.)
- **Gancho de teste headless:** FIFO `/run/zterm.in` pra eu digitar por SSH e
  conferir pela captura `dd /dev/fb0`→PNG, sem o Hil tocar em nada.
- **Cores fósforo:** tiradas de `z-terminal/web/style.css` (verde P1, âmbar P3).
- **Macros:** `/etc/zterm/macros`, formato de linha do z-terminal; lista de
  comandos perigosos e confirmação reaproveitadas do z-terminal.

## Ordem de trabalho (agrupa os passos físicos)
1. **Miolo headless** — libvterm + pty + render + FIFO de teste. Testo 100% por
   SSH/captura. (sem toque, sem Hil)
2. **Toque** — calibração ABS/orientação + teclado virtual + barra de botões +
   macros + PIN. 1 sessão de calibração com o Hil.
3. **BT** — adicionar bluez ao rootfs (rebuild do rootfs) + pareamento + mapa por
   captura. 1 sessão de pareamento com o Hil. (desligar descobrível após parear)

## O que fica a cargo do builder
- Escolha fina da fonte Latin-1 e conversão pra header C.
- Parser de damage/render eficiente (scroll via memmove no buffer da tela).
- Layout exato da barra de botões e do teclado virtual (tamanho dos alvos de
  toque), a ajustar quando o design system do Hil chegar.
- Esquema de inatividade/relock do PIN.
- Empacotar no overlay (S-script de abertura do terminal) e no rootfs; bluez no
  defconfig do buildroot na fase 3.

## Trade-off assumido
"A" deixou de ser um console do kernel: o teclado BT entra na mesma app. Logo,
**não há log de boot / console de resgate na tela** se a app ou o boot falhar.
Fica possível depois como fbcon opcional, mas fbcon disputaria o framebuffer com
splash e painel — não é de graça.
