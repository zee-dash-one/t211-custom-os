#!/usr/bin/env python3
# Gera o roteiro de shell (para o aparelho, via ssh sh -s) do teste do terminal (Tarefa 6).
# As coordenadas de cada tecla vem do layout gerado (layout_gen.h): centro da tecla, na camada certa.
# Uso: dev_term_plan.py CAMINHO_DA_ZKBD [full|vi12] > roteiro.sh
#   full: roteiro completo (dev_term.sh).   vi12: 12 aberturas de vi com :q (dev_term.sh vi12).
# Tempo entre toques: GAP segundos (padrao 0,25; mesma base de tempo do ztap e do redesenho).
import os
import re
import sys

D = sys.argv[1]
MODO = sys.argv[2] if len(sys.argv) > 2 else "full"
GAP = os.environ.get("ZT_GAP", "0.25")
TECLA = re.compile(r'\{"([^"]+)", "((?:[^"\\]|\\.)*)", (\d), \{(\d+), (\d+), (\d+), (\d+)\}')
keys = {}
for linha in open(D + "/layout_gen.h", encoding="utf-8"):
    m = TECLA.search(linha)
    if m:
        ident, layer = m.group(1), int(m.group(3))
        x, y, w, h = (int(m.group(i)) for i in (4, 5, 6, 7))
        keys.setdefault((ident, layer), (x + w // 2, y + h // 2))

out = []
layer = [0]


def tap(x, y):
    out.append("T %d %d" % (x, y))


def key(ident, lay):
    if (ident, lay) not in keys:
        raise SystemExit("tecla sem posicao: %s/%d" % (ident, lay))
    tap(*keys[(ident, lay)])


def to_layer(alvo):
    if layer[0] == alvo:
        return
    key("seg_123" if alvo == 1 else "seg_abc", layer[0])
    layer[0] = alvo


def char(c):
    if "a" <= c <= "z":
        to_layer(0)
        key("c_%02x" % ord(c), 0)
    elif c == " ":
        to_layer(0)
        key("space", 0)
    elif c == ";":
        to_layer(0); key("c_3b", 0)
    elif c == ">":
        to_layer(0); key("c_3e", 0)
    elif c == "/":
        to_layer(0); key("c_2f", 0)
    elif c == "-":
        to_layer(1); key("c_2d", 1)
    elif c == ":":
        to_layer(1); key("c_3a", 1)
    else:
        raise SystemExit("caractere sem tecla no roteiro: %r" % c)


def digita(texto):
    for c in texto:
        char(c)


def enter():
    key("enter", layer[0])


def segura(x, y, ms):
    out.append("H %d %d %d" % (x, y, ms))


def espera(s):
    out.append("sleep %s" % s)


def shot(nome):
    out.append("dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > /tmp/zterm/%s.raw" % nome)


def eco(rotulo, comando):
    out.append("echo %s=%s" % (rotulo, comando))


def cabecalho(com_big):
    out.append("trap 'exit 1' INT TERM HUP")
    out.append("T() { ztap \"$1\" \"$2\" >/dev/null; sleep %s; }" % GAP)
    out.append("H() { ztap hold \"$1\" \"$2\" \"$3\" >/dev/null; sleep 0.3; }")
    out.append("P=")
    out.append("trap 'kill $P 2>/dev/null; i=0; while kill -0 $P 2>/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done; kill -9 $P 2>/dev/null; wait $P 2>/dev/null; /etc/init.d/S90panel start' EXIT")
    out.append("/etc/init.d/S90panel stop")
    out.append("mkdir -p /tmp/zterm; rm -f /tmp/ztok /tmp/ztvi /tmp/ztbig /tmp/zterm/*.raw")
    if com_big:
        out.append("seq 1 200000 > /tmp/zterm/big")
    out.append("printf '\\377\\376\\303(\\n\\364\\217\\277\\277\\n' > /tmp/ztbad")
    out.append("printf '\\344\\270\\255\\n\\357\\274\\241\\n' > /tmp/ztwide")
    out.append("/tmp/zterm/zterm --seconds 240 --nograb --trace 2>/tmp/zterm/err.log &")
    out.append("P=$!")
    espera(2)


def vi_passo(i):
    """abre vi, manda :q, mede; se o vi ficou, reenvia ESC :q (diagnostico) e marca. Traz o trace do passo."""
    out.append("VI_L0=$(wc -l < /tmp/zterm/err.log)")
    digita("vi /tmp/ztvi"); enter(); espera(1.5)
    eco("VI_OPEN%s" % i, "$(pidof vi || true)")
    shot("vi%s" % i)
    digita(":q"); espera(0.4); shot("vi_q%s" % i if i else "vi_q"); enter(); espera(1.2)
    out.append("if pidof vi >/dev/null 2>&1; then echo VI_RETRY%s=1; fi" % i)
    out.append("if pidof vi >/dev/null 2>&1; then")
    key("esc", 0); digita(":q"); enter(); espera(1.2)
    out.append("fi")
    eco("VI_AFTER%s" % i, "$(pidof vi || true)")
    out.append("echo VI_TRACE%s_BEGIN; tail -n +$((VI_L0+1)) /tmp/zterm/err.log; echo VI_TRACE%s_END" % (i, i))


if MODO == "vi12":
    cabecalho(False)
    for n in range(1, 13):
        vi_passo(str(n))
    out.append("echo FIM")
    print("\n".join(out))
    sys.exit(0)

cabecalho(True)
# 1) oi e a versao do kernel
digita("echo oi; uname -r"); enter(); espera(1.2); shot("oi")
# 2) marcador por arquivo (sem depender de ler a tela)
digita("echo ok > /tmp/ztok"); enter(); espera(0.8)
# 3) ls com cor na raiz; popup da tecla e (segurar) e fechar por toque fora
digita("ls --color /"); enter(); espera(1.2); shot("ls")
segura(*keys[("c_65", 0)], 450); espera(0.6); shot("pop")
tap(900, 120); espera(0.8); shot("pop_fechado")
# 4) vi: abre, :q; o trace de teclas do passo sai sempre (VI_TRACE)
vi_passo("")
# 5) UTF-8 ruim e U+10FFFF; caractere largo (U+4E2D) e fullwidth (U+FF21): o app tem de continuar vivo
digita("cat /tmp/ztbad"); enter(); espera(1.2)
shot("bad")
eco("ALIVE_BAD", "$(kill -0 $P 2>/dev/null && echo 1 || echo 0)")
digita("cat /tmp/ztwide"); enter(); espera(1.2)
shot("wide")
# 5b) alca: esconde a gaveta (terminal com 600 px), aba de baixo mostra de novo
out.append("T 512 405"); espera(0.8); shot("oculta")
out.append("T 512 596"); espera(0.8)
# 5c) saida grande (200 mil linhas) com toque no meio: a gaveta tem de esconder enquanto o texto corre
digita("cat /tmp/zterm/big; echo fim > /tmp/ztbig"); enter()
out.append("T 512 405")
espera(0.4)
eco("FLOOD_EARLY", "$([ -f /tmp/ztbig ] && echo 1 || echo 0)")
shot("flood")
out.append("t0=$(cut -d' ' -f1 /proc/uptime); n=0; while [ ! -f /tmp/ztbig ] && [ $n -lt 480 ]; do sleep 0.5; n=$((n+1)); done; t1=$(cut -d' ' -f1 /proc/uptime)")
out.append('echo FLOOD_SECS=$(echo $t0 $t1 | awk \'{printf "%.1f", $2-$1}\')')
eco("BIG", "$(cat /tmp/ztbig 2>/dev/null || true)")
out.append("T 512 596"); espera(1.0); shot("mostra")
# 6) exit: o shell sai, o zterm sai limpo e o painel volta (trap EXIT)
digita("exit"); enter(); espera(2)
out.append("wait $P; echo RC_ZTERM=$?")
out.append("echo ZUMBIS=$(for p in /proc/[0-9]*; do awk '$3==\"Z\"' $p/stat 2>/dev/null; done | wc -l)")
out.append("echo FIM")
print("\n".join(out))
