# 05 — Pendências (em 17/12/2026)

Ordem combinada com o Hil. Tudo o que já está pronto está no README, na tabela "O que já funciona".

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
