#!/bin/sh
# Passos do teste "modo troca nunca chega ao shell" NO APARELHO (dev_trocar_shell.sh). Roda no tablet.
# Recebe PIN1 e PIN2 pela entrada padrao (nunca argv, nunca impressos). BIN = zterm de teste (--shell).
# marca.sh cria SHELL_ABRIU quando um shell e aberto: se o modo troca chegasse ao shell, o arquivo apareceria.
set -eu
D=/tmp/zshell
BIN=$D/zterm-test
read -r P1
read -r P2
T() { ztap "$1" "$2" >/dev/null; sleep 0.8; }
dig() {
  case "$1" in
    0) T 652 579 ;; 1) T 652 532 ;; 2) T 733 532 ;; 3) T 813 532 ;;
    4) T 652 485 ;; 5) T 733 485 ;; 6) T 813 485 ;; 7) T 652 438 ;;
    8) T 733 438 ;; 9) T 813 438 ;;
  esac
}
digits() { s=$1; while [ -n "$s" ]; do c=${s%"${s#?}"}; dig "$c"; s=${s#?}; done; }
ENTER_PIN() { T 974 485; }
ESC_PIN() { T 43 438; }
marca() { test -e $D/SHELL_ABRIU && echo 1 || echo 0; }
rodar() {   # $1 = argumentos do zterm; devolve o rc em RC
  rm -f $D/SHELL_ABRIU
  "$BIN" "$@" --shell $D/marca.sh </dev/null >$D/log.txt 2>&1 &
  ZP=$!
  sleep 1.5
}
sair() { RC=0; wait $ZP || RC=$?; }

cat > $D/marca.sh <<'SH'
#!/bin/sh
touch /tmp/zshell/SHELL_ABRIU
sleep 20
SH
chmod 755 $D/marca.sh

# 1) sem PIN: a troca cria PIN1 (dois toques), sai com 0 e NAO abre shell
rodar --trocar-pin
digits "$P1"; ENTER_PIN; sleep 0.5; digits "$P1"; ENTER_PIN; sleep 4
sair; echo "CHK criar_rc=$RC shell=$(marca)"

# 2) PIN1 atual: troca para PIN2 (sem shell). Com PIN1 errado o modo nao troca e nao abre shell
rodar --trocar-pin
digits "$P2"; ENTER_PIN; sleep 1; ESC_PIN; sleep 1
sair; echo "CHK errado_rc=$RC shell=$(marca)"
rodar --trocar-pin
digits "$P1"; ENTER_PIN; sleep 1
digits "$P2"; ENTER_PIN; sleep 0.5; digits "$P2"; ENTER_PIN; sleep 4
sair; echo "CHK trocar_rc=$RC shell=$(marca)"

# 3) so o PIN2 abre o terminal normal; o PIN1 nao
rodar
digits "$P1"; ENTER_PIN; sleep 2; echo "CHK pin1_shell=$(marca)"
ESC_PIN; sair
rodar
digits "$P2"; ENTER_PIN; sleep 2; echo "CHK pin2_shell=$(marca)"
kill $ZP 2>/dev/null || true; sair
rm -f $D/SHELL_ABRIU
echo "steps: fim"
