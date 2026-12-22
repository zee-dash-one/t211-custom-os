#!/bin/sh
# Teste da Tela Dispositivo NO APARELHO (Tarefas 6 e 7): zwatcher-test (PIN em /tmp/zw/pin, desligar falso),
# boot simulado pelo S90zwatcher, terminal, Voltar, Config, Power, kill -9, ocioso, alerta, consumo, plano B.
# O PIN do Hil (/etc/zterm/pin) nunca e lido, mexido nem usado: so os metadados (ls -ln) antes e depois; se
# mudarem, o teste falha. PIN de teste aleatorio, so pela entrada padrao (nunca argv, nunca impresso).
# Exige o conjunto antigo parado (S80powerkey desligaria o aparelho com o Power injetado): o roteiro confere.
# O zwatcher de producao (S90zwatcher) e parado durante o teste e religado no fim.
# Capturas em build/dev/*.png (fora do git: podem mostrar rede). Nao reinicia nem desliga o aparelho.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
R=$(cd "$D/../.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8 -o LogLevel=ERROR"
SSH="ssh $H -p 22 root@192.168.2.46"
OUT="$D/build/dev/zw_out.txt"
ARM=/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc
STRIP=/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-strip
fail() { echo "FALHOU: $1" >&2; exit 1; }
PIN=$(python3 -I -c 'import secrets; print("%012d" % secrets.randbelow(10**12))')
PIN2=$(python3 -I -c 'import secrets; print("%012d" % secrets.randbelow(10**12))')

make -s -C "$D" arm
make -s -C "$R/tools/zkbd" build/arm/zterm build/arm/zcfg
mkdir -p "$D/build/dev" "$R/tools/ztest/build"
$ARM -O2 -static -Wall -Wno-unused-function -Wno-misleading-indentation -I"$R/tools/ztest" "$R/tools/ztest/ztap.c" -o "$R/tools/ztest/build/ztap" -lm
$STRIP "$R/tools/ztest/build/ztap"

meta() { $SSH 'ls -ln --full-time /etc/zterm/pin 2>&1; ls -ln --full-time /etc/zterm/pin.lock 2>&1; true' || echo ERRO_SSH; }
M0=$(meta)
case "$M0" in *ERRO_SSH*) fail "ssh nao respondeu";; esac

dep() { cat "$1" | $SSH "cat > /tmp/zw/$2.new && chmod 755 /tmp/zw/$2.new && mv -f /tmp/zw/$2.new /tmp/zw/$2"; }
$SSH 'mkdir -p /tmp/zw && chmod 700 /tmp/zw'
dep "$D/build/arm/zwatcher-test" zwatcher-test
dep "$R/tools/zkbd/build/arm/zterm" zterm
dep "$R/tools/zkbd/build/arm/zcfg" zcfg
dep "$R/tools/ztest/build/ztap" ztap
dep "$R/overlay/etc/init.d/S90zwatcher" S90zwatcher
dep "$D/test/zw_steps.sh" zw_steps.sh

printf '%s\n%s\n' "$PIN" "$PIN2" | $SSH 'sh /tmp/zw/zw_steps.sh' > "$OUT" 2>&1 || true
cat "$OUT"

M1=$(meta)
[ "$M0" = "$M1" ] || fail "metadados do PIN do Hil mudaram: antes [$M0] depois [$M1]"
echo "PIN do Hil intocado (metadados iguais)"
# o roteiro para o zwatcher de producao (um dono da tela por vez): religa o conjunto instalado, se houver
$SSH '[ -x /etc/init.d/S90zwatcher ] && /etc/init.d/S90zwatcher start >/dev/null; true'
if printf '%s\n%s\n' "$PIN" "$PIN2" | grep -qFf - "$OUT"; then fail "PIN de teste apareceu na saida"; fi
HITS=$(printf '%s\n%s\n' "$PIN" "$PIN2" | $SSH 'grep -rlF -f /dev/stdin /var/log /tmp/zw 2>/dev/null' || true)
[ -z "$HITS" ] || fail "PIN de teste achado no aparelho em: $HITS"

for c in $($SSH 'ls /tmp/zw/cap 2>/dev/null' | sed -n 's/\.raw$//p'); do
  $SSH "cat /tmp/zw/cap/$c.raw" > "$D/build/dev/$c.raw"
  python3 -I "$R/tools/zkbd/test/fb2png.py" "$D/build/dev/$c.raw" "$D/build/dev/$c.png"
  rm -f "$D/build/dev/$c.raw"
