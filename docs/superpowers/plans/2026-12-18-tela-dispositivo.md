# Tela Dispositivo, bloqueio do aparelho e tela apagada — plano

> Execução: superpowers:subagent-driven-development (`coder`/Haiku escreve, revisão Sonnet, `senior` só se travar).

**Objetivo:** um programa `zwatcher` dono da tela: PIN ao ligar, tela Dispositivo, Power apaga, Voltar, terminal vivo.
**Spec:** `docs/superpowers/specs/2026-12-18-tela-dispositivo-design.md` (manda). Desenho: `docs/design/dashboard-mock/index.html`.
**Arquitetura:** C99 estático em `tools/zwatcher/`, reusando `tools/zkbd/` (zui, zfont, zinput, zpin, zconf, zkbd). Lógica pura
testada no servidor; tela, toque e botões no aparelho. `zterm` e `zcfg` viram filhos do `zwatcher`.

## Global Constraints
- fb0 1024×600 BGRX; toque e Voltar/Menu em `event0` (KEY_BACK 158); Power em `event1` (116; 1 aperta, 0 solta).
- Compilar como o `tools/zkbd` (mesmas flags, inclusive VFP); `make arm` sem warnings.
- Power: toque curto apaga/acende; 2000 ms segurando desliga. `tela_min` padrão 5, 0 nunca (inteiro 0..120, resto = 5).
- Coleta: tela acesa CPU/RAM 2 s, resto 10–30 s; apagada 60 s. Apagada não desenha nada.
- Limiares em `/etc/zwatcher.conf` (atenção/perigo): CPU 70/90, RAM 75/90, disco 80/95, bateria 25/10 sem carregar, temp. bateria 40/45.
  Só perigo de bateria, temperatura e disco acende a tela.
- Saúde = cor **com** palavra e símbolo (✓ OK, △, ×). Lavanda é interação.
- **O PIN do Hil (`/etc/zterm/pin`) nunca é lido, alterado nem apagado por teste.** Teste no aparelho usa binário de teste com
  diretório de PIN em `/tmp`. Teste no aparelho só com o Hil avisado (ele usa o tablet).
- Falha fecha: erro lendo o PIN, ou queda do `zwatcher`, nunca mostra terminal nem Config.
- Sem som. Sem SSID, MAC, IP ou segredo no git (`~/t211-backup/scan-segredos.sh` antes de commit). Commits sem assinatura.
- Branch `feature/tela-dispositivo`. Só RECOVERY pode ser gravada; não reiniciar o aparelho sem o Hil.

## Review Focus
1. Dois desenhadores ao trocar de tela (terminal ↔ início ↔ bloqueio): nunca os dois no fb.
2. Power apertado durante Config, teste de hardware, popup ou comando rodando: bloqueia sem perder o terminal.
3. Toque que já estava na tela (ou na fila) quando a tela apaga/acende não pode digitar no PIN nem no shell.
4. `/proc` ou `/sys` ilegível, valor absurdo ou contador que volta (rede): mostra "--", nunca trava.
5. Boot com relógio errado, sem rede, sem `/etc/zwatcher.conf`: a tela abre com os padrões.

## Tarefas

### Task 1: Coleta e limiares — `zsys.[ch]`, `test/test_zsys.c`
Produz: `typedef struct zsys {...}`; `int zsys_le(zsys *, const char *raiz)` (raiz "" no aparelho, pasta falsa no teste);
`zsys_nivel zsys_avalia(const zsys *, const zlimiar *, int item)` → OK, ATENCAO, PERIGO ou SEM_DADO;
`void zlimiar_carrega(zlimiar *, const char *conf)`.
- [ ] Testes: CPU = delta entre duas leituras de `/proc/stat` (1ª = SEM_DADO); RAM = total−livre−buffers−cached; disco por
  `statvfs`; bateria carregando nunca é perigo; contador de rede que volta não dá negativo; arquivo ausente/lixo → SEM_DADO;
  conf inválido → padrão daquela chave.

