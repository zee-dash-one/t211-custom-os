# 05 — Pendências (em 19/12/2026)

Ordem combinada com o Hil. Tudo o que já está pronto está no README, na tabela "O que já funciona".

## Tela Dispositivo, bloqueio e tela apagada (estado em 19/12/2026)

**Provado no aparelho** (`tools/zwatcher/test/dev_zwatcher.sh`, binário de teste com PIN em `/tmp`, toques e botões
injetados com `ztap`): boot simulado pelo `S90zwatcher` (start volta em menos de 1 s); PIN de teste criado → tela
Dispositivo com dados reais; TERMINAL → `top` → Voltar → início → TERMINAL mostra o mesmo `top`, sem segundo PIN;
`exit`; Config e Voltar; Power com a Config aberta; Power curto apaga (brilho 0) e acende no PIN; Power com o terminal
na tela não o mata; Power segurado 2,5 s chama o desligar (falso); `kill -9` no zwatcher → religa bloqueado, sem zterm
órfão; ocioso com `tela_min=1`; alerta grave simulado (bateria 5 % sem carregador, raiz falsa) acende com o título;
troca de PIN pela Config (ESC cancela; troca e o PIN novo desbloqueia); plano B (5 quedas → conjunto antigo sobe).
PIN do Hil intocado (metadados iguais antes e depois). Desenho da tela inteira no A9: 51 a 58 ms.

**Não visto ainda** (fica para o Hil, ou para depois):
- Reinício real com o conjunto novo e o uso com o dedo (roteiro em `docs/04-testes.md`).
- Desligar de verdade com o Power segurado (só o comando falso foi chamado).
- O `zwatcher` de produção só foi visto parado na tela de PIN (com o PIN do Hil); os fluxos foram provados com o
  `zwatcher-test`, que difere só na leitura dos argumentos.
- Terminal do plano B (`zterm-run` com o zterm novo e o painel em `/root/boot-antigo/`): o painel antigo subiu e desenhou
  pelo vigia, mas abrir o terminal por ele pediria o PIN do Hil, então não foi exercitado.
- As somas dos binários entregues estão em `~/t211-backup/overlay-bin/MD5SUMS` (o `data/checksums.txt` só lista as imagens).
- Vibração do alerta sentida no dedo; alertas de temperatura e de disco (só a bateria foi simulada).
- Consumo sem carregador: a medida foi com o cabo ligado e a carga parada pelo 80/60 (acesa −431 a −483 mA, apagada
  −282 a −296 mA depois de assentar; `current_now` muda devagar, então é só indicativo).
- Boot com o relógio errado (o topo mostra `--:--`) e sem rede: coberto no servidor, não provocado no aparelho.
- Coletor pendurado (`bluetoothctl`/`wpa_cli`/`tailscale` sem responder): o prazo de 8 s mata o grupo; não foi provocado.
- Prazo de 2 s do terminal que não responde ao `O` (SIGKILL) e o `x` do zterm: cobertos na máquina de estados e no
  teste de host do zterm, não provocados no aparelho.
- Falha intermitente vista uma vez em `make -j4 -C tools/zwatcher test` (18/12): em 19/12 passaram 15 rodadas
  seguidas com `make -B -j4` (recompila tudo) e mais 10 com `make -j4`. Não reproduzida; causa não achada.

**Limites conhecidos desta entrega:**
- Na tela de PIN a coleta pausa (o `zpingate` segura o laço); alertas novos aparecem depois do PIN ou quando a tela apaga.
- O Power na tela de PIN apaga a tela e descarta o que foi digitado (de propósito).
- A troca de PIN termina na tela inicial (não volta à Config com "PIN trocado"), e a primeira tela da troca diz só
  "Digite o PIN" (é o PIN atual; depois vem "PIN atual certo: digite o novo").
- Se o zwatcher cair no meio de um teste de hardware da Config, o `zhw`/`ztouch` daquele teste pode seguir até terminar
  (só o `zcfg` tem PDEATHSIG; o `ZW_MATA_CONFIG` mata o grupo todo).
- Barras do Wi-Fi pelos limiares do painel antigo (−55/−67/−75 dBm).
- Os roteiros antigos `tools/zkbd/test/dev_*.sh` continuam parando quando há PIN no aparelho (de propósito); o roteiro
  da tela nova é `tools/zwatcher/test/dev_zwatcher.sh`, que nunca toca no PIN do Hil.

