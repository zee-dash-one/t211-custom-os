# Teclado virtual + terminal no tablet T211 — plano de implementação

> **Para quem executa:** use superpowers:subagent-driven-development (um agente novo por tarefa; o `coder`/Haiku escreve, o `senior`/Opus entra só
> se a tarefa travar) ou superpowers:executing-plans. Os passos usam caixas `- [ ]`.

**Objetivo:** levar para o aparelho (framebuffer 1024×600, toque, sem GPU) o teclado virtual e o terminal já desenhados no mockup, com PIN, seleção/cópia,
calculadora e macros.

**Arquitetura:** um conjunto de programas em C estático (musl) em `tools/zkbd/`, sem dependência de X/Wayland. Lógica pura (calculadora, variantes,
gestos, layout) é testada **no servidor**, em x86, com testes de unidade; a camada de tela e toque é testada **no aparelho** com `ztap` (injeta
toques calibrados) e captura do framebuffer. O layout das teclas é **extraído do próprio mockup** por script, para o mockup continuar sendo a única fonte do desenho.

**Stack:** C99 + `arm-buildroot-linux-musleabi-gcc -static`; `stb_truetype.h` (domínio público) para fontes; `libvterm` 0.3.3 (vendorizado) para o
emulador; fontes DejaVu Sans / DejaVu Sans Mono / FreeSans / DejaVu Math TeX Gyre (já no servidor); Playwright (venv em
`/opt/data/server-projects/price-monitor/venv`) só para extrair o layout.

**Specs:** `docs/superpowers/specs/2026-12-17-teclado-virtual-design.md` (manda em tudo) e `docs/superpowers/specs/2026-12-16-terminal-nativo-design.md`
(PIN, pty, libvterm; a parte "teclado BT primeiro" ficou **superada**: o teclado do Hil é só BLE e o chip é BT 3.0).
Mockup de referência: `docs/design/dashboard-mock/index.html` (tela Terminal). Capturas de aceite: `docs/img/mock-*.png`.

## Global Constraints
- Tela: **/dev/fb0 1024×600, 32 bpp BGRX, stride 4096**. Toque: `/dev/input/event0`, calibração em `/etc/touch.conf` (`loadcal()` de `zfb.h`). Botões: event1 (Power), event8 (Vol, Home=172).
- Compilar com `/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc -O2 -static -Wall` e `strip`. Rootfs 488 MB (375 MB livres), RAM 819 MB, sem swap.
- **Gaveta ≤ 200 px** (alça 12 + 4 + 4 linhas de 42 + 3 espaços de 5 = 199). Teclas de letra **56 px**; especiais externas das linhas 1/3 **92 px**; Tab e Enter (linha 2) **61 px**; centro **186 px**; blocos de **397 px**; espaço entre blocos **10 px**.
- Linha 4: `Ctrl 52 · fn 50 · Alt 52 · ☺ 46 · 🎤 46 · @ 46 · > 46 | ESPAÇO (≥ 330) | ! ? # / ´ (46 cada)`. Na camada 123 sem `@` e `>`.
- Temporização: toque longo em tecla **400 ms**; em texto **450 ms**; arrasto pra cima **≥ 14 px**; cancelar toque longo se mover **> 12 px** (tecla) / **> 10 px** (texto); repetição **400 ms** e depois **70 ms** (← → ↑ ↓ ⌫).
- Cores (tokens do mockup): fundo `#101119`, tecla principal `#151620`, tecla de comando `#0d0e15`, accent `#b6a4ec`, accent suave `#3c3458`, vermelho `#d93526`, texto `#e8e6f0`/`#b0adbf`/`#858196`, terminal `#55f0a0`.
- Histórico de cópias: **5** itens, mais recente em cima, sem duplicar o topo. Calculadora: até **10 casas** decimais sem zeros sobrando; formatos **ISO** (padrão: sem milhar, decimal `.`) e **PT-BR** (milhar `.`, decimal `,`).
- **Segredos nunca no git**: o PIN fica só como hash salgado em `/etc/zterm/pin` (modo 0600, só no aparelho). Nada de MAC, SSID, senha ou IP real da tailnet em arquivo versionado.
- Gravar **só RECOVERY**; nunca KERNEL/MISC. Não reiniciar o aparelho sem o Hil. Painel (`S90panel`) para quando o terminal abre e **volta sempre** ao sair (inclusive em falha).
- Configuração é do Hil: variantes em `/etc/zterm/variants`, macros em `/etc/zterm/macros`, preferências em `/etc/zterm/zterm.conf`. Nada disso fixo no código.
- Som das teclas **fica de fora** até o áudio do aparelho funcionar (perfil `off` fixo); o retorno é a **vibração** (`/sys` do vibrador, como `vib()` de `zfb.h`).
- Trabalho no branch `feature/teclado-terminal-real` (gitflow enxuto, ver `docs/06-fluxo-git.md`); commits `tipo(escopo): resumo`, **sem linha de assinatura** (pedido do Hil). Antes de cada commit rodar a varredura de segredos **local** (`~/t211-backup/scan-segredos.sh <arquivos novos>`); o script fica **fora do git** porque contém os padrões sensíveis. Nunca escrever esses padrões em arquivo versionado.

