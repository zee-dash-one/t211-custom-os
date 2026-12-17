#!/bin/sh
# Roteiro do aparelho para o terminal (Tarefa 6). Digita no teclado da gaveta (zkbd) com ztap:
# "echo oi; uname -r", "echo ok > /tmp/ztok" (marcador), "ls --color", "vi /tmp/ztvi" e ":q",
# "cat /tmp/ztbad" (UTF-8 ruim e U+10FFFF) e "exit". Para o S90panel antes e o volta SEMPRE ao sair (trap).
# Capturas em build/shots/term_*.png (leia-as: alinhamento, cursor, tofu). Nao reinicia o aparelho.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
fail() { echo "FALHOU: $1" >&2; exit 1; }
KERNEL_ESPERADO="3.4.113-Entangled-V1.1"

make -s -C "$D" arm
K=$($SSH uname -r)
echo "kernel do aparelho: $K"
[ "$K" = "$KERNEL_ESPERADO" ] || fail "kernel = [$K], esperado [$KERNEL_ESPERADO]"
$SSH 'mkdir -p /tmp/zterm'
cat "$D/build/arm/zterm" | $SSH 'cat > /tmp/zterm/zterm && chmod 755 /tmp/zterm/zterm'
mkdir -p "$D/build/shots"
python3 -I "$D/test/dev_term_plan.py" "$D" > "$D/build/shots/term_plan.sh"
$SSH 'sh -s' < "$D/build/shots/term_plan.sh" > "$D/build/shots/term_out.txt" 2>&1 || true
OUT="$D/build/shots/term_out.txt"
cat "$OUT"

# marcador escrito pelo shell (digitado no teclado): tem de ser exatamente "ok"
M=$($SSH 'cat /tmp/ztok 2>/dev/null' || true)
[ "$M" = "ok" ] || fail "marcador /tmp/ztok = [$M], esperado [ok]"
grep -q '^VI_OPEN=[0-9]' "$OUT" || fail "vi nao abriu (sem processo vi)"
grep -q '^VI_AFTER=$' "$OUT" || fail "vi nao saiu com :q"
grep -q '^FLOOD_EARLY=0$' "$OUT" || fail "a saida grande acabou antes do toque (teste invalido)"
grep -q '^BIG=fim$' "$OUT" || fail "saida grande (seq 200000) nao terminou"
grep -q '^FLOOD_SECS=' "$OUT" || fail "sem tempo da saida grande"
grep -q '^ALIVE_BAD=1$' "$OUT" || fail "zterm caiu com UTF-8 ruim / U+10FFFF"
grep -q '^RC_ZTERM=0$' "$OUT" || fail "zterm nao saiu limpo quando o shell saiu"
grep -q '^ZUMBIS=0$' "$OUT" || fail "sobrou processo zumbi"

# o trap EXIT do roteiro reinicia o painel depois do fim da sessao
PN=$($SSH 'ps | grep -c "[S]90panel start" || true')
[ "$PN" = 1 ] || fail "painel: [$PN] loops de S90panel start (esperado 1)"
for n in oi ls pop pop_fechado vi vi_q bad oculta flood mostra; do
    $SSH "cat /tmp/zterm/$n.raw" > "$D/build/shots/term_$n.raw"
    python3 -I "$D/test/fb2png.py" "$D/build/shots/term_$n.raw" "$D/build/shots/term_$n.png"
    rm -f "$D/build/shots/term_$n.raw"
    echo "$D/build/shots/term_$n.png"
done
$SSH 'rm -f /tmp/zterm/big /tmp/zterm/*.raw /tmp/zterm/rchar.log /tmp/zterm/ev.txt /tmp/zterm/evdump /tmp/zterm/rep*' || true
if grep -q '^VI_RETRY=1$' "$OUT"; then
    echo "dev_term: ok COM REENVIO DO :q (VI_RETRY=1: o q do primeiro :q nao chegou ao vi; log em $OUT)"
else
    echo "dev_term: ok (marcador=ok; vi abriu e saiu com :q; UTF-8 ruim sem queda; saida limpa; painel de volta)"
fi