**Deferidos do desenvolvimento (ledger `.superpowers/sdd/2026-12-18-tela-dispositivo/progress.md`):**
- T1: contador de rede de 32 bits que volta; `iowait` que volta mostra `--` por um ciclo; os nós de `/proc` e `/sys`
  agora foram vistos no aparelho (CPU, RAM, disco, dados, bateria, temperatura, rede, ligado há aparecem com valor).
- T2: alerta pendente pisca ao apagar (aceito).
- T3: recorte do chamador descartado; disco de dados sem nível (só texto); o lote copia o retângulo envolvente.
  Custo no A9: medido (51 a 58 ms a tela inteira).
- T4: tique −1 com o dedo pressionado logo após abrir (sem risco: contato sem tracking id); o zterm depende de `../zwatcher`.
- T5: o `o` pode se perder se o pipe de eventos encher. O KEY_BACK no zterm foi provado no aparelho.

## Teclado virtual e terminal (estado em 18/12/2026)

**Provado no aparelho (aceite `tools/zkbd/test/dev_aceite.sh`, passou):** PIN na primeira abertura; `echo ação` com o `ã` pelo popup;
copiar uma palavra da saída e colar; `(12+3)*4` enviado como `60`; `1/0` não insere nada; macro **Disco**; `exit` volta ao painel;
ao fim: sem PIN, sem zterm, 1 painel, `zterm.conf`, `macros` e clip iguais ao início.

**Limites conhecidos (não são bugs da entrega, são o que não existe):**
- **Sem rolagem para trás (scrollback):** a saída do terminal só mostra a tela atual. A macro **Logs** mostra `dmesg | tail -18` por isso.
- **Ctrl+V só chega ao shell em tela cheia:** fora de tela cheia (ex.: `less`/`vi` fechado) o Ctrl+V não é enviado ao shell.
- **Histórico de cópias em texto claro:** o histórico da área de transferência fica em `/var/lib/zterm/clip` sem criptografia.
- **Arquivo de PIN corrompido permite criar outro:** se `/etc/zterm/pin*` estiver ruim, o terminal oferece criar um PIN novo (o contador e o bloqueio continuam valendo).
- **Não rodar `dev_*.sh` enquanto o Hil usa o aparelho:** os roteiros tomam o toque e mexem no painel.
- **Trava por inatividade só conta o toque:** os botões físicos não chegam ao zterm (o Home é do `zgate`). `travar_min`
  vale na próxima abertura do terminal.

**Já resolvido (baixa):** popup do PIN invisível e segurar dígito (C1); OK como Enter no PIN (I1); histórico fantasma ao fechar a gaveta (I3);
falhas do PIN sem aviso (I4, agora no log e na tela 3 s); zona do TERMINAL no zgate (M1); macro Logs com `tail -18`;
popup cortado e lento (I2: um quadro só, build com o FPU); trava por inatividade (I5, `travar_min`, Ruling 38, provada com `dev_trava.sh`).

**Ainda não visto no aparelho** (feito só no servidor, com teste de unidade ou contagem):
- Vibração física (o pulso foi contado no código, não sentido no dedo).
- Popup de 3 opções, arrasto pra cima (swipe-up), `fn`, `Ans`, `±`, `π`, `10^`: só testados no servidor e em roteiros antigos.
- Bracketed paste (colar com aspas do shell) ativo.
- Alça inicial da seleção, Ctrl+Shift na palavra, vibração da seleção.
- Reinício real com esta build: o Hil faz. Depois do boot, conferir `zterm`, `zgate`, `S90panel`, `bluetoothd`, `tailscaled`.
- Bloqueio de 30 s e contador de erros: testados reiniciando o zterm, **não** o aparelho.
- Tela de resultado da troca de PIN: **vista no aparelho** (captura `cfg_troca_resultado.png`, 18/12): título "PIN trocado", sem teclado.
- `reboot`, ESC e o modo somente leitura (`ro`): não testados no aparelho.
- Som das teclas: fora de propósito (o áudio do aparelho ainda não funciona).

**Pendências deferidas do desenvolvimento** (não bloqueiam o uso; ordem por área):

