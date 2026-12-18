#!/bin/sh
# Passos do teste da Config > TECLADO NO APARELHO (Tarefa 11). Roda no tablet, chamado por dev_cfg.sh.
# Recebe PIN1 e PIN2 (12 digitos, aleatorios) pela entrada padrao: nunca por argv, nunca impressos.
# Toques com ztap. Capturas em /tmp/zcfg (o host puxa e converte). Coordenadas: Config (zcfg.c, bloco TECLADO),
# teclado numerico e PIN (pin_steps.sh / dev_calc_plan.py).
set -eu
D=/tmp/zcfg
mkdir -p "$D"
read -r P1
read -r P2
cap() { dd if=/dev/fb0 bs=4096 count=600 2>/dev/null > "$D/$1.raw"; }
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
ESC_PIN() { T 43 438; }                  # ESC da gaveta 123 (layout_gen.h, camada 1)
TERMINAL() { T 784 42; }
CONFIG() { ztap 900 50 >/dev/null; sleep 1.5; }   # canto do painel (zgate) abre a Config
VIB=117; FMT=313; PINB=509; SOM=705; BTN_Y=564   # bloco TECLADO: centro de cada controle
SAIR() { T 908 554; sleep 1; }
# contagens: o zterm e o zcfg aparecem com argumentos (zterm --trocar-pin, zcfg --aviso N); zterm-run/zcfg-run nao contam
n_start() { ps | grep -c '[{]S90panel}' || true; }   # laco do painel (subshell {S90panel})
n_sh()    { ps | grep -c '[s]h -l' || true; }
n_zt()    { ps | grep '[/]usr/bin/zterm' | grep -vc 'zterm-run' || true; }
n_wrap()  { ps | grep -c '[z]term-run' || true; }
n_cfg()   { ps | grep '[/]usr/bin/zcfg' | grep -vc 'zcfg-run' || true; }
conf()    { sed -n "s/^$1=//p" /etc/zterm/zterm.conf 2>/dev/null | tail -1; }
pin_md5() { md5sum /etc/zterm/pin | cut -d' ' -f1; }
# terminal aberto com PIN: 1 se abriu o shell (sh -l)
abre_term() {
  TERMINAL; sleep 1.5
  digits "$1"; ENTER_PIN; sleep 2
  n_sh
}
# mata o terminal (TERM) e espera o painel voltar
fecha_term() {
  ZP=$(ps | grep '[/]usr/bin/zterm' | grep -v 'zterm-run' | awk '{print $1}' | head -1)
  [ -n "$ZP" ] && kill "$ZP" 2>/dev/null || true
  i=0; while [ "$(n_wrap)" != 0 ] && [ $i -lt 40 ]; do sleep 0.1; i=$((i+1)); done
  sleep 1
}
# PIN1 com o primeiro digito trocado (errado, mas com 12 digitos)
FIRST=${P1%"${P1#?}"}
PWRONG="$(( (FIRST + 1) % 10 ))${P1#?}"

# seguranca: nao toca num PIN real
if [ -e /etc/zterm/pin ]; then echo "PIN_EXISTENTE: parei sem tocar"; exit 2; fi
sleep 2
echo "CHK zgate=$(ps | grep -c '[z]gate' || true) panel_antes=$(n_start)"

# 1) Config abre; TECLADO aparece com o estado do arquivo
CONFIG; echo "CHK cfg_abriu=$(n_cfg)"; cap cfg_0

# 2) vibrar: toque desliga (conf vibrar=0) e liga de novo (vibrar=1); a tela mostra na hora
T $VIB $BTN_Y; echo "CHK vib_off=$(conf vibrar) cfg=$(n_cfg)"; cap cfg_vib_off
T $VIB $BTN_Y; echo "CHK vib_on=$(conf vibrar) cfg=$(n_cfg)"

# 3) formato: toque troca numfmt; PT-BR fica para o teste do painel numerico
T $FMT $BTN_Y; echo "CHK fmt_ptbr=$(conf numfmt) cfg=$(n_cfg)"; cap cfg_fmt_ptbr

# 4) Som: travado, nao muda conf nem fecha a tela
T $SOM $BTN_Y; echo "CHK som_conf=$(conf numfmt)/$(conf vibrar) cfg=$(n_cfg)"; cap cfg_som

# 5) PIN: sem PIN ainda -> Config sai, a troca cria o PIN (dois toques) e sai; a Config volta com o aviso
T $PINB $BTN_Y; sleep 2
echo "CHK troca_entrou_wrap=$(n_wrap) cfg_saiu=$(test "$(n_cfg)" = 0 && echo 1 || echo 0) panel_durante=$(n_start)"
cap troca_criar0
digits "$P1"; ENTER_PIN; sleep 0.5
digits "$P1"; ENTER_PIN; sleep 4
echo "CHK criou_pin=$(test -e /etc/zterm/pin && echo 1 || echo 0) zterm=$(n_zt) sh=$(n_sh) wrap=$(n_wrap) cfg_volta=$(n_cfg) panel_durante=$(n_start)"
cap troca_criada_aviso
SAIR

