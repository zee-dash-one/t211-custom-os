#!/usr/bin/env python3
# Gera o roteiro do aparelho para a trava por inatividade (Ruling 38) com travar_min=1. Uso: dev_trava_plan.py ZKBD
# (dev_trava.sh chama; o PIN entra pela entrada padrao do roteiro, nunca em argv). Roda NO aparelho:
#  1. abre o terminal criando o PIN de teste (1o digito SEGURADO 600 ms; confirma com OK, nao ENTER)
#  2. "cd" e "sh zt": deixa (sleep 75; seq 1 30000; touch lido) em fundo e cat > /tmp/ztrava/in em primeiro plano
#  3. 60 s sem toque: travou. A saida do seq e lida (lido aparece; sem leitura o seq bloquearia) e nada e
#     desenhado (tela antes = tela depois); digitos + ENTER + OK na trava nao chegam ao cat; mesmo shell
#  4. PIN certo destrava: "x" + ENTER chega ao cat (in = "x"); Ctrl+D encerra o cat
#  5. trava de novo; ESC na trava: zterm e shell saem, painel volta
#  6. abre de novo (PIN pedido), trava, PIN apagado na trava: o terminal fecha e nenhum PIN novo e criado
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


def tap(ident, lay):
    out.append("T %d %d" % keys[(ident, lay)])


DIG = {str(d): keys[("c_3%d" % d, 1)] for d in range(10)}
CASE = " ".join("%s) T %d %d;;" % (d, x, y) for d, (x, y) in sorted(DIG.items()))
CASE_H = " ".join("%s) H %d %d;;" % (d, x, y) for d, (x, y) in sorted(DIG.items()))

out.append("set -u")
out.append("mkdir -p /tmp/ztrava; rm -f /tmp/ztrava/*")
out.append("T() { ztap \"$1\" \"$2\" >/dev/null; sleep 0.35; }")
out.append("H() { ztap hold \"$1\" \"$2\" 600 >/dev/null; sleep 0.5; }")
out.append("cap() { dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > /tmp/ztrava/$1.raw; }")
out.append("shpid() { Z=$(pidof zterm); [ -n \"$Z\" ] || return 0; for d in /proc/[0-9]*; do set -- $(cat $d/stat 2>/dev/null); [ \"${4:-}\" = \"$Z\" ] && echo $1; done | head -1; }")
out.append("vivo() { [ -n \"$1\" ] && kill -0 \"$1\" 2>/dev/null && echo 1 || echo 0; }")
# digita o PIN; com 'segura' o primeiro digito e segurado 600 ms (tela do PIN sem popup: tem de digitar 1 vez)
out.append('digita() { s=$PIN; if [ "${1:-}" = segura ]; then c=${s%"${s#?}"}; case $c in ' + CASE_H + ' esac; s=${s#?}; fi; '
           'while [ -n "$s" ]; do c=${s%"${s#?}"}; case $c in ' + CASE + ' esac; s=${s#?}; done; }')
OK1 = "T %d %d" % keys[("ok", 1)]
out.append("read -r PIN")
out.append("printf '%s\\n' '(sleep 75; seq 1 30000; touch /tmp/ztrava/lido) &' 'exec cat > /tmp/ztrava/in' > /root/zt")
out.append(": > /tmp/ztrava/in")
out.append("LOG0=$(grep -c 'trava: PIN apagado' /var/log/zterm.log 2>/dev/null || true)")
out.append("sleep 2")
out.append("T 784 42")                                   # TERMINAL no painel
out.append("sleep 2")
out.append("digita segura; " + OK1 + "; sleep 1")        # criar: 1o digito segurado, confirma com OK
out.append("digita segura; " + OK1 + "; sleep 3")        # repetir
out.append("echo ABRIU=$(pidof zterm >/dev/null && echo 1 || echo 0)")
out.append("SH1=$(shpid); echo SH1_VIVO=$(vivo \"$SH1\")")
for ident in ("c_63", "c_64"):                         # cd
    tap(ident, 0)
tap("enter", 0); out.append("sleep 1")
for ident in ("c_73", "c_68"):                         # sh zt
    tap(ident, 0)
tap("space", 0)
for ident in ("c_7a", "c_74"):
    tap(ident, 0)
