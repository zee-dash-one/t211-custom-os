#!/usr/bin/env python3
"""Extrai o layout do teclado do mockup (docs/design/dashboard-mock/index.html) para layout_gen.h.

Abre o mockup no Chromium headless (1024x600), abre a gaveta #kbd e, para cada camada
(ABC, 123, #+=), le getBoundingClientRect de cada tecla, do painel central e da alca.
Saida deterministica: ordem do DOM, sem horario, bordas arredondadas por aresta.
Uso: gen_layout.py [saida.h]   (padrao: layout_gen.h ao lado deste script)
"""
import os
import re
import sys
from playwright.sync_api import sync_playwright

HERE = os.path.dirname(os.path.abspath(__file__))
MOCK = os.path.join(HERE, "..", "..", "docs", "design", "dashboard-mock", "index.html")
CHROME = "/home/melchior/.cache/ms-playwright/chromium-1259/chrome-linux64/chrome"
SAIDA = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "layout_gen.h")

# tokens do mockup (cores exatas: o gerador falha se o CSS mudar)
TOK = {
    "k1": "rgb(21, 22, 32)",        # #151620 tecla principal
    "k2": "rgb(13, 14, 21)",        # #0d0e15 tecla de comando
    "bg": "rgb(16, 17, 25)",        # #101119 fundo da gaveta
    "surface": "rgb(24, 26, 38)",   # #181a26 painel central
    "deep": "rgb(11, 12, 18)",      # #0b0c12 bg-deep (segmentos, botoes do centro)
    "muted": "rgb(60, 52, 88)",     # #3c3458 accent-muted
    "accent": "rgb(182, 164, 236)", # #b6a4ec
    "pill": "rgba(183, 174, 220, 0.3)",
    "verm": "rgba(217, 53, 38, 0.16)",
    "none": "rgba(0, 0, 0, 0)",
}

JS = r"""() => {
  const out = [];
  const q = '#kbd .kpanel, #kbd .kpseg, #kbd .kpseg .s, #kbd .kpb, #kbd .k, #kbd .kpill';
  document.querySelectorAll(q).forEach(el => {
    const r = el.getBoundingClientRect();
    const cs = getComputedStyle(el);
    const sp = el.querySelector(':scope > span');
    const ii = el.querySelector(':scope > i');
    const raw = sp ? sp.textContent : ((ii || el.children.length) ? '' : el.textContent);
    out.push({
      cls: el.className, tag: el.tagName, raw: raw, upper: cs.textTransform === 'uppercase',
      x0: Math.round(r.left), y0: Math.round(r.top), x1: Math.round(r.right), y1: Math.round(r.bottom),
      bg: cs.backgroundColor, opacity: cs.opacity, seg: el.classList.contains('kpseg'),
    });
  });
  return out;
}"""

# texto do mockup -> id estavel
ESPECIAIS = {
    "Esc": "esc", "Tab": "tab", "⇧": "shift", "⌫": "bksp", "Enter ↵": "enter", "✓ OK": "ok",
    "Ctrl": "ctrl", "fn": "fn", "Alt": "alt", "☺": "smile", "🎤": "mic", "espaço": "space",
    "↑": "up", "↓": "down", "←": "left", "→": "right", "📋": "hist", "⚡": "macros",
    "ABC": "seg_abc", "123": "seg_123", "#+=": "seg_sym",
}


def estilo(e):
    """classe + cor computada -> (estilo, id fixo ou None, cor esperada). Confere o token do mockup."""
    c = e["cls"]
    t = c.split()
    bg = e["bg"]
    if "kpill" in t:
        return "CENTRO", "pill", TOK["pill"]
    if e["tag"] == "DIV" and c == "kpanel":
        return "CENTRO", "panel", TOK["surface"]
    if "kpseg" in t:
        return "CENTRO", "seg", TOK["deep"]
    if "s" in t and e["raw"] in ("ABC", "123", "#+="):
        on = "on" in t
        return ("ACENTO" if on else "CENTRO"), None, (TOK["muted"] if on else TOK["none"])
    if "kpb" in t:
        return "CENTRO", None, TOK["deep"]
    if "del" in t:
        return "DESTAQUE_VERM", None, TOK["verm"]
    if "ok" in t:
        return "DESTAQUE_ROXO", None, TOK["accent"]
    if "ent" in t or "op" in t:
        return "ACENTO", None, TOK["muted"]
    if "fn" in t:
        return "COMANDO", None, TOK["k2"]
    return "PRINCIPAL", None, TOK["k1"]


