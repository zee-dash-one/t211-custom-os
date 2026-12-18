#!/bin/sh
# Teste do painel de macros NO APARELHO (Tarefa 10). Cria um PIN de teste aleatorio (nunca impresso), abre o
# terminal e o painel (tecla ⚡), instala um arquivo de macros de TESTE com comandos inofensivos:
#   Disco  = df -h / | tee /tmp/zmac/disco   (executa e grava a saida: verificacao automatica)
#   Perigo = echo NAO > /tmp/zmac/marca      (flag 1: pede confirmacao)
#   Lista  = echo poweroff > /tmp/zmac/marca2 (flag 0, mas casa a lista: pede confirmacao)
# Confere: Cancelar, toque fora, duplo toque na macro e duplo toque no Confirmar (antes de 600 ms) nao executam;
# Confirmar depois do atraso executa; texto digitado sem Enter: so o comando da macro roda (I1); com cat rodando,
# a macro nao envia nada (I1). PARA se /etc/zterm/pin existir (guarda fail-closed, antes de qualquer escrita).
# /etc/zterm/macros e zterm.conf sao restaurados (trap); S90panel volta SEMPRE. Capturas em build/shots/macros_*.png
# (git-ignored). Nao reinicia o aparelho. Nao roda comando destrutivo: so echo, df, cat.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
H="-i /home/melchior/.ssh/id_tablet_ed25519 -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8"
SSH="ssh $H -p 22 root@192.168.2.46"
OUT="$D/build/shots/macros_out.txt"
fail() { echo "FALHOU: $1" >&2; exit 1; }

make -s -C "$D" arm
G=$($SSH 'if test -e /etc/zterm/pin; then echo PIN_SIM; else echo SEM_PIN; fi' 2>/dev/null) || G=ERRO
if [ "$G" != SEM_PIN ]; then echo "guarda do PIN nao respondeu SEM_PIN (PIN existe ou ssh falhou): parei sem tocar nele" >&2; exit 2; fi
PIN=$(python3 -I -c 'import secrets; print("%012d" % secrets.randbelow(10**12))')
MD5_CONF=$($SSH 'md5sum /etc/zterm/zterm.conf 2>/dev/null | awk "{print \$1}"' 2>/dev/null || true)
MD5_MAC=$($SSH 'md5sum /etc/zterm/macros 2>/dev/null | awk "{print \$1}"' 2>/dev/null || true)
MACROS_ANTES=$($SSH 'if [ -e /etc/zterm/macros ]; then echo file; else echo none; fi' 2>/dev/null || true)

limpa() {   # sempre: PIN de teste fora, macros e conf restaurados, zterm morto; o wrapper religa o painel
  $SSH 'rm -f /etc/zterm/pin /etc/zterm/pin.lock /etc/zterm/pin.lock.tmp /etc/zterm/pin.tmp; if [ -e /tmp/zmac-orig/macros.orig ]; then if cp -p /tmp/zmac-orig/macros.orig /etc/zterm/macros.new && mv -f /etc/zterm/macros.new /etc/zterm/macros; then rm -f /tmp/zmac-orig/macros.orig; else echo RESTAURAR_FALHOU_BACKUP_MANTIDO >&2; fi; elif [ -e /tmp/zmac-orig/macros.none ]; then rm -f /etc/zterm/macros; fi; for p in $(ps | grep " /usr/bin/zterm\$" | awk "{print \$1}"); do kill $p 2>/dev/null; done; sleep 8; if [ "$(ps | grep -c "[{]S90panel}")" != 1 ] || [ -n "$(ps | grep " /usr/bin/zterm\$")" ]; then for p in $(ps | grep " /usr/bin/zterm\$" | awk "{print \$1}"); do kill -9 $p 2>/dev/null; done; /etc/init.d/S90panel stop >/dev/null 2>&1; rm -rf /var/run/zterm-run.lock; /etc/init.d/S90panel start >/dev/null 2>&1; sleep 4; fi; rm -rf /tmp/zmac /tmp/zmac_steps.sh; if [ ! -e /tmp/zmac-orig/macros.orig ]; then rm -rf /tmp/zmac-orig; fi' || true
  $SSH 'echo PAINEL_LACOS=$(ps | grep -c "[{]S90panel}"); echo ZTERM_FINAL=$(ps | grep -c " /usr/bin/zterm$") WRAP_FINAL=$(ps | grep -c "[z]term-run"); echo CONF_MD5=$(md5sum /etc/zterm/zterm.conf 2>/dev/null | awk "{print \$1}"); echo MAC_MD5=$(md5sum /etc/zterm/macros 2>/dev/null | awk "{print \$1}")' > "$OUT.fim" 2>/dev/null || true
  cat "$OUT.fim" 2>/dev/null || true
}

