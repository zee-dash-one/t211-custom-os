#!/usr/bin/env python3
# Checagem de glifos: todo caractere nao-ASCII do mockup e de data/variants.conf tem de ter
# glifo na cadeia de fontes do zfont (a mesma do aparelho, testada pelo build/glyph_has).
# Uso: python3 tools/zkbd/test/glyph_check.py  -> "N/N cobertos"; sai 1 se faltar algum.
# Grava build/glyphs.txt (um caractere por linha) para test/dev_glyphs.sh.
import os, subprocess, sys, unicodedata

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = os.path.abspath(os.path.join(ROOT, "..", ".."))
MOCK = os.path.join(REPO, "docs", "design", "dashboard-mock", "index.html")
VARS = os.path.join(ROOT, "data", "variants.conf")
FONTES = [
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuMathTeXGyre.ttf",
]
# Nao e glifo: espacos, controle, marcas e joiners (nao ha nenhum no mockup/variantes hoje).
IGNORAR = {"Zs", "Zl", "Zp", "Cc", "Cf", "Mn", "Me"}


def coletar(caminho, so_linhas_validas=False):
    cs = set()
    with open(caminho, encoding="utf-8") as f:
        for linha in f:
            if so_linhas_validas and linha.lstrip().startswith("//"):
                continue
            for c in linha:
                if ord(c) > 127 and ord(c) <= 0xFFFF and unicodedata.category(c) not in IGNORAR:
                    cs.add(c)
    return cs


def main():
    usados = coletar(MOCK) | coletar(VARS, so_linhas_validas=True)
    ordem = sorted(usados, key=ord)
    subprocess.run(["make", "-s", "-C", ROOT, "build/glyph_has"], check=True)
    entrada = "\n".join(ordem) + "\n"
    r = subprocess.run([os.path.join(ROOT, "build", "glyph_has")] + FONTES,
                       input=entrada, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stderr)
        return 1
    tem = {}
    for linha in r.stdout.splitlines():
        hexcp, ok = linha.split()
        tem[int(hexcp[2:], 16)] = ok == "1"
    faltam = [c for c in ordem if not tem.get(ord(c))]
    for c in faltam:
        print("SEM GLIFO: U+%04X %s" % (ord(c), c))
    bons = [c for c in ordem if tem.get(ord(c))]
    os.makedirs(os.path.join(ROOT, "build"), exist_ok=True)
    with open(os.path.join(ROOT, "build", "glyphs.txt"), "w", encoding="utf-8") as f:
        f.write("".join(c + "\n" for c in bons))
    print("%d/%d cobertos" % (len(bons), len(ordem)))
    return 1 if faltam else 0


if __name__ == "__main__":
    sys.exit(main())