*Calculadora e formatos*
- Cadeias muito longas de `^` podem estourar a pilha (sem limite de profundidade).
- `ans` com NaN ou infinito passa sem checagem; 400 dígitos depois do ponto são reportados como "estouro".
- `0^(-1)` diz "estouro" em vez de "divisão por zero".
- Resultado acima de 40 caracteres em decimal vira erro (decidido), e `|x| < 1e-13` vira zero.
- Expressão com 17 dígitos aparece ao continuar a conta (cosmético).
- Captura do erro no modo NUM não foi feita.

*Gestos e toque*
- Repetição de ⌫ e setas continua se o dedo sai da tecla (o cancelamento é ignorado quando a repetição está ligada).
- A vigia de toque preso só atua em teclas com repetição.
- `SYN_DROPPED` não descarta até o próximo `SYN_REPORT`; frame com `-1` e id novo no mesmo pacote perde o toque novo.
- `seed_slots` não roda depois de `SYN_DROPPED`.
- A ordem "decide nova pressão antes de `zg_feed`": um `down=1` depois da vigia pode perder o TAP.
- `zinput_now_ms` e `next_tick` usam `long` de 32 bits: voltam depois de ~24,8 dias de uptime (um tique extra, inofensivo).
- Ponto de variante pode aparecer sem popup (células filtradas).
- A espera de 120 ms da tecla que repete depende das batidas periódicas do toque.
- `ztap drag` não foi exercitado no aparelho (a T5 usou).

*Teclado (layout e popups)*
- Popup de `a` (3 linhas, 156 px, y 300 a 456): a captura 0,6 s depois de abrir mostra o popup cortado em y=400 (o teclado aparece por baixo); 2 s depois está inteiro. Causa não achada: parece quadro ainda em desenho no momento da captura (o desenho no ARM é lento). A correção da linha de baixo ainda precisa de teste no aparelho (toque em `æ`).
- Popups da camada 123 ainda não usam as entradas `pad:` de `variants` (era pedido na spec: popups iguais ao painel numérico).
- Texto do popup com 17 px; o mockup tem 19 px.
- Tecla morta para o `´` (acento agudo solto): a spec não define; em aberto com o Hil.
- `U+FFFF` decodifica como `U+FFFF` (caixa) e não `U+FFFD`; mesma aparência.
- Offset dos tijolos da linha 2 só é checado na camada ABC (vale para `#+=` também).
- Layout e fonte: `gen_layout.py` usa caminho fixo do Chromium e não confere a contagem de teclas por camada.
- Raios e tamanhos de fonte fixos em `zkbd_draw.c`; `C_DEEP` fixo no clip; `layout_gen.h` define dados sem `static` (ok enquanto incluído uma vez).
- Tecla de segmento inativa pressionada não dá feedback.
- Espaço na camada 123 mede 322 px (medido no mockup); a regra "≥ 330" vale só para ABC e `#+=`.

*Terminal (libvterm, tela)*
- Fila de 4096 bytes pode cortar uma sequência de escape (melhor descartar o bloco inteiro).
- Saída de 1,29 MB leva ~25 s (libvterm); a UI responde, com atraso de toque de até 0,25 s.
- Caractere largo (CJK/emoji): a célula de continuação recebe quadradinho por cima (corrigido na T6; sem teste de host para largos e para resize).
- Faixa da aba (gaveta escondida) sobrepõe 6 px da última linha.
- `Alt+Backspace` e `Alt/Ctrl+Enter` sem mapeamento.
- `kbd_refresh` redesenha fora do limite de frequência.
- 15 variáveis `static` em `zterm.c`; `zkbd.c` ficou grande (~300 linhas de popup: separar em `zpopup.c`).
- Cor, fonte, HOME e shell fixos (pedido do brief).
- Scrollback: a T6 não tinha (`sb_pushline`); conferir se a T8 ligou de fato.
- Vi `:q` falhou 2 de ~7 vezes antes (causa achada: bug da T4 na espera do toque, corrigido; o roteiro reenvia, mas a taxa só foi medida antes da correção).

*Seleção e cópia*
- Zero em `zsel_cut_bytes` é ambíguo para seleção maior que 4 KB.
- `Shift+setas` é interceptado fora da tela cheia (muda a regra R23).
- Patch local no libvterm: `vterm_state_get_bracketpaste` (manter ao atualizar o vendor).