done
$SSH 'rm -rf /tmp/zw/cap /tmp/zw/pin /tmp/zw/raiz'

g() { grep -q "$1" "$OUT" || fail "$2"; }
g "^CHK start_segundos=[01]$" "S90zwatcher start demorou"
g "^CHK zwatcher_vivo=1$" "zwatcher nao subiu"
g "^CHK inicio_log=1$" "PIN criado nao levou ao inicio"
g "^CHK terminal_zterm=1$" "terminal nao abriu"
g "^CHK top_rodando=1$" "top nao rodou no terminal"
g "^CHK apos_voltar zterm=1 top=1 mesmo_zterm=1$" "Voltar matou o terminal ou o comando"
g "^CHK de_novo mesmo_zterm=1 pins=1$" "terminal de novo pediu PIN ou trocou de sessao"
g "^CHK exit zterm=0 top=0$" "exit nao encerrou o terminal"
g "^CHK config_aberta=1$" "Config nao abriu"
g "^CHK config_depois_voltar=0$" "Voltar nao fechou a Config"
g "^CHK power_na_config brilho=0 config=0$" "Power com a Config: nao apagou ou a Config ficou viva"
g "^CHK power_apaga brilho=0 " "Power curto nao apagou"
g "^CHK power_acende brilho=[1-9]" "Power nao acendeu"
g "^CHK power_no_terminal brilho=0 zterm=1$" "Power no terminal: nao apagou ou perdeu o terminal"
g "^CHK terminal_volta mesmo=1$" "terminal nao voltou o mesmo depois do Power"
g "^CHK desligou=1 zw=1$" "Power segurado nao chamou o desligar (falso)"
g "^CHK antes_kill zterm=1$" "kill -9: terminal nao estava aberto"
g "^CHK pos_kill zw=1 novo=1 zterm=0 brilho=[1-9]" "kill -9: nao religou, zterm orfao ou tela escura"
g "^CHK pos_kill_desbloqueio=1$" "depois do kill -9 o PIN nao desbloqueou"
g "^CHK troca_tela config=0$" "PIN trocar: a Config nao saiu para a tela de troca"
g "^CHK troca_cancelada=1 config=0$" "ESC na troca nao voltou ao inicio"
g "^CHK trocou=1$" "troca de PIN nao terminou"
g "^CHK pin_novo=1$" "o PIN novo nao desbloqueou"
g "^CHK ocioso_depois brilho=0$" "ocioso (tela_min=1) nao apagou"
g "^CHK alerta brilho=[1-9][0-9]* segundos=[0-9]* log=1$" "alerta grave nao acendeu a tela"
g "^CHK plano_b segundos=[0-9]* panel=1 zgate=1 powerkey=1 vigia=0$" "plano B nao subiu o conjunto antigo"
g "^CHK plano_b_parado=0$" "plano B nao parou"
g "^steps: fim" "roteiro nao chegou ao fim"
ls "$D"/build/dev/*.png
echo "dev_zwatcher: ok"
g "^CHK ligada_trancou brilho=[1-9][0-9]* log=[1-9]" "tela_ligada: o ocioso apagou ou nao trancou"
g "^CHK ligada_terminal_pede_pin zterm=0$" "trancada: TERMINAL abriu sem PIN"
g "^CHK ligada_esc zterm=0$" "trancada: ESC no PIN abriu o terminal"
g "^CHK ligada_pin_terminal zterm=1$" "trancada: PIN certo nao levou ao terminal"
g "^CHK ligada_terminal_oculto zterm=1 mesmo=1 brilho=[1-9]" "trancada: terminal parado nao ocultou vivo ou a tela apagou"
g "^CHK ligada_pin_30s config=0$" "trancada: 30 s no PIN abriu a Config"
g "^CHK ligada_power_apaga brilho=0$" "trancada: Power curto nao apagou"
g "^CHK ligada_config_gravou=1 relida=1$" "Config: botao TELA nao gravou ou o zwatcher nao releu"
g "^CHK reset_restart segundos=[0-5] zw=1 zterm=0$" "pin-reset: restart com terminal vivo falhou ou demorou"
g "^CHK reset_criou=1$" "pin-reset: o zwatcher novo nao ofereceu criar o PIN"
echo "tela sempre ligada e pin-reset: ok"
