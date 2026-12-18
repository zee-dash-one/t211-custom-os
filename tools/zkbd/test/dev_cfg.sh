#!/bin/sh
# Teste da Config > TECLADO NO APARELHO (Tarefa 11): vibrar e formato gravam zterm.conf e a tela mostra na hora;
# Som travado; PIN: criar, trocar e cancelar (sem shell fora do terminal); painel volta ao sair.
# Roteiro: cfg_steps.sh. PINs de teste aleatorios (nunca impressos, nunca em argv). PARA se /etc/zterm/pin existir.
# zterm.conf do aparelho fica em /tmp/zcfg-orig e volta no fim; PINs de teste apagados; painel volta sempre (trap).
# Capturas em build/shots/cfg_*.png (git-ignored). Nao reinicia o aparelho.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
R=$(cd "$D/../.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
ARM=/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc
STRIP=/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-strip
OUT="$D/build/shots/cfg_out.txt"
fail() { echo "FALHOU: $1" >&2; exit 1; }

# guarda ANTES de qualquer escrita: so SEM_PIN explicito libera o roteiro (falha fecha)
G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi

set -- $(python3 -I -c 'import secrets
a = secrets.randbelow(10**12)
b = (a + 1 + secrets.randbelow(10**12 - 1)) % 10**12
print("%012d %012d" % (a, b))')
P1=$1; P2=$2

make -s -C "$D" arm
mkdir -p "$D/build/shots"

limpa() {   # sempre: PINs de teste fora, conf restaurado, zterm morto; o wrapper religa o painel
  $SSH 'rm -f /etc/zterm/pin /etc/zterm/pin.lock /etc/zterm/pin.lock.tmp /etc/zterm/pin.tmp; if [ -e /tmp/zcfg-orig/conf.orig ]; then mv /tmp/zcfg-orig/conf.orig /etc/zterm/zterm.conf; elif [ -e /tmp/zcfg-orig/conf.none ]; then rm -f /etc/zterm/zterm.conf; fi; for p in $(ps | grep "[/]usr/bin/zterm" | grep -v zterm-run | awk "{print \$1}"); do kill $p 2>/dev/null; done; sleep 4; for p in $(ps | grep "[/]usr/bin/zterm" | grep -v zterm-run | awk "{print \$1}"); do kill -9 $p 2>/dev/null; done; rm -rf /tmp/zcfg /tmp/zcfg_steps.sh /tmp/zcfg-orig' >/dev/null 2>&1 || true
  $SSH 'i=0; while [ -n "$(ps | grep "[z]term-run" | grep -v "sh -c")" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i+1)); done; if [ "$(ps | grep -c "[{]S90panel}")" != 1 ]; then /etc/init.d/S90panel stop >/dev/null 2>&1; for p in $(ps | grep "[{]S90panel}" | awk "{print \$1}"); do kill -9 $p 2>/dev/null; done; /etc/init.d/S90panel start >/dev/null 2>&1; sleep 1; fi; rm -rf /var/run/zterm-run.lock' >/dev/null 2>&1 || true
  $SSH 'echo PAINEL_LACOS=$(ps | grep -c "[{]S90panel}"); echo ZTERM_FINAL=$(ps | grep "[/]usr/bin/zterm" | grep -v zterm-run | grep -vc "sh -c"); echo WRAP_FINAL=$(ps | grep "[z]term-run" | grep -vc "sh -c"); echo CFG_FINAL=$(ps | grep "[/]usr/bin/zcfg" | grep -v zcfg-run | grep -vc "sh -c")' > "$OUT.fim" 2>/dev/null || true
}

# backup do conf do aparelho (fora do /tmp/zcfg que o roteiro apaga) e so depois a trap
MD5_ANTES=$($SSH 'mkdir -p /tmp/zcfg-orig && if [ -e /etc/zterm/zterm.conf ]; then cp -p /etc/zterm/zterm.conf /tmp/zcfg-orig/conf.orig && md5sum /etc/zterm/zterm.conf | cut -d" " -f1; else : > /tmp/zcfg-orig/conf.none; echo NONE; fi' 2>/dev/null) || fail "backup do zterm.conf falhou: parei antes de escrever"
[ -n "$MD5_ANTES" ] || fail "backup sem md5"
trap 'limpa' EXIT
trap 'exit 1' INT TERM HUP

# implantacao (cat > .new; mv): terminal, Config e os dois lancadores
deploy() { cat "$1" | $SSH "cat > $2.new && chmod $3 $2.new && mv -f $2.new $2"; }
deploy "$D/build/arm/zterm" /usr/bin/zterm 755
deploy "$D/build/arm/zcfg" /usr/bin/zcfg 755
deploy "$R/overlay/usr/bin/zterm-run" /usr/bin/zterm-run 755
deploy "$R/tools/ztest/zcfg-run" /usr/bin/zcfg-run 755
cat "$D/test/cfg_steps.sh" | $SSH 'cat > /tmp/zcfg_steps.sh && chmod 755 /tmp/zcfg_steps.sh'
# os PINs de teste vao por entrada padrao: nunca em argv, nunca em log
printf '%s\n%s\n' "$P1" "$P2" | $SSH 'sh /tmp/zcfg_steps.sh' > "$OUT" 2>&1 || true
cat "$OUT"

# varredura: PIN nao pode estar na saida local nem em logs/capturas/conf do aparelho
if printf '%s\n%s\n' "$P1" "$P2" | grep -qFf - "$OUT"; then fail "PIN apareceu na saida do teste"; fi
HITS=$(printf '%s\n%s\n' "$P1" "$P2" | $SSH 'grep -rlF -f /dev/stdin /var/log /tmp /etc/zterm 2>/dev/null' || true)
[ -z "$HITS" ] || fail "PIN achado no aparelho em: $HITS"

for c in troca_resultado cfg_0 cfg_vib_off cfg_fmt_ptbr cfg_som troca_criar0 troca_criada_aviso num_ptbr troca_novo troca_ok_aviso p1_errado atual_errado_cfg cancela_novo cancela_volta idle_aviso; do
  $SSH "cat /tmp/zcfg/$c.raw" > "$D/build/shots/cfg_$c.raw" 2>/dev/null || true
  [ -s "$D/build/shots/cfg_$c.raw" ] && python3 -I "$D/test/fb2png.py" "$D/build/shots/cfg_$c.raw" "$D/build/shots/cfg_$c.png"
  rm -f "$D/build/shots/cfg_$c.raw"
done

grep -q "^CHK zgate=1 " "$OUT" || fail "zgate nao estava de pe"
grep -q "^CHK cfg_abriu=1$" "$OUT" || fail "canto do painel nao abriu a Config"
grep -q "^CHK vib_off=0 cfg=1$" "$OUT" || fail "vibrar: toque nao gravou vibrar=0 (ou a Config fechou)"
grep -q "^CHK vib_on=1 cfg=1$" "$OUT" || fail "vibrar: segundo toque nao voltou para vibrar=1"
grep -q "^CHK fmt_ptbr=ptbr cfg=1$" "$OUT" || fail "formato: toque nao gravou numfmt=ptbr"
grep -q "^CHK som_conf=ptbr/1 cfg=1$" "$OUT" || fail "som travado mudou o conf ou fechou a Config"
grep -q "^CHK troca_entrou_wrap=[1-9] cfg_saiu=1 panel_durante=0$" "$OUT" || fail "troca de PIN nao saiu da Config ou painel estava de pe"
grep -q "^CHK criou_pin=1 zterm=0 sh=0 wrap=0 cfg_volta=1 panel_durante=0$" "$OUT" || fail "criar PIN pela troca: sem PIN, sobra de processo, Config nao voltou ou painel de pe"
grep -q "^CHK p1_abre=1$" "$OUT" || fail "terminal nao abriu com o PIN criado pela troca"
grep -q "^CHK fim_term_panel=1 zterm=0 wrap=0 sh=0$" "$OUT" || fail "fechar o terminal nao devolveu o painel limpo"
grep -q "^CHK atual_errado_ainda_pede=[1-9] cfg=0 pin_igual=1$" "$OUT" || fail "PIN atual errado na troca: nao continuou pedindo ou trocou o PIN"
grep -q "^CHK atual_errado_cfg=1 wrap=0 pin_igual=1$" "$OUT" || fail "PIN atual errado: ESC nao voltou a Config mantendo o PIN"
grep -q "^CHK trocar2_wrap=[1-9] cfg_saiu=1$" "$OUT" || fail "segunda troca nao entrou"
grep -q "^CHK trocou_cfg_volta=1 zterm=0 sh=0 wrap=0$" "$OUT" || fail "troca PIN1->PIN2: Config nao voltou ou sobrou processo"
grep -q "^CHK sair_panel=1 cfg=0$" "$OUT" || fail "SAIR nao devolveu o painel"
grep -q "^CHK p1_errado_sh=0 " "$OUT" || fail "PIN antigo abriu o shell depois da troca"
grep -q "^CHK p2_abre=1$" "$OUT" || fail "PIN novo nao abriu depois da troca"
grep -q "^CHK p2_fim_panel=1 zterm=0 wrap=0$" "$OUT" || fail "PIN novo: fim do terminal sem painel limpo"
grep -q "^CHK cancela_cfg_volta=1 wrap=0 zterm=0 pin_igual=1$" "$OUT" || fail "cancelar a troca: PIN mudou, Config nao voltou ou sobrou processo"
grep -q "^CHK cancela_p2_abre=1$" "$OUT" || fail "cancelar a troca: PIN antigo deixou de abrir"
grep -q "^CHK cancela_fim_panel=1 cfg=0$" "$OUT" || fail "fim da Config: painel nao voltou sozinho"
grep -q "^CHK idle_wrap=0 cfg=1 pin_igual=1$" "$OUT" || fail "ociosidade na troca (120 s): nao saiu do gate mantendo o PIN, ou a Config nao voltou"
grep -q "^CHK idle_fim_panel=1 cfg=0$" "$OUT" || fail "fim apos ociosidade: painel nao voltou sozinho"
grep -q "^steps: fim" "$OUT" || fail "roteiro nao chegou ao fim"

limpa
trap - EXIT
grep -q "^PAINEL_LACOS=1$" "$OUT.fim" || fail "fim: nao ha exatamente 1 laco de painel"
grep -q "^ZTERM_FINAL=0$" "$OUT.fim" && grep -q "^WRAP_FINAL=0$" "$OUT.fim" && grep -q "^CFG_FINAL=0$" "$OUT.fim" || fail "fim: sobrou zterm, zterm-run ou zcfg"
MD5_DEPOIS=$($SSH 'if [ -e /etc/zterm/zterm.conf ]; then md5sum /etc/zterm/zterm.conf | cut -d" " -f1; else echo NONE; fi' 2>/dev/null || true)
[ "$MD5_ANTES" = "$MD5_DEPOIS" ] || fail "zterm.conf nao voltou igual ao do aparelho"
HITS2=$($SSH 'test -e /etc/zterm/pin && echo PIN_SOBROU || echo SEM_PIN' 2>/dev/null || true)
[ "$HITS2" = SEM_PIN ] || fail "PIN de teste sobrou no aparelho"
echo "dev_cfg: ok (ver as capturas cfg_*.png em $D/build/shots)"
