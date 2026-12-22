# 04 — Testes (staging)

Estratégia (do advisor): validar em etapas, do menor risco ao maior, sempre na partição **RECOVERY** para o boot normal continuar Android stock.

## Pré-teste — caminho de resgate (PASSOU, 16/12)
Objetivo: garantir que não existe trava sticky que cause boot-loop sem USB.
- `setprop sys.powerctl reboot,recovery` → entrou na recovery (TWRP) → ciclo de energia → **voltou ao Android sozinho**. Sem loop.
- Bônus: confirmou que a **tela funciona em modo recovery**.

## Stage-1 — nosso kernel + ramdisk existente (✅ PASSOU, 16/12)
Imagem: `stage1_recovery.img` = **nosso `zImage`** (3.4.113, DEVTMPFS+btmrvl) + o **ramdisk que estava na RECOVERY** (que acabou sendo **TWRP 2.7.1.0**). Gravada em mmcblk0p10 por `dd` (leitura-de-volta com sha idêntico). Boot pelo combo Vol-CIMA+Home+Power.
- **Resultado: TWRP subiu gráfico e por toque.** Prova que **nosso kernel boota em hardware real** e que **framebuffer + touch + MMC funcionam**. Era o maior risco do projeto.
- Depois, timeout do TWRP reiniciou no Android normal → boot normal intacto.