# 6) PIN criado abre o terminal; o numero aparece no formato do zterm.conf (PT-BR)
echo "CHK p1_abre=$(abre_term "$P1")"
T 94 579; T 887 579; sleep 1                 # fn + # : painel numerico
T 627 147; sleep 0.6                         # CALC
T 739 317; T 796 317; T 853 317; T 739 274; T 853 360; T 796 274; sleep 1
cap num_ptbr
fecha_term
echo "CHK fim_term_panel=$(n_start) zterm=$(n_zt) wrap=$(n_wrap) sh=$(n_sh)"

# 7) troca com PIN atual ERRADO: continua pedindo (sem trocar); ESC volta sem aviso e PIN igual
ANTES=$(pin_md5)
CONFIG; T $PINB $BTN_Y; sleep 2
digits "$PWRONG"; ENTER_PIN; sleep 2
echo "CHK atual_errado_ainda_pede=$(n_wrap) cfg=$(n_cfg) pin_igual=$(test "$ANTES" = "$(pin_md5)" && echo 1 || echo 0)"
ESC_PIN; sleep 2.5
echo "CHK atual_errado_cfg=$(n_cfg) wrap=$(n_wrap) pin_igual=$(test "$ANTES" = "$(pin_md5)" && echo 1 || echo 0)"
cap atual_errado_cfg

# 8) troca com o PIN atual certo: PIN1 -> PIN2; o resultado aparece na Config
T $PINB $BTN_Y; sleep 2
echo "CHK trocar2_wrap=$(n_wrap) cfg_saiu=$(test "$(n_cfg)" = 0 && echo 1 || echo 0)"
digits "$P1"; ENTER_PIN; sleep 1; cap troca_novo
digits "$P2"; ENTER_PIN; sleep 0.5
digits "$P2"; ENTER_PIN; sleep 1; cap troca_resultado   # tela do zterm: so o resultado (T12)
sleep 3
echo "CHK trocou_cfg_volta=$(n_cfg) zterm=$(n_zt) sh=$(n_sh) wrap=$(n_wrap)"
cap troca_ok_aviso
SAIR; echo "CHK sair_panel=$(n_start) cfg=$(n_cfg)"

# 9) PIN1 agora falha (sem shell); PIN2 abre
TERMINAL; sleep 1.5
digits "$P1"; ENTER_PIN; sleep 2; cap p1_errado
echo "CHK p1_errado_sh=$(n_sh) zterm=$(n_zt)"
ESC_PIN; sleep 2
echo "CHK p1_fim_panel=$(n_start) wrap=$(n_wrap)"
echo "CHK p2_abre=$(abre_term "$P2")"
fecha_term
echo "CHK p2_fim_panel=$(n_start) zterm=$(n_zt) wrap=$(n_wrap)"

# 10) cancelar a troca no novo PIN mantem o antigo (PIN2), sem aviso de sucesso
ANTES=$(pin_md5)
CONFIG; T $PINB $BTN_Y; sleep 2
digits "$P2"; ENTER_PIN; sleep 1
digits "$P1"; ENTER_PIN; sleep 1; cap cancela_novo
ESC_PIN; sleep 2.5
echo "CHK cancela_cfg_volta=$(n_cfg) wrap=$(n_wrap) zterm=$(n_zt) pin_igual=$(test "$ANTES" = "$(pin_md5)" && echo 1 || echo 0)"
cap cancela_volta
SAIR
echo "CHK cancela_p2_abre=$(abre_term "$P2")"
fecha_term
echo "CHK cancela_fim_panel=$(n_start) cfg=$(n_cfg)"

# 11) ociosidade na troca (120 s sem toque): sai mantendo o PIN antigo e avisa "tempo esgotado"
ANTES=$(pin_md5)
CONFIG; T $PINB $BTN_Y; sleep 2
digits "$P2"; ENTER_PIN; sleep 1
sleep 124                  # zterm sai em 120 s + 3 s do aviso; o aviso da Config dura 3 s
echo "CHK idle_wrap=$(n_wrap) cfg=$(n_cfg) pin_igual=$(test "$ANTES" = "$(pin_md5)" && echo 1 || echo 0)"
cap idle_aviso
SAIR
echo "CHK idle_fim_panel=$(n_start) cfg=$(n_cfg)"

echo "steps: fim"