## Review Focus
1. **O terminal sai (usuário digita `exit`, o app cai, ou o toque trava)** → o painel tem de voltar sozinho e sem processo zumbi. Teste na Task 7.
2. **Perda do evento de soltar o dedo** (Power apertado, toque que some) → a repetição de ⌫/setas **para** (vigia de 1 s sem evento). Teste na Task 4.
3. **PIN ausente, corrompido ou errado várias vezes** → nunca abre o shell sem PIN; arquivo ruim força criar PIN novo; 5 erros = bloqueio de 30 s. Teste na Task 7.
4. **UTF-8 inválido na saída do shell e glifo que nenhuma fonte tem** → mostra quadradinho, nunca derruba o app. Teste na Task 2 e 6.
5. **Conta absurda na calculadora** (`1/0`, `9^999`, parêntese aberto, `2..3`, texto de 500 caracteres) → mostra erro e **não envia**, sem travar. Teste na Task 1.

---

## File Structure (`tools/zkbd/`)
| Arquivo | Responsabilidade |
|---|---|
| `Makefile` | `make test` (x86, host) e `make arm` (estático, aparelho) |
| `zcalc.[ch]` | avaliador seguro (sem `eval`) e formatação ISO/PT-BR — **lógica pura** |
| `zvar.[ch]` | lê `/etc/zterm/variants` e responde as 3 linhas de variantes de uma tecla — **pura** |
| `zgest.[ch]` | reconhecedor de gestos (toque, longo, arrasto pra cima, repetição) alimentado por eventos — **puro** |
| `zfont.[ch]` | `stb_truetype` com cadeia de fontes e cache de glifos |
| `zui.[ch]` | quadro em memória, retângulo arredondado com borda suave, texto, cópia dos trechos alterados para o `/dev/fb0` |
| `zinput.[ch]` | lê o toque (calibrado) e os botões; devolve eventos |
| `gen_layout.py` → `layout_gen.h` | extrai do mockup as posições, rótulos e estilos de cada tecla |
| `zkbd.[ch]` | teclado: camadas, ⇧/Ctrl/Alt/fn, popup, repetição; devolve `zkey` |
| `zterm.c` | pty + libvterm + desenho da grade + gaveta + PIN + seleção |
| `zsel.[ch]` | modelo de seleção, alças, barra de ações, histórico de cópias |
| `znum.c` | painel numérico e calculadora (usa `zcalc`) |
| `zmacros.c` | painel de macros, lê `/etc/zterm/macros` |
| `vendor/libvterm/`, `vendor/stb_truetype.h` | fontes de terceiros |
| `test/` | testes de unidade (host) e roteiros do aparelho (`dev_*.sh`) |

**Tipos comuns** (em `zkbd.h`, usados por todas as tarefas):
```c
typedef struct { int x, y, w, h; } zrect;
enum { ZM_SHIFT = 1, ZM_CTRL = 2, ZM_ALT = 4 };
enum { ZS_NONE, ZS_ENTER, ZS_BKSP, ZS_DEL, ZS_TAB, ZS_ESC, ZS_UP, ZS_DOWN, ZS_LEFT, ZS_RIGHT,
       ZS_HOME, ZS_END, ZS_PGUP, ZS_PGDN };
typedef struct { uint32_t cp; int special; unsigned mods; } zkey;   // cp = caractere; special != 0 = tecla de função
```

