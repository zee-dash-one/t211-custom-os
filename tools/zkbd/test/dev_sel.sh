#!/bin/sh
# Teste de selecao e copia NO APARELHO (Tarefa 8): toque longo na palavra, Ctrl+C/V, Shift+setas + Ctrl+X.
# Usa o fluxo do dev_pin: PIN de teste aleatorio (12 digitos, nunca impresso, so pela entrada padrao),
# apagado ao fim; PARA se /etc/zterm/pin ja existir; /var/lib/zterm/clip existente e guardado e restaurado.
# O painel (S90panel) e restaurado sempre (trap). Capturas em build/shots/sel_*.png.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
ARM=/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc
STRIP=/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-strip
OUT="$D/build/shots/sel_out.txt"
fail() { echo "FALHOU: $1" >&2; exit 1; }
PIN=$(python3 -I -c 'import secrets; print("%012d" % secrets.randbelow(10**12))')

limpa() {   # sempre: PIN de teste fora, clip restaurado, painel de volta
  $SSH 'rm -f /etc/zterm/pin /etc/zterm/pin.lock /etc/zterm/pin.lock.tmp /etc/zterm/pin.tmp; rm -f /var/lib/zterm/clip /var/lib/zterm/clip.tmp; if [ -e /tmp/zsel/clip.orig ]; then mv /tmp/zsel/clip.orig /var/lib/zterm/clip; fi; for p in $(ps | grep " /usr/bin/zterm\$\| [z]term-run" | awk "{print \$1}"); do kill -9 $p 2>/dev/null; done; sleep 1; for p in $(ps | grep "[S]90panel start" | awk "{print \$1}"); do kill -9 $p; done; /etc/init.d/S90panel start >/dev/null 2>&1; rm -f /tmp/zsel_steps.sh' >/dev/null 2>&1 || true
}
trap 'limpa' EXIT
trap 'exit 1' INT TERM HUP

make -s -C "$D" arm
if $SSH 'test -e /etc/zterm/pin'; then echo "PIN_EXISTENTE no aparelho: parei sem tocar nele" >&2; exit 2; fi
$SSH 'mkdir -p /tmp/zsel && if [ -e /var/lib/zterm/clip ]; then cp -p /var/lib/zterm/clip /tmp/zsel/clip.orig; fi; true'
cat "$D/build/arm/zterm" | $SSH "cat > /usr/bin/zterm.new && chmod 755 /usr/bin/zterm.new && mv -f /usr/bin/zterm.new /usr/bin/zterm"
python3 -I "$D/test/dev_sel_plan.py" "$D" | $SSH 'cat > /tmp/zsel_steps.sh && chmod 755 /tmp/zsel_steps.sh'
printf '%s\n' "$PIN" | $SSH 'sh /tmp/zsel_steps.sh' > "$OUT" 2>&1 || true
if printf '%s\n' "$PIN" | grep -qFf - "$OUT"; then fail "PIN apareceu na saida do teste"; fi
cat "$OUT"

for n in t0 t1 sel_palavra copiou colou sel_abc recortou painel painel_colou; do
  $SSH "cat /tmp/zsel/$n.raw" > "$D/build/shots/sel_$n.raw" 2>/dev/null || true
  [ -s "$D/build/shots/sel_$n.raw" ] && python3 -I "$D/test/fb2png.py" "$D/build/shots/sel_$n.raw" "$D/build/shots/sel_$n.png"
  rm -f "$D/build/shots/sel_$n.raw"
done
grep -q "^ABRIU=1$" "$OUT" || fail "terminal nao abriu com o PIN criado"
grep -q "^CLIP=tailscale$" "$OUT" || fail "Ctrl+C nao copiou a palavra para /var/lib/zterm/clip"
grep -q "^CLIP_MODO=-rw-------$" "$OUT" || fail "modo do arquivo de copias nao e 0600"
grep -q "^FIM_ZTERM=0 WRAP=0$" "$OUT" || fail "zterm/zterm-run nao sairam"
echo "dev_sel: ok (ver as capturas sel_*.png)"