*Macros*
- A prova de que a macro não envia nada com `cat` rodando não discrimina (usar `sleep 4`).
- `zmac_can_send` em `zterm.c` não tem teste de host.
- `docker -H x stop` escapa da lista de perigosos.
- O backup de macros pode ser sobrescrito.
- Leitura do shell (`read`) e linha com `\` ainda recebem a macro.
- O aviso "feche o programa" não foi visto em captura.

*PIN, Config e wrappers*
- `zterm-run`: exit code sem teste.
- Falhas de lock e de input são mudas (sem mensagem).
- `zcfg --aviso` usa `atoi`.
- M4 (ver o registro da Tarefa 7) mitigado, não eliminado.
- Home e CONFIG com `zgate` reiniciado e o terminal travado: sem watchdog.
- M7 (apagar o PIN) sem teste de host.
- M10 (escalonamento de tentativas) não implementado (a spec não pede).
- `zcfg` e `zgate` (de `tools/ztest`) compilam com avisos de `zfb.h` (já existiam; fora do `make arm`).

*Ferramentas e servidor*
- `dev_zkbd.sh`, `dev_type.sh`, `devshot.sh`, `dev_glyphs.sh` e `dev_trocar_shell.sh` usam IP da LAN e chave fixos (aceito pelo Hil).
- `dev_term.sh` está desativado; o aceite é o `dev_aceite.sh`.
- `dev_type.sh` tem margem estreita (≥ 20 de 30 apagados).
- `zkbd_type` sem tratamento de SIGTERM e sem recorte de texto largo.
- Na T4, `loadcal` (inverso do `ztap`) está duplicado em `zinput.c` e `ztap.c`.
- Código UTF-8 duplicado em `zkbd_type.c`; `zvib.c` tem `else` redundante e `<stdlib.h>` sem uso.
- Dois testes com `(void)` sem uso; checagem frouxa (`nout <= i+1`) no teste de soltar.

*Reconhecido e decidido*
- Parêntese aberto é fechado automaticamente (a spec manda; se o Hil esperar erro, mudar).
- π como literal (`2π` vira `2 * 3.14159...`) e popup próprio com `zkbd_popup_place`.
- O PIN fica na camada 123 do teclado, não no painel numérico (decidido: já funciona e é testado).
- Som das teclas fica de fora até o áudio funcionar (`perfil off`).

## Para o Hil (físico, sem pressa)
1. **Testar a tela de Configurações com o dedo**: CONFIG (ou Home) → abrir um teste → responder "Funcionou?" → SAIR.
   Com o fone ligado, usar **TOCAR BIP** na tela do Bluetooth.
2. ~~**Próximo boot de verdade**~~ ✅ **Confirmado em 17/12/2026**: num boot real (uptime ~26 min, sem religar nada à mão)
   `wpa_supplicant` subiu aos 10 s, `bluetoothd` aos 11 s, `bluealsa` aos 14 s, e `zgate`, `S90panel` e `tailscaled` aos 24 s.

## Próximos passos técnicos (em ordem)
1. **Som e microfone do próprio tablet.** Precisa de **uma ida ao Android** pra copiar a configuração do mixer
   (rotas do codec 88PM805). Depois: `alsa-utils`/`tinyalsa` no rootfs e destravar os blocos Som e Microfone no `zcfg`.
2. **Ajustes na tela de Configurações**: brilho, faixa de carga (hoje em `/etc/chargectl.conf`), PIN do terminal, data/hora.
   Os limites são do Hil: sempre lidos de arquivo, nunca fixos no código.
3. **Telas de Bluetooth e Wi-Fi** (abrem ao tocar nos ícones): buscar e parear aparelhos, escolher rede.
4. **Terminal na tela** (`zterm-fb`), com barra de atalhos e PIN. Design em `docs/superpowers/specs/2026-12-16-terminal-nativo-design.md`.
5. **Dashboard com dados reais** (as 5 telas do mockup em `docs/design/dashboard-mock/`), puxando do cockpit.
6. **Ponte de energia** (WOL + desligar). Decisão do Hil em 17/12/2026: o **tablet é o emissor padrão** de WOL (tem bateria, não cai
   com a queda de energia da tomada). O Firestick (fixo em casa, na tailnet) seria reserva, mas hoje aparece **offline** e um Android sem app
   de WOL comandável não serve; reserva melhor: roteador com WOL ou outro aparelho sempre ligado na LAN.
   - Servidor: a placa de rede `enp2s0` já está com `Wake-on: g` (confirmado), mas **não há arquivo que persista isso**; criar um
     link/serviço pequeno (mudança no servidor: pedir o ok do Hil). A BIOS (ligar por rede / religar após queda) não dá pra conferir daqui.
   - Tablet: um `zwake` minúsculo manda o pacote na LAN; o MAC do servidor fica em arquivo **só no aparelho**, fora do GitHub.
   - Disparo: `melchior-commands wake` (SSH pela tailnet até o tablet) e um botão "Ligar servidor" na tela Servidor do painel.
   - Só dá pra provar de ponta a ponta **com o servidor desligado** (teste combinado com o Hil, depois de `shutdown` por SSH).
7. **Reiniciar pelo menu**: só depois de testar de propósito o `reboot("recovery")`. O `reboot` comum cai no Android.
8. **Limpeza**: tirar do kernel os módulos de telefonia (não usamos o rádio celular).

9. **Servidor como retaguarda do tablet** (decisão do Hil em 17/12/2026: "deixar pra depois"). Em vez de rodar um navegador moderno
   no aparelho (819 MB de RAM, sem GPU utilizável, sem swap), o z-server-01 expõe **uma porta** e o tablet só mostra e toca:
   - **Navegador remoto**: Chromium no servidor (Playwright já instalado), tela enviada ao tablet como imagem, toque vira clique e
     rolagem, o teclado virtual digita nos campos. Funciona com qualquer site, inclusive o cockpit.
   - **Assistente de IA**: uma tela de conversa no tablet. **MALICE é o padrão**, com lista dos outros agentes para escolher; histórico recente
     + resumo do passado (resumido pelos próprios agentes) como contexto. Rascunho em `docs/superpowers/specs/2026-12-17-assistente-ia-design.md`.
   - Cuidados desde o início: porta só na **LAN/tailnet**, nunca aberta pra fora; **autenticação** (as escritas do cockpit já exigem token);
     o tablet é um aparelho de baixa confiança (qualquer um pode pegá-lo), então **PIN para abrir**, **token curto e de menor privilégio**,
     agente com acesso limitado e **nada de segredo** no tablet. Chromium **isolado** (container/usuário próprio). Respeitar o AGENTS.md
     (sem reiniciar serviços, sem segredos em prompt).
   - Alternativas locais já avaliadas: **NetSurf** (o Buildroot traz o frontend SDL 1.2/framebuffer; precisa ligar o toque) para páginas
     simples, e **Lynx/Links** em modo texto dentro do terminal. Modernos (WPE/WebKit/Chromium) no aparelho: descartados.

## Limites conhecidos (não são bugs)
- **Bluetooth 3.0 sem BLE** (HCI versão 5, bit LE desligado). Sensores BLE e teclados/mouses só-BLE não funcionam.
  O teclado e o mouse do Hil nunca apareceram em busca; o fone TWS aparece na hora.
- **USB sem dados**: todo acesso é por rede.
- **Bússola** só fica precisa com o aparelho deitado (sem compensar inclinação).
- O painel antigo (`fbtext`) pisca ao redesenhar a tela inteira. Some quando o dashboard novo substituir ele.

## Housekeeping
- O servidor do mockup (`http://192.168.2.37:8789/`) e a regra de firewall `tmp-zpanel-mock` ainda estão ligados,
  pra o Hil seguir olhando o desenho. Derrubar quando o dashboard for pro aparelho.