# backup: se nao der, nada foi alterado e o roteiro para (sem trap ainda)
$SSH 'mkdir -p /tmp/zmac-orig && if [ -e /etc/zterm/macros ]; then cp -p /etc/zterm/macros /tmp/zmac-orig/macros.orig; else : > /tmp/zmac-orig/macros.none; fi' || fail "backup de /etc/zterm/macros falhou: nada foi alterado"
if [ "$MACROS_ANTES" = file ]; then
  MD5_BKP=$($SSH 'md5sum /tmp/zmac-orig/macros.orig 2>/dev/null | awk "{print \$1}"' 2>/dev/null || true)
  [ -n "$MD5_MAC" ] && [ "$MD5_BKP" = "$MD5_MAC" ] || fail "backup nao confere com o original: nada foi alterado"
fi
trap 'limpa' EXIT
trap 'exit 1' INT TERM HUP
cat "$D/build/arm/zterm" | $SSH "cat > /usr/bin/zterm.new && chmod 755 /usr/bin/zterm.new && mv -f /usr/bin/zterm.new /usr/bin/zterm"

# roteiro do aparelho: PIN de teste (linha de entrada) -> terminal -> macros (coordenadas: layout_gen.h e zmacros.c)
#  tecla ⚡ (macros) centro (570,485); slots: x = 124 + col*178 + 86, y = 420 + row*58 + 26 -> 0 (210,446) 1 (388,446) 2 (566,446)
#  coluna da esquerda: teclado/Cancelar (60,440), Confirmar (60,486), pagina (60,532); fora da confirmacao (700,500)
cat > "$OUT.steps" <<'PLANO'
set -u
mkdir -p /tmp/zmac; rm -f /tmp/zmac/*
T() { ztap "$1" "$2" >/dev/null; sleep 0.45; }
cap() { dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > /tmp/zmac/$1.raw; }
read -r PIN
sleep 2
T 784 42
sleep 2
for rep in 1 2; do
  s=$PIN
  while [ -n "$s" ]; do c=${s%"${s#?}"}; case $c in 0) T 652 579;; 1) T 652 532;; 2) T 733 532;; 3) T 813 532;; 4) T 652 485;; 5) T 733 485;; 6) T 813 485;; 7) T 652 438;; 8) T 733 438;; 9) T 813 438;; esac; s=${s#?}; done
  T 974 485
  sleep 1
done
sleep 2
echo ABRIU=$(ps | grep -c ' /usr/bin/zterm$')
cat > /etc/zterm/macros <<'M'
# teste (Tarefa 10): comandos inofensivos
Disco | df -h / | tee /tmp/zmac/disco | 0
Perigo | echo NAO > /tmp/zmac/marca | 1
Lista | echo poweroff > /tmp/zmac/marca2 | 0
Malformada sem flags
M
T 570 485; sleep 1.0; cap macros_aberto
ztap drag 210 446 214 448 200 >/dev/null; sleep 2.5; cap macros_disco
echo DISCO_ARQ=$(grep -c Filesystem /tmp/zmac/disco 2>/dev/null)
T 388 446; sleep 0.8; cap macros_confirma
T 60 440; sleep 0.8
echo MARCA_1=$(test -e /tmp/zmac/marca && echo 1 || echo 0)
T 388 446; sleep 0.8; T 700 500; sleep 0.8
echo MARCA_2=$(test -e /tmp/zmac/marca && echo 1 || echo 0)
ztap 388 446 >/dev/null; ztap 388 446 >/dev/null; sleep 1.0
echo MARCA_3=$(test -e /tmp/zmac/marca && echo 1 || echo 0)
ztap 388 446 >/dev/null; ztap 60 486 >/dev/null; ztap 60 486 >/dev/null; sleep 1.2
echo MARCA_4=$(test -e /tmp/zmac/marca && echo 1 || echo 0)
cap macros_duplo
T 700 500; sleep 0.8
T 566 446; sleep 0.8; cap macros_lista
T 60 440; sleep 0.8
echo LISTA_1=$(test -e /tmp/zmac/marca2 && echo 1 || echo 0)
T 566 446; sleep 1.2; T 60 486; sleep 1.2
echo LISTA_OK=$(cat /tmp/zmac/marca2 2>/dev/null)
T 388 446; sleep 1.2; cap macros_perigo_depois
T 60 486; sleep 1.2
echo MARCA_OK=$(cat /tmp/zmac/marca 2>/dev/null)
T 60 440; sleep 0.8
rm -f /tmp/zmac/disco /tmp/zmac/resto
PLANO
# I1: texto digitado sem Enter; a macro tem de rodar so o seu comando (Ctrl-E Ctrl-U antes)
python3 -I "$D/test/dev_macros_keys.py" "$D" 'echo resto > /tmp/zmac/resto ' >> "$OUT.steps"
cat >> "$OUT.steps" <<'PLANO'
cap macros_digitado
T 570 485; sleep 1.0
ztap drag 210 446 214 448 200 >/dev/null; sleep 2.5
echo I1_RESTO=$(test -e /tmp/zmac/resto && echo 1 || echo 0)
echo I1_DISCO=$(grep -c Filesystem /tmp/zmac/disco 2>/dev/null)
cap macros_linha
T 60 440; sleep 0.8
rm -f /tmp/zmac/disco
PLANO
# I1: com cat rodando (programa em primeiro plano), a macro nao envia nada
python3 -I "$D/test/dev_macros_keys.py" "$D" 'cat
' >> "$OUT.steps"
cat >> "$OUT.steps" <<'PLANO'
T 570 485; sleep 1.0
ztap 210 446 >/dev/null; sleep 1.5
echo I1_CAT=$(test -e /tmp/zmac/disco && echo 1 || echo 0)
cap macros_cat
T 60 440; sleep 0.8; cap macros_fecha
PLANO
$SSH 'cat > /tmp/zmac_steps.sh && chmod 755 /tmp/zmac_steps.sh' < "$OUT.steps"
printf '%s\n' "$PIN" | $SSH 'sh /tmp/zmac_steps.sh' > "$OUT" 2>&1 || true
if printf '%s\n' "$PIN" | grep -qFf - "$OUT"; then fail "PIN apareceu na saida do teste"; fi
cat "$OUT"
for n in macros_aberto macros_disco macros_confirma macros_lista macros_duplo macros_perigo_depois macros_digitado macros_linha macros_cat macros_fecha; do
  $SSH "cat /tmp/zmac/$n.raw" > "$D/build/shots/$n.raw" 2>/dev/null || true
  [ -s "$D/build/shots/$n.raw" ] && python3 -I "$D/test/fb2png.py" "$D/build/shots/$n.raw" "$D/build/shots/$n.png"
  # o MARCA_4 so prova algo se a caixa continuar aberta depois do duplo toque: pixel vermelho da borda do Confirmar (13,486)
  if [ "$n" = macros_duplo ]; then
    if python3 -I -c 'import sys; d=open(sys.argv[1],"rb").read(); o=486*4096+13*4; sys.exit(0 if d[o+2]>150 and d[o+1]<100 else 1)' "$D/build/shots/$n.raw" 2>/dev/null; then echo CONF_ABERTA_DUPLO=1 >> "$OUT"; else echo CONF_ABERTA_DUPLO=0 >> "$OUT"; fi
  fi
  rm -f "$D/build/shots/$n.raw"
done
grep -q "^ABRIU=1$" "$OUT" || fail "terminal nao abriu com o PIN criado"
grep -q "^MARCA_1=0$" "$OUT" || fail "Cancelar executou o perigoso"
grep -q "^MARCA_2=0$" "$OUT" || fail "toque fora da confirmacao executou o perigoso"
grep -q "^MARCA_3=0$" "$OUT" || fail "duplo toque na macro executou o perigoso"
grep -q "^CONF_ABERTA_DUPLO=1$" "$OUT" || fail "o duplo toque no Confirmar fechou a caixa: MARCA_4 nao prova nada"
grep -q "^MARCA_4=0$" "$OUT" || fail "duplo toque no Confirmar (antes de 600 ms) executou"
grep -q "^LISTA_1=0$" "$OUT" || fail "Cancelar na macro da lista executou"
grep -q "^LISTA_OK=poweroff$" "$OUT" || fail "Confirmar da macro da lista nao executou"
grep -q "^MARCA_OK=NAO$" "$OUT" || fail "Confirmar depois do atraso nao executou o perigoso"
grep -q "^DISCO_ARQ=1$" "$OUT" || fail "Disco nao executou (df -h / nao gravou em /tmp/zmac/disco)"
grep -q "^I1_RESTO=0$" "$OUT" || fail "I1: o texto digitado (echo resto > ...) foi executado junto com a macro"
grep -q "^I1_DISCO=1$" "$OUT" || fail "I1: com o texto digitado, a macro nao rodou sozinha"
grep -q "^I1_CAT=0$" "$OUT" || fail "I1: com cat rodando, a macro enviou comando"
trap - EXIT
limpa                                   # restaura macros e conf e grava o .fim ANTES de checar o estado final
grep -q "^PAINEL_LACOS=1$" "$OUT.fim" || fail "fim: nao ha exatamente 1 laco de painel"
grep -q "^ZTERM_FINAL=0 WRAP_FINAL=0$" "$OUT.fim" || fail "fim: sobrou zterm/zterm-run"
MD5_FIM=$(sed -n 's/^CONF_MD5=//p' "$OUT.fim")
[ -n "$MD5_CONF" ] && [ "$MD5_CONF" = "$MD5_FIM" ] || fail "zterm.conf mudou (ou md5 indisponivel)"
MAC_FIM=$(sed -n 's/^MAC_MD5=//p' "$OUT.fim")
[ "$MD5_MAC" = "$MAC_FIM" ] || fail "macros nao voltou ao que estava"
echo "dev_macros: ok (ver as capturas macros_*.png)"