## Stage-2 — nosso initramfs mínimo (✅ PASSOU, 16/12)
Imagem: `stage2.img` (5,1 MB, sha `b99b4eba…`) = **nosso `zImage`** + **initramfs BusyBox estático** nosso. Construção:
- BusyBox 1.37.0 **estático** (musl, armv7, sem INTERP). Gotcha: o defconfig liga `SHA1_HWACCEL`/`SHA256_HWACCEL` (código SHA-NI x86) que **não compila em ARM** → desligar os dois.
- cpio **`newc` via `gen_init_cpio`** (não `find|cpio`, pois como usuário comum não se cria `/dev/console`). Lista inclui `nod /dev/console 600 0 0 c 5 1`, `/bin/busybox` (755), `slink /bin/sh busybox`, `/init` (755). gzip (`CONFIG_RD_GZIP=y`).
- `/init` (ver `../overlay/init-stage2` / `/data/t211-build/stage2/initramfs/init`): monta proc/sys/**devtmpfs** (DEVTMPFS_MOUNT não monta em initramfs), liga backlight (`/sys/class/backlight/panel`), espera a partição (race do eMMC), monta CACHE e grava um **canal de debug**, pinta o framebuffer de branco, dorme 45s e `reboot -f`.

Flash por `dd` na RECOVERY (pré-verificação da região do stage-1 `5d2b2b3f…`, releitura `b99b4eba…`). Boot pelo combo Vol-CIMA+Home+Power.
- **Resultado: tela branca + reboot automático ao Android em ~45s.** O init rodou como **PID 1** (confirmado em `marker.txt`: `init=/init pid=1`). Prova que **o NOSSO userspace sobe no nosso kernel** (stage-1 provou "um" userspace/TWRP; este prova **o nosso**).
- Debug coletado em `/cache/STAGE2/` (cópia durável em `/data/t211-build/stage2/debug/`): kernel `3.4.113-Entangled-V1.1 #2 SMP`; filesystems incl. **ext4/vfat/exfat**; backlight=`panel`, graphics=`fb0`+`fb1`; **cartão SD presente** (`mmcblk1`+`mmcblk1p1`, ~1,84 GB **vfat com 1,1 GB usados**); `/dev/block/loop0` existe; `/proc/last_kmsg` capturou nosso boot (cita 3.4.113).

## Stage-3 — rootfs completo (✅ SO NO AR: PID 1 + Wi-Fi + Internet + BT + SSH-chave, 16/12)
Decisão do Hil: **(B) arquivo loop no /data** (não formata nada; o cartão SD tem 1,1 GB de dados dele).

Desenho: RECOVERY leva `zImage` + um initramfs que monta o `/data` do Android, faz `losetup` do `rootfs.ext4` e `switch_root` pra ele.
- **rootfs regerado 3.4-compatível**: item bloqueante era `metadata_csum`+`orphan_file` (3.4 recusa) → `BR2_TARGET_ROOTFS_EXT2_MKFS_OPTIONS="-O ^64bit,^metadata_csum,^orphan_file"`, tamanho 512 MB. **Features finais sem csum/orphan/64bit.** Imagem `rootfs.ext4` (512 MB, sha `cb01a6fe…`).
- **Teste decisivo PASSOU**: a imagem **montou read-only no próprio Android (kernel 3.4)** via `mount -o loop,ro` — prova de compatibilidade antes de qualquer flash.
- **`/init` do stage-3** (ver `../overlay/init-stage3`): monta proc/sys/devtmpfs, liga backlight, espera `mmcblk0p17`, monta `/data`, `losetup /dev/loop0 /ad/t211/rootfs.ext4`, monta o loop em `/newroot`, **`mount --move`** de `/data`→`/newroot/mnt/android-data` e de dev/proc/sys (busybox switch_root não move), grava marcador pré-pivô e `exec switch_root /newroot /sbin/init`. Em qualquer falha: grava motivo na CACHE+kmsg e reinicia (nunca deixa PID 1 morrer).
- **rootfs instrumentado**: `S00stage3` (marcador de vida + dead-man: sem IP em wlan0 em ~200s → reboot pro Android), `S45wifi` (sobe wlan0/wpa_supplicant/udhcpc), `S99stage3` (dump dmesg/ip/lsmod). Markers vão em `/mnt/android-data/T211_STAGE3/`.
- **Escape da senha de uso único**: `/root/.ssh/authorized_keys` (nossa chave) + `S50dropbear` → se o wifi subir, SSH por chave no NOSSO OS. wifi: Android carrega `mlan`+`sd8xxx` sem params → `S30hw` faz igual; wpa de `/etc/wpa_supplicant.conf` (rede do Hil, PSK só na imagem, fora do repo).
- Imagem `stage3.img` (5,1 MB, sha `1d276b53…`) **gravada na RECOVERY** (pré-check stage-2 `b99b4eba`, releitura `1d276b53`).

### Boot test #1 (✅ pivô PASSOU, 16/12)
Boot pelo combo → logo Samsung (sem tela branca, esperado) → ~4 min → reboot ao Android.
- **Markers provam SUCESSO do pivô**: sem `/cache/STAGE3_FAIL.txt`; `T211_STAGE3_prepivot.txt = STAGE3_PREPIVOT_OK`; `boot.txt = STAGE3_ROOTFS_ALIVE`, hostname `buildroot`, kernel `3.4.113`, **`pid1_comm=init`** → **o NOSSO SO completo bootou como PID 1**. O reboot foi o dead-man (sem IP).
- **Firmware OK** (meu `fw_helper` 3.4 funcionou): `fw_helper: OK mrvl/sd8787_uapsta.bin` → `FW download over 461524/461524` → `WLAN FW is active` → `Driver loaded successfully`.
- **Bluetooth OK**: `hci=hci0` criado. 🎉
- **Única falha: `wlan0` nunca apareceu.** Causa: o driver criava `mlan0`/`uap0`/`wfd0` (nomes crus do Marvell), e `S30hw`/`S45wifi` procuravam `wlan0`.

### Root-cause do Wi-Fi (resolvido, 16/12)
Investigação na sessão viva do Android stock:
- Boot normal usa `-iwlan0 -Dnl80211`. O `wlan0` vem de **`/system/bin/MarvellWirelessDaemon`**, que carrega `sd8xxx` com params. String extraída (linha 395) + apêndices:
  `drv_mode=5 cfg80211_wext=12 sta_name=wlan wfd_name=p2p max_vir_bss=1 p2p_enh=1 cal_data_cfg=mrvl/cal_data.conf reg_alpha2=EU mac_addr=<MAC do /efs>`
- **`sta_name=wlan` → é o que renomeia a STA para `wlan0`**; `cfg80211_wext=12` habilita nl80211; `cal_data_cfg`+`reg_alpha2=EU` dão calibração/regulatório p/ 5GHz (a rede-alvo é 5 GHz). MAC real vem de `/efs/wifi/.mac.info`.
- **Acerto aplicado** no `S30hw` (carrega `sd8xxx` com esses params, com fallback sem `mac_addr`) e no `S45wifi` (`-Dnl80211,wext`, + dump de `scan_results`/`status`). Verificado dentro do `rootfs.ext4` gravado (shas S30hw `b69bf5ce`, S45wifi `70db2e21`; `cal_data.conf`/`reg_alpha2`/`S50dropbear`/`authorized_keys` presentes). **Teste de boot #2 pendente.**
### Boot test #3 (🟢 Wi-Fi conectou, mas reboot ~241s, 16/12)
Com `reg_alpha2=BR` o scan passou a ver as **duas** redes (5GHz -39 e 2.4GHz -33). **wpa `COMPLETED` na 5GHz**, `udhcpc` pegou **IP 192.168.2.46**, `wlan0 UP`. **Wi-Fi 100%.** Porém reiniciou aos ~241s **com IP** (não era o dead-man). `last_kmsg`: `panic ← watchdog(timer_fn) ← kthread`.

### Root-cause do reboot (resolvido, 16/12)
Nosso kernel foi compilado com os detectores de travamento em **modo debug, panic=1**: `BOOTPARAM_SOFTLOCKUP_PANIC_VALUE=1`, `HARDLOCKUP=1`, `HUNG_TASK=1` (timeout 120s). O stock de produção tem isso off. O gatilho real: o kthread **`kadaptiveup`** (escalonamento de tensão Marvell) fica preso em D-state (espera algo do stack Android que não existe no nosso) → `hung_task` detecta em 2×120s (~241s) → panic.
- **Fix (sem rebuild de kernel):** `S00stage3` desliga cedo via `/proc/sys/kernel/{softlockup_panic,hung_task_panic,panic_on_oops,watchdog,nmi_watchdog}`. É thread inofensivo; vira só aviso no log.

### Boot test #4 (✅✅ PASSOU — SO NO AR, 16/12)
Bootou e **ficou de pé** (uptime >6,5 min, sem reboot). **Entrei por SSH-chave** (`ssh -i ~/.ssh/id_tablet_ed25519 root@192.168.2.46`, Dropbear porta 22 — **fim das senhas de uso único**). Confirmado no aparelho: hostname `buildroot`, kernel `3.4.113-Entangled-V1.1`, PID 1 = init, **`hci0`** (BT), **ping 8.8.8.8 ~18ms** (internet), 792 MB RAM livre, rootfs loop 12%, Tailscale instalado. Único ruído: `kadaptiveup blocked >120s` a cada 120s no dmesg (benigno, não reinicia mais).

**ESTADO: o T211 roda nosso Linux próprio, com Wi-Fi/internet, BT e SSH por chave — mas só quando bootado via combo na RECOVERY (KERNEL/boot normal continua Android intacto).**

- Pendente p/ frente: configurar Tailscale (`--tun=userspace-networking`, 3.4 não tem nf_tables) e entrar na tailnet; driver de carga 80/60; UI framebuffer; trigger WOL; (opcional) rebuild do kernel com os panic=0 e, mais pra frente, decidir flashar KERNEL p/ boot 24/7 sem combo.

## Bateria — controle de carga 80/60 (validado 16/12/2026)

Patch de kernel em `sec_battery.c` (ver `kernel/patches/0001-battery-slate-mode-80-60.patch`):
- `sec_bat_set_charge()` passa a honrar `batt_slate_mode` (nao habilita carga com slate=1).
- A escrita de `batt_slate_mode` aplica a decisao na hora (placa lt02 usa `CABLE_CHECK_INT`, sem POLLING, entao o caminho de recomputo de cabo nao bastava).

Teste controlado (plugado, kernel build #3):

| Momento | battery/current_now | sec-charger/online |
|---|---|---|
| baseline (slate=0) | +724 mA (Charging) | 1 |
| slate=1 (parar) | -409 mA | 0 |
| slate=0 (retomar, ~10s) | +740 mA | 1 |

Retomada confirmada estavel por 95s. **Observacao:** com a carga desligada o sistema
puxa da bateria (~-400 mA), nao do VBUS — logo o daemon cicla 80->60->80 (descarga lenta
ate LOW, recarrega ate HIGH). Isso e o efeito de longevidade desejado (nunca fica em 100%).

Daemon `overlay/etc/init.d/S70chargectl`: idempotente, com histerese e auto-correcao
(a cada ciclo calcula o estado desejado e so escreve se `batt_slate_mode` divergir).
Limiares em `/etc/chargectl.conf` (do usuario; padrao HIGH=80 LOW=60).

## Boot limpo validado — tudo sobe sozinho (16/12/2026)

Apos reflash do kernel #3 (patch bateria) e boot pelo combo:
- Botao Power (1 clique) -> `poweroff` limpo (watcher S80powerkey). Plugado, o
  bootloader religa em carga stock; desplugado fica off (limite do bootloader).
- Boot pelo combo: os 4 servicos sobem sozinhos (uptime ~59s):
  `S60tailscaled` (reconecta na tailnet pelo estado salvo), `S70chargectl`,
  `S80powerkey`, `S90panel` (painel aparece na tela). Wi-Fi .46 e tailnet ok.
- Bateria 80/60 em acao: ao bater 80% o painel mostra "segurando 80/60" (amarelo)
  e descarrega devagar ate 60%; depois recarrega. Ciclo ~3h (~8 rasos/dia).

Limite conhecido: o nosso OS so entra pelo combo (boot normal = Android). Fix
definitivo (boot 24/7 sem combo) = flashar KERNEL, passo grande ainda adiado.

## Kernel #4 com Bluetooth do backports (17/12)
Imagem `stage3-v4bt.img` (sha `e1ae8175…`) gravada na RECOVERY sobre a `stage3-v2.img` (`9170adf6…`, guardada como volta).
Detalhes em `../docs/bluetooth.md` e `../patches/backports/README.md`.

### Boot test #1 (❌ travou no logo, 4 min)
- Lido pelo Android em `/data/T211_STAGE3/hw.log` e `/proc/last_kmsg`: o Wi-Fi subiu, mas o `btmrvl_sdio` novo também
  pegou a função `0x911B` (AMP) do chip; `HSCFG command failed` e `FW failed to be active in time` travaram o
  barramento SDIO, que o Bluetooth divide com o Wi-Fi. Sem rede, nada respondeu.
- Correção: tirar o `0x911B` da tabela do driver, desligar o power-save (como no driver antigo), carregar o
  Bluetooth em segundo plano e criar a chave `nobt` pra desligar o BT pelo Android sem regravar nada.

### Boot test #2 (✅ PASSOU)
- Painel na tela, Wi-Fi ok, driver só na função `0x911A`, nenhum erro de SDIO, nenhuma tarefa travada.
- `bluetoothd` subia antes do Bluetooth terminar de carregar → o `S30hw` agora reinicia ele (e o `bluealsa`) no fim.
- Fone TWS pareado, conectado e tocando tons por A2DP.

## Configurações › Diagnóstico (17/12)
Testado pelo servidor com toques simulados (`ztap`) e capturas do `/dev/fb0` a cada passo:
painel com CONFIG → grade de testes → Bateria → Bluetooth → "Funcionou?" → volta ao painel, vigia (`zgate`) ativo.
Falta o teste com o dedo do Hil.

## Teclado virtual e terminal (18/12/2026)

### Como testar (no servidor e no aparelho)
- **Servidor, sem aparelho:** `timeout 600 make -C tools/zkbd test`. Tem que terminar com "todos os testes passaram".
  Inclui a guarda dos roteiros (`test/test_dev_guard.py`): todo roteiro que mexe no aparelho para sem achar `SEM_PIN`.
- **Binários:** `make -C tools/zkbd arm` (sem warnings).
- **Aceite no aparelho:** `sh tools/zkbd/test/dev_aceite.sh`. Ele faz, nesta ordem:
  1. Cria um PIN de teste aleatório (12 dígitos, nunca impresso, entra pela entrada padrão) e abre o terminal. Na criação, o
     1º dígito é **segurado** 600 ms (tem de entrar uma vez só, sem popup) e a 1ª digitação é confirmada com **✓ OK**.
  2. Digita `clear` e `echo ação` pelo teclado virtual. O `ã` vem do popup de segurar o `a`.
  3. Copia a palavra da saída (toque longo + Ctrl+C) e cola no prompt (Ctrl+V). Confere `/var/lib/zterm/clip`.
  4. Chama `dev_calc.sh`: `(12+3)*4` → `60` no prompt, e `1/0` não insere nada.
  5. Chama `dev_macros.sh`: macro **Disco** (`df -h /`) roda e grava a saída.
  6. `exit` volta ao painel.
  7. No fim confere: sem `/etc/zterm/pin*`, sem zterm vivo, 1 laço de `S90panel`, `zterm.conf`, `macros` e `clip` iguais ao início.
  Se a guarda achar `/etc/zterm/pin`, o roteiro para sem tocar em nada.
- **Capturas:** ficam em `tools/zkbd/build/shots/` (fora do git). Algumas estão em `docs/img/`.
- **Trava por inatividade no aparelho:** `sh tools/zkbd/test/dev_trava.sh` (~5 min; põe `travar_min=1` só durante o teste).
  Confere: trava após 1 min sem toque; a saída do shell é lida e nada aparece na tela travada; dígitos, ENTER e OK
  na trava não chegam ao shell; o PIN certo destrava (mesmo shell); ESC na trava sai; PIN apagado na trava fecha
  o terminal sem criar PIN. O PIN de teste é criado com o 1º dígito segurado e confirmado com ✓ OK.
- **Roteiros antigos:** `dev_term.sh` está desativado de propósito (desde a Tarefa 7, o zterm pede o PIN). Use `dev_aceite.sh`.

Resultado do último aceite (18/12/2026): passou. Ver o que foi visto e o que não foi em `docs/05-pendencias.md`.

### Roteiro manual para o Hil (com o dedo)
Faça com o tablet já ligado e o painel na tela. Cada passo diz o que esperar.

1. **Abrir o terminal:** toque em **TERMINAL** no painel.
   Espera: aparece "Crie um PIN" (ou "Digite o PIN", se já existir um).
2. **Criar o PIN:** digite um PIN de 4 a 12 dígitos e repita. Confirme com **ENTER** ou com **✓ OK** (os dois valem).
   Recomendado: 6 dígitos ou mais (4 é o mínimo aceito).
   Espera: o terminal abre com o prompt `#`. Este é o PIN da primeira abertura; guarde-o.
3. **Digitar com acento:** digite `echo ação`. Para o `ã`, **segure o `a`** e escolha o `ã` no popup.
   Espera: a linha mostra `echo ação` e, embaixo, `ação`.
4. **Copiar e colar:** segure a palavra `ação` na saída (um toque longo, até aparecer a seleção). Toque em **CTRL** e depois em **C**.
   Depois toque em **CTRL** e **V**.
   Espera: `ação` aparece no prompt. Cancele a linha com **CTRL** + **C**.
5. **Calcular:** toque em **fn** e depois em **#** (painel numérico). Vá para **CALC**, digite `(12+3)*4` e toque em **Enviar**.
   Espera: o número `60` vai para o prompt. Não é preciso apertar Enter.
6. **Macro:** toque em **⚡** (macros) e depois em **Disco**.
   Espera: aparece `df -h /` no prompt e a tabela de disco logo abaixo.
7. **Sair:** toque em **teclado** (o painel de macros fica aberto na gaveta; volte ao teclado), digite `exit` e Enter.
   Espera: volta ao painel em até 3 s. O painel aparece e o relógio atualiza.
8. **Vibração:** em **CONFIG › TECLADO**, mude **Vibrar** para desligado e de volta para ligado.
   Espera: a tela mostra a mudança na hora. (A vibração física ainda não foi checada com o dedo; ver `docs/05-pendencias.md`.)
9. **Troca de PIN:** no bloco **TECLADO** da Config, use o botão de trocar PIN e digite o PIN atual e o novo duas vezes.
   Espera: a tela mostra **"PIN trocado"** (ou "PIN nao trocado" com o motivo), sem campo de PIN e sem teclado. Some sozinha em 3 s
   ou ao tocar.
10. **Segurar dígito no PIN:** na tela do PIN, segure um dígito (ex.: `1`) e solte.
    Espera: o dígito entra no campo na soltura; nenhum popup aparece. Toque em seguida outro dígito: ele entra normalmente.
11. **ESC no PIN:** na tela do PIN, toque em **ESC**.
    Espera: o terminal fecha sem abrir shell e o painel volta. Nada é escrito no log.
12. **Trava por inatividade:** abra o terminal e não toque na tela por 5 minutos (padrão `travar_min=5`).
    Espera: a tela volta para "Digite o PIN". Digite o PIN e confirme: o terminal volta como estava, com o mesmo shell.
    Trave de novo e toque em **ESC**: o terminal fecha e o painel volta. (Para testar mais rápido, ponha `travar_min=1`
    em `/etc/zterm/zterm.conf` e depois volte para 5.)
13. **Falha visível:** se o terminal não abrir por erro de arquivo (ex.: `/etc/zterm` sem escrita), a tela mostra o motivo por 3 s
    e o motivo fica em `/var/log/zterm.log` (sem PIN e sem o que foi digitado).

### Se precisar apagar o PIN de teste (por SSH)
`rm /etc/zterm/pin*` apaga o PIN, o contador e o bloqueio. Na próxima abertura o terminal pede um PIN novo.

## Tela Dispositivo, bloqueio e tela apagada (19/12/2026)

O `zwatcher` virou o dono da tela (spec `docs/superpowers/specs/2026-12-18-tela-dispositivo-design.md`). O boot sobe
`S90zwatcher`; o conjunto antigo (`S80powerkey`, `S90panel`, `S91zgate`) saiu do boot e ficou em `/root/boot-antigo/`
(cópia em `~/t211-backup/boot-antigo/`), como plano B.

### Como testar
- **Servidor:** `make -j4 -C tools/zwatcher test` e `make -j4 -C tools/zkbd test` (as duas suítes podem rodar juntas).
  `make -C tools/zwatcher arm` gera `zwatcher` (produto, sem argumentos) e `zwatcher-test` (só teste: exige `--pin-dir /tmp/...`
  e `--desliga CMD`).
- **Aparelho:** `sh tools/zwatcher/test/dev_zwatcher.sh` (~6 min). Exige o conjunto antigo **parado** (o `S80powerkey`
  desligaria o aparelho com o Power injetado; o roteiro confere e para). O zwatcher instalado é parado durante o teste
  e religado no fim (`S90zwatcher start`). Usa só o `zwatcher-test` em `/tmp/zw`, com PIN de
  teste em `/tmp/zw/pin`. O PIN do Hil (`/etc/zterm/pin`) não é lido: o roteiro compara só os metadados (`ls -ln`) antes e
  depois e falha se mudarem. Capturas em `tools/zwatcher/build/dev/` (fora do git).

Fases do roteiro: boot simulado pelo `S90zwatcher start` (volta em menos de 1 s); criar o PIN de teste → tela inicial;
TERMINAL → `top` rodando → Voltar (`ztap key0 158`) → tela inicial → TERMINAL de novo mostra o `top`, mesmo zterm, sem
segundo PIN → `q`, `exit` → tela inicial; Config (engrenagem) → Voltar fecha; Power com a Config aberta apaga e mata a
Config; Power curto (`ztap key1 116 120`) apaga (brilho 0) e outro acende pedindo o PIN; Power com o terminal na tela
apaga sem matar o terminal; Power segurado 2,5 s chama o "desligar" falso (cria `/tmp/zw/desligou`); `kill -9` no
zwatcher com o terminal aberto → o vigia religa em PIN, sem zterm órfão, tela acesa; consumo acesa x apagada; ocioso
com `tela_min=1` apaga; alerta grave (raiz falsa com bateria 5 % sem carregador) acende a tela com "Bateria baixa sem
carregador" sobre o PIN; troca de PIN pela Config (ESC cancela; troca e o PIN novo desbloqueia); plano B (`ZW_BIN=/bin/false`: 5 quedas → painel + zgate + powerkey sobem).

Resultado (19/12/2026): **passou** (3 rodadas; a 3ª com a troca de PIN) (ver números e o que não foi visto em `docs/05-pendencias.md`).
- Desenho da tela inicial inteira no A9: 51 a 58 ms (cartão sozinho é bem menos; só o cartão que muda é repintado).
- Consumo (`current_now`, 10 amostras de 1 s em cada estado, com o carregador ligado e a carga parada pelo 80/60, então é
  só indicativo; o valor muda devagar): tela inicial acesa −431 a −483 mA; apagada −282 a −296 mA depois de assentar
  (3 rodadas). A tela apagada poupa da ordem de 150 mA. Medir sem o carregador fica para o Hil.

### Tela sempre ligada (22/12/2026, branch `feature/tela-sempre-ligada`)
No servidor (passou): `make -j4 -C tools/zkbd test` e `make -j4 -C tools/zwatcher test` em paralelo ("todos os testes
passaram"); `make -C tools/zwatcher arm` e `zterm`/`zcfg` do `tools/zkbd` sem avisos.
- Máquina: 21 testes de sequência exata da tela trancada (um deles com o dedo entregue à tela de PIN, como o executor faz); fuzzer de 60 s fora do repo (~570 milhões de passos, sombra
  "PIN desde o último trancamento" calculada só de eventos e ações, sem violação); 7 mutações, 6 mortas pelos testes
  (zerar o destino ao acender é equivalente: já zera ao apagar).
- Renders no host: `make -C tools/zwatcher shots` (`trancado.png`, `trancado_perigo.png`) e `make -C tools/zkbd cfg-shots`
  (Config com o botão TELA, depois do toque e com a gravação falhando). Conferidos a olho.
- `zterm`: ao ocultar o fb fica preto antes do `o` (`test_zfilho_bin.py`). `S90zwatcher`: `preto()` com sysfs falso
  escreve exatamente stride × linhas de zeros e não escreve sem os números.
- Aparelho: **não rodado**. A fase 9b do `dev_zwatcher.sh` (trancar, PIN pedido, ESC, 30 s, terminal oculto, Power, botão
  TELA com conf de teste, pin-reset com terminal vivo e criação do PIN) está pronta.

**Instalação no aparelho (preparada, não executada; precisa do OK do Hil).** Arquivos e md5 do build de 22/12:

| No servidor | No aparelho | md5 |
|---|---|---|
| `tools/zwatcher/build/arm/zwatcher` | `/usr/bin/zwatcher` | `c4b5eacd19b6bfe42f85729ac8d1c523` |
| `tools/zkbd/build/arm/zterm` | `/usr/bin/zterm` | `14ec3ca2087338193b1e881a6fa23c25` |
| `tools/zkbd/build/arm/zcfg` | `/usr/bin/zcfg` | `aed0854960826b765e1b99d9d50eb033` |
| `overlay/etc/init.d/S90zwatcher` | `/etc/init.d/S90zwatcher` | `224d82957ffcb7d3886442ca599c10cd` |

1. Cópia de segurança: `mkdir -p /root/antes-tela-ligada && cp -p /usr/bin/zwatcher /usr/bin/zterm /usr/bin/zcfg /etc/init.d/S90zwatcher /root/antes-tela-ligada/`.
2. Enviar cada arquivo como `.new` (`cat arquivo | ssh ... 'cat > /usr/bin/zwatcher.new'`), conferir o `md5sum` da tabela,
   `chmod 755` e `mv -f` por cima (o `mv` não mexe no programa que está rodando).
3. `/etc/zwatcher.conf` não é tocado: sem a chave, `tela_ligada` vale 0 (igual a hoje). Liga pelo botão TELA da Config.
4. Valer agora: `/etc/init.d/S90zwatcher restart` (o terminal aberto é encerrado; pede o PIN de novo). Só com o OK do Hil.
5. Voltar atrás: `cp -p /root/antes-tela-ligada/* ` para os mesmos lugares (zwatcher, zterm e zcfg em `/usr/bin`,
   S90zwatcher em `/etc/init.d`) e `S90zwatcher restart`; se a tela não subir, `sh /root/boot-antigo/voltar.sh`.

### Roteiro do Hil depois do reinício (com o dedo)
1. **Ligar** pelo combo (Vol-CIMA + Home + Power). Espera: abertura e depois **"Digite o PIN"** (o seu PIN de sempre).
2. **PIN:** digite e toque em **✓ OK**. Espera: a **tela Dispositivo** (CPU, RAM, DISCO, BATERIA, rede, ligado há, temp., tailnet).
3. **Terminal:** toque em **TERMINAL**. Rode algo demorado (ex.: `top`). Aperte **Voltar** (tecla física). Espera: volta à
   tela Dispositivo. Toque em **TERMINAL** de novo: o `top` continua lá, sem pedir PIN. `q` e `exit` voltam ao início.
4. **Config:** toque na **engrenagem**. Espera: Diagnóstico. **Voltar** volta ao início.
5. **Power curto:** apaga a tela. Outro toque acende e pede o PIN.
6. **Ocioso:** 5 min sem tocar (`tela_min` em `/etc/zwatcher.conf`; 0 = nunca) apaga a tela e passa a pedir o PIN.
7. **Desligar:** segure o Power **2 s**. Espera: o tablet desliga (o toque curto não desliga mais).
8. **Trocar PIN:** Config › TECLADO › PIN trocar. Espera: tela de PIN em modo troca (atual, novo, repetir); ao terminar,
   volta à tela Dispositivo. ESC cancela.

Logs: `/var/log/zwatcher.log` (sem PIN). Se algo travar a tela, o SSH continua: `ssh root@<tablet>`.

### Voltar atrás (um comando por SSH)
```sh
ssh root@<tablet> sh /root/boot-antigo/voltar.sh
```
Para o `S90zwatcher`, move-o para `/root/boot-novo/`, põe de volta `S80powerkey`, `S90panel`, `S91zgate` no
`/etc/init.d` e os sobe (painel de texto; TERMINAL abre o terminal com o mesmo PIN pelo `zterm-run`). Nada é apagado.
Para voltar ao novo: `mv /root/boot-novo/S90zwatcher /etc/init.d/ && rm /etc/init.d/S80powerkey /etc/init.d/S90panel /etc/init.d/S91zgate`
(as cópias ficam em `/root/boot-antigo/`) e reiniciar.

O vigia faz isso sozinho, só para a sessão atual, se o `zwatcher` cair 5 vezes em 60 s (motivo em `/var/log/zwatcher.log`).
