#!/bin/sh
# Passos do teste de PIN NO APARELHO (Tarefa 7). Roda no tablet, chamado por dev_pin.sh.
# Recebe o PIN de teste (12 digitos) e um PIN errado pela entrada padrao: nunca por argv, nunca impressos.
# Sem set -x. Toques com ztap. Capturas em /tmp/zpin (o host puxa e converte).
set -eu
D=/tmp/zpin
mkdir -p "$D"
read -r PIN
read -r WRONG
cap() { dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > "$D/$1.raw"; }
T() { ztap "$1" "$2" >/dev/null; sleep 0.4; }
dig() {
  case "$1" in
    0) T 652 579 ;; 1) T 652 532 ;; 2) T 733 532 ;; 3) T 813 532 ;;
    4) T 652 485 ;; 5) T 733 485 ;; 6) T 813 485 ;; 7) T 652 438 ;;
    8) T 733 438 ;; 9) T 813 438 ;;
  esac
}
digits() { s=$1; while [ -n "$s" ]; do c=${s%"${s#?}"}; dig "$c"; s=${s#?}; done; }
ENTER_NUM() { T 974 485; }
TERMINAL() { T 784 42; }
# abre o terminal: toca TERMINAL ate o zterm-run aparecer (3 tentativas). OPEN_TRIES = toques dados.
open_term() {
  i=0
  while [ "$(n_wrap)" = 0 ] && [ $i -lt 3 ]; do TERMINAL; sleep 1.5; i=$((i+1)); done
  OPEN_TRIES=$i
  [ "$(n_wrap)" = 0 ] && echo "CHK abrir_falhou lock=$(test -d /var/run/zterm-run.lock && echo sim || echo nao) zgate=$(ps | grep -c '[z]gate')"
  return 0
}
n_start() { ps | grep -c '[S]90panel start' || true; }
n_sh()    { ps | grep -c '[s]h -l' || true; }
n_zt()    { ps | grep -c ' /usr/bin/zterm$' || true; }
n_wrap()  { ps | grep -c '[z]term-run' || true; }
wait_panel() {                    # ate 3 s: painel de volta (1 laco), sem zterm nem sh; imprime decimos
  i=0
  while { [ "$(n_start)" != 1 ] || [ "$(n_zt)" != 0 ] || [ "$(n_sh)" != 0 ]; } && [ $i -lt 30 ]; do sleep 0.1; i=$((i+1)); done
  sleep 0.6                        # o 'S90panel start' que religou ainda esta saindo: conta so o estado firme
  echo "$i"
}
# seguranca: nao toca num PIN real
if [ -e /etc/zterm/pin ]; then echo "PIN_EXISTENTE: parei sem tocar"; exit 2; fi
cleanup() {
  rm -f /etc/zterm/pin /etc/zterm/pin.lock /etc/zterm/pin.lock.tmp /etc/zterm/pin.tmp
  /etc/init.d/S90panel start >/dev/null 2>&1 || true
}
trap cleanup EXIT
trap 'exit 1' INT TERM HUP
sleep 2
echo "CHK zgate=$(ps | grep -c '[z]gate' || true) panel_antes=$(n_start)"

# 1) TERMINAL -> criar PIN (digitado, antes do Enter: so pontos) -> repetir -> terminal abre
open_term; echo "CHK abrir_tentativas=$OPEN_TRIES"
digits "$PIN"; sleep 0.5; cap typing; ENTER_NUM; sleep 0.8; cap create0
digits "$PIN"; ENTER_NUM; sleep 2
cap term_open
echo "CHK terminal_aberto_sh=$(n_sh) zterm=$(n_zt) panel_sumiu=$(n_start)"

# 2) instancia unica: segundo zterm-run sai na hora e nao cria outro terminal
RC2=0; /usr/bin/zterm-run </dev/null >/dev/null 2>&1 || RC2=$?; echo "CHK segunda_rc=$RC2 zterm_depois=$(n_zt)"

# 3) exit + Enter -> painel volta, nada sobra
T 259 438; T 198 532; T 765 438; T 381 438; T 981 485
echo "CHK saida_tempo_decimos=$(wait_panel) panel=$(n_start) sh=$(n_sh) zterm=$(n_zt) wrap=$(n_wrap)"
# I1: depois da saida normal o S90panel stop tem de derrubar o laco, e o start religa exatamente 1
/etc/init.d/S90panel stop >/dev/null 2>&1; sleep 1; echo "CHK stop_normal_loops=$(n_start)"
/etc/init.d/S90panel start >/dev/null 2>&1; sleep 1; echo "CHK start_normal_loops=$(n_start)"

# 4) relancar -> pede PIN -> 5 errados -> bloqueio na tela, sem shell
open_term; cap ask
i=0; while [ $i -lt 5 ]; do digits "$WRONG"; ENTER_NUM; sleep 1; i=$((i+1)); done
sleep 0.5; cap lock5
echo "CHK bloqueio_sh=$(n_sh) zterm=$(n_zt)"
sleep 3; cap lock5b                 # M5: o contador tem de ter descido nestes 3 s


# 5) kill -9 do zterm (esta na tela de bloqueio) -> painel em <= 3 s
ZP=$(ps | grep ' /usr/bin/zterm$' | grep -v grep | awk '{print $1}' | head -1)
kill -9 "$ZP" 2>/dev/null || true
echo "CHK kill9_zterm_decimos=$(wait_panel) panel=$(n_start) wrap=$(n_wrap) zterm=$(n_zt)"

# 6) bloqueio persiste apos o restart do zterm
open_term; cap lock_persist
echo "CHK bloqueio_persiste_sh=$(n_sh)"
sleep 31

# 7) depois do bloqueio: PIN certo abre o terminal; kill -9 do zterm-run -> painel em <= 3 s, sem zterm orfao
open_term; digits "$PIN"; ENTER_NUM; sleep 2
echo "CHK pos_bloqueio_sh=$(n_sh) zterm=$(n_zt) wrap=$(n_wrap)"
WP=$(cat /var/run/zterm-run.lock/pid 2>/dev/null || true)
kill -9 "$WP" 2>/dev/null || true
echo "CHK kill9_wrap_decimos=$(wait_panel) panel=$(n_start) zterm=$(n_zt) sh=$(n_sh)"
# I1 depois de kill -9 do zterm-run
/etc/init.d/S90panel stop >/dev/null 2>&1; sleep 1; echo "CHK stop_kill9_loops=$(n_start)"
/etc/init.d/S90panel start >/dev/null 2>&1; sleep 1; echo "CHK start_kill9_loops=$(n_start)"

# 8) lock de instancia com pid morto (pid reciclado/sobra): o zterm-run tem de subir mesmo assim
mkdir -p /var/run/zterm-run.lock && echo 999999 > /var/run/zterm-run.lock/pid
open_term; echo "CHK lock_morto_sobe=$(n_wrap)"
WP=$(cat /var/run/zterm-run.lock/pid 2>/dev/null || true)
kill -9 "$WP" 2>/dev/null || true
echo "CHK lock_morto_fim_decimos=$(wait_panel) panel=$(n_start) zterm=$(n_zt)"

# 9) PIN corrompido: forca criar, sem shell
printf 'garbage\n' > /etc/zterm/pin
open_term; cap corrupt
echo "CHK corrompido_sh=$(n_sh) zterm=$(n_zt)"
WP=$(cat /var/run/zterm-run.lock/pid 2>/dev/null || true)
kill -9 "$WP" 2>/dev/null || true
echo "CHK corrompido_fim_decimos=$(wait_panel) panel=$(n_start) zterm=$(n_zt)"
echo "steps: fim"
