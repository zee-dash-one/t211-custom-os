#!/bin/sh
# Desenha os glifos cobertos no aparelho, em paginas de 140, e captura cada uma em build/shots/.
# Para o S90panel antes e o volta SEMPRE ao sair (trap), mesmo em falha.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi
FONTES=/usr/share/fonts/truetype

python3 -I "$D/test/glyph_check.py" >/dev/null          # gera build/glyphs.txt; falha se faltar glifo
make -s -C "$D" arm
N=$(wc -l < "$D/build/glyphs.txt")
PAGINAS=$(( (N + 139) / 140 ))

$SSH 'mkdir -p /usr/share/fonts/ztw /tmp/zkbd'
for f in dejavu/DejaVuSans.ttf freefont/FreeSans.ttf dejavu/DejaVuMathTeXGyre.ttf dejavu/DejaVuSansMono.ttf; do
    cat "$FONTES/$f" | $SSH "cat > /usr/share/fonts/ztw/$(basename "$f")"
done
cat "$D/build/arm/dev_glyphs" | $SSH 'cat > /tmp/zkbd/dev_glyphs && chmod 755 /tmp/zkbd/dev_glyphs'
cat "$D/build/glyphs.txt" | $SSH 'cat > /tmp/zkbd/glifos.txt'

$SSH "sh -s $PAGINAS" <<'REMOTO'
trap '/etc/init.d/S90panel start' EXIT
/etc/init.d/S90panel stop
p=0
while [ "$p" -lt "$1" ]; do
    /tmp/zkbd/dev_glyphs "$p" < /tmp/zkbd/glifos.txt
    dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > /tmp/zkbd/fb$p.raw
    p=$((p + 1))
done
REMOTO

mkdir -p "$D/build/shots"
p=0
while [ "$p" -lt "$PAGINAS" ]; do
    $SSH "cat /tmp/zkbd/fb$p.raw" > "$D/build/shots/glifos_$p.raw"
    python3 -I "$D/test/fb2png.py" "$D/build/shots/glifos_$p.raw" "$D/build/shots/v_glifos_$p.png"
    rm -f "$D/build/shots/glifos_$p.raw"
    echo "$D/build/shots/v_glifos_$p.png"
    p=$((p + 1))
done