tap("enter", 0)
out.append("T0=$(date +%s); sleep 3")
out.append("CATP=$(pidof cat | awk '{print $1}'); echo CAT_VIVO=$(vivo \"$CATP\")")
out.append("cap aberto")
out.append("while [ $(( $(date +%s) - T0 )) -lt 64 ]; do sleep 1; done")
out.append("cap travado_a")
out.append("echo TRAVOU_ZTERM=$(pidof zterm >/dev/null && echo 1 || echo 0)")
out.append("i=0; while [ ! -e /tmp/ztrava/lido ] && [ $i -lt 40 ]; do sleep 1; i=$((i+1)); done")
out.append("echo LIDO=$([ -e /tmp/ztrava/lido ] && echo 1 || echo 0) LIDO_S=$(( $(date +%s) - T0 ))")
out.append("sleep 2; cap travado_b")
out.append("cmp -s /tmp/ztrava/travado_a.raw /tmp/ztrava/travado_b.raw && echo TELA_IGUAL=1 || echo TELA_IGUAL=0")
out.append("cmp -s /tmp/ztrava/aberto.raw /tmp/ztrava/travado_a.raw && echo TELA_MUDOU=0 || echo TELA_MUDOU=1")
out.append("SH2=$(shpid); [ -n \"$SH1\" ] && [ \"$SH1\" = \"$SH2\" ] && echo MESMO_SHELL=1 || echo MESMO_SHELL=0")
# na trava: 1 2 3 ENTER OK (curto demais: nao conta erro) -> nada pode chegar ao cat
out.append("T %d %d; T %d %d; T %d %d" % (DIG["1"] + DIG["2"] + DIG["3"]))
tap("enter", 1)
out.append(OK1 + "; sleep 1")
out.append("echo IN_TRAVADO=$(wc -c < /tmp/ztrava/in)")
out.append("cap travado_teclas")
out.append("digita; " + OK1 + "; sleep 3")                # PIN certo: destrava
out.append("cap destravado")
tap("c_78", 0)                                           # x ENTER: agora chega ao cat
tap("enter", 0)
out.append("sleep 1")
out.append("echo IN_DEPOIS=$(cat /tmp/ztrava/in)")
tap("ctrl", 0)                                           # Ctrl+D: fim do cat
tap("c_64", 0)
out.append("sleep 1; echo CAT_FIM=$(vivo \"$CATP\")")
# fase 2: trava de novo e ESC na trava = sair do terminal
out.append("T1=$(date +%s); while [ $(( $(date +%s) - T1 )) -lt 64 ]; do sleep 1; done")
out.append("cap travado2")
out.append("T %d %d; sleep 7" % keys[("esc", 1)])
out.append("P=$(cat /var/run/panel.pid 2>/dev/null)")
out.append("echo ESC_ZTERM=$(pidof zterm >/dev/null && echo 1 || echo 0) ESC_SH=$(vivo \"$SH1\") ESC_PAINEL=$(vivo \"$P\")")
# fase 3: PIN apagado com a tela travada: fecha e nao cria PIN
out.append("T 784 42; sleep 2")
out.append("digita; " + OK1 + "; sleep 3")
out.append("echo ABRIU3=$(pidof zterm >/dev/null && echo 1 || echo 0)")
out.append("SH3=$(shpid); echo SH3_VIVO=$(vivo \"$SH3\")")
out.append("T3=$(date +%s); while [ $(( $(date +%s) - T3 )) -lt 64 ]; do sleep 1; done")
out.append("cap travado3")
out.append("rm -f /etc/zterm/pin")
out.append("digita; " + OK1 + "; sleep 8")
out.append("P=$(cat /var/run/panel.pid 2>/dev/null)")
out.append("echo APAGADO_ZTERM=$(pidof zterm >/dev/null && echo 1 || echo 0) APAGADO_SH=$(vivo \"$SH3\") APAGADO_PIN=$([ -e /etc/zterm/pin ] && echo 1 || echo 0) APAGADO_PAINEL=$(vivo \"$P\")")
out.append("LOG1=$(grep -c 'trava: PIN apagado' /var/log/zterm.log 2>/dev/null || true); echo APAGADO_LOG=$(( LOG1 - LOG0 ))")
out.append("echo steps: fim")
print("\n".join(out))
