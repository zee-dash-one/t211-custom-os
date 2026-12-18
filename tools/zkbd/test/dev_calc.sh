#!/bin/sh
# Teste do painel numerico e da calculadora NO APARELHO (Tarefa 9): fn+# abre o painel, CALC: (12+3)*4 -> 60,
# 200+10% -> 220, 1/0 -> erro sem inserir, chip ISO/PT-BR regrava zterm.conf, popup do Enviar (numero puro).
# Usa o PIN de teste aleatorio (12 digitos, nunca impresso). PARA se /etc/zterm/pin existir.
# zterm.conf do aparelho e guardado em /tmp/zcalc-orig (fora do /tmp/zcalc que o roteiro apaga) e restaurado. S90panel volta sempre (trap).
# Capturas em build/shots/calc_*.png (git-ignored). Nao reinicia o aparelho.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
OUT="$D/build/shots/calc_out.txt"
fail() { echo "FALHOU: $1" >&2; exit 1; }
PIN=$(python3 -I -c 'import secrets; print("%012d" % secrets.randbelow(10**12))')

limpa() {   # sempre: PIN de teste fora, conf restaurado, zterm morto; o wrapper religa o painel
  $SSH 'rm -f /etc/zterm/pin /etc/zterm/pin.lock /etc/zterm/pin.lock.tmp /etc/zterm/pin.tmp; if [ -e /tmp/zcalc-orig/conf.orig ]; then mv /tmp/zcalc-orig/conf.orig /etc/zterm/zterm.conf; elif [ -e /tmp/zcalc-orig/conf.none ]; then rm -f /etc/zterm/zterm.conf; fi; for p in $(ps | grep " /usr/bin/zterm\$" | awk "{print \$1}"); do kill $p 2>/dev/null; done; sleep 8; if [ "$(ps | grep -c "[{]S90panel}")" != 1 ] || [ -n "$(ps | grep " /usr/bin/zterm\$")" ]; then for p in $(ps | grep " /usr/bin/zterm\$" | awk "{print \$1}"); do kill -9 $p 2>/dev/null; done; /etc/init.d/S90panel stop >/dev/null 2>&1; rm -rf /var/run/zterm-run.lock; /etc/init.d/S90panel start >/dev/null 2>&1; sleep 4; fi; rm -rf /tmp/zcalc /tmp/zcalc-orig /tmp/zdbg.txt /tmp/zcalc_steps.sh' >/dev/null 2>&1 || true
  $SSH 'echo PAINEL_LACOS=$(ps | grep -c "[{]S90panel}"); echo ZTERM_FINAL=$(ps | grep -c " /usr/bin/zterm$") WRAP_FINAL=$(ps | grep -c "[z]term-run")' > "$OUT.fim" 2>/dev/null || true
  cat "$OUT.fim" 2>/dev/null || true
}

make -s -C "$D" arm
G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi
$SSH 'mkdir -p /tmp/zcalc-orig; if [ -e /etc/zterm/zterm.conf ]; then cp -p /etc/zterm/zterm.conf /tmp/zcalc-orig/conf.orig; else : > /tmp/zcalc-orig/conf.none; fi; true'
trap 'limpa' EXIT
trap 'exit 1' INT TERM HUP
cat "$D/build/arm/zterm" | $SSH "cat > /usr/bin/zterm.new && chmod 755 /usr/bin/zterm.new && mv -f /usr/bin/zterm.new /usr/bin/zterm"
python3 -I "$D/test/dev_calc_plan.py" "$D" > "$D/build/shots/calc_plan.sh" || fail "roteiro nao gerou"
$SSH 'cat > /tmp/zcalc_steps.sh && chmod 755 /tmp/zcalc_steps.sh' < "$D/build/shots/calc_plan.sh"
printf '%s\n' "$PIN" | $SSH 'sh /tmp/zcalc_steps.sh' > "$OUT" 2>&1 || true
if printf '%s\n' "$PIN" | grep -qFf - "$OUT"; then fail "PIN apareceu na saida do teste"; fi
cat "$OUT"
for n in num_aberto calc_aberto calc_60 envio_60 calc_220 erro_1_0 chip_ptbr popup_envio popup3 swipe3 fn_envio ans_10 sinal_m10 erro_200 numero_longo num_erro fim; do
  $SSH "cat /tmp/zcalc/$n.raw" > "$D/build/shots/calc_$n.raw" 2>/dev/null || true
  [ -s "$D/build/shots/calc_$n.raw" ] && python3 -I "$D/test/fb2png.py" "$D/build/shots/calc_$n.raw" "$D/build/shots/calc_$n.png"
  rm -f "$D/build/shots/calc_$n.raw"
done
grep -q "^ABRIU=1$" "$OUT" || fail "terminal nao abriu com o PIN criado"
grep -q "^R1=60$" "$OUT" || fail "(12+3)*4 nao inseriu 60 no prompt"
grep -q "^R2=220$" "$OUT" || fail "200+10% nao inseriu 220 no prompt"
grep -q "^R3_BYTES=1$" "$OUT" || fail "1/0 inseriu alguma coisa (esperado so a linha vazia)"
grep -q "^CONF_PTBR=numfmt=ptbr$" "$OUT" || fail "chip nao regravou numfmt=ptbr em zterm.conf"
grep -q "^R4=1234567.891$" "$OUT" || fail "popup do Enviar: numero puro nao inseriu 1234567.891"
grep -q "^R5=60$" "$OUT" || fail "popup de 3 opcoes: resultado nao inseriu 60"
grep -q "^R6=60$" "$OUT" || fail "arrasto pra cima: popup nao abriu ou resultado nao inseriu (esperado 60)"
grep -q "^R7=42$" "$OUT" || fail "fn + Enviar nao abriu o popup (42 nao inserido)"
grep -q "^R8=10$" "$OUT" || fail "Ans nao usou o ultimo resultado (esperado 10)"
grep -q "^R9=-10$" "$OUT" || fail "sinal (±) nao trocou o numero (esperado -10)"
grep -q "^R10_BYTES=1$" "$OUT" || fail "10^200 inseriu alguma coisa (esperado so a linha vazia)"
grep -q "^R11=6.2831853072$" "$OUT" || fail "pi: 2π= nao deu 6.2831853072"
grep -q "^R12=0.25$" "$OUT" || fail "1/x: 4 1/x = nao deu 0.25"
grep -q "^R13=99999999999999.9$" "$OUT" || fail "numero longo (999999999999999/10) nao foi enviado inteiro"
grep -q "^CONF_COMENT=[1-9]" "$OUT" || fail "zterm.conf perdeu os comentarios"
trap - EXIT
limpa                                   # restaura o conf e grava o .fim ANTES de checar o estado final
grep -q "^PAINEL_LACOS=1$" "$OUT.fim" || fail "fim: nao ha exatamente 1 laco de painel"
grep -q "^ZTERM_FINAL=0 WRAP_FINAL=0$" "$OUT.fim" || fail "fim: sobrou zterm/zterm-run"
echo "dev_calc: ok (ver as capturas calc_*.png)"
