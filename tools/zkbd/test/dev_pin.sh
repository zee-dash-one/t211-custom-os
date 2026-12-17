#!/bin/sh
# Teste de PIN, entrada pelo painel e saida segura NO APARELHO (Tarefa 7).
# Gera um PIN de teste aleatorio (nunca impresso nem em argv: vai por entrada padrao ao tablet) e um errado.
# Se ja houver /etc/zterm/pin no aparelho, PARA sem tocar. Roteiro: pin_steps.sh (no tablet).
# O painel e restaurado pelo proprio roteiro (trap); os PINs de teste sao apagados no fim.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
R=$(cd "$D/../.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
ARM=/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc
OUT="$D/build/shots/pin_out.txt"
fail() { echo "FALHOU: $1" >&2; exit 1; }
PIN=$(python3 -I -c 'import secrets; print("%06d" % secrets.randbelow(10**6))')
WRONG=$(python3 -I -c 'import sys; p=sys.argv[1]; print(str((int(p[0])+1) % 10) + p[1:])' "$PIN")

make -s -C "$D" arm zterm-test
mkdir -p "$D/build/shots" "$D/build/arm"
$ARM -O2 -static -Wall -I"$R/tools/ztest" "$R/tools/ztest/zgate.c" -o "$D/build/arm/zgate" -lm 2>/dev/null
$ARM -O2 -static -Wall "$R/tools/fbui/fbtext.c" -o "$D/build/arm/fbtext" -lm 2>/dev/null

if $SSH 'test -e /etc/zterm/pin'; then echo "PIN_EXISTENTE no aparelho: parei sem tocar nele" >&2; exit 2; fi

# implantacao (tar-pipe/cat): binarios e scripts novos; versao anterior guardada no aparelho
$SSH 'mkdir -p /tmp/zpin/old && cp -f /usr/bin/zterm-run /usr/bin/zgate /usr/bin/fbtext /etc/init.d/S90panel /tmp/zpin/old/ 2>/dev/null; true'
deploy() { cat "$1" | $SSH "cat > $2.new && chmod $3 $2.new && mv -f $2.new $2"; }
deploy "$D/build/arm/zterm" /usr/bin/zterm 755
deploy "$R/overlay/usr/bin/zterm-run" /usr/bin/zterm-run 755
deploy "$D/build/arm/zgate" /usr/bin/zgate 755
deploy "$D/build/arm/fbtext" /usr/bin/fbtext 755
deploy "$R/overlay/etc/init.d/S90panel" /etc/init.d/S90panel 755
printf '%s\n' 'for p in $(ps | grep "[S]90panel start" | awk "{print \$1}"); do kill -9 $p; done' '/etc/init.d/S90panel start >/dev/null 2>&1' '/etc/init.d/S91zgate restart >/dev/null 2>&1' | $SSH 'sh -s'
sleep 2

cat "$D/test/pin_steps.sh" | $SSH 'cat > /tmp/zpin_steps.sh && chmod 755 /tmp/zpin_steps.sh'
# o PIN e o errado vao por entrada padrao: nunca em argv, nunca em log
printf '%s\n%s\n' "$PIN" "$WRONG" | $SSH 'sh /tmp/zpin_steps.sh' > "$OUT" 2>&1 || true
cat "$OUT"

for c in create0 confirm term_open ask lock5 lock_persist corrupt; do
  $SSH "cat /tmp/zpin/$c.raw" > "$D/build/shots/pin_$c.raw" 2>/dev/null || true
  [ -s "$D/build/shots/pin_$c.raw" ] && python3 -I "$D/test/fb2png.py" "$D/build/shots/pin_$c.raw" "$D/build/shots/pin_$c.png"
done
grep -q "PIN_EXISTENTE" "$OUT" && fail "havia PIN real no aparelho"
grep -q "^CHK terminal_aberto_sh=1 " "$OUT" || fail "terminal nao abriu com o PIN criado"
grep -q "^CHK saida_tempo_decimos=[0-9]* panel=1 sh=0 zterm=0 wrap=0$" "$OUT" || fail "saida: painel/sh/zterm/zterm-run nao voltaram limpos"
grep -q "^CHK bloqueio_sh=0 " "$OUT" || fail "bloqueio abriu o shell"
grep -q "^CHK kill9_zterm_decimos=[0-9]* panel=1 " "$OUT" || fail "kill -9 do zterm: painel nao voltou"
grep -q "^CHK bloqueio_persiste_sh=0" "$OUT" || fail "bloqueio nao persistiu apos o restart"
grep -q "^CHK pos_bloqueio_sh=1 " "$OUT" || fail "PIN certo depois do bloqueio nao abriu o terminal"
grep -q "^CHK kill9_wrap_decimos=[0-9]* panel=1 zterm=0 sh=0$" "$OUT" || fail "kill -9 do zterm-run: painel/orfao"
grep -q "^CHK corrompido_sh=0 " "$OUT" || fail "PIN corrompido abriu o shell"
grep -q "^steps: fim" "$OUT" || fail "roteiro nao chegou ao fim"

$SSH 'rm -f /tmp/zpin_steps.sh; rm -rf /tmp/zpin/*.raw; test ! -e /etc/zterm/pin && test ! -e /etc/zterm/pin.lock && echo "limpo: sem pin no aparelho"'
echo "dev_pin: ok"
