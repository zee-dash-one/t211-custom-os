#!/bin/sh
# Desenha a gaveta do teclado no aparelho, uma camada por vez (3 s cada), captura cada uma
# e confere 5 pixels da camada ABC. Para o S90panel antes e o volta SEMPRE ao sair (trap).
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi

make -s -C "$D" arm
$SSH 'mkdir -p /tmp/zkbd'
cat "$D/build/arm/zkbd_demo" | $SSH 'cat > /tmp/zkbd/zkbd_demo && chmod 755 /tmp/zkbd/zkbd_demo'

$SSH <<'REMOTO'
trap 'exit 1' INT TERM HUP
trap '/etc/init.d/S90panel start' EXIT
/etc/init.d/S90panel stop
for l in 0 1 2; do
    /tmp/zkbd/zkbd_demo $l
    dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > /tmp/zkbd/fb$l.raw
    sleep 3
done
REMOTO

mkdir -p "$D/build/shots"
for l in 0 1 2; do
    $SSH "cat /tmp/zkbd/fb$l.raw" > "$D/build/shots/zkbd_$l.raw"
    python3 -I "$D/test/fb2png.py" "$D/build/shots/zkbd_$l.raw" "$D/build/shots/v_zkbd_$l.png"
    echo "$D/build/shots/v_zkbd_$l.png"
done
python3 -I "$D/test/probe_zkbd.py" "$D/build/shots/zkbd_0.raw"
rm -f "$D/build/shots/zkbd_0.raw" "$D/build/shots/zkbd_1.raw" "$D/build/shots/zkbd_2.raw"
