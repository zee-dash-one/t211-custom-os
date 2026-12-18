#!/bin/sh
# Trava por inatividade NO APARELHO (Ruling 38), com travar_min=1 so durante o teste (zterm.conf restaurado).
# Roteiro: dev_trava_plan.py (ver o cabecalho). PIN de teste aleatorio de 12 digitos, so pela entrada padrao.
# Guarda fail-closed ANTES de qualquer escrita: com /etc/zterm/pin existente, para sem tocar nele.
# No fim: sem /etc/zterm/pin*, sem zterm, 1 laco de painel, zterm.conf igual ao inicio. Capturas em
# build/shots/trava_*.png (git-ignored). Nao reinicia o aparelho. Leva ~5 min (tres esperas de 1 min).
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
OUT="$D/build/shots/trava_out.txt"
fail() { echo "FALHOU: $1" >&2; exit 1; }

G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi
PIN=$(python3 -I -c 'import secrets; print("%012d" % secrets.randbelow(10**12))')

limpa() {   # sempre: PIN de teste fora, conf restaurado, zterm morto, painel de pe (1 laco)
  $SSH 'rm -f /etc/zterm/pin /etc/zterm/pin.lock /etc/zterm/pin.lock.tmp /etc/zterm/pin.tmp /root/zt; if [ -e /tmp/ztrava-orig/zterm.conf ]; then cp -p /tmp/ztrava-orig/zterm.conf /etc/zterm/zterm.conf.new && mv -f /etc/zterm/zterm.conf.new /etc/zterm/zterm.conf && rm -rf /tmp/ztrava-orig; elif [ -e /tmp/ztrava-orig/none ]; then rm -f /etc/zterm/zterm.conf; rm -rf /tmp/ztrava-orig; fi; for p in $(ps | grep " /usr/bin/zterm\$" | awk "{print \$1}"); do kill $p 2>/dev/null; done; sleep 8; if [ "$(ps | grep -c "[{]S90panel}")" != 1 ] || [ -n "$(ps | grep " /usr/bin/zterm\$")" ]; then for p in $(ps | grep " /usr/bin/zterm\$" | awk "{print \$1}"); do kill -9 $p 2>/dev/null; done; /etc/init.d/S90panel stop >/dev/null 2>&1; rm -rf /var/run/zterm-run.lock; /etc/init.d/S90panel start >/dev/null 2>&1; sleep 4; fi; rm -rf /tmp/ztrava /tmp/ztrava_steps.sh' >/dev/null 2>&1 || true
}

make -s -C "$D" arm
mkdir -p "$D/build/shots"
ANTES=$($SSH 'md5sum /etc/zterm/zterm.conf 2>/dev/null | awk "{print \$1}"; echo FIM_REF' 2>/dev/null) || fail "nao li o estado inicial"
# backup do conf; se nao der, nada foi alterado
$SSH 'mkdir -p /tmp/ztrava-orig && if [ -e /etc/zterm/zterm.conf ]; then cp -p /etc/zterm/zterm.conf /tmp/ztrava-orig/zterm.conf; else : > /tmp/ztrava-orig/none; fi' || fail "backup do zterm.conf falhou: nada foi alterado"
trap 'limpa' EXIT
trap 'exit 1' INT TERM HUP
# travar_min=1 so no teste (a linha antiga sai; o resto fica)
$SSH 'f=/etc/zterm/zterm.conf; { grep -v "^[[:space:]]*travar_min[[:space:]]*=" "$f" 2>/dev/null || true; echo travar_min=1; } > "$f.new" && chmod 600 "$f.new" && mv -f "$f.new" "$f"' || fail "nao gravei travar_min=1"
cat "$D/build/arm/zterm" | $SSH "cat > /usr/bin/zterm.new && chmod 755 /usr/bin/zterm.new && mv -f /usr/bin/zterm.new /usr/bin/zterm"
python3 -I "$D/test/dev_trava_plan.py" "$D" > "$D/build/shots/trava_plan.sh" || fail "roteiro nao gerou"
$SSH 'cat > /tmp/ztrava_steps.sh && chmod 755 /tmp/ztrava_steps.sh' < "$D/build/shots/trava_plan.sh"
printf '%s\n' "$PIN" | $SSH 'sh /tmp/ztrava_steps.sh' > "$OUT" 2>&1 || true
if printf '%s\n' "$PIN" | grep -qFf - "$OUT"; then fail "PIN apareceu na saida do teste"; fi
cat "$OUT"
for n in aberto travado_a travado_b travado_teclas destravado travado2 travado3; do
  $SSH "cat /tmp/ztrava/$n.raw" > "$D/build/shots/trava_$n.raw" 2>/dev/null || true
  [ -s "$D/build/shots/trava_$n.raw" ] && python3 -I "$D/test/fb2png.py" "$D/build/shots/trava_$n.raw" "$D/build/shots/trava_$n.png"
  rm -f "$D/build/shots/trava_$n.raw"
