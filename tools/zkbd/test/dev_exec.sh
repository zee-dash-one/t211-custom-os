#!/bin/sh
# Teste de saida segura no aparelho (Tarefa 7): sem PIN verificado NAO existe shell, o zterm sai
# sozinho pelo --seconds e o painel volta. Usa zterm-test (build de teste); o produto nao aceita --shell.
# Para o S90panel antes e o religa SEMPRE ao sair (trap EXIT; INT/TERM/HUP saem por ele). Nao reinicia o aparelho.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
OUT="$D/build/shots/exec_out.txt"
fail() { echo "FALHOU: $1" >&2; exit 1; }
make -s -C "$D" arm zterm-test
mkdir -p "$D/build/shots"
cat "$D/build/arm/zterm-test" | $SSH 'mkdir -p /tmp/zterm && cat > /tmp/zterm/zterm-test && chmod 755 /tmp/zterm/zterm-test'
$SSH 'sh -s' <<'REMOTO' > "$OUT" 2>&1 || true
trap '/etc/init.d/S90panel start >/dev/null 2>&1' EXIT
trap 'exit 1' INT TERM HUP
/etc/init.d/S90panel stop >/dev/null 2>&1 || true
/tmp/zterm/zterm-test --nograb --seconds 3; echo "RC_SEM_PIN=$?"
echo "SHELL_FILHO=$(ps | grep -c '[s]h -l' || true)"
echo "ZUMBIS=$(ps | grep -c '[<]defunct[>]' || true)"
REMOTO
cat "$OUT"
grep -q "^RC_SEM_PIN=1$" "$OUT" || fail "zterm sem PIN verificado nao saiu com 1"
grep -q "^SHELL_FILHO=0$" "$OUT" || fail "ha shell (sh -l) sem PIN verificado"
grep -q "^ZUMBIS=0$" "$OUT" || fail "ha processo zumbi"
PN=$($SSH 'ps | grep -c "[S]90panel start" || true')
[ "$PN" = 1 ] || fail "painel: [$PN] loops de S90panel start (esperado 1)"
echo "dev_exec: ok"