## Feito (para não repetir)
- Boot por estágios até o SO completo, Wi-Fi, SSH por chave, Tailscale, carga 80/60, splash, painel, Power desliga.
- Testes de hardware (touch calibrado, tela, botões, vibração, sensores).
- Bluetooth: kernel #4 sem o BT da Samsung + backports 4.4.2 (patch em `patches/backports/`), bluez 5.79 com plugins
  de áudio e HID, `bluealsa` como fonte A2DP. Fone pareado e tocando.
- Tela de Configurações › Diagnóstico (`tools/ztest/`), aberta pelo CONFIG do painel ou pela tecla Home.

### Achados da última revisão (não corrigidos)

- Toque no exato momento em que a trava por inatividade dispara pode cair na tela do PIN; se cair no ESC, o terminal e o shell são encerrados. Janela curta, achado por leitura, não reproduzido. Contorno: `travar_min=0`. Correção prevista: não travar com toque pendente e ignorar o dedo que já estava na tela.
- Na trava, falha de toque ou `/etc/zterm` sem escrita encerra o terminal só com linha no log, sem aviso na tela.
- A ligação da trava dentro do `zterm.c` não tem teste no servidor (só as funções de `ztrava.c`).

### Tela sempre ligada (22/12, branch `feature/tela-sempre-ligada`, sem merge)

