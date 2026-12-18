#!/bin/sh
# Captura o framebuffer do aparelho agora (sem parar o painel). Uso: devshot.sh NOME
# -> build/shots/v_NOME.png
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
mkdir -p "$D/build/shots"
ssh $H -p 22 root@192.168.2.46 'dd if=/dev/fb0 bs=4096 count=600 2>/dev/null' > "$D/build/shots/fb_$1.raw"
python3 -I "$D/test/fb2png.py" "$D/build/shots/fb_$1.raw" "$D/build/shots/v_$1.png"
rm -f "$D/build/shots/fb_$1.raw"
echo "$D/build/shots/v_$1.png"
