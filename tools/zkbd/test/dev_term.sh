#!/bin/sh
# Roteiro do aparelho para o terminal (Tarefa 6). Digita no teclado da gaveta (zkbd) com ztap:
# "echo oi; uname -r", "echo ok > /tmp/ztok" (marcador), "ls --color /", popup, "vi /tmp/ztvi" e ":q",
# "cat /tmp/ztbad" (UTF-8 ruim e U+10FFFF), "cat /tmp/ztwide" (U+4E2D e U+FF21), enxurrada, "exit".
# Uso: dev_term.sh          roteiro completo
#      dev_term.sh vi12     so 12 aberturas de vi com :q (conta quantas passaram)
# Para o S90panel antes e o volta SEMPRE ao sair (trap com kill + wait). Capturas em build/shots/term_*.png.
# Nao reinicia o aparelho. Falha de qualquer passo (inclusive VI_RETRY) sai com codigo 1.
# DESATIVADO SOZINHO (Tarefa 7): o zterm agora pede o PIN antes de qualquer shell e o build de produto
# nao tem --shell. Para rodar o terminal no aparelho use test/dev_pin.sh (cria o PIN de teste, abre o terminal
# e apaga o PIN). Este script so sai com erro para nao dar falso positivo; os passos do roteiro ficam no
# dev_term_plan.py para reuso depois do PIN.
set -eu
echo "FALHOU: dev_term.sh nao roda sozinho desde a Tarefa 7 (zterm pede PIN; use test/dev_pin.sh)" >&2
exit 1
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
fail() { echo "FALHOU: $1" >&2; exit 1; }
KERNEL_ESPERADO="3.4.113-Entangled-V1.1"
MODO=${1:-full}

make -s -C "$D" arm
K=$($SSH uname -r)
echo "kernel do aparelho: $K"
[ "$K" = "$KERNEL_ESPERADO" ] || fail "kernel = [$K], esperado [$KERNEL_ESPERADO]"
$SSH 'mkdir -p /tmp/zterm'
cat "$D/build/arm/zterm" | $SSH 'cat > /tmp/zterm/zterm && chmod 755 /tmp/zterm/zterm'
mkdir -p "$D/build/shots"
python3 -I "$D/test/dev_term_plan.py" "$D" "$MODO" > "$D/build/shots/term_plan.sh"
$SSH 'sh -s' < "$D/build/shots/term_plan.sh" > "$D/build/shots/term_out.txt" 2>&1 || true
OUT="$D/build/shots/term_out.txt"
cat "$OUT"

# painel: exatamente um loop de S90panel start (o trap do roteiro o religa)
PN=$($SSH 'ps | grep -c "[S]90panel start" || true')
[ "$PN" = 1 ] || fail "painel: [$PN] loops de S90panel start (esperado 1)"

if [ "$MODO" = vi12 ]; then
    OK=0; ALL=0
    for i in $(seq 1 12); do
        ALL=$((ALL+1))
        o=$(grep "^VI_OPEN$i=[0-9]" "$OUT" || true); a=$(grep "^VI_AFTER$i=\$" "$OUT" || true); r=$(grep "^VI_RETRY$i=1" "$OUT" || true)
        if [ -n "$o" ] && [ -n "$a" ] && [ -z "$r" ]; then OK=$((OK+1)); else echo "vi $i: open=[$o] after_ok=[$a] retry=[$r]"; fi
    done
    echo "vi12: $OK de $ALL passaram sem reenvio"
    [ "$OK" = 12 ] || fail "vi12: $OK de 12 (ver VI_TRACE$i no $OUT)"
    echo "dev_term vi12: ok"
    exit 0
fi

# marcador escrito pelo shell (digitado no teclado): tem de ser exatamente "ok"
M=$($SSH 'cat /tmp/ztok 2>/dev/null' || true)
[ "$M" = "ok" ] || fail "marcador /tmp/ztok = [$M], esperado [ok]"
grep -q '^VI_OPEN=[0-9]' "$OUT" || fail "vi nao abriu (sem processo vi)"
grep -q '^VI_AFTER=$' "$OUT" || fail "vi nao saiu com :q"
grep -q '^VI_RETRY=1$' "$OUT" && fail "o :q nao chegou ao vi na primeira vez (VI_RETRY=1): ver VI_TRACE acima"
grep -q '^ALIVE_BAD=1$' "$OUT" || fail "zterm caiu com UTF-8 ruim / U+10FFFF"
grep -q '^FLOOD_EARLY=0$' "$OUT" || fail "a saida grande acabou antes do toque (teste invalido)"
grep -q '^BIG=fim$' "$OUT" || fail "saida grande (seq 200000) nao terminou"
grep -q '^FLOOD_SECS=' "$OUT" || fail "sem tempo da saida grande"
grep -q '^RC_ZTERM=0$' "$OUT" || fail "zterm nao saiu limpo quando o shell saiu"
grep -q '^ZUMBIS=0$' "$OUT" || fail "sobrou processo zumbi"

# capturas: o painel volta no trap; depois do fim da sessao
for n in oi ls pop pop_fechado vi vi_q bad wide oculta flood mostra; do
    $SSH "cat /tmp/zterm/$n.raw" > "$D/build/shots/term_$n.raw"
    python3 -I "$D/test/fb2png.py" "$D/build/shots/term_$n.raw" "$D/build/shots/term_$n.png"
    rm -f "$D/build/shots/term_$n.raw"
    echo "$D/build/shots/term_$n.png"
done
$SSH 'rm -f /tmp/zterm/big /tmp/zterm/*.raw /tmp/zterm/rchar.log /tmp/zterm/ev.txt /tmp/zterm/evdump /tmp/zterm/rep*' || true
echo "dev_term: ok (marcador=ok; vi saiu com :q sem reenvio; UTF-8 ruim e largos sem queda; saida limpa; painel de volta)"
