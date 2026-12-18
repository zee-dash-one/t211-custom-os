#!/usr/bin/env python3
# Gera o roteiro de shell do aparelho para o painel numerico (Tarefa 9). Coordenadas: layout_gen.h (teclado)
# e formulas do painel (znum.c: grade fixa em y=212, popup do Enviar acima do botao, clamp de 8 px).
# Uso: dev_calc_plan.py CAMINHO_DA_ZKBD > roteiro.sh   (dev_calc.sh chama; o PIN entra pela entrada padrao)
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


def digita(texto):
    for c in texto:
        if c == " ":
            key("space")
        elif "a" <= c <= "z":
            key("c_%02x" % ord(c))
        elif c in ">/.,;":
            key("c_%02x" % ord(c))
        else:
            raise SystemExit("caractere sem tecla: %r" % c)


# grade do painel (fixa): centro de cada tecla; L = 3 colunas, R = 4 colunas de numeros
GY = 212
LXC = [561, 618, 675]
RXC = [739, 796, 853, 910]
ROWC = [GY + 19 + 43 * r for r in range(4)]          # 231, 274, 317, 360
PAD = {"(": (LXC[0], ROWC[0]), ")": (LXC[1], ROWC[0]), "%": (LXC[2], ROWC[0]), "fn": (LXC[0], ROWC[3])}
NUM = {"7": (RXC[0], ROWC[0]), "8": (RXC[1], ROWC[0]), "9": (RXC[2], ROWC[0]), "/": (RXC[3], ROWC[0]),
       "4": (RXC[0], ROWC[1]), "5": (RXC[1], ROWC[1]), "6": (RXC[2], ROWC[1]), "*": (RXC[3], ROWC[1]),
       "1": (RXC[0], ROWC[2]), "2": (RXC[1], ROWC[2]), "3": (RXC[2], ROWC[2]), "-": (RXC[3], ROWC[2]),
       "0": (RXC[0], ROWC[3]), ",": (RXC[1], ROWC[3]), ".": (RXC[2], ROWC[3]), "+": (RXC[3], ROWC[3])}
BK = (967, ROWC[0])
EQ = (967, ROWC[1])
ENVIAR = (967, GY + 86 + 40)                          # botao alto (2 linhas): centro y = 338
SEG_CALC = (627, 147)                                # tap no CALC com o painel em NUM (topo 121); em CALC o cabecalho e y=123
X_NUM = (981, 146)
X_CALC = (981, 123)
CHIP = (713, 123)
HASH = keys[("c_23", 0)]


CAL = {"^": (LXC[1], ROWC[1]), "±": (LXC[2], ROWC[1]), "√": (LXC[0], ROWC[1]), "π": (LXC[0], ROWC[2]),
       "ANS": (LXC[1], ROWC[2]), "C": (LXC[2], ROWC[2]),
       "1/x": (LXC[2], ROWC[3]), "x2": (LXC[1], ROWC[3])}


def num(texto):
    mapa = {"(": PAD["("], ")": PAD[")"], "%": PAD["%"], "=": EQ}
    i = 0
    while i < len(texto):
        if texto.startswith("ANS", i):
            tap(*CAL["ANS"]); i += 3; continue
        c = texto[i]
        i += 1
        if c in mapa:
            tap(*mapa[c])
        elif c in CAL:
            tap(*CAL[c])
        elif c in NUM:
            tap(*NUM[c])
        else:
            raise SystemExit("sem tecla no painel: %r" % c)


def abre_painel():
    out.append("H %d %d 600" % HASH)                 # # segurado = painel
    out.append("sleep 1.0")


out.append("set -u")
out.append("mkdir -p /tmp/zcalc; rm -f /tmp/zcalc/*")
out.append("T() { ztap \"$1\" \"$2\" >/dev/null; sleep 0.45; }")
out.append("H() { ztap hold \"$1\" \"$2\" \"$3\" >/dev/null; sleep 0.8; }")
out.append("cap() { dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > /tmp/zcalc/$1.raw; }")
out.append("read -r PIN")
out.append("sleep 2")
out.append("T 784 42")                               # TERMINAL no painel
out.append("sleep 2")
dig = {"0": (652, 579), "1": (652, 532), "2": (733, 532), "3": (813, 532), "4": (652, 485),
       "5": (733, 485), "6": (813, 485), "7": (652, 438), "8": (733, 438), "9": (813, 438)}
