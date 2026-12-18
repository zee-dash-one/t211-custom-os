#!/bin/sh
# Prova NO APARELHO de que o modo troca (zterm --trocar-pin) nunca chega ao shell: o zterm de teste (com --shell)
# roda a troca e um marcador prova se abriu shell. Roteiro: shell_steps.sh. PINs aleatorios (nunca impressos).
# ZT_BIN=caminho troca o binario de teste (so para a mutacao do revisor). PARA se /etc/zterm/pin existir.
# Nao reinicia o aparelho; PINs de teste apagados no fim; painel volta sempre (trap).
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
OUT="$D/build/shots/shell_out.txt"
fail() { echo "FALHOU: $1" >&2; exit 1; }

G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi

set -- $(python3 -I -c 'import secrets
a = secrets.randbelow(10**12)
b = (a + 1 + secrets.randbelow(10**12 - 1)) % 10**12
print("%012d %012d" % (a, b))')
P1=$1; P2=$2

if [ -n "${ZT_BIN:-}" ]; then BIN=$ZT_BIN; else make -s -C "$D" arm zterm-test; BIN=$D/build/arm/zterm-test; fi
mkdir -p "$D/build/shots"
limpa() {
  $SSH 'rm -f /etc/zterm/pin /etc/zterm/pin.lock /etc/zterm/pin.lock.tmp /etc/zterm/pin.tmp; for p in $(ps | grep "[z]term-test" | awk "{print \$1}"); do kill -9 $p 2>/dev/null; done; sleep 1; if [ "$(ps | grep -c "[{]S90panel}")" != 1 ]; then /etc/init.d/S90panel stop >/dev/null 2>&1; for p in $(ps | grep "[{]S90panel}" | awk "{print \$1}"); do kill -9 $p 2>/dev/null; done; /etc/init.d/S90panel start >/dev/null 2>&1; sleep 1; fi; rm -rf /tmp/zshell' >/dev/null 2>&1 || true
}
$SSH 'mkdir -p /tmp/zshell' || fail "ssh sem /tmp"
trap limpa EXIT
trap 'exit 1' INT TERM HUP
cat "$BIN" | $SSH 'cat > /tmp/zshell/zterm-test && chmod 755 /tmp/zshell/zterm-test'
cat "$D/test/shell_steps.sh" | $SSH 'cat > /tmp/zshell/steps.sh && chmod 755 /tmp/zshell/steps.sh'
printf '%s\n%s\n' "$P1" "$P2" | $SSH 'sh /tmp/zshell/steps.sh' > "$OUT" 2>&1 || true
cat "$OUT"
if printf '%s\n%s\n' "$P1" "$P2" | grep -qFf - "$OUT"; then fail "PIN apareceu na saida do teste"; fi

grep -q "^CHK criar_rc=0 shell=0$" "$OUT" || fail "modo troca (criar): saiu sem 0 ou abriu shell"
grep -q "^CHK errado_rc=1 shell=0$" "$OUT" || fail "modo troca com PIN atual errado: ESC nao saiu com 1 ou abriu shell"
grep -q "^CHK trocar_rc=0 shell=0$" "$OUT" || fail "modo troca (trocar): saiu sem 0 ou abriu shell"
grep -q "^CHK pin1_shell=0$" "$OUT" || fail "PIN antigo abriu o shell"
grep -q "^CHK pin2_shell=1$" "$OUT" || fail "PIN novo nao abriu o shell"
grep -q "^steps: fim" "$OUT" || fail "roteiro nao chegou ao fim"
trap - EXIT
limpa
echo "dev_trocar_shell: ok (modo troca nao chega ao shell)"
