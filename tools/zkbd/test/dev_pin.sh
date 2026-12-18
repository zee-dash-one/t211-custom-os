#!/bin/sh
# Teste de PIN, entrada pelo painel e saida segura NO APARELHO (Tarefa 7).
# PIN de teste aleatorio de 12 digitos: nunca impresso, nunca em argv; vai por entrada padrao ao tablet.
# Se ja houver /etc/zterm/pin no aparelho, PARA sem tocar. Roteiro: pin_steps.sh (no tablet).
# O painel e restaurado pelo proprio roteiro (trap); os PINs de teste sao apagados no fim.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
R=$(cd "$D/../.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
ARM=/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc
STRIP=/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-strip
OUT="$D/build/shots/pin_out.txt"
fail() { echo "FALHOU: $1" >&2; exit 1; }
PIN=$(python3 -I -c 'import secrets; print("%012d" % secrets.randbelow(10**12))')
D1=${PIN%"${PIN#?}"}; REST=${PIN#?}
WRONG="$(( (D1 + 1) % 10 ))$REST"

make -s -C "$D" arm zterm-test
mkdir -p "$D/build/shots" "$D/build/arm"
$ARM -O2 -static -Wall -I"$R/tools/ztest" "$R/tools/ztest/zgate.c" -o "$D/build/arm/zgate" -lm 2>/dev/null
$ARM -O2 -static -Wall "$R/tools/fbui/fbtext.c" -o "$D/build/arm/fbtext" -lm 2>/dev/null
$STRIP "$D/build/arm/zgate" "$D/build/arm/fbtext"

G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi

# implantacao (cat > .new; mv): binarios stripped e scripts; versao anterior guardada no aparelho
$SSH 'mkdir -p /tmp/zpin/old && cp -f /usr/bin/zterm-run /usr/bin/zgate /usr/bin/fbtext /etc/init.d/S90panel /tmp/zpin/old/ 2>/dev/null; true'
deploy() { cat "$1" | $SSH "cat > $2.new && chmod $3 $2.new && mv -f $2.new $2"; }
deploy "$D/build/arm/zterm" /usr/bin/zterm 755
deploy "${ZRUN_SRC:-$R/overlay/usr/bin/zterm-run}" /usr/bin/zterm-run 755   # ZRUN_SRC: so para o teste de mutacao
deploy "$D/build/arm/zgate" /usr/bin/zgate 755
deploy "$D/build/arm/fbtext" /usr/bin/fbtext 755
deploy "$R/overlay/etc/init.d/S90panel" /etc/init.d/S90panel 755
printf '%s\n' 'for p in $(ps | grep "[S]90panel start" | awk "{print \$1}"); do kill -9 $p; done' '/etc/init.d/S90panel start >/dev/null 2>&1' '/etc/init.d/S91zgate restart >/dev/null 2>&1' | $SSH 'sh -s'
sleep 2

cat "$D/test/pin_steps.sh" | $SSH 'cat > /tmp/zpin_steps.sh && chmod 755 /tmp/zpin_steps.sh'
# o PIN e o errado vao por entrada padrao: nunca em argv, nunca em log
printf '%s\n%s\n' "$PIN" "$WRONG" | $SSH 'sh /tmp/zpin_steps.sh' > "$OUT" 2>&1 || true
cat "$OUT"

# varredura: o PIN (e o errado) nao pode estar na saida local nem em logs/capturas do aparelho
if printf '%s\n%s\n' "$PIN" "$WRONG" | grep -qFf - "$OUT"; then fail "PIN apareceu na saida do teste"; fi
HITS=$(printf '%s\n%s\n' "$PIN" "$WRONG" | $SSH 'grep -rlF -f /dev/stdin /var/log /tmp /etc/zterm 2>/dev/null' || true)
[ -z "$HITS" ] || fail "PIN achado no aparelho em: $HITS"

grep -q "PIN_EXISTENTE" "$OUT" && fail "havia PIN real no aparelho"
grep -q "^CHK terminal_aberto_sh=1 " "$OUT" || fail "terminal nao abriu com o PIN criado"
grep -q "^CHK segunda_rc=1 zterm_depois=1$" "$OUT" || fail "segunda instancia do zterm-run nao saiu com 1 / criou outro terminal"
grep -q "^CHK saida_tempo_decimos=[0-9]* panel=1 sh=0 zterm=0 wrap=0$" "$OUT" || fail "saida: painel/sh/zterm/zterm-run nao voltaram limpos"
grep -q "^CHK bloqueio_sh=0 " "$OUT" || fail "bloqueio abriu o shell"
grep -q "^CHK kill9_zterm_decimos=[0-9]* panel=1 " "$OUT" || fail "kill -9 do zterm: painel nao voltou"
grep -q "^CHK bloqueio_persiste_sh=0" "$OUT" || fail "bloqueio nao persistiu apos o restart"
grep -q "^CHK pos_bloqueio_sh=1 " "$OUT" || fail "PIN certo depois do bloqueio nao abriu o terminal"
grep -q "^CHK kill9_wrap_decimos=[0-9]* panel=1 zterm=0 sh=0$" "$OUT" || fail "kill -9 do zterm-run: painel/orfao"
grep -q "^CHK lock_morto_sobe=[12]$" "$OUT" || fail "lock com pid morto impediu o terminal"
grep -q "^CHK lock_morto_fim_decimos=[0-9]* panel=1 zterm=0$" "$OUT" || fail "lock morto: painel/orfao depois do kill"
grep -q "^CHK corrompido_sh=0 " "$OUT" || fail "PIN corrompido abriu o shell"
grep -q "^CHK corrompido_fim_decimos=[0-9]* panel=1 zterm=0$" "$OUT" || fail "PIN corrompido: painel/orfao"
grep -q "^CHK abrir_tentativas=1$" "$OUT" || fail "primeiro toque em TERMINAL nao abriu (tentativas: $(grep -o 'abrir_tentativas=[0-9]*' "$OUT" | head -1))"
grep -q "^CHK stop_normal_loops=0$" "$OUT" || fail "saida normal: S90panel stop nao derrubou o laco (SIG_IGN herdado?)"
grep -q "^CHK start_normal_loops=1$" "$OUT" || fail "saida normal: S90panel start nao deu exatamente 1 laco"
grep -q "^CHK stop_kill9_loops=0$" "$OUT" || fail "kill -9: S90panel stop nao derrubou o laco"
grep -q "^CHK start_kill9_loops=1$" "$OUT" || fail "kill -9: S90panel start nao deu exatamente 1 laco"
grep -q "^steps: fim" "$OUT" || fail "roteiro nao chegou ao fim"

for c in typing create0 term_open ask lock5 lock5b lock_persist corrupt; do
  $SSH "cat /tmp/zpin/$c.raw" > "$D/build/shots/pin_$c.raw" 2>/dev/null || true
  [ -s "$D/build/shots/pin_$c.raw" ] && python3 -I "$D/test/fb2png.py" "$D/build/shots/pin_$c.raw" "$D/build/shots/pin_$c.png"
done
$SSH 'rm -f /tmp/zpin_steps.sh /tmp/zpin/*.raw /tmp/zpin/wr.log /tmp/zpin/vt.log /tmp/zpin/probe.raw /tmp/zpin/vt.sh /usr/bin/zterm-run.real; test ! -e /etc/zterm/pin && test ! -e /etc/zterm/pin.lock && echo "limpo: sem pin no aparelho"'
echo "dev_pin: ok"
