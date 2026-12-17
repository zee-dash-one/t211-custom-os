#!/bin/sh
# Teste do relato de falha do exec no terminal (Tarefa 6, rodada 2). Roda no aparelho:
#   zterm --shell /caminho/inexistente  -> tem de sair com 1 e imprimir "nao abriu o shell"
#   zterm (shell padrao, sem tecla)     -> tem de rodar e sair com 0 no --seconds (EOF = sucesso)
# Para o S90panel antes e o volta SEMPRE ao sair (trap com kill limitado). Nao reinicia o aparelho.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
fail() { echo "FALHOU: $1" >&2; exit 1; }
make -s -C "$D" arm
cat "$D/build/arm/zterm" | $SSH 'mkdir -p /tmp/zterm && cat > /tmp/zterm/zterm && chmod 755 /tmp/zterm/zterm'
$SSH 'sh -s' <<'REMOTO' > "$D/build/shots/exec_out.txt" 2>&1 || true
P=""
trap 'kill $P 2>/dev/null; i=0; while kill -0 $P 2>/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done; kill -9 $P 2>/dev/null; wait $P 2>/dev/null; /etc/init.d/S90panel start' EXIT
/etc/init.d/S90panel stop >/dev/null 2>&1 || true
/tmp/zterm/zterm --nograb --seconds 3 --shell /caminho/inexistente/sh; echo "RC_FALHA=$?"
/tmp/zterm/zterm --nograb --seconds 3; echo "RC_OK=$?"
echo "ZUMBIS=$(ps | grep -c '[<]defunct[>]' || true)"
REMOTO
cat "$D/build/shots/exec_out.txt"
grep -q "nao abriu o shell" "$D/build/shots/exec_out.txt" || fail "falha do exec nao foi relatada"
grep -q "RC_FALHA=1" "$D/build/shots/exec_out.txt" || fail "zterm com exec falho nao saiu com 1"
grep -q "RC_OK=0" "$D/build/shots/exec_out.txt" || fail "zterm com shell padrao nao saiu com 0"
PN=$($SSH 'ps | grep -c "[S]90panel start" || true')
[ "$PN" = 1 ] || fail "painel: [$PN] loops de S90panel start (esperado 1)"
echo "dev_exec: ok"
