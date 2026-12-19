# zkbd — teclado virtual e terminal do T211

Programas em C (musl, estáticos) para a tela de 1024×600 do tablet, sem X e sem GPU.
Tem o teclado virtual (com popups de acentos e a gaveta), o terminal (pty + libvterm), o PIN,
a seleção e cópia, a calculadora, as macros e o bloco TECLADO da Config.

## Programas que vão para o aparelho

| Arquivo no aparelho | O que faz |
|---|---|
| `/usr/bin/zterm` | terminal: pede o PIN antes de qualquer shell, depois abre o shell |
| `/usr/bin/zterm-run` | wrapper: para o painel, abre o zterm e **sempre** religa o painel (inclusive se o zterm morrer) |
| `/usr/bin/zgate` | vigia o botão CONFIG e a tecla Home e abre a Config |
| `/usr/bin/zcfg`, `/usr/bin/zcfg-run` | tela de Configurações (inclui o bloco TECLADO) |
| `/usr/bin/fbtext`, `/etc/init.d/S90panel` | painel de status (o botão TERMINAL fica nele) |
| `/usr/share/fonts/ztw/*.ttf` | fontes (DejaVu, FreeSans, DejaVu Math) |
| `/etc/touch.conf` | calibração do toque |

## Configuração do Hil (não vem fixa no código)

Estes arquivos ficam em `/etc/zterm/`. O que o overlay traz é só o ponto de partida: **se o arquivo já existe
no aparelho, ele não é trocado**.

### `variants` — acentos e especiais do segurar

Uma linha por tecla: `tecla = especiais | acentos | foneticos`. Os grupos são separados por `|`, os glifos por espaço.
Um grupo pode ficar vazio. Para escrever o próprio `|`, use `\|`.

```
a = ⓐ ª ∀ α @ | á à â ã ä å ā ą | æ ɑ ɒ ɐ
```

- Linha que começa com `//` é comentário.
- `pad:X` é a tabela do teclado numérico (a calculadora). Os grupos extras viram acentos.
- Chave duplicada: vale a **primeira** (ainda pendente, ver `docs/05-pendencias.md`).

### `macros` — botão ⚡ do teclado

Uma macro por linha: `nome | comando | perigoso`. `perigoso` é `0` ou `1`.

```
Disco | df -h / | 0
Desligar | poweroff | 1
```

- Comando com `1`, ou que tenha `poweroff`, `halt`, `reboot`, `rm -r`, `dd`, `mkfs` etc., pede confirmação
  (o Confirmar só vale depois de 600 ms).
- Até 45 macros (3 páginas de 15). Linha malformada ou longa demais (mais de 240 bytes) é ignorada, com aviso no painel.
- O comando pode ter `|` dentro: o nome vai até o primeiro `|` e a flag fica depois do último.
- Macro não roda enquanto há programa em primeiro plano (`cat`, `vi`, `less` etc.).

### `zterm.conf` — preferências

```
// comentário: linha com // ou # no começo
vibrar=1
numfmt=iso
travar_min=5
```

- `vibrar=1` (padrão): pulso de 15 ms a cada tecla. `vibrar=0` desliga. Qualquer outro valor mantém o padrão (ligado).
- **Cuidado:** `vibrar=0 // comentário` **não desliga** a vibração (o valor vira `0 // comentário`, que não é `0`).
  Comentário só em linha própria.
- `numfmt=iso` (padrão, ponto decimal, sem milhar) ou `numfmt=ptbr` (milhar com `.`, decimal com `,`).
  O painel numérico regrava essa linha; a Config também.