def cstr(s):
    """literal C: ASCII imprimivel fica; o resto (e \\ " ?) vira escape octal de 3 digitos."""
    out = []
    for b in s.encode("utf-8"):
        if 0x20 <= b < 0x7F and chr(b) not in '\\"?':
            out.append(chr(b))
        else:
            out.append("\\%03o" % b)
    return '"' + "".join(out) + '"'


def monta_id(label):
    """id: ESPECIAIS, ou c_<hex> para um caractere (letra, digito, simbolo)."""
    if label in ESPECIAIS:
        return ESPECIAIS[label]
    if len(label) == 1:
        return "c_%x" % ord(label)
    raise SystemExit("gen_layout: rotulo sem id: %r" % (label,))


def main():
    total = 0
    with sync_playwright() as p:
        b = p.chromium.launch(executable_path=CHROME, headless=True)
        pg = b.new_page(viewport={"width": 1024, "height": 600})
        # so arquivo local: nada de rede (fontes do Google etc.)
        pg.route("**/*", lambda route: route.continue_() if route.request.url.startswith("file://") else route.abort())
        pg.goto("file://" + os.path.abspath(MOCK))
        pg.add_style_tag(content="*{transition:none!important;animation:none!important}")
        pg.evaluate("openKbd()")
        kb = pg.evaluate("() => { const r = document.getElementById('kbd').getBoundingClientRect(); return [r.left, r.top, r.width, r.height]; }")
        if [round(v) for v in kb] != [0, 400, 1024, 200]:
            raise SystemExit("gen_layout: gaveta fora de (0,400,1024,200): %r" % (kb,))
        gr = pg.evaluate("() => { const r = document.getElementById('kgrip').getBoundingClientRect(); return [Math.round(r.left), Math.round(r.top), Math.round(r.width), Math.round(r.height)]; }")
        blocos = []
        for layer in range(3):
            pg.locator("#kbd .kpseg .s").nth(layer).click()
            pg.wait_for_timeout(50)
            dados = pg.evaluate(JS)
            bloco = []
            for e in dados:
                if e["x0"] == e["x1"] or e["y0"] == e["y1"]:
                    raise SystemExit("gen_layout: elemento sem area: %r" % (e["cls"],))
                st, ident, esperado = estilo(e)
                if e["bg"] != esperado:
                    raise SystemExit("gen_layout: cor fora do token (%s %s): %s != %s" % (e["cls"], e["raw"], e["bg"], esperado))
                label = e["raw"].upper() if e["upper"] else e["raw"]
                if ident is None:
                    ident = monta_id(e["raw"])
                if len(label.encode("utf-8")) >= 12:
                    raise SystemExit("gen_layout: rotulo com 12 bytes ou mais: %r" % label)
                fade = "fade" in e["cls"].split()
                if fade != (ident == "mic" or (ident == "shift" and layer != 0)):
                    raise SystemExit("gen_layout: fade inesperado em %s (camada %d)" % (ident, layer))
                bloco.append((ident, label, "ZKS_" + st, (e["x0"], e["y0"], e["x1"] - e["x0"], e["y1"] - e["y0"])))
            total += len(bloco)
            blocos.append((layer, bloco))
        b.close()

    saida = [
        "/* GERADO por tools/zkbd/gen_layout.py a partir de docs/design/dashboard-mock/index.html.",
        "   Nao editar a mao: rode o gerador de novo. */",
        "#ifndef ZKBD_LAYOUT_GEN_H",
        "#define ZKBD_LAYOUT_GEN_H",
        '#include "zkbd.h"',
        "",
        "const zrect ZK_DRAWER = {0, 400, 1024, 200};",
        "const zrect ZK_GRIP = {%d, %d, %d, %d};" % tuple(gr),
        "",
        "const zkeydef ZK_KEYS[] = {",
    ]
    for layer, bloco in blocos:
        nome = ["ABC", "123", "#+="][layer]
        saida.append("    /* camada %d: %s */" % (layer, nome))
        for ident, label, st, (x, y, w, h) in bloco:
            saida.append('    {%s, %s, %d, {%d, %d, %d, %d}, %s},' % (
                cstr(ident), cstr(label), layer, x, y, w, h, st))
    saida += [
        "};",
        "const int ZK_NKEYS = %d;" % total,
        "",
        "#endif",
        "",
    ]
    with open(SAIDA, "w", encoding="utf-8") as f:
        f.write("\n".join(saida))
    print("gen_layout: %d teclas em 3 camadas -> %s" % (total, SAIDA))


if __name__ == "__main__":
    main()
