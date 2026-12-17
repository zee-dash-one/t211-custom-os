#!/bin/sh
# Passos do teste de PIN NO APARELHO (Tarefa 7). Roda no tablet, chamado por dev_pin.sh.
# Recebe o PIN de teste e um PIN errado pela entrada padrao (nunca por argv, nunca impressos).
# Nao usa set -x. Tapa com ztap. Capturas em /tmp/zpin (o host puxa e converte).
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
# abre o terminal: toca TERMINAL ate o zterm-run aparecer (3 tentativas; o zgate pode estar subindo)
open_term() {
  i=0
  # o zgate recem-iniciado perde o primeiro toque (zfb): um toque neutro antes (fora das zonas) o acorda
  while [ "$(n_wrap)" = 0 ] && [ $i -lt 3 ]; do T 500 300; TERMINAL; sleep 1.5; i=$((i+1)); done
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

# 1) TERMINAL -> criar PIN -> repetir -> terminal abre
open_term; cap create0
echo "CHK tela_criar_sh=$(n_sh) wrap=$(n_wrap)"
digits "$PIN"; ENTER_NUM; sleep 0.8; cap confirm
digits "$PIN"; ENTER_NUM; sleep 2
cap term_open
echo "CHK terminal_aberto_sh=$(n_sh) zterm=$(n_zt) panel_sumiu=$(n_start)"

# 2) exit + Enter -> painel volta, nada sobra
T 259 438; T 198 532; T 765 438; T 381 438; T 981 485
echo "CHK saida_tempo_decimos=$(wait_panel) panel=$(n_start) sh=$(n_sh) zterm=$(n_zt) wrap=$(n_wrap)"

# 3) relancar -> pede PIN -> 5 errados -> bloqueio na tela, sem shell
open_term; cap ask
i=0; while [ $i -lt 5 ]; do digits "$WRONG"; ENTER_NUM; sleep 1; i=$((i+1)); done
sleep 0.5; cap lock5
echo "CHK bloqueio_sh=$(n_sh) zterm=$(n_zt)"

# 4) kill -9 do zterm (esta na tela de bloqueio) -> painel em <= 3 s
ZP=$(ps | grep ' /usr/bin/zterm$' | grep -v grep | awk '{print $1}' | head -1)
kill -9 "$ZP" 2>/dev/null || true
echo "CHK kill9_zterm_decimos=$(wait_panel) panel=$(n_start) wrap=$(n_wrap) zterm=$(n_zt)"

# 5) bloqueio persiste apos o restart (a tela pede espera)
open_term; cap lock_persist
echo "CHK bloqueio_persiste_sh=$(n_sh)"
ps | grep '[z]term-run' >/dev/null 2>&1 && echo "CHK wrap_aberto_no_bloqueio=1" || true
sleep 31

# 6) depois do bloqueio: PIN certo abre o terminal; kill -9 do zterm-run -> painel em <= 3 s, sem zterm orfao
open_term; digits "$PIN"; ENTER_NUM; sleep 2
echo "CHK pos_bloqueio_sh=$(n_sh) zterm=$(n_zt) wrap=$(n_wrap)"
WP=$(cat /var/run/zterm-run.lock/pid 2>/dev/null || true)
kill -9 "$WP" 2>/dev/null || true
echo "CHK kill9_wrap_decimos=$(wait_panel) panel=$(n_start) zterm=$(n_zt) sh=$(n_sh)"

# 7) PIN corrompido: forca criar, sem shell
printf 'garbage\n' > /etc/zterm/pin
open_term; cap corrupt
echo "CHK corrompido_sh=$(n_sh) zterm=$(n_zt)"
WP=$(ps | grep '[z]term-run' | grep -v grep | awk '{print $1}' | head -1)
[ -n "$WP" ] && kill -9 "$WP" 2>/dev/null || true
echo "CHK corrompido_fim_decimos=$(wait_panel) panel=$(n_start) zterm=$(n_zt)"
echo "steps: fim"