- `travar_min=5` (padrão): depois de 5 minutos sem toque, o terminal **trava** e volta para a tela do PIN.
  `travar_min=0` desliga. Só vale inteiro de 0 a 120; qualquer outro valor (ou comentário na mesma linha) = 5.
  Vale na próxima abertura do terminal.
  - Travado, o shell **continua aberto**: o que ele imprime é lido, mas não aparece; nenhuma tecla chega a ele.
  - Ao travar, fecham: histórico, macros (e a confirmação), painel numérico, seleção, aviso, popup e tecla em repetição.
  - PIN certo devolve a tela como estava (com o que o shell imprimiu). Mesmo contador e bloqueio de 30 s do PIN.
  - **ESC** na tela travada sai do terminal (o shell é encerrado) e o painel volta.
  - Se o PIN sumir ou corromper com a tela travada, o terminal **fecha** (não oferece criar PIN novo com o shell aberto).
  - Conta só o toque na tela. Os botões físicos não chegam ao terminal (o Home é do `zgate`).

### PIN — `/etc/zterm/pin`

- **Criado na primeira abertura do terminal**: digitar o PIN duas vezes (4 a 12 dígitos).
- Guardado só como hash salgado (`/etc/zterm/pin`). Os erros ficam em `/etc/zterm/pin.lock`.
  5 erros seguidos = bloqueio de 30 s, que sobrevive a reiniciar o terminal.
- Arquivo ruim (corrompido) força criar um PIN novo. Sem `/etc/zterm` gravável, nada abre.
- **Esqueceu o PIN?** Por SSH: `rm /etc/zterm/pin*` (apaga o PIN, o contador e o bloqueio). Na próxima abertura cria-se outro.
  Este é o único jeito; não há recuperação.
- Troca de PIN: Config › TECLADO. Modo de linha de comando: `zterm --trocar-pin` (confere o atual, grava o novo e sai).
- Modo filho (Tela Dispositivo): `zterm --filho <fd_cmd> <fd_evt>`, aberto pelo `zwatcher`. Sem PIN e sem trava (o zwatcher bloqueia o aparelho); nasce oculto e so desenha depois do `M`. Protocolo em `zfilho.h`. Os fds tem de ser pipes (`S_ISFIFO`), fora de 0/1/2, com o sentido certo; `zterm-run` nao repassa `--filho` (so aceita `trocar-pin`). Os fds vao marcados `CLOEXEC` e o shell nao herda nenhum dos dois. Teste no host: `test/test_zfilho_bin.py`.

### Histórico de cópias — `/var/lib/zterm/clip`

Até 5 itens, o mais recente em cima. Criado sozinho na primeira cópia (modo 0600).
Fica em `/var/lib` (no rootfs), então sobrevive a reinício.

## Como compilar

```
make -C tools/zkbd test   # testes de unidade no servidor (x86, com ASan/UBSan). Fim: "todos os testes passaram"
make -C tools/zkbd arm    # binários para o aparelho em tools/zkbd/build/arm/ (sem warnings)
```

Os binários de produto são `zterm`, `zcfg`, `zkbd-type` (teste) e `zterm-test` (com `--shell`, só para teste; nunca vai para o produto).
Compilador: `/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc -O2 -static -Wall`.

## Arquivos principais

| Arquivo | Papel |
|---|---|
| `zcalc.c` | calculadora segura (sem `eval`), formatos ISO e PT-BR |
| `zvar.c` | lê `variants` |
| `zgest.c` | toque, toque longo, arrasto pra cima, repetição (puro, testado no host) |
| `zkbd.c`, `zkbd_draw.c` | teclado: camadas, ⇧/Ctrl/Alt/fn, popup, repetição |
| `layout_gen.h` | posições das teclas, gerado do mockup por `gen_layout.py` |
| `zterm.c` | pty, libvterm, gaveta, PIN, seleção, macros |
| `zpin.c` | PIN: hash, contador, bloqueio, arquivo ruim |
| `zsel.c` | seleção, alças, histórico de cópias |
| `znum.c`, `znumst.c`, `zcalc.c` | painel numérico e calculadora |
| `zmacros.c` | macros |
| `zconf.c` | leitura e gravação atômica de `zterm.conf` |
| `zinput.c` | toque e botões (calibrado), vigia de toque preso |
| `vendor/` | libvterm 0.3.3 e stb_truetype (de terceiros) |
| `test/` | testes de unidade (`test_*.c`) e roteiros do aparelho (`dev_*.sh`) |

Roteiros do aparelho e a guarda de segurança: `docs/04-testes.md`.
