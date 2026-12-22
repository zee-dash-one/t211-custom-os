# zver: leitor de código colorido (Python, JavaScript, TypeScript)

Pedido do Hil (22/12): "estilo para linguagens python, javascript e typescript para melhorar leitura". Escolha: opção A.

## O que é
`zver [-l py|js|ts] [-n|-N] [arquivo ...]` roda DENTRO do terminal do tablet (zterm). Não desenha no fb: escreve
sequências ANSI (SGR 256 cores), que o zterm já mostra (TERM=xterm-256color). Por isso nunca briga com a tela
(o erro do `zhw sensores`). Sem arquivo, lê a entrada padrão: `cat x.py | zver -l py` (filtro).

## Comportamento
- Linguagem: `-l` manda; senão pela extensão (.py; .js .mjs .cjs .jsx; .ts .tsx .mts .cts); senão pela primeira linha
  (`#!...python`, `node`, `deno`, `tsx`); senão sem cor (texto puro, sem erro).
- Números de linha ligados por padrão (`-N` desliga, `-n` liga). Largura da tela via ioctl TIOCGWINSZ (padrão 80x24).
  Linha longa quebra na largura (sem cortar), o número só na primeira parte.
- Saída é terminal (isatty) e o texto passa de uma tela: leitor de página na tela alternativa (`ESC[?1049h`).
  Teclas: espaço/PgDn/f = página abaixo; b/PgUp = acima; j/Enter/seta baixo = linha abaixo; k/seta cima = linha acima;
  g/Home = início; G/End = fim; `/texto` + Enter procura a próxima ocorrência, `n` repete; q ou ESC = sair.
  Barra de estado na última linha, em vídeo reverso: `arquivo  linha X/Y  linguagem`. Ao sair restaura o terminal
  (modo cru desfeito, tela normal) em qualquer saída, inclusive sinal (SIGINT/SIGTERM/SIGHUP).
- Saída não é terminal (pipe/arquivo) ou cabe numa tela: imprime tudo e sai, com cores só se isatty ou `-c`; `NO_COLOR` desliga.
- Vários arquivos: lê em sequência, cabeçalho com o nome. Arquivo ilegível: mensagem em português no stderr, código 1, os demais seguem.
- Arquivo binário (byte 0 nos primeiros 4 KB): recusa com mensagem. Tabulação vira 4 colunas. CRLF aceito.

## Cores (fundo escuro do terminal; índices xterm-256)
palavra-chave 141 (lilás) · texto/aspas 150 (verde claro) · número 215 (laranja) · comentário 244 (cinza) ·
nome de função/classe na definição 117 (azul claro) · decorador 179 (amarelo) · constante embutida (True/None/true/null/undefined) 215 ·
operador/pontuação sem cor · número de linha 240.

## Lexer (puro, testável no servidor)
`zhl.h`/`zhl.c`: `zhl_inicia(zhl_estado*, zhl_lang)` e `zhl_linha(zhl_estado*, const char *linha, size_t n, zhl_span *out, int max)`
devolve spans {ini, fim, classe}. O estado atravessa linhas: Python `"""`/`'''` (com prefixos r f b u rb br fr rf), JS/TS
comentário de bloco `/* */` e template literal `` ` `` (com `${...}` aninhado simples: o conteúdo de `${}` é código,
um nível de profundidade basta; mais fundo vira texto). Python: `#` comentário, `@decorador`, `def`/`class` + nome.
JS/TS: `//`, `/* */`, aspas, template, números (hex 0x, bin 0b, oct 0o, decimal com `_`, expoente, sufixo n BigInt),
regex literal só quando a barra aparece onde se espera expressão (depois de `( , = : [ ! & | ? { } ; return typeof`
ou início da linha): senão é divisão. TS acrescenta palavras-chave (interface type enum namespace declare abstract
implements readonly keyof infer is as satisfies private protected public override unique never unknown any).
Linha de 100 KB, aspas sem fechar, arquivo vazio, UTF-8 (bytes >= 0x80 contam como texto, nunca quebram o span no meio
de um caractere) e NUL não podem travar nem estourar buffer.

## Fora do escopo (YAGNI)
Edição; outras linguagens; rolagem por toque (o teclado virtual tem setas e as teclas acima); realce semântico.

## Entrega
Binário `zver` ARM estático em `/usr/bin/zver`; macro `zver` NÃO entra (precisa de argumento). Testes no servidor (lexer por
tabela + fuzz + leitor via pty em python3 -I), 1 revisão, instalação no tablet depois que passar; testar no aparelho só
imprimindo (sem tocar no PIN do Hil): `zver` direto por SSH com `script`/saída em pipe, e as capturas do fb com o terminal
só se o Hil estiver de acordo.
