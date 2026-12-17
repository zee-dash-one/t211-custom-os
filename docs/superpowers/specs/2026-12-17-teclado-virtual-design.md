# Teclado virtual na tela do T211 — design (mockup aprovado para seguir)

Data: 17/12/2026 · Desenho de referência do Hil: "Teclado Z-WATCHER em Tablet Samsung.png" (fora do repo).
Mockup navegável: `docs/design/dashboard-mock/index.html` → tela Terminal.

## Por que agora
O teclado e o mouse do Hil são só BLE e o chip do tablet é Bluetooth 3.0 sem BLE (ver `docs/bluetooth.md`).
Então o terminal local depende do **teclado na tela**. Ele também serve a senha do Wi-Fi, o PIN do terminal e os Ajustes.

## Decisões
- **Gaveta de baixo pra cima**, no máximo **200 px** (1/3 de 600). Aberta, ocupa o lugar do rodapé de navegação e o conteúdo
  **encolhe** (não é coberto). Fechada: só uma alça. Abre/fecha por arrasto ou toque.
- **Teclas de 42 px** (~6 mm nessa tela de 7"): limite do conforto; é o preço do teto de 1/3.
- **QWERTY pt-BR** em blocos de 6 teclas por lado + centro fixo de 186 px (abas ABC/123/#+=, setas em T invertido,
  histórico de cópias e macros). Linha 4: Ctrl, Alt, ☺, 🎤 | espaço | ! @ # ?
- **Esc, Tab, ⇧, Enter, ⌫** em posições fixas em todas as camadas. **✓ OK** = Enter nos formulários.
- **⇧** uma vez = uma maiúscula, duplo toque = caps lock. **Ctrl/Alt** armam por uma tecla; toque longo trava.
- **Histórico de cópias**: fila das últimas 5, mais recente em cima, toque cola, "limpar" esvazia.
- **Macros**: grade 3×5 por página (3 páginas), nome + comando; comando perigoso (⚠) pede confirmação.
  O arquivo real será `/etc/zterm/macros` (limites e macros são do Hil, nunca fixos no código).
- **Sem globo/engrenagem/idioma**: o idioma é fixo pt-BR.

## Visual (rodada 2, 17/12/2026)
- **Teclas sem borda**, quase da cor do fundo. **Principais** (letras, números, símbolos, espaço) um degrau mais claras;
  **de comando** (Esc, Tab, ⇧, Ctrl, Alt, ☺, 🎤) um degrau mais escuras, em caixa-alta pequena.
- **Destaques**: ⌫ e **Del** em vermelho suave; **Enter** em roxo suave; **✓ OK/Send** em roxo sólido.
- **Tijolos**: letras de 56 px; linhas 1 e 3 com especial externa de 92 px; linha 2 deslocada meia tecla pra fora em cada
  bloco (Tab e Enter de 61 px), deixando um vão de ~31 px junto ao centro.
- **Centro = painel de navegação**: moldura própria, abas ABC/123/#+= como controle segmentado, setas em D-pad,
  📋 e ⚡ como botões-ícone. Não se parece com as teclas de digitar.

## Usabilidade (rodada 3, 17/12/2026)
- **Toque longo = o "fn" da tecla** (≥ 400 ms; cancela se o dedo arrastar > 12 px). Abre um popup acima da tecla com até
  2 linhas: **especiais ligados à tecla** (ex.: `e` → ⓔ ℯ ∊ € &) e **acentos** (pt-BR primeiro: é è ê ë ē ė ę ě ẹ).
  Os acentos seguem o ⇧ (maiúsculos com ⇧ ativo). Seleciona arrastando e soltando, ou tocando depois de soltar.
  Dígitos viram frações/sobrescritos; pontuação e símbolos têm variantes (¿ ¡ « » “ ” € £ ¥ ≠ ≈ ± …).
- **Linha 4 da direita**: ver rodada 4 abaixo. **Não há tecla Del**: ela é "fn + ⌫" (segurar o ⌫): menu com **Del**, **palavra ^W**
  e **linha ^U** (os dois últimos são proposta minha).
- **fn + # = teclado numérico flutuante**: visor, padrão de calculadora (`7 8 9 /`, `4 5 6 *`, `1 2 3 -`, `0 . = +`), ⌫, ✕ e
  **Send**, que insere o visor no prompt, fecha o painel e limpa. Só ✕ ou Send fecham; tocar fora não.
- **Som das teclas**, configurável (Configurações › TECLADO): Desligado, **Suave** (padrão) e Datilografia; volume padrão 25%.
  Cada tipo de tecla soa diferente (letra, espaço, Enter com um "ding" suave, ⌫, modificadoras) e o tom varia ±6%.
  A tabela de variantes e os sons vão para arquivos de configuração (o Hil edita), nunca fixos no código.

## Cursor, setas e linha 4 (rodada 4, 17/12/2026)
- **Setas de verdade**: ←/→ movem o cursor; **Ctrl+seta** pula palavra; **Shift+seta** seleciona; **Shift+↓/↑** seleciona até o
  fim/começo da linha; ↑/↓ percorrem o **histórico de comandos**. Digitar com seleção substitui; **Ctrl+C com seleção copia** para
  o histórico de cópias (sem `^C`); **Ctrl+V** cola. ←, →, ↑, ↓ e ⌫ **repetem** ao segurar (400 ms + 70 ms).
- **Conflito resolvido**: nas teclas que repetem, o menu "fn" abre **arrastando pra cima** (Del/palavra/linha no ⌫; Home/End/PgUp/PgDn
  nas setas). Nas demais, toque longo **ou** arrasto pra cima. Teclas com variantes têm um pontinho no canto.
- **Fonéticos (IPA)** como 3ª linha do popup (æ ɑ ɛ ə ɜ ɪ ɔ ʊ ʌ ʃ ʒ θ tʃ ð dʒ ŋ ɹ ɾ ɡ); `;` abre `: ː ˈ ˌ`.
- **⇧ segurado = Caps Lock** (duplo toque também).
- **Linha 4**: `Ctrl Alt ☺ 🎤 @ >` | espaço | `! ? # / ´`. `>` abre `< ( ) { } [ ] »`; `/` abre `\ | ÷`; `´` abre `´ ` ' "`.
- **Pergunta aberta**: `´` é só o caractere ou tecla morta (`´` + `a` = `á`)? Está como caractere.
- **No terminal real** (não nos campos de formulário): ←/→, Ctrl+←/→ e ↑/↓ funcionam via readline, direto. **Shift+seta** vira seleção da
  tela feita pelo emulador (serve para copiar), pois o shell não sabe selecionar um trecho do comando.

## Numérico, camada 123 e tecla fn (rodada 5a, 17/12/2026)
- **Painel numérico flutuante** (fn + #) redesenhado: à **direita** o teclado numérico padrão (`7 8 9 /` `4 5 6 *` `1 2 3 -` `0 , . +`, mais ⌫, `=` e um
  **Send** alto); à **esquerda** símbolos de número/moeda (`( ) %`, `$ # °`, `± ≈ ≠`, `fn ^ √`). `$` abre as outras moedas (€ £ ¥ ¢ ₿ ₹ ₽ ₩ / ₪ ₺ ฿ ₫ ₴ ₦ R$ CHF);
  `(` abre `< { [ « ⟨`, `)` abre os fechamentos. `.` e `,` sempre à mão. O que se digita vai ao visor; Send insere no prompt e fecha.
- **Camada 123** do teclado principal segue o mesmo padrão: grade reta, numérico à direita (a última linha da direita vira `0 , . + =`), símbolos de número/moeda à esquerda.
- **Tecla `fn`**: primeira da esquerda na linha 4, em todas as camadas e no painel numérico. **Toque arma** (próxima tecla age como se segurada, sem esperar),
  toque de novo desarma, **toque longo trava**. Com fn: setas = **← Home, → End, ↑ PgUp, ↓ PgDn**; ⌫ = **Del**; ⇧ = **Caps Lock**; teclas com variantes abrem o popup na hora.
- **Pontinho** de "esta tecla tem variantes" em todas as teclas com popup. Linha 4: `fn Ctrl Alt ☺ 🎤 @ >` | espaço | `! ? # / ´`.
- Falta no mockup: PgUp/PgDn não têm efeito (o terminal da demo não rola). A seleção estilo Android é a rodada 5b.

## Calculadora no painel numérico (rodada 7, 17/12/2026)
- **Posição da fn**: passou a ser **entre Ctrl e Alt** na linha 4: `Ctrl fn Alt ☺ 🎤 @ >` | espaço | `! ? # / ´` (nas 3 camadas). No painel numérico a fn segue na esquerda.
- O painel flutuante (fn + #) ganhou o seletor **NUM | CALC** (mesmo padrão do ABC/123/#+=), o **destino** ("→ Terminal") e o ✕. O modo fica lembrado.
- **CALC é um auxílio**: a pessoa faz a conta, vê o resultado e **manda só o resultado** ao campo de destino (✓ Enviar insere na posição do cursor, fecha
  o painel e guarda o valor em `Ans`). Visor de 2 linhas (expressão; resultado, com o parcial apagado enquanto digita). Mesma grade do NUM; à esquerda:
  `( ) %`, `√ ^ ±`, `π Ans C`, `fn x² 1/x`.
- **Avaliador próprio, sem `eval`**: `+ − * / ^ √ ( ) %`, precedência, unários, parênteses fechados sozinhos. `%` à moda de calculadora
  (`200+10% = 220`, `200*10% = 20`, `50% = 0,5`). Erro (ex.: divisão por zero) aparece em vermelho e **não envia**.
- **Formato dos números** (decisão do Hil): **ISO** (sem milhar, decimal `.`, padrão) ou **PT-BR** (milhar `.`, decimal `,`). Troca num toque pelo chip do cabeçalho
  do CALC, ou em Configurações › TECLADO › "Formato dos números" (os dois ficam sincronizados). Só a exibição e o envio mudam; o valor interno é cru.
  Em PT-BR o milhar é agrupado enquanto se digita. As teclas `,` e `.` entram as duas como decimal.
- **Popup do ✓ Enviar** (toque longo / arrasto pra cima / fn), com **prévia** de cada opção: **resultado** (formatado), **expressão = resultado** (some quando a
  conta é só um número) e **número puro** (sempre cru/ISO, o certo para colar num comando).
- Não testado no mockup: o envio do "número puro" até o prompt e o formato numa mensagem de erro.

## Seleção e cópia estilo Android (rodada 5b — proposta aprovada pelo Hil em 17/12/2026)
Mockup feito em 17/12/2026 (aguarda o teste do Hil no navegador); este texto é o desenho combinado.
Limites conhecidos do mockup: o realce não cobre o prefixo `root@z-watcher:~#` quando a seleção atravessa a linha do prompt; as alças podem ficar
cortadas pela gaveta perto da borda de baixo; testado só com mouse (não em tela de toque real).
- **Toque longo no texto do terminal** (≥ 450 ms) seleciona a **palavra** sob o dedo. Aparecem **duas alças** arrastáveis (início e fim)
  e uma **barra flutuante** com **Selecionar tudo · Copiar · Colar · Recortar**. Arrastar uma alça aumenta ou diminui a área, com precisão
  de caractere, atravessando linhas. Toque curto fora limpa a seleção.
- **Regras das ações**: *Copiar* põe o texto no topo do **histórico de cópias** (fila de 5) com um aviso rápido "copiado". *Recortar* só vale
  quando a seleção está inteira dentro da linha do prompt (a parte editável); na saída do terminal fica esmaecido. *Colar* usa o item mais
  recente e substitui a seleção, se estiver no prompt. *Selecionar tudo* pega o prompt inteiro (se a seleção começou nele) ou todo o terminal.
  Toque longo depois do fim do prompt mostra só **Colar · Selecionar tudo**.
- **O teclado inicia o mesmo comportamento**: **Shift + setas** (e Ctrl+Shift por palavra) criam a seleção e mostram alças e barra, que
  acompanham o teclado; **Ctrl+A** seleciona tudo, **Ctrl+C** copia (sem seleção continua sendo `^C`), **Ctrl+X** recorta, **Ctrl+V** cola.
  Digitar com seleção substitui; ⌫/Del apaga a seleção.
- **Na versão real (terminal de verdade)**: a seleção vive sobre o **buffer de tela do emulador** (libvterm), então copiar a saída funciona
  direto. **Colar** vai ao shell como *bracketed paste*. **Recortar** só é possível na linha de comando atual: o shell, e não o emulador,
  é dono do texto digitado; para apagar o trecho, a app leva o cursor até o fim da seleção (←/→) e manda ⌫ na quantidade de caracteres. Funciona
  bem em comando de uma linha; em comando que quebra em várias linhas ou em apps de tela cheia (vim), **Recortar fica desabilitado**.
  Nos campos de formulário do próprio painel (PIN, senha do Wi-Fi, Ajustes) tudo funciona como no mockup.

## Custos para a versão real (no aparelho)
- **Som depende do áudio do aparelho**, que ainda precisa da ida ao Android (mixer do codec). Pelo fone BT o atraso é alto
  demais para teclado. Enquanto isso, o retorno possível é a **vibração**, que já funciona.
- **Fonte**: a atual só tem os acentos do português. Para ⓔ ℯ ∊ ẹ ě etc. é preciso uma fonte reduzida (só os glifos usados).

## Pontos em aberto
- **🎤** fica esmaecido até o áudio do aparelho funcionar (precisa da ida ao Android).
- **☺ emoji** exige fonte colorida; fica só visual até haver uso real.
- A 3ª linha da grade de macros encosta na borda de baixo; ajustar na versão do aparelho.

![teclado](../../img/mock-teclado-abc.png)
![copias](../../img/mock-teclado-copias.png)
![macros](../../img/mock-teclado-macros.png)
