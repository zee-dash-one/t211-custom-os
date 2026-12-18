#!/bin/sh
# Prova host do zterm-run: dois TERM seguidos durante o cleanup ainda religam o painel, e o S90panel stop
# derruba o laco. Usa uma copia do wrapper com caminhos trocados por falsos (zterm que ignora TERM e um
# S90panel de mentira) numa pasta temporaria; busybox sh. Uso: test_wrapper_cleanup.sh [wrapper_fonte]
# Com o trap antigo (trap '' EXIT) o segundo TERM mata o cleanup e o teste falha.
set -u
SRC=${1:-$(cd "$(dirname "$0")/../../.." && pwd)/overlay/usr/bin/zterm-run}
BB=$(command -v busybox) || { echo "sem busybox"; exit 1; }
D=$(mktemp -d "${TMPDIR:-/tmp}/zrun.XXXXXX") || exit 1
# laços falsos vivos (lê /proc: o ps do host so mostra o nome do programa)
laco() { for p in /proc/[0-9]*; do tr '\0' ' ' < "$p/cmdline" 2>/dev/null | grep -F "$D/S90panel start" | grep -qv grep && echo "${p#/proc/}"; done; }
fail() { echo "FALHOU: $1" >&2; cleanup_all; exit 1; }
cleanup_all() { for p in $(laco); do kill -9 "$p" 2>/dev/null; done
  [ -f "$D/panel.pid" ] && kill -9 "$(cat "$D/panel.pid")" 2>/dev/null
  [ -f "$D/zt.pid" ] && kill -9 "$(cat "$D/zt.pid")" 2>/dev/null
  rm -rf "$D"; }

# zterm falso: ignora TERM (o derruba espera o teto de 1,5 s)
printf '#!/bin/sh\necho $$ > %s/zt.pid\ntrap "" TERM\nwhile :; do sleep 1; done\n' "$D" > "$D/zt"
# S90panel falso: start deixa um laco 'S90panel start' vivo; stop mata o pid
cat > "$D/S90panel" <<EOS
#!/bin/sh
case "\$1" in
  start) echo x >> $D/started; while :; do sleep 1; done & echo \$! > $D/panel.pid ;;
  stop) kill \$(cat $D/panel.pid 2>/dev/null) 2>/dev/null; true ;;
esac
EOS
chmod 755 "$D/zt" "$D/S90panel"
# copia do wrapper com caminhos apontando para a pasta de teste
sed -e "s|^LOCK=.*|LOCK=$D/lock|" -e "s|^ZTERM=.*|ZTERM=$D/zt|" -e "s|^PANEL=.*|PANEL=$D/S90panel|" \
    -e "s|/usr/bin/zterm|$D/zt|g" "$SRC" > "$D/zterm-run"
chmod 755 "$D/zterm-run"

"$BB" sh "$D/zterm-run" </dev/null >/dev/null 2>&1 &
W=$!
i=0; while [ ! -f "$D/zt.pid" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
[ -f "$D/zt.pid" ] || fail "zterm falso nao subiu"
kill -TERM "$W" 2>/dev/null
sleep 0.3
kill -TERM "$W" 2>/dev/null          # segundo TERM, durante o derruba
wait "$W" 2>/dev/null

# o painel tem de ter sido religado (restore) e o laco tem de existir
[ -f "$D/started" ] || fail "painel nao foi religado depois de dois TERM"
[ -n "$(laco)" ] || fail "nenhum laco do painel vivo apos religar"
# S90panel stop derruba o laco
"$D/S90panel" stop
sleep 0.5
[ -z "$(laco)" ] || fail "S90panel stop nao derrubou o laco"
cleanup_all
echo "test_wrapper_cleanup: ok"