---

### Task 1: Calculadora, variantes e gestos (lógica pura, no servidor)
**Files:** Create `tools/zkbd/{Makefile,zcalc.c,zcalc.h,zvar.c,zvar.h,zgest.c,zgest.h}`, `tools/zkbd/data/variants.conf`, `tools/zkbd/test/{test_zcalc.c,test_zvar.c,test_zgest.c}`
**Interfaces — Produces:**
```c
enum { ZF_ISO = 0, ZF_PTBR = 1 };
int  zcalc_eval(const char *expr, double ans, double *out, char *err, size_t errsz); // 0 ok, !=0 erro (err em português)
void zcalc_format(double v, int fmt, char *out, size_t n);          // até 10 casas, sem zeros sobrando
void zcalc_group_typing(const char *raw, int fmt, char *out, size_t n); // "1234" -> "1.234" em PT-BR
typedef struct { char sp[10][8], ac[10][8], ipa[10][8]; int nsp, nac, nipa; } zvarrow;
int  zvar_load(const char *path);                       // 0 ok
int  zvar_lookup(const char *key_utf8, zvarrow *out);   // 1 achou, 0 não
typedef enum { ZG_TAP, ZG_LONG, ZG_SWIPE_UP, ZG_REPEAT, ZG_UP_EVENT } zgtype;
typedef struct { int down, x, y; long ms; } ztouch;      // down 1/0, tempo em ms
typedef struct { zgtype t; int x, y; } zgest;
int  zg_feed(void *state, const ztouch *ev, zgest *out, int max);   // devolve nº de gestos
void zg_init(void *state, int long_ms, int swipe_px, int cancel_px, int rep_first, int rep_next);
```
- [ ] **Step 1: testes (host)** — `test_zcalc.c`: `eval("(12+3)*4")==60`; `eval("200+10%")==220`; `eval("200*10%")==20`; `eval("50%")==0.5`; `eval("2^10")==1024`; `eval("√144")==12`; `eval("1/0")` erro "divisão por zero"; `eval("9^999")` erro (estouro); `eval("(2+3")` fecha o parêntese e dá 5; `eval("2..3")` erro; entrada de 500 caracteres não estoura o buffer; `format(1234567.891, ZF_ISO)=="1234567.891"`, `format(…, ZF_PTBR)=="1.234.567,891"`; `group_typing("1234", ZF_PTBR)=="1.234"`. `test_zvar.c`: `e` devolve `ⓔ ℯ ∊ € &` / `é è ê ë ē ė ę ě ẹ` / `ɛ ə ɜ`; tecla sem entrada devolve 0; arquivo ausente devolve erro sem travar. `test_zgest.c`: toque curto → `ZG_TAP`; segurar 400 ms → `ZG_LONG`; mover 12 px antes de 400 ms → nada de LONG; subir ≥ 14 px → `ZG_SWIPE_UP`; segurar além de 400 ms numa tecla com repetição → `ZG_REPEAT` a cada 70 ms; **sem evento por 1000 ms com dedo "embaixo" → para de repetir** (Review Focus 2).
- [ ] **Step 2:** `make -C tools/zkbd test` → falha (arquivos não existem).
- [ ] **Step 3:** implementar `zcalc` (descida recursiva própria, **sem `eval`/`strtod` com locale**; `%` pós-fixo com a regra de calculadora; `√` e `^`), `zvar` (formato `chave = especiais | acentos | fonéticos`, uma linha por tecla; gerar `data/variants.conf` extraindo a tabela do mockup com um script de uma vez só e daí em diante o arquivo manda) e `zgest` (máquina de estados sem alocação).
- [ ] **Step 4:** `make -C tools/zkbd test` → `todos os testes passaram` (saída 0).
- [ ] **Step 5:** commit `feat(zkbd): calculadora, variantes e gestos (logica pura) com testes`.

