#!/usr/bin/env python3
# Gera o fundo da tela de abertura (logo Z-Watcher centralizado no preto)
# no formato do framebuffer (1024x600 BGRX) + um PNG de previa (com 3 pontinhos)
# pra conferir. Decodificador PNG puro (sem PIL).
import sys, struct, zlib, os
HERE=os.path.dirname(os.path.abspath(__file__))

LOGO = os.path.join(HERE, "logo.png")
OUTRAW = os.path.join(HERE, "splash_base.raw")
OUTPNG = os.path.join(HERE, "splash_preview.png")
SW, SH = 1024, 600          # tela
LOGO_H = 360                # altura alvo do logo
DOTS_Y = 548               # centro y dos pontinhos
DOTR = 11                  # raio do pontinho
DOT_GAP = 46               # espaco entre centros
DOT_RGB = (170, 110, 235)  # roxo neon

def decode_png_rgba(path):
    d = open(path, "rb").read()
    assert d[:8] == b"\x89PNG\r\n\x1a\n"
    pos = 8; w = h = bd = ct = None; idat = b""
    while pos < len(d):
        ln = struct.unpack(">I", d[pos:pos+4])[0]; typ = d[pos+4:pos+8]
        data = d[pos+8:pos+8+ln]; pos += 12 + ln
        if typ == b"IHDR":
            w, h, bd, ct = struct.unpack(">IIBB", data[:10])
        elif typ == b"IDAT":
            idat += data
        elif typ == b"IEND":
            break
    assert bd == 8 and ct == 6, f"esperado RGBA8, veio bd={bd} ct={ct}"
    raw = zlib.decompress(idat)
    stride = w * 4
    out = bytearray(w * h * 4)
    prev = bytearray(stride)
    p = 0
    for y in range(h):
        ft = raw[p]; p += 1
        line = bytearray(raw[p:p+stride]); p += stride
        if ft == 1:      # Sub
            for i in range(4, stride): line[i] = (line[i] + line[i-4]) & 255
        elif ft == 2:    # Up
            for i in range(stride): line[i] = (line[i] + prev[i]) & 255
        elif ft == 3:    # Average
            for i in range(stride):
                a = line[i-4] if i >= 4 else 0
                line[i] = (line[i] + ((a + prev[i]) >> 1)) & 255
        elif ft == 4:    # Paeth
            for i in range(stride):
                a = line[i-4] if i >= 4 else 0
                b = prev[i]; c = prev[i-4] if i >= 4 else 0
                pp = a + b - c
                pa = abs(pp-a); pb = abs(pp-b); pc = abs(pp-c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        out[y*stride:(y+1)*stride] = line
        prev = line
    return w, h, out

def main():
    w, h, px = decode_png_rgba(LOGO)
    tw = int(LOGO_H * w / h); th = LOGO_H
    # downscale por acumulacao (area), compondo sobre preto (rgb*a/255)
    accR = [0.0]*(tw*th); accG = [0.0]*(tw*th); accB = [0.0]*(tw*th); cnt = [0]*(tw*th)
    for sy in range(h):
        ty = sy * th // h
        base = sy*w*4; tbase = ty*tw
        for sx in range(w):
            o = base + sx*4
            a = px[o+3]
            tx = sx * tw // w
            k = tbase + tx
            accR[k] += px[o]*a/255.0; accG[k] += px[o+1]*a/255.0; accB[k] += px[o+2]*a/255.0
            cnt[k] += 1
    # buffer da tela em BGRX, fundo preto
    buf = bytearray(SW*SH*4)
    ox = (SW - tw)//2; oy = max(0, (DOTS_Y - DOTR - 24) - th)  # logo acima dos pontos
    if oy < 8: oy = 8
    for ty in range(th):
        for tx in range(tw):
            k = ty*tw+tx; c = cnt[k]
            if not c: continue
            r = int(accR[k]/c); g = int(accG[k]/c); b = int(accB[k]/c)
            X = ox+tx; Y = oy+ty
            if 0 <= X < SW and 0 <= Y < SH:
                d = (Y*SW + X)*4
                buf[d] = b; buf[d+1] = g; buf[d+2] = r; buf[d+3] = 0
    open(OUTRAW, "wb").write(buf)

    # previa PNG (com 3 pontinhos de exemplo) em RGB
    prev = bytearray(buf)  # copia
    def dot(cx, cy):
        r2 = DOTR*DOTR
        for yy in range(cy-DOTR, cy+DOTR+1):
            for xx in range(cx-DOTR, cx+DOTR+1):
                if (xx-cx)**2+(yy-cy)**2 <= r2 and 0<=xx<SW and 0<=yy<SH:
                    d=(yy*SW+xx)*4; prev[d]=DOT_RGB[2]; prev[d+1]=DOT_RGB[1]; prev[d+2]=DOT_RGB[0]
    cx0 = SW//2
    for i in (-1,0,1): dot(cx0 + i*DOT_GAP, DOTS_Y)
    # BGRX -> PNG RGB
    out = bytearray()
    for y in range(SH):
        out.append(0)
        row = prev[y*SW*4:(y+1)*SW*4]
        for x in range(SW):
            o=x*4; out.append(row[o+2]); out.append(row[o+1]); out.append(row[o])
    def chunk(t,dd): c=struct.pack(">I",len(dd))+t+dd; return c+struct.pack(">I",zlib.crc32(t+dd)&0xffffffff)
    png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack(">IIBBBBB",SW,SH,8,2,0,0,0))
    png+=chunk(b'IDAT',zlib.compress(bytes(out),6))+chunk(b'IEND',b'')
    open(OUTPNG,"wb").write(png)
    print(f"logo src {w}x{h} -> {tw}x{th}, ox={ox} oy={oy}; base.raw e preview.png prontos")

main()