for rep in range(2):
    out.append("s=$PIN")
    out.append("while [ -n \"$s\" ]; do c=${s%\"${s#?}\"}; case $c in 0) T 652 579;; 1) T 652 532;; 2) T 733 532;; 3) T 813 532;; 4) T 652 485;; 5) T 733 485;; 6) T 813 485;; 7) T 652 438;; 8) T 733 438;; 9) T 813 438;; esac; s=${s#?}; done")
    out.append("T 974 485")
    out.append("sleep 1")
out.append("sleep 2")
out.append("echo ABRIU=$(ps | grep -c ' /usr/bin/zterm$')")

# 1) (12+3)*4 em CALC -> Enviar -> 60 no prompt
digita("echo "); out.append("sleep 0.4")
abre_painel(); out.append("cap num_aberto")
tap(*SEG_CALC); out.append("sleep 0.6")              # no modo NUM o painel e mais baixo: CALC fica em y=147
out.append("cap calc_aberto")
num("(12+3)*4=")
out.append("sleep 0.5"); out.append("cap calc_60")
tap(*ENVIAR); out.append("sleep 0.8")
out.append("cap envio_60")
digita(" >/tmp/zcalc/a"); key("enter"); out.append("sleep 1.5")
out.append("echo R1=$(cat /tmp/zcalc/a 2>/dev/null | tr -d '\\n')")

# 2) 200+10% -> 220
digita("echo "); out.append("sleep 0.4")
abre_painel()
num("200+10%=")
out.append("sleep 0.5"); out.append("cap calc_220")
tap(*ENVIAR); out.append("sleep 0.8")
digita(" >/tmp/zcalc/b"); key("enter"); out.append("sleep 1.5")
out.append("echo R2=$(cat /tmp/zcalc/b 2>/dev/null | tr -d '\\n')")

# 3) 1/0 -> erro, Enviar nao insere nada (o painel fica aberto)
digita("echo "); out.append("sleep 0.4")
abre_painel()
num("1/0=")
tap(*ENVIAR); out.append("sleep 0.8")
out.append("cap erro_1_0")
tap(*X_CALC); out.append("sleep 0.6")
digita(" >/tmp/zcalc/e"); key("enter"); out.append("sleep 1.5")
out.append("echo R3_BYTES=$(wc -c < /tmp/zcalc/e 2>/dev/null)")

# 3b) popup do Enviar com 3 opcoes (toque longo): escolhe "resultado" -> 60
digita("echo "); out.append("sleep 0.4")
abre_painel()
num("(12+3)*4=")
out.append("sleep 0.4")
out.append("H 967 338 700"); out.append("sleep 0.8")
out.append("cap popup3")
tap(886, 164); out.append("sleep 0.8")                 # 1a opcao = resultado
digita(" >/tmp/zcalc/d"); key("enter"); out.append("sleep 1.5")
out.append("echo R5=$(cat /tmp/zcalc/d 2>/dev/null | tr -d '\\n')")

# 3c) arrasto pra cima no Enviar: abre o popup de 3 opcoes; escolhe "resultado" -> 60
digita("echo "); out.append("sleep 0.4")
abre_painel()
num("(12+3)*4=")
out.append("ztap drag 967 338 967 290 400 >/dev/null; sleep 1.0")
out.append("cap swipe3")
tap(886, 164); out.append("sleep 0.8")
digita(" >/tmp/zcalc/f"); key("enter"); out.append("sleep 1.5")
out.append("echo R6=$(cat /tmp/zcalc/f 2>/dev/null | tr -d '\\n')")

# 3d) fn + Enviar: abre o popup (fn desarma depois) -> resultado 42
digita("echo "); out.append("sleep 0.4")
abre_painel()
num("7*6=")
tap(561, 360); out.append("sleep 0.5")               # fn armada
tap(*ENVIAR); out.append("sleep 0.8")
out.append("cap fn_envio")
tap(886, 164); out.append("sleep 0.8")
digita(" >/tmp/zcalc/h"); key("enter"); out.append("sleep 1.5")
out.append("echo R7=$(cat /tmp/zcalc/h 2>/dev/null | tr -d '\\n')")

