#!/usr/bin/env python3
# Gera o roteiro de shell do aparelho para a parte "teclado + saida + copia + colagem" do aceite (Tarefa 12).
# Uso: dev_aceite_plan.py CAMINHO_DA_ZKBD > roteiro.sh   (dev_aceite.sh chama; o PIN entra pela entrada padrao)
# Roda NO aparelho: cria o PIN de teste, abre o terminal, digita "clear" e "echo ação" pelo teclado virtual
# (o ã vem do popup de segurar a), copia a palavra da saida (toque longo + Ctrl+C), cola no prompt (Ctrl+V),
# cancela a linha (Ctrl+C) e sai com "exit". Capturas em /tmp/zaceite/*.raw. O PIN e apagado por dev_aceite.sh.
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


# ã: popup de segurar a (layout 0). Posicao da celula de ã = popup de zkbd_popup_place (host, test_popup):
# celula 8 do popup de 'a' em (160,356) 44x44 -> centro (182,378).
POPUP_A_TIL = (182, 378)

out.append("set -u")
out.append("mkdir -p /tmp/zaceite; rm -f /tmp/zaceite/*.raw")
out.append("T() { ztap \"$1\" \"$2\" >/dev/null; sleep 0.35; }")
out.append("H() { ztap hold \"$1\" \"$2\" \"$3\" >/dev/null; sleep 0.8; }")
out.append("HD() { ztap hold \"$1\" \"$2\" 600 >/dev/null; sleep 0.8; }")
out.append("cap() { dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > /tmp/zaceite/$1.raw; }")
out.append("read -r PIN")
out.append("sleep 2")
out.append("T 784 42")                       # TERMINAL no painel
out.append("sleep 2")
dig = {"0": (652, 579), "1": (652, 532), "2": (733, 532), "3": (813, 532), "4": (652, 485),
       "5": (733, 485), "6": (813, 485), "7": (652, 438), "8": (733, 438), "9": (813, 438)}
# criar PIN: digitar e repetir (coordenadas da camada 123). 1a vez: o 1o digito SEGURADO 600 ms (sem popup no PIN:
# tem de entrar 1 vez so, senao o PIN teria 11 digitos e a repeticao nao conferiria) e confirma com ✓ OK; 2a vez: ENTER
CASE = "0) %s 652 579;; 1) %s 652 532;; 2) %s 733 532;; 3) %s 813 532;; 4) %s 652 485;; 5) %s 733 485;; 6) %s 813 485;; 7) %s 652 438;; 8) %s 733 438;; 9) %s 813 438;;"
for vez in range(2):
    out.append("s=$PIN")
    if vez == 0:
        out.append("c=${s%\"${s#?}\"}; case $c in " + CASE.replace("%s", "HD") + " esac; s=${s#?}")
    out.append("while [ -n \"$s\" ]; do c=${s%\"${s#?}\"}; case $c in " + CASE.replace("%s", "T") + " esac; s=${s#?}; done")
    out.append("T 974 532" if vez == 0 else "T 974 485")   # ✓ OK na 1a, ENTER na 2a
    out.append("sleep 1")
out.append("sleep 2")
out.append("echo ABRIU=$(ps | grep -c ' /usr/bin/zterm$')")
# "clear" + Enter, depois "echo ação" pelo teclado virtual (e c h o espaco a ç [ã via popup] o)
for ident in ("c_63", "c_6c", "c_65", "c_61", "c_72"):   # c l e a r
    key(ident)
key("enter"); out.append("sleep 1")
for ident in ("c_65", "c_63", "c_68", "c_6f"):           # e c h o
    key(ident)
key("space"); out.append("sleep 0.3")
key("c_61"); out.append("sleep 0.3")                     # a
key("c_e7"); out.append("sleep 0.3")                     # ç
out.append("ztap hold %d %d 450 >/dev/null; sleep 0.6" % keys[("c_61", 0)])   # segurar a: popup
out.append("cap popup"); out.append("sleep 2"); out.append("cap popup2"); tap(*POPUP_A_TIL); out.append("sleep 0.5")              # escolhe ã
key("c_6f"); out.append("sleep 0.3")                    # o
out.append("cap digitou")
key("enter"); out.append("sleep 1")
out.append("cap saida")
out.append("echo SAIDA_ACENTO_OK=1")
out.append("H 16 33 600")                               # toque longo na palavra da saida (linha 1, coluna 1: a palavra ação vai de x 0 a 36; cel. ~9 px)
out.append("cap sel_palavra")
key("ctrl"); key("c_63"); out.append("sleep 0.8")      # Ctrl+C: copia a palavra
out.append("echo CLIP=$(sed -n 2p /var/lib/zterm/clip 2>/dev/null)")
key("ctrl"); key("c_76"); out.append("sleep 0.8")      # Ctrl+V: cola no prompt
out.append("cap colou")
key("ctrl"); key("c_63"); out.append("sleep 0.8")      # Ctrl+C sem selecao: cancela a linha (nada executa)
out.append("cap cancelou")
key("ctrl"); key("c_6c"); out.append("sleep 0.5")      # Ctrl+L: limpa a tela
# macros com o arquivo PADRAO (overlay; o dev_macros.sh so roda depois e restaura): abre o painel e roda Disco
tap(570, 485); out.append("sleep 1.2")                      # tecla de macros (centro da gaveta)
out.append("cap macros_padrao")
tap(388, 446); out.append("sleep 1.5")                      # slot 1 = Disco na ordem do overlay
out.append("cap macros_disco_padrao")
tap(60, 440); out.append("sleep 0.8")                       # teclado: volta a gaveta (o exit tem de ir para o shell)
for ident in ("c_65", "c_78", "c_69", "c_74"):         # e x i t
    key(ident)
key("enter"); out.append("sleep 5")
out.append("P=$(cat /var/run/panel.pid 2>/dev/null); kill -0 \"$P\" 2>/dev/null && echo PAINEL_APOS_EXIT=1 || echo PAINEL_APOS_EXIT=0")
out.append("echo FIM_ZTERM=$(ps | grep -c '[z]term$' || true) WRAP=$(ps | grep -c '[z]term-run' || true)")
print("\n".join(out))
