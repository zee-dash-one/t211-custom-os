#!/usr/bin/env python3
# Gera as linhas "T x y" do roteiro para digitar texto no teclado ABC (camada 0) do aparelho (dev_macros.sh).
# Coordenadas do layout_gen.h. Uso: dev_macros_keys.py CAMINHO_DA_ZKBD TEXTO   (\n = Enter; so minusculas, > / e espaco)
import re
import sys

D = sys.argv[1]
TXT = sys.argv[2]
TECLA = re.compile(r'\{"([^"]+)", "((?:[^"\\]|\\.)*)", (\d), \{(\d+), (\d+), (\d+), (\d+)\}')
teclas = {}
for linha in open(D + "/layout_gen.h", encoding="utf-8"):
    m = TECLA.search(linha)
    if m:
        teclas.setdefault((m.group(1), int(m.group(3))), (int(m.group(4)) + int(m.group(6)) // 2,
                                                          int(m.group(5)) + int(m.group(7)) // 2))
for c in TXT:
    if c == " ":
        ident = "space"
    elif c == "\n":
        ident = "enter"
    elif c.islower() or c in ">/":
        ident = "c_%02x" % ord(c)
    else:
        raise SystemExit("sem tecla no roteiro: %r" % c)
    print("T %d %d" % teclas[(ident, 0)])