- Pronto no servidor: máquina (`ZE_TRANCADO`), Config (botão TELA), tela trancada, testes, fuzzer e mutações. Falta tudo no
  aparelho: instalar (passo em `docs/04-testes.md`) e rodar `tools/zwatcher/test/dev_zwatcher.sh` (fase 9b nova, nunca rodada).
- A tela de PIN do boot parada também tranca com `tela_ligada=1` (mostra os medidores sem ninguém ter digitado o PIN; nada
  sensível aparece). Se o Hil preferir que o boot fique no PIN até o primeiro desbloqueio, é uma linha na máquina.
- A Config continua sem ocioso na máquina: ela sai sozinha em 2 min e o relógio do trancamento recomeça ao voltar.
- O aviso de falha do botão TELA aparece na linha do TECLADO (mesmo lugar dos outros avisos da Config).
- Mutação sobrevivente esperada: zerar o destino ao acender (já zerado ao apagar).

### Revisão final da tela Dispositivo (19/12): liberou o reinício, corrigir antes do merge

- **Corrigido no branch `feature/tela-sempre-ligada` (22/12, falta o aparelho):** laço de falha da tela de PIN agora espera
  até 1 s no Power e no sinal antes de pedir de novo, e o aviso de 3 s também sai pelo Power.
- **Corrigido no mesmo branch (falta o aparelho):** queda com a tela apagada. O `zwatcher` pinta preto antes de acender
  (na partida e ao sair), o `S90zwatcher` escreve zeros no `/dev/fb0` (stride × linhas do sysfs, `head -c`) antes do
  `echo 150`, e o `zterm` pinta preto ao se ocultar (antes do `o`: um só desenhista).
- **Power segurado ~5 s na tela de PIN (causa achada por leitura, corrigida no mesmo branch):** desligar = 2 s + o
  `S90zwatcher stop` do `rcK`. O SIGTERM não tirava o `zwatcher` da tela de PIN (o laço do PIN repetia o `select` no
  EINTR), e o stop esperava os 3 s dele até o `kill -9`. Agora um auto-pipe do sinal entra no fd que interrompe o PIN.
  Conferir no aparelho que o desligar segurando o Power leva ~2 s.
- Não há vigia de travamento: `zwatcher` travado sem cair deixa o Power sem efeito (o desligamento forçado do aparelho continua).

### Revisão da tela sempre ligada (22/12): aceitos
- Na tela de PIN pedida, digitar não renova o relógio: quem demora mais de 30 s e erra volta aos medidores (incômodo, sem acesso).
- Se a Config for morta por prazo e `tela_ligada` mudar com o PIN já pedido, a tela de PIN trancada pode apagar depois pelo ocioso normal (inofensivo).
- A fase 9b do roteiro (queda com tela apagada, pin-reset com terminal vivo, Power na tela de PIN) ainda não rodou no tablet; `/sys/class/graphics/fb0/stride` e `virtual_size` precisam existir para o preto antes de acender.

## zver: limitacoes conhecidas
- Emoji e caracteres largos: a largura da tabela pequena do zver pode diferir do libvterm do zterm; a linha pode estourar um pouco.
- Numeracao de linha entre varios arquivos: a contagem e do documento concatenado, nao reinicia por arquivo.
- Realce impreciso: `type`, `any`, `get`, `of` e vizinhos podem sair como palavra-chave ou nao sair, conforme o contexto.
- Erro de escrita ignorado: falha de `write` no filtro nao muda o codigo de saida.
- Teto total: cada arquivo tem limite de 8 MB, mas o total de varios arquivos nao tem teto proprio.
- Nome de arquivo com bytes de controle: sai cru na mensagem de erro do stderr.