# 3e) Ans e ±: 2+3=5; Ans*2=10 ; 5 ± *2= -10
digita("echo "); out.append("sleep 0.4")
abre_painel()
num("2+3=")
num("ANS*2=")
out.append("sleep 0.4"); out.append("cap ans_10")
tap(*ENVIAR); out.append("sleep 0.8")
digita(" >/tmp/zcalc/i"); key("enter"); out.append("sleep 1.5")
out.append("echo R8=$(cat /tmp/zcalc/i 2>/dev/null | tr -d '\\n')")
digita("echo "); out.append("sleep 0.4")
abre_painel()
num("5")
tap(*CAL["±"]); out.append("sleep 0.4")
num("*2=")
out.append("sleep 0.4"); out.append("cap sinal_m10")
tap(*ENVIAR); out.append("sleep 0.8")
digita(" >/tmp/zcalc/j"); key("enter"); out.append("sleep 1.5")
out.append("echo R9=$(cat /tmp/zcalc/j 2>/dev/null | tr -d '\\n')")

# 3f) 10^200: nao cabe -> erro e Enviar nao insere nada
digita("echo "); out.append("sleep 0.4")
abre_painel()
num("10^200=")
out.append("sleep 0.5")
tap(*ENVIAR); out.append("sleep 0.8")
out.append("cap erro_200")
tap(*X_CALC); out.append("sleep 0.6")
digita(" >/tmp/zcalc/g"); key("enter"); out.append("sleep 1.5")
out.append("echo R10_BYTES=$(wc -c < /tmp/zcalc/g 2>/dev/null)")

# 3g) pi (R32), 1/x (R31) e numero longo (R31/R33): popup com previa longa
digita("echo "); out.append("sleep 0.4")
abre_painel()
num("2π=")
out.append("sleep 0.4")
tap(*ENVIAR); out.append("sleep 0.8")
digita(" >/tmp/zcalc/k"); key("enter"); out.append("sleep 1.5")
out.append("echo R11=$(cat /tmp/zcalc/k 2>/dev/null | tr -d '\\n')")

digita("echo "); out.append("sleep 0.4")
abre_painel()
num("4")
tap(*CAL["1/x"]); out.append("sleep 0.3")
num("=")
out.append("sleep 0.4")
tap(*ENVIAR); out.append("sleep 0.8")
digita(" >/tmp/zcalc/l"); key("enter"); out.append("sleep 1.5")
out.append("echo R12=$(cat /tmp/zcalc/l 2>/dev/null | tr -d '\\n')")

digita("echo "); out.append("sleep 0.4")
abre_painel()
num("999999999999999/10=")
out.append("sleep 0.4")
out.append("H 967 338 700"); out.append("sleep 0.8")
out.append("cap numero_longo")
tap(886, 164); out.append("sleep 0.8")
digita(" >/tmp/zcalc/m"); key("enter"); out.append("sleep 1.5")
out.append("echo R13=$(cat /tmp/zcalc/m 2>/dev/null | tr -d '\\n')")

# 4) chip ISO -> PT-BR regrava zterm.conf; 1234567.891 em PT-BR; popup do Enviar; numero puro
digita("echo "); out.append("sleep 0.4")
abre_painel()
num("1234567.891=")
out.append("sleep 1.0")
tap(*CHIP); out.append("sleep 1.0")
out.append("cap chip_ptbr")
out.append("echo CONF_PTBR=$(grep '^numfmt=' /etc/zterm/zterm.conf | tr -d '\\n')")
H = (967, 338)
out.append("H %d %d 700" % H)                        # toque longo no Enviar: popup com as opcoes
out.append("cap popup_envio")
out.append("T 886 260")                              # 2a opcao (numero puro) no popup
out.append("sleep 0.6")
digita(" >/tmp/zcalc/c"); key("enter"); out.append("sleep 1.5")
out.append("echo R4=$(cat /tmp/zcalc/c 2>/dev/null | tr -d '\\n')")
out.append("echo CONF_COMENT=$(grep -c '^// Configuracao' /etc/zterm/zterm.conf)")
# 5) NUM com 257 digitos: "expressao longa" (erro) sem sobrepor o numero
abre_painel()
num("7" * 257)
out.append("sleep 0.6")
out.append("cap num_erro")
out.append("cap fim")
print("\n".join(out))
