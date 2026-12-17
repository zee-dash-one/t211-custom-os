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
- **Del** (apagar à frente) entrou na linha 4, depois de `?` (decisão minha; o Hil citou Delete mas não o lugar).

## Pontos em aberto
- **🎤** fica esmaecido até o áudio do aparelho funcionar (precisa da ida ao Android).
- **☺ emoji** exige fonte colorida; fica só visual até haver uso real.
- A 3ª linha da grade de macros encosta na borda de baixo; ajustar na versão do aparelho.

![teclado](../../img/mock-teclado-abc.png)
![copias](../../img/mock-teclado-copias.png)
![macros](../../img/mock-teclado-macros.png)
