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

limpa() {   # sempre: PIN de teste fora, clip restaurado. So mata o zterm (o wrapper religa o painel sozinho);
            # se nao sobrou 1 laco de painel, zera o LOCK do wrapper e refaz o start (idempotente)
  $SSH 'rm -f /etc/zterm/pin /etc/zterm/pin.lock /etc/zterm/pin.lock.tmp /etc/zterm/pin.tmp; rm -f /var/lib/zterm/clip /var/lib/zterm/clip.tmp; if [ -e /tmp/zsel/clip.orig ]; then mv /tmp/zsel/clip.orig /var/lib/zterm/clip; fi; for p in $(ps | grep " /usr/bin/zterm\$" | awk "{print \$1}"); do kill $p 2>/dev/null; done; sleep 8; if [ "$(ps | grep -c "[{]S90panel}")" != 1 ] || [ -n "$(ps | grep " /usr/bin/zterm\$")" ]; then for p in $(ps | grep " /usr/bin/zterm\$" | awk "{print \$1}"); do kill -9 $p 2>/dev/null; done; /etc/init.d/S90panel stop >/dev/null 2>&1; rm -rf /var/run/zterm-run.lock; /etc/init.d/S90panel start >/dev/null 2>&1; sleep 4; fi; rm -f /tmp/zsel_steps.sh' >/dev/null 2>&1 || true
  $SSH 'P=$(cat /var/run/panel.pid 2>/dev/null); kill -0 "$P" 2>/dev/null && echo PAINEL_VIVO=1 || echo PAINEL_VIVO=0; echo PAINEL_LACOS=$(ps | grep -c "[{]S90panel}"); echo ZTERM_FINAL=$(ps | grep -c " /usr/bin/zterm$") WRAP_FINAL=$(ps | grep -c "[z]term-run")' > "$OUT.fim" 2>/dev/null || true
  cat "$OUT.fim" 2>/dev/null || true
}

make -s -C "$D" arm
G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi
$SSH 'mkdir -p /tmp/zsel && if [ -e /var/lib/zterm/clip ]; then cp -p /var/lib/zterm/clip /tmp/zsel/clip.orig; fi; true'
trap 'limpa' EXIT
trap 'exit 1' INT TERM HUP
cat "$D/build/arm/zterm" | $SSH "cat > /usr/bin/zterm.new && chmod 755 /usr/bin/zterm.new && mv -f /usr/bin/zterm.new /usr/bin/zterm"
python3 -I "$D/test/dev_sel_plan.py" "$D" > "$D/build/shots/sel_plan.sh" || fail "roteiro nao gerou"
$SSH 'cat > /tmp/zsel_steps.sh && chmod 755 /tmp/zsel_steps.sh' < "$D/build/shots/sel_plan.sh"
printf '%s\n' "$PIN" | $SSH 'sh /tmp/zsel_steps.sh' > "$OUT" 2>&1 || true
if printf '%s\n' "$PIN" | grep -qFf - "$OUT"; then fail "PIN apareceu na saida do teste"; fi
cat "$OUT"

for n in t0 meio_antes meio_recortou t1 pt_bar sel_palavra sel_arrasto copiou colou sel_abc recortou painel painel_colou copiou_rapido; do
  $SSH "cat /tmp/zsel/$n.raw" > "$D/build/shots/sel_$n.raw" 2>/dev/null || true
  [ -s "$D/build/shots/sel_$n.raw" ] && python3 -I "$D/test/fb2png.py" "$D/build/shots/sel_$n.raw" "$D/build/shots/sel_$n.png"
  rm -f "$D/build/shots/sel_$n.raw"
done
grep -q "^ABRIU=1$" "$OUT" || fail "terminal nao abriu com o PIN criado"
grep -q "^CLIP=tailscale$" "$OUT" || fail "Ctrl+C nao copiou a palavra para /var/lib/zterm/clip"
grep -q "^CLIP_MODO=-rw-------$" "$OUT" || fail "modo do arquivo de copias nao e 0600"
grep -q "^FIM_ZTERM=0 WRAP=0$" "$OUT" || fail "zterm/zterm-run nao sairam"
grep -q "^CLIP_ARRASTO=12|tailscale|#||$" "$OUT" || fail "arrastar a alca do fim nao pegou a linha de baixo (ver sel_arrasto.png)"
grep -q "^MEIO=abc$" "$OUT" || fail "Recortar no meio da linha nao apagou so 'xyz' (ver meio_*.png)"
trap - EXIT
limpa
grep -q "^PAINEL_LACOS=1$" "$OUT.fim" || fail "fim: nao ha exatamente 1 laco de painel"
grep -q "^ZTERM_FINAL=0 WRAP_FINAL=0$" "$OUT.fim" || fail "fim: sobrou zterm/zterm-run"
grep -q "^PAINEL_VIVO=1$" "$OUT.fim" || fail "fim: pid do pidfile nao esta vivo"
grep -q "^PAINEL_APOS_EXIT=1$" "$OUT" || fail "painel nao voltou depois do exit"
echo "dev_sel: ok (ver as capturas sel_*.png)"