done
chk() { grep -q "^$1$" "$OUT" || fail "$2"; }
chk "ABRIU=1" "terminal nao abriu com o PIN criado (1o digito segurado, OK confirmando)"
chk "SH1_VIVO=1" "shell nao achado"
chk "CAT_VIVO=1" "cat > in nao comecou (digitacao de 'sh zt')"
chk "TRAVOU_ZTERM=1" "zterm saiu em vez de travar"
chk "LIDO=1 LIDO_S=[0-9]*" "saida do shell nao foi lida durante a trava (seq bloqueou)"
chk "TELA_IGUAL=1" "algo foi desenhado na tela travada quando o shell escreveu"
chk "TELA_MUDOU=1" "a tela nao mudou ao travar"
chk "MESMO_SHELL=1" "o shell nao e o mesmo durante a trava"
chk "IN_TRAVADO=0" "tecla na trava chegou ao shell"
chk "IN_DEPOIS=x" "depois do PIN certo a tecla nao chegou ao shell (nao destravou?)"
chk "CAT_FIM=0" "Ctrl+D nao encerrou o cat"
chk "ESC_ZTERM=0 ESC_SH=0 ESC_PAINEL=1" "ESC na trava nao saiu do terminal / painel nao voltou"
chk "ABRIU3=1" "terminal nao abriu com o PIN pedido"
chk "SH3_VIVO=1" "shell da fase 3 nao achado"
chk "APAGADO_ZTERM=0 APAGADO_SH=0 APAGADO_PIN=0 APAGADO_PAINEL=1" "PIN apagado na trava: nao fechou, criou PIN ou painel nao voltou"
chk "APAGADO_LOG=1" "PIN apagado na trava: sem a linha no /var/log/zterm.log"
chk "steps: fim" "roteiro nao chegou ao fim"
trap - EXIT
limpa
FIM=$($SSH 'md5sum /etc/zterm/zterm.conf 2>/dev/null | awk "{print \$1}"; echo PIN=$(test -e /etc/zterm/pin && echo 1 || echo 0); echo LACOS=$(ps | grep -c "[{]S90panel}"); echo ZTERM=$(ps | grep -c " /usr/bin/zterm$")' 2>/dev/null) || fail "nao li o estado final"
echo "$FIM" | grep -q "^PIN=0$" || fail "sobrou /etc/zterm/pin"
echo "$FIM" | grep -q "^ZTERM=0$" || fail "sobrou zterm vivo"
echo "$FIM" | grep -q "^LACOS=1$" || fail "nao ha exatamente 1 laco de painel"
[ "$(printf '%s\n' "$ANTES" | grep -v FIM_REF)" = "$(printf '%s\n' "$FIM" | head -1)" ] || fail "zterm.conf mudou em relacao ao inicio"
echo "dev_trava: ok (ver build/shots/trava_*.png)"
