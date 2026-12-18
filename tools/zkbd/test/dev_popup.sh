#!/bin/sh
# Roteiro do aparelho para o popup de variantes (Tarefa 5). Abre os popups de e (segurar), s (arrasto pra cima)
# e ⌫ (arrasto pra cima), captura cada um (build/shots/pop_*.png) e confere "oi ação" no log do zkbd-type:
# o, i, espaço, a, ç, segurar a -> escolhe ã no popup, o, Enter.
# Para o S90panel antes e o volta SEMPRE ao sair (trap). Nao reinicia o aparelho.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi
fail() { echo "FALHOU: $1" >&2; exit 1; }

make -s -C "$D" arm
$SSH 'mkdir -p /tmp/zkbd /etc/zterm'
cat "$D/build/arm/zkbd-type" | $SSH 'cat > /tmp/zkbd/zkbd-type && chmod 755 /tmp/zkbd/zkbd-type'
# configuracao: so se o aparelho nao tiver (e do Hil; nao sobrescreve)
# grava em arquivo temporario e so troca quando a copia termina (falha no meio nao deixa vazio)
$SSH 'test -s /etc/zterm/variants || { cat > /etc/zterm/variants.tmp && mv /etc/zterm/variants.tmp /etc/zterm/variants; }' < "$D/data/variants.conf"
$SSH 'test -s /etc/zterm/zterm.conf || { cat > /etc/zterm/zterm.conf.tmp && mv /etc/zterm/zterm.conf.tmp /etc/zterm/zterm.conf; }' < "$D/../../overlay/etc/zterm/zterm.conf"

OUT=$($SSH <<'REMOTO'
P=""
trap 'exit 1' INT TERM HUP
trap 'kill "$P" 2>/dev/null; /etc/init.d/S90panel start' EXIT
/etc/init.d/S90panel stop
: > /var/log/zkbd-type.log
: > /tmp/zkbd/popup.err
/tmp/zkbd/zkbd-type --seconds 150 --nograb 2>/tmp/zkbd/popup.err &
P=$!
sleep 1
T() { ztap "$@" >/dev/null; sleep 0.3; }
shot() { dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > "/tmp/zkbd/$1.raw"; }
# popup de e: segurar 450 ms (centro da tecla e: 259,438); solta fora das celulas, fica aberto
ztap hold 259 438 450 >/dev/null; sleep 0.5; shot pop_e
T 900 120                                   # toque fora fecha sem digitar
# popup de s: arrasto pra cima 20 px em 150 ms (centro da tecla s: 167,485)
ztap drag 167 485 167 465 150 >/dev/null; sleep 0.5; shot pop_s
T 900 120
# popup de ⌫: arrasto pra cima (centro 966,438)
ztap drag 966 438 966 418 150 >/dev/null; sleep 0.5; shot pop_bk
T 900 120
# "oi ação": o i espaço a ç; segurar a; escolher ã pela posicao lida do popup; o; Enter
T 826 438; T 765 438; T 571 579; T 106 485; T 918 485
ztap hold 106 485 450 >/dev/null; sleep 0.5
set -- $(awk '$1=="C" && $6=="ã" {x=$2+int($4/2); y=$3+int($5/2)} END {print x, y}' /tmp/zkbd/popup.err)
[ -n "${1:-}" ] || { echo "sem celula ã no popup"; exit 1; }
echo "celula ã em $1,$2"
T "$1" "$2"
T 826 438; T 981 485
sleep 1
echo "--- log"
cat /var/log/zkbd-type.log
echo "--- err"
cat /tmp/zkbd/popup.err
echo "--- fim"
REMOTO
)

LOG=$(printf '%s\n' "$OUT" | sed -n '/^--- log$/,/^--- err$/p' | sed '1d;$d')
L1=$(printf '%s\n' "$LOG" | sed -n 1p)
[ "$L1" = "oi ação" ] || fail "linha 1 do log = [$L1], esperado [oi ação]"
mkdir -p "$D/build/shots"
printf '%s\n' "$OUT" | sed -n '/^--- err$/,/^--- fim$/p' | sed '1d;$d' > "$D/build/shots/popup.err"
for n in pop_e pop_s pop_bk; do
    $SSH "cat /tmp/zkbd/$n.raw" > "$D/build/shots/$n.raw"
    python3 -I "$D/test/fb2png.py" "$D/build/shots/$n.raw" "$D/build/shots/$n.png"
    echo "$D/build/shots/$n.png"
done
echo "dev_popup: ok (log=[oi ação]; popups e, s, ⌫ capturados)"