### Task 2: Fontes e desenho (zfont + zui) no aparelho
**Files:** Create `tools/zkbd/{zfont.c,zfont.h,zui.c,zui.h,vendor/stb_truetype.h,test/dev_glyphs.sh,test/glyph_check.py}`
**Interfaces — Consumes:** nada. **Produces:**
```c
int  zfont_init(const char *const *paths, int n);                  // cadeia: 1ª é a preferida
int  zfont_has(uint32_t cp);                                       // alguma fonte da cadeia tem o glifo?
int  zfont_text_w(int px, const char *utf8);
void zui_open(void);                                               // mmap do /dev/fb0 + quadro em memória
void zui_rrect(zrect r, int radius, uint32_t rgb, double alpha);   // cantos arredondados com borda suave
void zui_text(int px, int x, int y, uint32_t rgb, const char *utf8);
void zui_flush(zrect r);                                           // copia só o retângulo para o fb
```
- [ ] **Step 1: teste** — `glyph_check.py`: lê **todos os caracteres não-ASCII** de `docs/design/dashboard-mock/index.html` e de `data/variants.conf` e falha se algum não tiver glifo em nenhuma fonte da cadeia (hoje: DejaVu Sans cobre 280 de 308; FreeSans cobre os ⓐ–ⓩ e ₿; DejaVu Math TeX Gyre ou FreeSerif cobre ℊ). `dev_glyphs.sh`: desenha todos no aparelho e captura o fb.
- [ ] **Step 2:** rodar `python3 test/glyph_check.py` → falha enquanto a cadeia não existir.
- [ ] **Step 3:** copiar as fontes para `/usr/share/fonts/ztw/` no overlay; implementar `zfont` (cache de glifos por tamanho, **glifo ausente desenha quadradinho**, UTF-8 inválido vira `U+FFFD`, nunca aborta) e `zui` (desenhar só no quadro; `zui_flush` copia o retângulo).
- [ ] **Step 4:** `glyph_check.py` → `308/308 cobertos`; `dev_glyphs.sh` no aparelho → captura mostra os glifos sem quadradinhos nas variantes (olhar a imagem). Teste de robustez: texto com bytes `\xff\xfe` e `U+FFFF` não derruba `zui_text`.
- [ ] **Step 5:** commit.

