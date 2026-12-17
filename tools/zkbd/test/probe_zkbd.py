#!/usr/bin/env python3
"""Confere 5 pixels da captura ABC (fb BGRX, stride 4096) contra as cores do Global Constraints.
Uso: probe_zkbd.py ARQUIVO.raw. Sai com 1 se algum pixel fugir de +-6 por canal."""
import sys

PONTOS = [  # (nome, x, y, rgb esperado)
    ("fundo da gaveta", 5, 440, (0x10, 0x11, 0x19)),
    ("tecla principal q", 117, 438, (0x15, 0x16, 0x20)),
    ("tecla de comando Esc", 20, 438, (0x0d, 0x0e, 0x15)),
    ("tecla vermelha bksp (alfa .16)", 928, 438, (48, 23, 27)),
    ("tecla OK roxa", 928, 532, (0xb6, 0xa4, 0xec)),
]
STRIDE, TOL = 4096, 6

with open(sys.argv[1], "rb") as f:
    fb = f.read()
falhas = 0
for nome, x, y, esp in PONTOS:
    o = y * STRIDE + x * 4
    b, g, r = fb[o], fb[o + 1], fb[o + 2]
    got = (r, g, b)
    ok = all(abs(got[i] - esp[i]) <= TOL for i in range(3))
    falhas += not ok
    print("%-32s (%4d,%3d) got #%02x%02x%02x want #%02x%02x%02x %s" % (
        nome, x, y, r, g, b, esp[0], esp[1], esp[2], "OK" if ok else "FALHA"))
sys.exit(1 if falhas else 0)
