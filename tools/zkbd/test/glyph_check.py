# Checagem de glifos: todo caractere nao-ASCII do mockup e de data/variants.conf tem de ter
# glifo na cadeia de fontes do zfont (a mesma do aparelho, testada pelo build/glyph_has).
# Icones (ICONES) sao desenhados em vetor pelo Task 3 e ficam de fora da checagem de fonte,
# mas sao listados na saida. Qualquer outro caractere fora da cadeia, acima de U+FFFF,
# ou de categoria Zs/Cc/Cf/Mn/Me/... faz o script falhar.
# Uso: python3 tools/zkbd/test/glyph_check.py            -> "N/N cobertos"; sai 1 se faltar algo
#      python3 tools/zkbd/test/glyph_check.py --selftest -> prova que casos ruins reprovam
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
# Icones desenhados em vetor (Task 3), e so eles: qualquer outro caractere sem glifo reprova.
ICONES = {0x1F3A4: "microfone", 0x1F50B: "bateria", 0x1F321: "termometro", 0x1F4CB: "prancheta"}
# Categorias que nao podem chegar aqui (espaco, controle, marca combinante, joiner, seletor).
PROIBIDAS = {"Zs", "Zl", "Zp", "Cc", "Cf", "Mn", "Me", "Mc"}


def coletar(caminho, so_linhas_validas=False):
    cs = set()
    with open(caminho, encoding="utf-8") as f:
        for linha in f:
            if so_linhas_validas and linha.lstrip().startswith("//"):
                continue
            for c in linha:
                if ord(c) > 127:
                    cs.add(c)
    return cs


def analisar(usados):
    """Devolve (fonte_ok, fonte_falta, icones, erros) para um conjunto de caracteres."""
    erros, icones, para_fonte = [], [], []
    for c in sorted(usados, key=ord):
        cp = ord(c)
        if cp in ICONES:
            icones.append(c)
        elif cp > 0xFFFF:
            erros.append("acima de U+FFFF e fora da lista de icones: U+%04X" % cp)
        elif unicodedata.category(c) in PROIBIDAS:
            erros.append("categoria %s sem glifo proprio: U+%04X" % (unicodedata.category(c), cp))
        else:
            para_fonte.append(c)
    if not para_fonte and not erros:
        erros.append("nenhum caractere para checar")
    if erros:
        return [], [], icones, erros
    subprocess.run(["make", "-s", "-C", ROOT, "build/glyph_has"], check=True)
    entrada = "".join(c + "\n" for c in para_fonte)
    r = subprocess.run([os.path.join(ROOT, "build", "glyph_has")] + FONTES,
                       input=entrada, capture_output=True, text=True)
    if r.returncode != 0:
        return [], [], icones, [r.stderr.strip() or "glyph_has falhou"]
    tem = {}
    for linha in r.stdout.splitlines():
        hexcp, ok = linha.split()
        tem[int(hexcp[2:], 16)] = ok == "1"
    bons = [c for c in para_fonte if tem.get(ord(c))]
    faltam = [c for c in para_fonte if not tem.get(ord(c))]
    for c in faltam:
        erros.append("SEM GLIFO na cadeia: U+%04X %s" % (ord(c), c))
    return bons, faltam, icones, erros


def selftest():
    casos = {
        "emoji fora da lista": {"\U0001F642"},
        "marca combinante": {"e", "\u0301"},
        "espaco nao separavel": {"\u00a0"},
        "joiner": {"\u200d"},
        "PUA sem fonte": {"\ue000"},
        "icone da lista (deve passar)": {"\U0001F3A4", "a", "\u00e7"},
    }
    ok = True
    for nome, conj in casos.items():
        bons, faltam, icones, erros = analisar(conj)
        reprova = bool(erros)
        esperado = nome.startswith("icone")
        if reprova == esperado:
            print("SELFTEST FALHOU: %s -> %s" % (nome, erros or "passou"))
            ok = False
        else:
            print("selftest ok: %s -> %s" % (nome, "passa" if not reprova else "reprova: " + erros[0]))
    print("selftest: " + ("ok" if ok else "FALHOU"))
    return 0 if ok else 1


def main():
    if "--selftest" in sys.argv:
        return selftest()
    usados = coletar(MOCK) | coletar(VARS, so_linhas_validas=True)
    bons, faltam, icones, erros = analisar(usados)
    if icones:
        print("icones desenhados em vetor, fora da checagem de fonte: " +
              " ".join("U+%04X" % ord(c) for c in icones))
    for e in erros:
        print("ERRO: " + e)
    if erros:
        return 1
    os.makedirs(os.path.join(ROOT, "build"), exist_ok=True)
    with open(os.path.join(ROOT, "build", "glyphs.txt"), "w", encoding="utf-8") as f:
        f.write("".join(c + "\n" for c in bons))
    print("%d/%d cobertos" % (len(bons), len(bons) + len(faltam)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