### Task 2: Estados — `zestado.[ch]`, `test/test_zestado.c`
Produz: `ze_evento(zestado *, ze_tipo, long ms)` → ações (desenhar início/bloqueio, mostrar/ocultar terminal, abrir/matar
Config, apagar/acender, desligar). Estados: BLOQUEADO, INICIO, TERMINAL, CONFIG, APAGADO.
- [ ] Testes: boot → BLOQUEADO; PIN certo → INICIO; Power curto apaga e o próximo acende em BLOQUEADO; 2000 ms desliga sem
  apagar antes; ocioso em cada tela; Voltar em cada tela (no bloqueio, nada); alerta grave apagado acende em BLOQUEADO com
  título, não reacende o mesmo até resolver; toque em curso ao mudar de estado é ignorado até soltar.

### Task 3: Tela Dispositivo — `zhome.[ch]`, `test/test_zhome.c`
Consome: `zsys`, `zsys_avalia`, `zui_*`. Produz: `void zhome_desenha(const zsys *, const zlimiar *, int tudo)`,
`zhome_alvo zhome_toque(int x, int y)` (TERMINAL, CONFIG, nada).
- [ ] Testes: redesenho parcial não muda pixel fora do cartão alterado; SEM_DADO mostra "--"; abas apagadas não respondem.
- [ ] Render no servidor comparado lado a lado com o mockup (imagem lida antes de aceitar).

### Task 4: PIN fora do terminal — `zpingate.[ch]` (extraído de `zterm.c`)
Produz: `int zpingate_run(const zpingate_cfg *)` (desbloquear, criar, trocar; mesmo `zpin`, mesmo bloqueio de 30 s), com
título de alerta opcional e saída por evento externo (Power, ocioso).
- [ ] Mantém o que a revisão anterior exigiu: sem popup nem arrasto, ✓ OK = Enter, falha na tela e no log, fecha em erro.

### Task 5: Terminal como filho — `zterm.c`
`zterm --filho <fd_cmd> <fd_evt>`: comandos `M` mostrar, `O` ocultar (responde `o` depois de parar de desenhar e soltar o
toque); eventos `v` (Voltar: já ocultou), `a` (atividade = só toque aceito, ≤1/s; Ruling 8: saída do shell não é
atividade), `x` (não consegui mostrar: sem toque/grab; segue oculto, sem desenhar). `M` nasce oculto; o fb só é aberto no
primeiro `M`. Sem gate e sem trava nesse modo; EOF no `fd_cmd` pinta a tela de preto (se visível) e encerra o shell.
- [ ] Testes: protocolo (função pura); oculto não faz flush e continua lendo o pty; ao mostrar, tela inteira.

### Task 6: `zwatcher.c` + Config
Laço principal: `event0`, `event1`, filhos, timers, brilho (`/sys/class/backlight/panel/brightness`, guarda o anterior).
`zcfg` passa a sair com Voltar e devolve 3 para trocar PIN (o `zwatcher` chama `zpingate`).
- [ ] `dev_zwatcher.sh` (binário de teste, PIN em `/tmp`): boot→PIN→início; Terminal→comando rodando→Voltar→voltar ao
  terminal com a saída; Power (ztap key 116) apaga e pede PIN; ocioso; Config e Voltar; capturas lidas.

### Task 7: Boot, limpeza e aceite
`overlay/etc/init.d/S90zwatcher` (religa se cair). Saem `S80powerkey`, `S90panel`, `S91zgate`, `zterm-run`, `zcfg-run`,
`fbtext`, `zgate` (os antigos ficam em `~/t211-backup/` para voltar atrás).
- [ ] Atualizar README, `04-testes` (roteiro do Hil), `05-pendencias`; md5 aparelho × overlay; consumo com a tela apagada
  medido por `current_now` e relatado; reinício e aceite com o Hil.