### Task 3: Layout extraído do mockup + desenho do teclado
**Files:** Create `tools/zkbd/{gen_layout.py,layout_gen.h,zkbd_draw.c}`, `tools/zkbd/test/test_layout.c`
**Interfaces — Consumes:** Task 2 (`zui_*`). **Produces:**
```c
typedef struct { char id[12]; char label[12]; int layer; zrect r; int style; } zkeydef;   // style: PRINCIPAL, COMANDO, DESTAQUE_VERM, DESTAQUE_ROXO, ACENTO, CENTRO
extern const zkeydef ZK_KEYS[]; extern const int ZK_NKEYS;      // gerado
void zkbd_draw(zrect dirty, const struct zkbd_state *st);       // desenha só o que mudou
```
- [ ] **Step 1: teste** — `test_layout.c` (host) sobre `layout_gen.h`: gaveta com altura ≤ 200; letra com **56** de largura; `Esc/⇧/⌫/OK` com **92**; `Tab/Enter` com **61**; centro com **186**; linha 4 na ordem `Ctrl, fn, Alt, ☺, 🎤, @, >` e à direita `! ? # / ´`; **nenhum retângulo sai de 1024×600**; teclas da mesma linha não se sobrepõem.
- [ ] **Step 2:** `make test` → falha. 
- [ ] **Step 3:** `gen_layout.py` (Playwright, viewport 1024×600, abre o mockup, abre a gaveta e lê `getBoundingClientRect` + classe de cada tecla das camadas ABC/123/#+= e do painel central) → `layout_gen.h`. Implementar `zkbd_draw` com as cores do Global Constraints (sem bordas).
- [ ] **Step 4:** `make test` passa; no aparelho, `zkbd-demo` desenha a gaveta; capturar e **comparar a olho** com `docs/img/mock-teclado-abc.png` (e checar por script 5 pixels de referência: fundo, tecla principal, comando, ⌫ vermelho, ✓ OK roxo).
- [ ] **Step 5:** commit.

### Task 4: Lógica do teclado e campo de teste
**Files:** Create `tools/zkbd/{zkbd.c,zkbd.h,zinput.c,zinput.h,zkbd_demo.c}`, `tools/zkbd/test/{test_zkbd.c,dev_type.sh}`
**Interfaces — Consumes:** Tasks 1–3. **Produces:**
```c
typedef struct zkbd_state zkbd_state;
void  zkbd_init(zkbd_state *s);
int   zkbd_touch(zkbd_state *s, const ztouch *ev, zkey *out, int max);   // devolve nº de teclas geradas
int   zkbd_layer(const zkbd_state *s);                                    // 0 ABC, 1 123, 2 #+=
unsigned zkbd_mods_armed(const zkbd_state *s);  int zkbd_fn_state(const zkbd_state *s);  // 0 off, 1 armada, 2 travada
```
- [ ] **Step 1: teste (host)** — com toques sintéticos nas posições de `layout_gen.h`: tocar `q` → `cp='q'`; ⇧ depois `q` → `'Q'` e ⇧ desarma; ⇧ segurado 400 ms → caps lock; Ctrl armado + `c` → `cp='c', mods=ZM_CTRL`; **fn armada + `e` pede popup** e fn desarma; **fn + → devolve `ZS_END`**, fn + ← `ZS_HOME`, fn + ↑ `ZS_PGUP`, fn + ↓ `ZS_PGDN`, fn + ⌫ `ZS_DEL`; fn + ⇧ liga caps; aba 123 troca a camada e fn/Ctrl continuam; ← segurada repete `ZS_LEFT` até soltar; **dedo "preso" sem evento por 1 s para a repetição**; dois dedos ao mesmo tempo: o segundo é ignorado sem erro (Review Focus 2).
- [ ] **Step 2:** rodar → falha. **Step 3:** implementar `zkbd` e `zinput` (toque calibrado, apenas 1 dedo), mais `zkbd_demo` (campo de texto simples). **Step 4:** testes passam; no aparelho `dev_type.sh` injeta toques com `ztap` e confere o texto digitado pela captura. **Step 5:** commit.

### Task 5: Popups de variantes, fn, repetição e vibração
**Files:** Modify `tools/zkbd/{zkbd.c,zkbd_draw.c}`; Test `tools/zkbd/test/{test_popup.c,dev_popup.sh}`
**Interfaces — Consumes:** `zvar_lookup`, `zgest`. **Produces:** `zkbd` passa a emitir o caractere escolhido do popup como `zkey`.
- [ ] **Step 1: teste** — segurar `e` por 400 ms abre popup com 3 linhas (`ⓔ ℯ ∊ € &`, `é è ê ë ē ė ę ě ẹ`, `ɛ ə ɜ`); com ⇧ armado os acentos saem maiúsculos e o ⇧ é consumido; escolher `ã` em `a` devolve `cp=U+00E3`; arrastar pra cima ≥ 14 px abre o popup (única via em ⌫ e setas: ⌫ → `Del | palavra ^W | linha ^U`); `#` segurado devolve evento `ZS_OPEN_NUMPAD` (definir no enum); popup nunca sai da tela (clamp nas bordas).
- [ ] **Step 2–4:** implementar; no aparelho, `dev_popup.sh` captura 3 popups (`e`, `s`, `$`) e confere que **não há quadradinhos** (comparar com a captura do mockup). Vibrar 15 ms a cada tecla (ligável em `zterm.conf`: `vibrar=1`). **Step 5:** commit.

### Task 6: Terminal (pty + libvterm + desenho)
**Files:** Create `tools/zkbd/{zterm.c,keymap.c,keymap.h}`, `tools/zkbd/vendor/libvterm/`; Test `tools/zkbd/test/{test_keymap.c,dev_term.sh}`
**Interfaces — Consumes:** `zkey`. **Produces:** `size_t keymap_bytes(const zkey *k, char *out, size_t n);` (bytes xterm para o pty).
- [ ] **Step 1: teste (host)** — `keymap_bytes`: `ZS_ENTER`→`\r`; `ZS_BKSP`→`\x7f`; `ZS_DEL`→`ESC[3~`; `ZS_UP`→`ESC[A`; Ctrl+`c`→`\x03`; Ctrl+`d`→`\x04`; Ctrl+←→`ESC[1;5D`; Shift+→→`ESC[1;2C`; `ZS_HOME`→`ESC[H`; `ZS_END`→`ESC[F`; `ZS_PGUP`→`ESC[5~`; `ZS_PGDN`→`ESC[6~`; `ZS_TAB`→`\t`; `ZS_ESC`→`\x1b`; caractere acentuado → bytes UTF-8.
- [ ] **Step 2:** rodar → falha. **Step 3:** vendorizar libvterm 0.3.3; `zterm.c`: `forkpty`-equivalente (`openpty` + `fork` + `exec /bin/sh -l`, `TERM=xterm-256color`), grade de células com DejaVu Sans Mono, cor `#55f0a0` sobre `#070a08`, cursor bloco, rolagem pro fim, `TIOCSWINSZ` ao abrir/fechar a gaveta (**o terminal encolhe, não é coberto**). Saída com UTF-8 inválido não derruba (Review Focus 4).
- [ ] **Step 4:** no aparelho, `dev_term.sh` injeta toques para digitar `echo oi; uname -r`, Enter, e confere na captura a saída `3.4.113-Entangled-V1.1`; `ls --color`, `vi` (busybox) abre e sai com `:q`. **Step 5:** commit.

### Task 7: PIN, entrada pelo painel e saída segura
**Files:** Create `tools/zkbd/{zpin.c,zpin.h}`, `overlay/usr/bin/zterm-run`, Modify `overlay/etc/init.d/S91zgate`, `tools/fbui/fbtext.c` (segundo botão no canto), `tools/ztest/zgate.c`; Test `tools/zkbd/test/{test_zpin.c,dev_pin.sh}`
**Interfaces — Produces:** `int zpin_check(const char *pin); int zpin_set(const char *pin); int zpin_state(void);` (`0` ok, `1` sem PIN, `2` arquivo ruim, `3` bloqueado).
- [ ] **Step 1: teste (host)** — sem arquivo → `zpin_state()==1` (pede criar); arquivo com lixo → `==2` (força criar, **não abre**); PIN certo → ok; 5 erros → `==3` por 30 s; hash salgado (dois `zpin_set` iguais geram arquivos diferentes); o PIN **nunca** aparece em log; arquivo criado com modo `0600`.
- [ ] **Step 2–3:** implementar (SHA-256 próprio, sal de 16 bytes de `/dev/urandom`); `zterm-run` = `S90panel stop; zterm; S90panel start` **com `trap` para religar o painel em qualquer saída** (Review Focus 1); botão **TERMINAL** ao lado do **CONFIG** no painel e zona de toque correspondente no `zgate`; tela do PIN usa o painel numérico (Task 9) ou teclas simples até lá; digitar `exit` no shell volta ao painel.
- [ ] **Step 4:** `dev_pin.sh`: abrir → pedir criar PIN → criar → abrir → `exit` → painel de volta e **nenhum `zterm`/`sh` órfão** (`ps`); matar o `zterm` com `kill -9` → painel volta em ≤ 3 s. **Step 5:** commit.

### Task 8: Seleção, alças, barra de ações e histórico de cópias
**Files:** Create `tools/zkbd/{zsel.c,zsel.h}`; Modify `zterm.c`; Test `tools/zkbd/test/{test_zsel.c,dev_sel.sh}`
**Interfaces — Produces:** `zsel_word_at(...)`, `zsel_extend(...)`, `zclip_push(const char*)`, `const char *zclip_get(int i)` (0 = topo; arquivo `/var/lib/zterm/clip`, 5 itens).
- [ ] **Step 1: teste (host)** — palavra sob (linha, coluna); pontuação isolada seleciona só ela; arrastar a alça final atravessa linhas; `zclip_push` não duplica o topo e mantém 5; **Recortar** só quando a seleção está dentro da linha de comando atual; Ctrl+A/C/X/V e Shift+setas geram o mesmo estado.
- [ ] **Step 2–4:** implementar conforme "Seleção e cópia estilo Android" da spec (barra: **Selecionar tudo · Copiar · Colar · Recortar**; fecha depois de Copiar/Colar/Recortar; Colar vai como *bracketed paste*; Recortar na linha de comando leva o cursor ao fim da seleção e manda ⌫ N vezes; desabilitado em tela cheia e em comando de várias linhas). `dev_sel.sh`: toque longo em `tailscale` da saída → captura com alças e barra. **Step 5:** commit.

### Task 9: Painel numérico e calculadora
**Files:** Create `tools/zkbd/znum.c`; Modify `zkbd.c`; Test `tools/zkbd/test/dev_calc.sh`
**Interfaces — Consumes:** `zcalc_*`, `zkbd` (`ZS_OPEN_NUMPAD`).
- [ ] **Step 1: teste** — `dev_calc.sh` (aparelho): segurar `#` → painel; modo CALC; `(12+3)*4` → resultado `60`; `200+10%` → `220`; `1/0` → "erro" e **Enviar não insere**; ✓ Enviar insere só o resultado no destino e fecha; chip ISO⇄PT-BR reformata `1234567.891`; popup do Enviar com 3 opções e prévia; *número puro* insere sempre ISO. (As contas em si já passaram na Task 1.)
- [ ] **Step 2–4:** implementar o painel (modo NUM e CALC, destino, ✕, mesmo motor de popup, `fn` na esquerda da última linha) conforme a spec; formato guardado em `zterm.conf` (`numfmt=iso|ptbr`). **Step 5:** commit.

### Task 10: Macros
**Files:** Create `tools/zkbd/zmacros.c`, `overlay/etc/zterm/macros`; Test `tools/zkbd/test/{test_macros.c,dev_macros.sh}`
- [ ] **Step 1: teste (host)** — parser de `nome | comando | perigoso(0/1)`, 15 por página, 3 páginas; linha malformada é ignorada com aviso; comando perigoso (`poweroff`, `S90panel restart`, `rm -rf`, `docker stop`) **exige confirmação** antes de ir ao pty.
- [ ] **Step 2–4:** implementar o painel (grade 3×5 na altura da gaveta, `⌨ teclado` e página) com os exemplos do mockup no arquivo padrão; `dev_macros.sh`: tocar `Disco` digita `df -h /` e executa; tocar `Desligar` mostra a confirmação e **Cancelar não executa**. **Step 5:** commit.

### Task 11: Preferências na tela de Configurações
**Files:** Modify `tools/ztest/zcfg.c`, `overlay/etc/zterm/zterm.conf`; Test `tools/zkbd/test/dev_cfg.sh`
- [ ] Bloco **TECLADO** no `zcfg`: vibrar ao tocar (liga/desliga), formato dos números (ISO|PT-BR), PIN (trocar). Escreve em `/etc/zterm/zterm.conf`; o terminal relê ao abrir. **Teste:** mudar na tela, abrir o terminal, conferir o efeito. O controle de **som** aparece **travado ("requer áudio")** até a ida ao Android. Commit.

### Task 12: Integração no boot, backup e documentação
**Files:** Modify `docs/05-pendencias.md`, `README.md`, `docs/04-testes.md`, `tools/zkbd/README.md`; atualizar `~/t211-backup/overlay-bin/`
- [ ] Instalar binários, fontes e `/etc/zterm/*` no overlay **e** no aparelho; **reiniciar o aparelho (com o Hil presente)** e conferir: painel sobe, botão TERMINAL abre o PIN, terminal funciona, serviços de boot intactos (`bluetoothd`, `zgate`, `tailscaled`). Atualizar README (tabela "O que já funciona"), pendências e testes; copiar capturas reais para `docs/img/`; commit e push. **Teste final** = roteiro de aceite: digitar um comando com acento (`echo ação`), copiar uma palavra da saída e colar, calcular `(12+3)*4` e enviar, rodar uma macro, sair com `exit`.

---

## Auto-revisão (feita)
- **Cobertura da spec:** layout/tijolos/cores (T3) · camadas e ⇧/Ctrl/Alt/fn (T4) · variantes, fn, repetição, popups (T5) · terminal e teclas→bytes (T6) · PIN e entrada (T7) · seleção/cópia/histórico (T8) · numérico e calculadora ISO/PT-BR (T9) · macros e confirmação de perigosos (T10) · preferências (T11) · fonte ampla (T2) · boot/documentação (T12). **Fora de propósito:** som das teclas (áudio do aparelho ainda não funciona), teclado BT (o teclado do Hil é BLE), emoji colorido, `tmux`, rolagem com PgUp/PgDn além do buffer visível.
- **Consistência de tipos:** `zkey`, `zrect`, `ZS_*`, `ZM_*` definidos uma vez em `zkbd.h` e usados por T4–T10; `zcalc_*` só em T1/T9; `zvar_*` só em T1/T5; `ZS_OPEN_NUMPAD` é acrescentado ao enum em T5 e consumido em T9.
- **Proporção:** só assinaturas, valores da spec e testes; os algoritmos (descida recursiva, gestos, vterm) ficam para quem implementa.
