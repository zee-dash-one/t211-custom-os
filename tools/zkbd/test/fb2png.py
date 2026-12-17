#!/usr/bin/env python3
# Converte a captura crua do /dev/fb0 (1024x600, BGRX, stride 4096) em PNG.
# Uso: python3 test/fb2png.py CRU.raw SAIDA.png
import struct, sys, zlib

d = open(sys.argv[1], "rb").read()
W, H = 1024, 600
rows = bytearray()
for y in range(H):
    r = d[y * 4096:y * 4096 + W * 4]
    rows.append(0)
    for x in range(W):
        rows += bytes((r[x * 4 + 2], r[x * 4 + 1], r[x * 4]))


def chunk(t, b):
    return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b) & 0xFFFFFFFF)


with open(sys.argv[2], "wb") as f:
    f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(rows), 6)) + chunk(b"IEND", b""))
