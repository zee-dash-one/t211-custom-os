# Tela Dispositivo, bloqueio do aparelho e tela apagada

Status: aprovado pelo Hil em 18/12/2026.

## Para que serve
O tablet fica ligado como vigia. A tela inicial mostra de relance se ele está bem; ela apaga para poupar bateria
e só volta sozinha quando há um problema grave. Fonte do desenho: `docs/design/dashboard-mock/index.html`, tela Dispositivo.

## A tela inicial
- Topo: Z-WATCHER, BT, Wi-Fi, bateria, hora e data, e a engrenagem da Config.
- Quatro medidores: CPU, RAM, DISCO (`/`), BATERIA (cheia é verde). Cada um com estado em palavra e símbolo
  (✓ OK, △ atenção, × perigo), como pede o zui.
- Cartões: rede (baixado e enviado desde que ligou), tempo ligado (no lugar de Swap, que o tablet não tem),
  temperatura da bateria, tailnet. O disco de dados aparece junto do DISCO em texto pequeno.
- Embaixo: DISPOSITIVO e TERMINAL funcionam; SERVIDOR, PROJETOS e AGENTES ficam apagados.
- O sensor de temperatura do processador fica de fora: leu 80 °C parado. Volta se um teste com carga mostrar que varia.

## Bloqueio e Power
- Ao ligar: tela de PIN antes de qualquer outra coisa. Sem PIN, cria um.
- Toque curto no Power: apaga a tela. Outro toque acende e pede o PIN.
- Segurar o Power por 2 s: desliga (hoje o toque curto desliga).
- Sem toque por `tela_min` minutos (padrão 5, 0 nunca): apaga a tela e passa a pedir PIN.
- Entrar no Terminal ou na Config não pede PIN. `travar_min` deixa de existir. Trocar PIN continua na Config.
- Errar 5 vezes continua bloqueando por 30 s. PIN esquecido: apagar por SSH.

## Tela sempre ligada (uso como monitor; aprovado pelo Hil em 21/12/2026)
- Chave `tela_ligada=1|0` em `/etc/zwatcher.conf` (padrão 0; outro valor vale 0). Botão TELA na Config, ao lado do
  título: "Tela: apaga em N min", "Tela: nunca apaga" (tela_min=0) ou "Tela: sempre ligada". Gravação atômica que
  preserva linhas e comentários; falha aparece em vermelho na Config. O `zwatcher` relê o arquivo quando a Config sai.
- Com `tela_ligada=1`, depois de `tela_min` minutos sem toque (0 vale 5) a tela não apaga: fica **trancada** na tela
  Dispositivo, com os medidores atualizando, cadeado e "BLOQUEADO" no topo, cadeado na engrenagem e na aba TERMINAL.
  Vale para a tela inicial, o terminal na tela (oculta com a mesma espera e o mesmo prazo; o shell segue vivo) e a tela
  de PIN (inclusive a do boot e a acesa pelo Power).
- Trancada: TERMINAL ou engrenagem pedem o PIN; o PIN certo leva ao destino pedido; ESC ou 30 s parado voltam aos
  medidores trancados. Voltar não faz nada. Power curto apaga; acender pede o PIN como sempre.
- Alerta grave com a tela acesa só vibra. Nada de rede (IP, SSID) aparece na tela.
- Invariante testada (sequências, fuzzer e mutações): depois de trancar, apagar ou bloquear, terminal e Config só abrem
  depois do PIN certo.
- Sem `tela_ligada`, o comportamento é o de antes.

## Voltar e o terminal
- A tecla Voltar leva à tela inicial de qualquer tela (na tela de PIN não faz nada).
- O terminal continua vivo quando se sai dele e reabre como estava. Só `exit` o encerra.

## Tela apagada
- Terminal, programas e SSH continuam rodando. Nada é desenhado.
- A coleta passa de cada 2 s (CPU e RAM) para cada 60 s, só do que alimenta alertas.
- Alerta grave acende a tela e vibra. Aparece o título do alerta sobre a tela de PIN; para ver o resto, PIN.
  O mesmo alerta não acende de novo enquanto não for resolvido.
- Nesta entrega os alertas graves são do próprio tablet: bateria baixa sem carregador, bateria quente, disco cheio.

## Limiares (seus, em `/etc/zwatcher.conf`)
Padrões propostos, atenção / perigo: CPU 70/90 %, RAM 75/90 %, disco 80/95 %, bateria 25/10 % (sem carregar),
temperatura da bateria 40/45 °C. Só o perigo de bateria, temperatura e disco acende a tela. CPU e RAM não.

## Fora desta entrega
- Telas Servidor, Projetos e Agentes.
- **Alertas do cockpit** (próxima entrega): o cockpit já tem alertas com reconhecimento (`/api/alerts`). Falta
  decidir quais gravidades acendem a tela, um acesso só de leitura para o tablet e o que fazer sem rede.
- Telas de Wi-Fi e Bluetooth do topo.

## Alternativas
- **A (escolhida):** programa próprio em C, com a biblioteca de desenho do teclado, redesenhando só o que muda.
- B: arte do mockup pré-renderizada e só números por cima. Idêntica, mas cada ajuste visual regenera imagens.
- C: melhorar o painel de texto. Rápido, sem medidores.

## Como se monta
- Um programa `zwatcher` passa a ser o dono da tela: PIN, tela inicial, Power, Voltar e tempo ocioso.
  Substitui `S90panel`, `fbtext` e `zgate`; o `S80powerkey` é absorvido.
- O terminal continua um programa separado, que o `zwatcher` esconde e mostra (ele para de desenhar e solta o toque).
  Juntar os dois num só exigiria reescrever o terminal recém-aprovado.
- O PIN sai do `zterm` e passa ao `zwatcher`, com o mesmo arquivo e o mesmo bloqueio: o seu PIN continua valendo.
- Se o `zwatcher` cair, o boot o religa. Se não houver como ler o PIN, fica bloqueado; o SSH segue funcionando.
- Ao acender sem desenho próprio (queda com a tela apagada), o fb é pintado de preto antes; o terminal pinta preto ao se
  ocultar. SIGTERM interrompe a tela de PIN (o `S90zwatcher stop` não espera o `kill -9`).

## Como se prova
Coleta, limiares e a máquina de estados (bloqueado, ligado, apagado, alerta) testadas no servidor. No tablet:
toques simulados e capturas; reinício, Power, Voltar e consumo de bateria com a tela apagada são conferidos com você.

## Fica a critério de quem implementa
Disposição fina dos textos, formato do arquivo de estado dos alertas, intervalos das coletas lentas.

Cores de estado (pedido do Hil, 18/12): OK verde levemente azulado `#34d39a`, atenção amarelo `#f5cc2f`, perigo vermelho `#d93526`.
