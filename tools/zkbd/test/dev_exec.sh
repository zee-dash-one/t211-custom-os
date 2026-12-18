#!/bin/sh
# Teste de saida segura no aparelho (Tarefa 7). Usa zterm-test (build de teste); o produto nao aceita --shell.
#  1) sem PIN verificado nao existe shell: o zterm sai pelo --seconds (rc 1), sem sh -l, sem zumbi.
#  2) PIN criado na tela (12 digitos aleatorios, por entrada padrao), depois --shell inexistente:
#     "nao abriu o shell", rc 1, sem zumbi. Os PINs de teste sao apagados no fim (trap).
# Para o S90panel antes e o religa SEMPRE ao sair. Nao reinicia o aparelho.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
OUT="$D/build/shots/exec_out.txt"
fail() { echo "FALHOU: $1" >&2; exit 1; }
PIN=$(python3 -I -c 'import secrets; print("%012d" % secrets.randbelow(10**12))')
make -s -C "$D" arm zterm-test
mkdir -p "$D/build/shots"
G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then fail "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar"; fi
cat "$D/build/arm/zterm-test" | $SSH 'mkdir -p /tmp/zterm && cat > /tmp/zterm/zterm-test && chmod 755 /tmp/zterm/zterm-test'

# parte 1: sem PIN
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

# parte 2: PIN criado na tela, depois exec falho
cat > "$D/build/shots/exec_steps.sh" <<'REMOTO'
#!/bin/sh
set -eu
mkdir -p /tmp/zpin
read -r PIN
[ -e /etc/zterm/pin ] && { echo "PIN_EXISTENTE"; exit 2; }
trap 'rm -f /etc/zterm/pin /etc/zterm/pin.lock; /etc/init.d/S90panel start >/dev/null 2>&1' EXIT
trap 'exit 1' INT TERM HUP
T() { ztap "$1" "$2" >/dev/null; sleep 0.4; }
dig() { case "$1" in 0) T 652 579;; 1) T 652 532;; 2) T 733 532;; 3) T 813 532;; 4) T 652 485;; 5) T 733 485;; 6) T 813 485;; 7) T 652 438;; 8) T 733 438;; 9) T 813 438;; esac; }
digits() { s=$1; while [ -n "$s" ]; do c=${s%"${s#?}"}; dig "$c"; s=${s#?}; done; }
/etc/init.d/S90panel stop >/dev/null 2>&1 || true
/tmp/zterm/zterm-test --nograb --shell /caminho/inexistente/sh 2>/tmp/zpin/exec.err &
P=$!
sleep 2
digits "$PIN"; T 974 485; sleep 1
digits "$PIN"; T 974 485
set +e; wait $P; RC=$?; set -e
echo "RC_FALHA=$RC"
echo "ZUMBIS=$(ps | grep -c '[<]defunct[>]' || true)"
echo "SHELL_FILHO=$(ps | grep -c '[s]h -l' || true)"
echo "--- stderr"; cat /tmp/zpin/exec.err
REMOTO
mkdir -p /tmp/zpin 2>/dev/null || true
cat "$D/build/shots/exec_steps.sh" | $SSH 'cat > /tmp/zexec_steps.sh && chmod 755 /tmp/zexec_steps.sh'
printf '%s\n' "$PIN" | $SSH 'sh /tmp/zexec_steps.sh' > "$OUT" 2>&1 || true
cat "$OUT"
if printf '%s\n' "$PIN" | grep -qFf - "$OUT"; then fail "PIN apareceu na saida"; fi
grep -q "nao abriu o shell" "$OUT" || fail "falha do exec nao foi relatada"
grep -q "^RC_FALHA=1$" "$OUT" || fail "zterm com exec falho nao saiu com 1"
grep -q "^ZUMBIS=0$" "$OUT" || fail "exec falho: ha zumbi"
grep -q "^SHELL_FILHO=0$" "$OUT" || fail "exec falho: sobrou sh -l"
$SSH 'rm -f /tmp/zexec_steps.sh /tmp/zpin/exec.err; test ! -e /etc/zterm/pin && echo "limpo: sem pin"' | grep -q "limpo" || fail "PIN de teste sobrou no aparelho"
PN=$($SSH 'ps | grep -c "[S]90panel start" || true')
[ "$PN" = 1 ] || fail "painel: [$PN] loops de S90panel start (esperado 1)"
echo "dev_exec: ok"
