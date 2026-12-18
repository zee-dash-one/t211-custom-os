#!/bin/sh
# Roteiro do aparelho para o teclado (Tarefa 4). Injeta toques com ztap no zkbd-type e confere
# /var/log/zkbd-type.log: "oi aço" + Enter; ⌫ segurado 2 s apaga quase tudo de 30 letras; Caps por toque longo.
# Captura a tela com o texto digitado. Para o S90panel antes e o volta SEMPRE ao sair (trap).
# Pre-requisito: /usr/bin/ztap do aparelho novo (com hold/drag), deployado a parte.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi
fail() { echo "FALHOU: $1" >&2; exit 1; }

make -s -C "$D" arm
$SSH 'mkdir -p /tmp/zkbd'
cat "$D/build/arm/zkbd-type" | $SSH 'cat > /tmp/zkbd/zkbd-type && chmod 755 /tmp/zkbd/zkbd-type'

OUT=$($SSH <<'REMOTO'
P=""
trap 'exit 1' INT TERM HUP
trap 'kill "$P" 2>/dev/null; /etc/init.d/S90panel start' EXIT
/etc/init.d/S90panel stop
: > /var/log/zkbd-type.log
/tmp/zkbd/zkbd-type --seconds 90 --nograb &
P=$!
sleep 1
T() { ztap "$@" >/dev/null; sleep 0.3; }
# "oi aço" + Enter (coordenadas do layout ABC: o 826,438 · i 765,438 · espaço 571,579 · a 106,485 · ç 918,485 · Enter 981,485)
T 826 438; T 765 438; T 571 579; T 106 485; T 918 485; T 826 438
dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > /tmp/zkbd/type1.raw
T 981 485
# 30 letras x (198,532), depois ⌫ (966,438) segurado 2 s
for i in $(seq 30); do T 198 532; done
ztap hold 966 438 2000 >/dev/null; sleep 0.3
T 981 485
# Caps por toque longo em ⇧ (58,532) e a -> A
ztap hold 58 532 700 >/dev/null; sleep 0.3
T 106 485; T 981 485
sleep 1
echo "--- log"
cat /var/log/zkbd-type.log
echo "--- fim"
REMOTO
)

LOG=$(printf '%s\n' "$OUT" | sed -n '/^--- log$/,/^--- fim$/p' | sed '1d;$d')
L1=$(printf '%s\n' "$LOG" | sed -n 1p)
L2=$(printf '%s\n' "$LOG" | sed -n 2p)
L3=$(printf '%s\n' "$LOG" | sed -n 3p)
[ "$L1" = "oi aço" ] || fail "linha 1 = [$L1], esperado [oi aço]"
case "$L2" in ''|*[!x]*) fail "linha 2 deveria so ter x: [$L2]" ;; esac
[ "$(printf '%s' "$L2" | wc -c)" -le 10 ] || fail "⌫ segurado apagou pouco (sobraram $(printf '%s' "$L2" | wc -c) de 30): heartbeat ou repeticao falhou"
[ "$L3" = "A" ] || fail "caps por toque longo: linha 3 = [$L3], esperado [A]"
echo "dev_type: ok (linha1=[oi aço], ⌫ sobraram $(printf '%s' "$L2" | wc -c) de 30, caps=A)"

mkdir -p "$D/build/shots"
$SSH 'cat /tmp/zkbd/type1.raw' > "$D/build/shots/type1.raw"
python3 -I "$D/test/fb2png.py" "$D/build/shots/type1.raw" "$D/build/shots/type1.png"
echo "$D/build/shots/type1.png"
