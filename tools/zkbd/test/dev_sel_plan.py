#!/usr/bin/env python3
# Gera o roteiro de shell do aparelho para a selecao/copia (Tarefa 8). Coordenadas das teclas: layout_gen.h.
# Uso: dev_sel_plan.py CAMINHO_DA_ZKBD > roteiro.sh   (dev_sel.sh chama; o PIN entra pela entrada padrao)
# Roda NO aparelho: abre o terminal com o PIN, digita "clear" e "echo tailscale" (saida numa linha so),
# toque longo na palavra, Ctrl+C (copia), Ctrl+V (cola), "echo abc" + Shift+setas + Ctrl+X (recorta). Capturas em /tmp/zsel.
import re
import sys

D = sys.argv[1]
TECLA = re.compile(r'\{"([^"]+)", "((?:[^"\\]|\\.)*)", (\d), \{(\d+), (\d+), (\d+), (\d+)\}')
keys = {}
for linha in open(D + "/layout_gen.h", encoding="utf-8"):
    m = TECLA.search(linha)
    if m:
        keys.setdefault((m.group(1), int(m.group(3))), (int(m.group(4)) + int(m.group(6)) // 2,
                                                        int(m.group(5)) + int(m.group(7)) // 2))
out = []


def tap(x, y):
    out.append("T %d %d" % (x, y))


def key(ident, lay=0):
    tap(*keys[(ident, lay)])


def digita(texto):
    for c in texto:
        if c == " ":
            key("space")
        elif "a" <= c <= "z":
            key("c_%02x" % ord(c))
        elif c in ">/.,;":
            key("c_%02x" % ord(c))
        else:
            raise SystemExit("caractere sem tecla: %r" % c)


out.append("set -u")
out.append("mkdir -p /tmp/zsel; rm -f /tmp/zsel/*.raw")
out.append("T() { ztap \"$1\" \"$2\" >/dev/null; sleep 0.35; }")
out.append("H() { ztap hold \"$1\" \"$2\" \"$3\" >/dev/null; sleep 0.8; }")
out.append("cap() { dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > /tmp/zsel/$1.raw; }")
out.append("read -r PIN")
out.append("sleep 2")
out.append("T 784 42")                       # TERMINAL no painel
out.append("sleep 2")
dig = {"0": (652, 579), "1": (652, 532), "2": (733, 532), "3": (813, 532), "4": (652, 485),
       "5": (733, 485), "6": (813, 485), "7": (652, 438), "8": (733, 438), "9": (813, 438)}
for rep in range(2):                         # criar PIN: digitar e repetir
    out.append("s=$PIN")
    out.append("while [ -n \"$s\" ]; do c=${s%\"${s#?}\"}; case $c in 0) T 652 579;; 1) T 652 532;; 2) T 733 532;; 3) T 813 532;; 4) T 652 485;; 5) T 733 485;; 6) T 813 485;; 7) T 652 438;; 8) T 733 438;; 9) T 813 438;; esac; s=${s#?}; done")
    out.append("T 974 485")
    out.append("sleep 1")
out.append("sleep 2")
out.append("echo ABRIU=$(ps | grep -c ' /usr/bin/zterm$')")
out.append("cap t0")
# meio da linha: 'xyz' (colunas 7..9 do prompt '# ') recortada com a selecao; o cursor vai ao fim e apaga 3
digita("clear"); key("enter"); out.append("sleep 1")
digita("echo xyz abc > /tmp/zsel/cut"); out.append("sleep 0.5")
out.append("cap meio_antes")
out.append("H 76 9 600")                                    # toque longo em 'xyz' (linha 0)
key("ctrl"); key("c_78"); out.append("sleep 0.8")          # Ctrl+X no meio da linha
out.append("cap meio_recortou")
key("enter"); out.append("sleep 1.5")                      # roda: 'echo  abc > ...' grava 'abc'
out.append("echo MEIO=$(cat /tmp/zsel/cut 2>/dev/null)")
digita("clear"); key("enter"); out.append("sleep 1")
digita("echo tailscale"); key("enter"); out.append("sleep 1.5")
out.append("cap t1")
out.append("H 500 47 600")                                  # toque longo depois do fim do prompt (linha 2): so Colar e Selecionar tudo
out.append("cap pt_bar")
out.append("T 500 300")                                    # toque curto fora: some a barra
out.append("sleep 0.5")
H_X, H_Y = 36, 33                            # palavra 'tailscale' (linha 1, colunas 0..8)
out.append("H %d %d 600" % (H_X, H_Y))
out.append("cap sel_palavra")
# alca do fim (81,45) arrastada para a linha de baixo (linha 3): copia 'tailscale', '#' e linha vazia
out.append("ztap drag 81 45 40 76 600 >/dev/null; sleep 0.8")
out.append("cap sel_arrasto")
key("ctrl"); key("c_63"); out.append("sleep 0.8")          # Ctrl+C: copia o arrasto
out.append("echo CLIP_ARRASTO=$(head -c 16 /var/lib/zterm/clip 2>/dev/null | tr '\\n' '|')")
out.append("H %d %d 600" % (H_X, H_Y))                     # seleciona de novo a palavra
key("ctrl"); key("c_63"); out.append("sleep 0.8")          # Ctrl+C: copia so 'tailscale' (vira o topo)
out.append("echo CLIP=$(sed -n 2p /var/lib/zterm/clip 2>/dev/null)")
out.append("echo CLIP_MODO=$(ls -l /var/lib/zterm/clip 2>/dev/null | cut -c1-10)")
out.append("cap copiou")
out.append("sleep 0.1")
out.append("cap copiou_rapido")
key("ctrl"); key("c_76"); out.append("sleep 0.8")          # Ctrl+V: cola o topo no prompt
out.append("cap colou")
key("ctrl"); key("c_63"); out.append("sleep 0.8")          # Ctrl+C sem selecao: ^C no shell
digita("echo abc"); out.append("sleep 0.5")
for _ in range(3):
    key("shift"); key("left"); out.append("sleep 0.4")
out.append("cap sel_abc")
key("ctrl"); key("c_78"); out.append("sleep 1")             # Ctrl+X: recorta 'abc' da linha de comando
out.append("cap recortou")
key("hist"); out.append("sleep 0.8")                        # historico de copias (botao da gaveta)
out.append("cap painel")
tap(200, 84 + 20)                                          # item 0 (o topo): cola no prompt
out.append("sleep 0.8")
out.append("cap painel_colou")
key("ctrl"); key("c_63"); out.append("sleep 0.8")          # ^C: cancela a linha
digita("exit"); key("enter"); out.append("sleep 5")
out.append("P=$(cat /var/run/panel.pid 2>/dev/null); kill -0 \"$P\" 2>/dev/null && echo PAINEL_APOS_EXIT=1 || echo PAINEL_APOS_EXIT=0")
out.append("echo FIM_ZTERM=$(ps | grep -c '[z]term$' || true) WRAP=$(ps | grep -c '[z]term-run' || true)")
print("\n".join(out))
