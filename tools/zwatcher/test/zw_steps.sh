#!/bin/sh
# Passos do teste da Tela Dispositivo NO APARELHO (Tarefas 6 e 7). Roda no tablet, chamado por dev_zwatcher.sh.
# Le o PIN de TESTE (12 digitos, aleatorio) pela entrada padrao: nunca argv, nunca impresso.
# Usa so o zwatcher-test (PIN em /tmp/zw/pin, desligar = cria /tmp/zw/desligou). O PIN do Hil (/etc/zterm) nunca e
# lido nem tocado: so os metadados (ls -ln) sao conferidos pelo host antes e depois.
# Toques com /tmp/zw/ztap (key0 = event0, key1 = event1 com tempo). Capturas em /tmp/zw/cap (o host converte).
# Fases: boot simulado (S90zwatcher), PIN, inicio, terminal, Voltar, Config, Power, desligar falso, kill -9 e
# religar, ocioso + alerta (raiz falsa), consumo, plano B (ZW_BIN=/bin/false).
set -u
Z=/tmp/zw
C=$Z/cap
mkdir -p "$C"
read -r PIN
read -r PIN2
TAP=$Z/ztap
LOGF=$Z/zw.log
S90=$Z/S90zwatcher
ARGS_BASE="--pin-dir $Z/pin --zterm $Z/zterm --zcfg $Z/zcfg --log $LOGF --desliga $Z/desliga.sh"
cap() { dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > "$C/$1.raw"; }
T() { $TAP "$1" "$2" >/dev/null; sleep 0.35; }
dig() {
  case "$1" in
    0) T 652 579 ;; 1) T 652 532 ;; 2) T 733 532 ;; 3) T 813 532 ;;
    4) T 652 485 ;; 5) T 733 485 ;; 6) T 813 485 ;; 7) T 652 438 ;;
    8) T 733 438 ;; 9) T 813 438 ;;
  esac
}
digits() { s=$1; while [ -n "$s" ]; do c=${s%"${s#?}"}; dig "$c"; s=${s#?}; done; }
OK() { T 974 532; }
TERMINAL() { T 912 535; }
GEAR() { T 919 28; }
VOLTAR() { $TAP key0 158 >/dev/null; sleep 0.8; }
POWER() { $TAP key1 116 "${1:-120}" >/dev/null; sleep 0.8; }
ENTER() { T 981 485; }
ESC_PIN() { T 43 438; }                  # ESC da gaveta 123 (layout_gen.h, camada 1)
n_zw()   { ps | grep -c '[z]watcher-test' || true; }
n_zt()   { ps | grep -c '[z]term --filho' || true; }
n_top()  { ps | grep -c '[t]op$' || true; }
n_cfg()  { ps | grep -c '[ ]zcfg$' || true; }
zt_pid() { ps | grep '[z]term --filho' | awk '{print $1}' | head -1; }
zw_pid() { ps | grep '[z]watcher-test' | awk '{print $1}' | head -1; }
brilho() { cat /sys/class/backlight/panel/brightness; }
chk() { echo "CHK $*"; }
para_tudo() {
  ZW_BIN=$Z/zwatcher-test $S90 stop >/dev/null 2>&1
  for p in $(ps | grep -E '[z]watcher-test|[z]term --filho' | awk '{print $1}'); do kill -9 "$p" 2>/dev/null; done
}
fim() {
  para_tudo
  rm -rf "$Z/pin" "$Z/raiz"
  [ "$(brilho)" = 0 ] && echo 150 > /sys/class/backlight/panel/brightness
}
trap fim EXIT
trap 'exit 1' INT TERM HUP

# o conjunto antigo tem de estar parado: o S80powerkey desligaria o aparelho com o Power injetado
if ps | grep -qE '[S]80powerkey|od -A[n].*event1|[/]usr/bin/zgate|[S]90panel start'; then
  echo "CONJUNTO_ANTIGO_RODANDO: parei"; exit 2
fi
para_tudo; sleep 0.5
printf '#!/bin/sh\ntouch /tmp/zw/desligou\n' > $Z/desliga.sh; chmod 755 $Z/desliga.sh
rm -rf "$Z/pin" "$C"/*.raw "$Z/desligou" "$LOGF"; mkdir -p "$Z/pin"; chmod 700 "$Z/pin"
echo "tela_min=5" > $Z/zw.conf

# ---- 1. boot simulado: S90zwatcher start (volta na hora), PIN de teste criado, tela inicial
t0=$(date +%s)
ZW_BIN=$Z/zwatcher-test ZW_ARGS="$ARGS_BASE --conf $Z/zw.conf" $S90 start >/dev/null
t1=$(date +%s)
chk "start_segundos=$((t1 - t0))"
sleep 2
chk "zwatcher_vivo=$(n_zw)"
cap pin_criar
digits "$PIN"; OK; sleep 0.6; digits "$PIN"; OK; sleep 2.5
cap inicio
chk "inicio_log=$(grep -c 'resultado 0' $LOGF)"

# ---- 2. terminal: abre, "top" rodando, Voltar, inicio, terminal de novo com a saida, sem segundo PIN
TERMINAL; sleep 2
chk "terminal_zterm=$(n_zt)"
cap terminal
ZT1=$(zt_pid)
T 381 438; T 826 438; T 887 438; ENTER; sleep 2      # t o p Enter
chk "top_rodando=$(n_top)"
cap top
VOLTAR; sleep 1
cap voltar_inicio
chk "apos_voltar zterm=$(n_zt) top=$(n_top) mesmo_zterm=$([ "$(zt_pid)" = "$ZT1" ] && echo 1 || echo 0)"
TERMINAL; sleep 2
cap terminal_de_novo
chk "de_novo mesmo_zterm=$([ "$(zt_pid)" = "$ZT1" ] && echo 1 || echo 0) pins=$(grep -c 'tela de PIN' $LOGF)"
T 137 438; sleep 1                                      # q: sai do top
T 259 438; T 198 532; T 765 438; T 381 438; ENTER; sleep 2.5   # e x i t Enter
chk "exit zterm=$(n_zt) top=$(n_top)"
cap exit_inicio

# ---- 3. Config e Voltar
GEAR; sleep 2.5
chk "config_aberta=$(n_cfg)"
cap config
VOLTAR; sleep 2
chk "config_depois_voltar=$(n_cfg)"
cap config_voltar

# ---- 3b. Power com a Config aberta: apaga e mata a Config; acende no PIN
GEAR; sleep 2.5
POWER 120; sleep 1.5
chk "power_na_config brilho=$(brilho) config=$(n_cfg)"
POWER 120; sleep 1
digits "$PIN"; OK; sleep 2.5

# ---- 4. Power curto apaga; outro acende e pede o PIN; PIN -> inicio
B0=$(brilho)
POWER 120; sleep 0.5
chk "power_apaga brilho=$(brilho) antes=$B0"
POWER 120; sleep 1
chk "power_acende brilho=$(brilho)"
cap pin_pede
digits "$PIN"; OK; sleep 2.5
cap inicio2

# ---- 5. Power com o terminal na tela: apaga sem perder o terminal; volta com o mesmo
TERMINAL; sleep 2
ZT2=$(zt_pid)
POWER 120; sleep 1
chk "power_no_terminal brilho=$(brilho) zterm=$(n_zt)"
POWER 120; sleep 1
cap pin_pos_terminal
digits "$PIN"; OK; sleep 2.5
TERMINAL; sleep 2
chk "terminal_volta mesmo=$([ -n "$ZT2" ] && [ "$(zt_pid)" = "$ZT2" ] && echo 1 || echo 0)"
cap terminal_pos_power
VOLTAR; sleep 1

# ---- 6. Power segurado 2,5 s: "desliga" (binario de teste: so cria /tmp/zw/desligou)
POWER 2500; sleep 1
chk "desligou=$([ -e $Z/desligou ] && echo 1 || echo 0) zw=$(n_zw)"

# ---- 7. kill -9 no zwatcher com o terminal aberto: o vigia religa, bloqueado, sem zterm orfao
TERMINAL; sleep 2
ZW1=$(zw_pid)
N0=$(grep -c 'resultado 0' $LOGF)
chk "antes_kill zterm=$(n_zt)"
kill -9 "$ZW1"
sleep 4
chk "pos_kill zw=$(n_zw) novo=$([ "$(zw_pid)" != "$ZW1" ] && echo 1 || echo 0) zterm=$(n_zt) brilho=$(brilho)"
cap pos_kill
digits "$PIN"; OK; sleep 2.5
chk "pos_kill_desbloqueio=$(( $(grep -c 'resultado 0' $LOGF) - N0 ))"

# ---- 8. consumo e tempo de desenho (tela inicial acesa x apagada); carregador pode estar ligado
cap inicio3
amostra() { i=0; s=""; while [ $i -lt 10 ]; do s="$s $(cat /sys/class/power_supply/battery/current_now)"; sleep 1; i=$((i+1)); done; echo "$s"; }
SL0=$(cat /sys/class/power_supply/battery/batt_slate_mode 2>/dev/null)
chk "consumo_acesa=$(amostra) status=$(cat /sys/class/power_supply/battery/status) slate=$SL0"
POWER 120; sleep 2
chk "consumo_apagada=$(amostra) brilho=$(brilho) slate=$(cat /sys/class/power_supply/battery/batt_slate_mode 2>/dev/null)"
POWER 120; sleep 1
digits "$PIN"; OK; sleep 2.5
grep 'desenho da tela inicial' $LOGF | tail -3 | sed 's/^/DESENHO /'

# ---- 8b. trocar PIN pela Config: ESC cancela (volta ao inicio); depois troca de verdade e o novo desbloqueia
GEAR; sleep 2.5
T 509 564; sleep 2                                      # TECLADO > PIN trocar (zcfg sai com 3)
chk "troca_tela config=$(n_cfg)"
cap troca
T 43 438; sleep 2                                       # ESC: cancela a troca
chk "troca_cancelada=$(grep -c 'resultado 1 (troca)' $LOGF) config=$(n_cfg)"
cap troca_cancelada
GEAR; sleep 2.5
T 509 564; sleep 2
digits "$PIN"; OK; sleep 0.8; digits "$PIN2"; OK; sleep 0.6; digits "$PIN2"; OK; sleep 2.5
chk "trocou=$(grep -c 'resultado 0 (troca)' $LOGF)"
cap troca_inicio
N1=$(grep -c 'resultado 0$' $LOGF)
POWER 120; sleep 0.5; POWER 120; sleep 1
digits "$PIN2"; OK; sleep 2.5
cap pin_novo_inicio
chk "pin_novo=$(( $(grep -c 'resultado 0$' $LOGF) - N1 ))"

# ---- 9. ocioso (tela_min=1) e alerta grave (raiz falsa: bateria 5 % sem carregador) com a tela apagada
para_tudo; sleep 1
R=$Z/raiz
mkdir -p $R/proc/net $R/sys/class/power_supply/battery $R/sys/class/power_supply/ac
cp /proc/stat /proc/meminfo /proc/mounts $R/proc/; cp /proc/net/dev $R/proc/net/dev
echo 50 > $R/sys/class/power_supply/battery/capacity
echo Discharging > $R/sys/class/power_supply/battery/status
echo 300 > $R/sys/class/power_supply/battery/temp
echo 0 > $R/sys/class/power_supply/ac/online
echo "tela_min=1" > $Z/zw1.conf
ZW_BIN=$Z/zwatcher-test ZW_ARGS="$ARGS_BASE --conf $Z/zw1.conf --raiz $R" $S90 start >/dev/null
sleep 2
digits "$PIN2"; OK; sleep 2.5
cap inicio_raiz
chk "ocioso_antes brilho=$(brilho)"
sleep 66
chk "ocioso_depois brilho=$(brilho)"
echo 5 > $R/sys/class/power_supply/battery/capacity
i=0; while [ "$(brilho)" = 0 ] && [ $i -lt 70 ]; do sleep 1; i=$((i+1)); done
sleep 1
chk "alerta brilho=$(brilho) segundos=$i log=$(grep -c 'alerta grave: Bateria' $LOGF)"
cap alerta
para_tudo; sleep 1

# ---- 9b. tela sempre ligada (tela_ligada=1, tela_min=1): tranca sem apagar; TERMINAL/Config pedem o PIN;
# ESC e 30 s parado voltam a trancada; terminal parado oculta e tranca; Power apaga e acender pede PIN;
# a Config grava tela_ligada no conf de TESTE (ZCFG_ZWCONF) e o zwatcher rele ao sair dela
printf 'tela_min=1\ntela_ligada=1\n' > $Z/zw2.conf
ZW_BIN=$Z/zwatcher-test ZW_ARGS="$ARGS_BASE --conf $Z/zw2.conf" $S90 start >/dev/null
sleep 2
digits "$PIN2"; OK; sleep 2.5
sleep 64
chk "ligada_trancou brilho=$(brilho) log=$(grep -c 'tela_ligada=1' $LOGF)"
cap trancado
TERMINAL; sleep 1.5
chk "ligada_terminal_pede_pin zterm=$(n_zt)"
cap trancado_pin
ESC_PIN; sleep 1.5
chk "ligada_esc zterm=$(n_zt)"
cap trancado_esc
TERMINAL; sleep 1.5
digits "$PIN2"; OK; sleep 2.5
chk "ligada_pin_terminal zterm=$(n_zt)"
ZT3=$(zt_pid)
sleep 64
chk "ligada_terminal_oculto zterm=$(n_zt) mesmo=$([ -n "$ZT3" ] && [ "$(zt_pid)" = "$ZT3" ] && echo 1 || echo 0) brilho=$(brilho)"
cap trancado_pos_terminal
GEAR; sleep 1.5
sleep 32
chk "ligada_pin_30s config=$(n_cfg)"
cap trancado_30s
POWER 120; sleep 1
chk "ligada_power_apaga brilho=$(brilho)"
POWER 120; sleep 1
cap ligada_acende_pin
digits "$PIN2"; OK; sleep 2.5
GEAR; sleep 2.5
T 822 95; sleep 1.5                     # botao TELA da Config: passa a "apaga em N min"
cap config_tela
VOLTAR; sleep 1.5
chk "ligada_config_gravou=$(grep -c '^tela_ligada=0$' $Z/zw2.conf) relida=$(grep -c 'conf relida: tela_min=1 tela_ligada=0' $LOGF)"
# pin-reset (melchior-commands t211 pin-reset faz rm do PIN + S90zwatcher restart) com o terminal filho vivo:
# o restart encerra o zterm (EOF), sobe um zwatcher novo e ele oferece CRIAR o PIN
TERMINAL; sleep 2
VOLTAR; sleep 1
chk "reset_antes zterm=$(n_zt)"
rm -f $Z/pin/pin $Z/pin/pin.lock
t0=$(date +%s)
ZW_BIN=$Z/zwatcher-test ZW_ARGS="$ARGS_BASE --conf $Z/zw2.conf" $S90 restart >/dev/null
t1=$(date +%s)
sleep 2
chk "reset_restart segundos=$((t1 - t0)) zw=$(n_zw) zterm=$(n_zt)"
cap reset_criar
digits "$PIN2"; OK; sleep 0.6; digits "$PIN2"; OK; sleep 2.5
chk "reset_criou=$([ -s $Z/pin/pin ] && echo 1 || echo 0)"
para_tudo; sleep 1

# ---- 10. plano B: o zwatcher cai 5 vezes em 60 s -> o vigia sobe o conjunto antigo de /root/boot-antigo
ZW_BIN=/bin/false $S90 start >/dev/null
i=0; while ! ps | grep -q '[S]90panel start' && [ $i -lt 40 ]; do sleep 1; i=$((i+1)); done
sleep 4
chk "plano_b segundos=$i panel=$(ps | grep -c '[S]90panel start') zgate=$(ps | grep -c '[/]usr/bin/zgate') powerkey=$(ps | grep -c '[S]80powerkey start') vigia=$(ps | grep -c '[S]90zwatcher vigia')"
cap plano_b
# derruba o conjunto antigo (sem tocar na tela nem no Power enquanto ele roda)
/root/boot-antigo/S91zgate stop >/dev/null 2>&1; /root/boot-antigo/S90panel stop >/dev/null 2>&1; /root/boot-antigo/S80powerkey stop >/dev/null 2>&1
sleep 1
for p in $(ps | grep -E '[S]90panel start|[S]80powerkey start|[/]usr/bin/zgate' | awk '{print $1}'); do kill -9 "$p" 2>/dev/null; done
for p in $(ps | grep 'od -An -tu2' | grep -v grep | awk '{print $1}'); do kill "$p" 2>/dev/null; done
chk "plano_b_parado=$(ps | grep -cE '[S]90panel start|[S]80powerkey start|[/]usr/bin/zgate')"
echo "steps: fim"
