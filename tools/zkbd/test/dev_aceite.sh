#!/bin/sh
# ACEITE do terminal no aparelho (Tarefa 12). Substitui o dev_term.sh (desativado desde a T7). Roteiro:
#  1. PIN de teste aleatorio (12 digitos, nunca impresso, so pela entrada padrao), criado na primeira abertura
#  2. "clear" e "echo ação" pelo teclado virtual (ã pelo popup de segurar a); copiar a palavra e colar
#  3. dev_calc.sh: (12+3)*4 -> 60 enviado ao prompt; dev_macros.sh: macro Disco (df) executada
#  4. "exit" volta ao painel
# No fim confere: sem /etc/zterm/pin*, sem zterm vivo, 1 laco de S90panel, zterm.conf/macros/clip como antes.
# Guarda fail-closed ANTES de qualquer escrita: com /etc/zterm/pin existente, para sem tocar nele.
# Capturas em build/shots/aceite_*.png (git-ignored). Nao reinicia o aparelho.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
OUT="$D/build/shots/aceite_out.txt"
fail() { echo "FALHOU: $1" >&2; exit 1; }

G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi
PIN=$(python3 -I -c 'import secrets; print("%012d" % secrets.randbelow(10**12))')

limpa() {   # sempre: PIN de teste fora, clip restaurado, zterm morto; o wrapper religa o painel
  $SSH 'rm -f /etc/zterm/pin /etc/zterm/pin.lock /etc/zterm/pin.lock.tmp /etc/zterm/pin.tmp; rm -f /var/lib/zterm/clip.tmp; if [ -e /tmp/zaceite-orig/clip ]; then mv -f /tmp/zaceite-orig/clip /var/lib/zterm/clip; elif [ -e /tmp/zaceite-orig/clip.none ]; then rm -f /var/lib/zterm/clip; fi; for p in $(ps | grep " /usr/bin/zterm\$" | awk "{print \$1}"); do kill $p 2>/dev/null; done; sleep 8; if [ "$(ps | grep -c "[{]S90panel}")" != 1 ] || [ -n "$(ps | grep " /usr/bin/zterm\$")" ]; then for p in $(ps | grep " /usr/bin/zterm\$" | awk "{print \$1}"); do kill -9 $p 2>/dev/null; done; /etc/init.d/S90panel stop >/dev/null 2>&1; rm -rf /var/run/zterm-run.lock; /etc/init.d/S90panel start >/dev/null 2>&1; sleep 4; fi; rm -rf /tmp/zaceite /tmp/zaceite_steps.sh' >/dev/null 2>&1 || true
}

make -s -C "$D" arm
# estado de referencia (hash, nunca o conteudo): o fim tem de bater com o inicio
ANTES=$($SSH 'md5sum /etc/zterm/zterm.conf /etc/zterm/macros /var/lib/zterm/clip 2>/dev/null | awk "{print \$1, \$2}"; echo FIM_REF' 2>/dev/null) || fail "nao li o estado inicial"
$SSH 'mkdir -p /tmp/zaceite-orig && if [ -e /var/lib/zterm/clip ]; then cp -p /var/lib/zterm/clip /tmp/zaceite-orig/clip; else : > /tmp/zaceite-orig/clip.none; fi; true' || fail "backup do clip falhou"
trap 'limpa' EXIT
trap 'exit 1' INT TERM HUP
cat "$D/build/arm/zterm" | $SSH "cat > /usr/bin/zterm.new && chmod 755 /usr/bin/zterm.new && mv -f /usr/bin/zterm.new /usr/bin/zterm"
python3 -I "$D/test/dev_aceite_plan.py" "$D" > "$D/build/shots/aceite_plan.sh" || fail "roteiro nao gerou"
$SSH 'cat > /tmp/zaceite_steps.sh && chmod 755 /tmp/zaceite_steps.sh' < "$D/build/shots/aceite_plan.sh"
printf '%s\n' "$PIN" | $SSH 'sh /tmp/zaceite_steps.sh' > "$OUT" 2>&1 || true
if printf '%s\n' "$PIN" | grep -qFf - "$OUT"; then fail "PIN apareceu na saida do teste"; fi
cat "$OUT"
for n in popup popup2 digitou saida sel_palavra colou cancelou macros_padrao macros_disco_padrao; do
  $SSH "cat /tmp/zaceite/$n.raw" > "$D/build/shots/aceite_$n.raw" 2>/dev/null || true
  [ -s "$D/build/shots/aceite_$n.raw" ] && python3 -I "$D/test/fb2png.py" "$D/build/shots/aceite_$n.raw" "$D/build/shots/aceite_$n.png"
  rm -f "$D/build/shots/aceite_$n.raw"
done
grep -q "^ABRIU=1$" "$OUT" || fail "terminal nao abriu com o PIN criado"
grep -q "^SAIDA_ACENTO_OK=1$" "$OUT" || fail "roteiro nao chegou a saida de echo ação"
grep -q "^CLIP=ação$" "$OUT" || fail "copiar a palavra da saida nao gravou 'ação' em /var/lib/zterm/clip"
grep -q "^FIM_ZTERM=0 WRAP=0$" "$OUT" || fail "zterm/zterm-run nao sairam"
grep -q "^PAINEL_APOS_EXIT=1$" "$OUT" || fail "painel nao voltou depois do exit"
trap - EXIT
limpa
# o resto do aceite: calculadora e macro (cada roteiro cria o proprio PIN de teste e limpa no fim)
sh "$D/test/dev_calc.sh" || fail "calculadora (dev_calc.sh) falhou"
sh "$D/test/dev_macros.sh" || fail "macro Disco (dev_macros.sh) falhou"
# fim: estado final = inicio, sem PIN, sem zterm, 1 laco de painel
FIM=$($SSH 'md5sum /etc/zterm/zterm.conf /etc/zterm/macros /var/lib/zterm/clip 2>/dev/null | awk "{print \$1, \$2}"; echo PIN=$(test -e /etc/zterm/pin && echo 1 || echo 0); echo LACOS=$(ps | grep -c "[{]S90panel}"); echo ZTERM=$(ps | grep -c " /usr/bin/zterm$"); echo WRAP=$(ps | grep -c "[z]term-run")' 2>/dev/null) || fail "nao li o estado final"
echo "$FIM" | grep -q "^PIN=0$" || fail "sobrou /etc/zterm/pin no aparelho"
echo "$FIM" | grep -q "^ZTERM=0$" || fail "sobrou zterm vivo"
echo "$FIM" | grep -q "^WRAP=0$" || fail "sobrou zterm-run vivo"
echo "$FIM" | grep -q "^LACOS=1$" || fail "nao ha exatamente 1 laco de painel"
[ "$(printf '%s\n' "$ANTES" | grep -v FIM_REF)" = "$(printf '%s\n' "$FIM" | grep -v '^PIN=\|^LACOS=\|^ZTERM=\|^WRAP=')" ] || fail "zterm.conf, macros ou clip mudaram em relacao ao inicio"
echo "dev_aceite: ok (ver as capturas aceite_*.png e as de dev_calc/dev_macros)"
