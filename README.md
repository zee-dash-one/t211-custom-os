<div align="center">

<img src="docs/img/hero.png" alt="Z-Watcher: um Linux feito do zero pra um Galaxy Tab 3 que estava na gaveta" width="100%">

<br><br>

![Kernel](https://img.shields.io/badge/kernel-3.4.113%20pr%C3%B3prio-b6a4ec?style=for-the-badge&labelColor=171a27)
![Buildroot](https://img.shields.io/badge/rootfs-Buildroot%20%2B%20musl-b6a4ec?style=for-the-badge&labelColor=171a27)
![Bluetooth](https://img.shields.io/badge/bluetooth-bluez%205.79-b6a4ec?style=for-the-badge&labelColor=171a27)
![Status](https://img.shields.io/badge/status-rodando%20no%20aparelho-75c4b7?style=for-the-badge&labelColor=171a27)

**Samsung Galaxy Tab 3 7.0 · SM-T211 · Marvell PXA988 · 1 GB RAM · tela 1024×600**

[Como ficou](#-como-ficou) · [Do boot à tela](#-do-boot-à-tela) · [O que funciona](#-o-que-já-funciona) · [Testes](#-testes-de-hardware) · [Dashboard](#-para-onde-vai-o-dashboard) · [A jornada](#%EF%B8%8F-a-jornada) · [Por dentro](#-por-dentro)

</div>

---

Um tablet de 2013, parado anos numa gaveta, com Android 4.4 e USB que já nem passa dados.
Em vez de jogar fora, ele ganhou **um sistema Linux montado do zero**: kernel compilado aqui, sistema enxuto
feito no Buildroot e **telas desenhadas pixel a pixel direto no framebuffer**, sem X11, sem Wayland, sem navegador.

O objetivo é virar o **painel 24/7 do servidor `z-server-01`**: ligado na tomada, segurando a bateria entre 60% e 80%,
dentro da tailnet, mostrando a saúde do servidor e servindo de ponte pra ligá-lo de longe.

> **O Android continua intacto.** O nosso sistema mora na partição de recovery: ligar normalmente abre o Android,
> e o combo **Vol-CIMA + Home + Power** abre o Z-Watcher.

## 📸 Como ficou

Capturas tiradas **da tela do próprio tablet** (`/dev/fb0`), não de simulação.

<table>
<tr>
<td width="50%"><img src="docs/img/painel.png" alt="Painel de status"></td>
<td width="50%"><img src="docs/img/tela-config.png" alt="Configurações › Diagnóstico"></td>
</tr>
<tr>
<td align="center"><b>Painel de status</b><br><sub>bateria, Wi-Fi, Bluetooth, tailnet, memória e disco. O botão <code>CONFIG</code> abre as configurações.</sub></td>
<td align="center"><b>Configurações › Diagnóstico</b><br><sub>cada teste guarda o resultado com a data. Estado sempre em palavra e forma: ✓ × ○ △</sub></td>
</tr>
<tr>
<td><img src="docs/img/tela-bateria.png" alt="Bateria ao vivo"></td>
<td><img src="docs/img/tela-bluetooth.png" alt="Bluetooth ao vivo"></td>
</tr>
<tr>
<td align="center"><b>Bateria ao vivo</b><br><sub>corrente, temperatura e o controle de carga 80/60 trabalhando</sub></td>
<td align="center"><b>Bluetooth ao vivo</b><br><sub>adaptador, pareados e o botão que toca um bip no fone</sub></td>
</tr>
</table>

<div align="center">
<img src="docs/img/tela-funcionou.png" alt="O teste funcionou?" width="60%">
<br><sub>Depois de cada teste de tela cheia, o tablet pergunta. A resposta fica no bloco do teste.</sub>
</div>

## 🎬 Do boot à tela

<table>
<tr>
<td width="50%"><img src="docs/img/abertura.png" alt="Tela de abertura"></td>
<td width="50%"><img src="docs/img/painel.png" alt="Painel"></td>
</tr>
<tr>
<td align="center"><b>1 · Abertura</b><br><sub>logo com fade e os três pontinhos enquanto o sistema sobe</sub></td>
<td align="center"><b>2 · Painel</b><br><sub>assim que o Wi-Fi e os serviços estão de pé</sub></td>
</tr>
</table>

```mermaid
flowchart LR
    P(["Power"]) --> A["Android 4.4<br/>intacto"]
    C(["Vol-CIMA + Home + Power"]) --> R["RECOVERY<br/>kernel nº 4 + initramfs"]
    R --> L["rootfs.ext4 em loop<br/>no /data do Android"]
    L --> H["Wi-Fi · Bluetooth<br/>SSH · Tailscale · 80/60"]
    H --> U["abertura → PIN<br/>→ tela Dispositivo"]

    classDef z fill:#1d1b2e,stroke:#b6a4ec,color:#e8e6f0
    classDef a fill:#171a27,stroke:#4a4d63,color:#a9a5bd
    class C,R,L,H,U z
    class P,A a
```

O sistema inteiro roda **de dentro de um arquivo** no armazenamento do Android: nada foi formatado,
e o cartão SD com os dados antigos ficou intocado.

## ✅ O que já funciona

| | Parte | Estado | Onde ler |
|---|---|---|---|
| 🚀 | Boot do nosso SO (kernel + initramfs + rootfs em loop no /data) | ✅ | `docs/04-testes.md` |
| 📶 | Wi-Fi 2,4/5 GHz, SSH por chave (dropbear), Tailscale | ✅ | `docs/04-testes.md` |
| 🔋 | Carga 80/60 (patch no driver + `chargectl`) | ✅ | `overlay/etc/init.d/S70chargectl` |
| 🖼️ | Abertura animada no framebuffer (o painel de texto antigo virou plano B) | ✅ | `tools/splash`, `tools/fbui` |
| 🔒 | Tela Dispositivo (zwatcher): PIN ao ligar, CPU/RAM/disco/bateria, rede, tailnet; Voltar; tela apaga sozinha (`tela_min`); alerta grave acende | ✅ provado no aparelho com toques e botões simulados (19/12); falta o dedo e o reinício | `tools/zwatcher/`, `docs/04-testes.md` |
| ⏻ | Power: toque curto apaga/acende a tela (e pede o PIN), segurar 2 s desliga (sem cair no Android) | ✅ simulado (desligar com comando falso); falta o dedo | `overlay/etc/init.d/S90zwatcher` |
| 👆 | Testes de hardware: touch calibrado, tela, botões, vibração, sensores | ✅ | `tools/ztest/README.md` |
| 🎧 | Bluetooth: kernel #4 + backports 4.4, bluez 5.79, fone tocando por A2DP | ✅ | `docs/bluetooth.md`, `patches/backports/` |
| ⚙️ | Configurações › Diagnóstico (botão CONFIG ou tecla Home) | ✅ testado por toque simulado; falta o teste com o dedo | `tools/ztest/README.md` |
| 🔊 | Som e microfone do próprio tablet | ⏳ precisa copiar a config de áudio do Android | `docs/05-pendencias.md` |
| ⌨️ | Teclado virtual e terminal na tela: PIN na primeira abertura, digitar com acento (segurar a letra), copiar e colar, calculadora (ISO/PT-BR), macros, Config › TECLADO | ✅ aceite no aparelho (18/12); falta o teste com o dedo e o reinício | `tools/zkbd/README.md`, `docs/04-testes.md`, `docs/05-pendencias.md` |

> [!NOTE]
> **Limite do hardware:** o chip Bluetooth é **3.0, sem BLE**. Sensores BLE e teclados ou mouses só-BLE
> não funcionam com ele. Teclados, mouses e fones Bluetooth "clássicos" funcionam.

## 🧪 Testes de hardware

Cada peça do tablet tem um teste próprio, desenhado no mesmo estilo e aberto pela tela de Configurações.

<table>
<tr>
<td width="33%"><img src="docs/img/teste-touch.png" alt="Calibração do toque"></td>
<td width="33%"><img src="docs/img/teste-desenho.png" alt="Desenho com vários dedos"></td>
<td width="33%"><img src="docs/img/teste-sensores.png" alt="Sensores ao vivo"></td>
</tr>
<tr>
<td align="center"><b>Toque</b><br><sub>4 alvos calibram o touch (erro máx. 5,2 px)</sub></td>
<td align="center"><b>Desenho</b><br><sub>multitoque, cada dedo numa cor</sub></td>
<td align="center"><b>Sensores</b><br><sub>nível de bolha, bússola, luz, proximidade e grip</sub></td>
</tr>
<tr>
<td><img src="docs/img/teste-botoes.png" alt="Botões"></td>
<td><img src="docs/img/teste-vibracao.png" alt="Vibração"></td>
<td></td>
</tr>
<tr>
<td align="center"><b>Botões</b><br><sub>Power, volume, Home, Menu e Voltar</sub></td>
<td align="center"><b>Vibração</b><br><sub>curto, longo e pulsos</sub></td>
<td></td>
</tr>
</table>

## 🎨 Para onde vai: o dashboard

O desenho final, no estilo **zui** do z-cockpit, está pronto como mockup (`docs/design/dashboard-mock/`) e vai sendo
levado pro framebuffer tela a tela. **Dispositivo** e **Terminal** já rodam no tablet (`tools/zwatcher/`, `tools/zkbd/`);
Servidor, Projetos e Agentes ficam apagados na barra de baixo. Valores de exemplo.

<table>
<tr>
<td width="50%"><img src="docs/img/mock-dispositivo.png" alt="Dispositivo"></td>
<td width="50%"><img src="docs/img/mock-servidor.png" alt="Servidor"></td>
</tr>
<tr>
<td align="center"><b>Dispositivo</b><br><sub>CPU, RAM, disco e bateria do tablet</sub></td>
<td align="center"><b>Servidor</b><br><sub>saúde do z-server-01 e os 3 discos</sub></td>
</tr>
<tr>
<td><img src="docs/img/mock-projetos.png" alt="Projetos"></td>
<td><img src="docs/img/mock-agentes.png" alt="Agentes"></td>
</tr>
<tr>
<td align="center"><b>Projetos</b><br><sub>tarefas do dia e luzes de local/produção, do cockpit</sub></td>
<td align="center"><b>Agentes</b><br><sub>cada agente com o limite do seu jeito</sub></td>
</tr>
<tr>
<td><img src="docs/img/mock-terminal.png" alt="Terminal"></td>
<td><img src="docs/img/mock-config.png" alt="Configuração"></td>
</tr>
<tr>
<td align="center"><b>Terminal</b><br><sub>shell na tela, barra de atalhos e macros</sub></td>
<td align="center"><b>Configuração</b><br><sub>diagnóstico e ajustes</sub></td>
</tr>
</table>

## 🗺️ A jornada

| Etapa | O que aconteceu | |
|---|---|---|
| **Gaveta** | Tablet morto, USB sem dados. Acesso só por Wi-Fi, via SSH com senha de uso único no Android. | 🔌 |
| **Stage-1** | Nosso kernel bootou com o TWRP que já estava lá: tela e toque funcionando. Maior risco do projeto vencido. | ✅ |
| **Stage-2** | Um initramfs nosso rodou como PID 1 e pintou a tela de branco. | ✅ |
| **Stage-3** | O sistema completo subiu de dentro de um arquivo no /data, com Wi-Fi, SSH por chave e Tailscale. | ✅ |
| **Na tela** | Carga 80/60 no driver, abertura animada, painel de status e Power que desliga. | ✅ |
| **Testes** | Touch calibrado, tela, botões, vibração e sensores, cada um validado no aparelho. | ✅ |
| **Bluetooth** | O bluez 5 não falava com o Bluetooth antigo da Samsung. Kernel #4 com o Bluetooth do projeto backports; o 1º boot travou, o 2º passou e um fone tocou. | ✅ |
| **Configurações** | Diagnóstico no próprio tablet, aberto pelo botão CONFIG ou pela tecla Home. | ✅ |
| **Próximo** | Som e microfone, Ajustes, dashboard com dados reais, ligar o servidor por WOL. | ⏳ |

Detalhes de cada etapa em `docs/04-testes.md`. O que falta, em ordem, em `docs/05-pendencias.md`.

## 🔧 Por dentro

### Escopo (decidido com o Hil)
- **Painel no framebuffer** (sem X11/Wayland) + caixinha por rede, bem enxuto.
- **Bluetooth** via BlueZ: HID (teclado/mouse/controle) e **A2DP** (áudio). ~~BLE~~: o chip não tem.
- **Carga controlada**: parar em 80%, voltar em 60%. Os limites ficam em `/etc/chargectl.conf`.
- **Ponte Tailscale**: ligar o servidor de longe por **Wake-on-LAN** e desligar por SSH.
- **24/7 na tomada.**

### Restrições de hardware (ver `data/device-facts.md`)
- **USB sem dados**: todo acesso é por **rede/SSH**.
- **O aparelho já vinha modificado**: root, BusyBox e **TWRP 2.7.1.0** na recovery.
- Chip Wi-Fi/BT: **Marvell 8787** (SDIO). Wi-Fi = `wlan0`/nl80211. BT = `hci0` via `btmrvl_sdio`.

<details>
<summary><b>Estrutura do repositório</b></summary>

| Caminho | Conteúdo |
|---|---|
| `docs/01-hardware.md` | Aparelho, chips, partições (resumo; dados crus em `data/`) |
| `docs/02-build.md` | Como o kernel e o rootfs (Buildroot) são construídos |
| `docs/03-flash-e-boot.md` | Acesso SSH, ferramenta de boot.img, procedimento de `dd`, segurança |
| `docs/04-testes.md` | Estágios de boot (stage-1/2/3) e os boot tests |
| `docs/05-pendencias.md` | O que falta, em ordem |
| `docs/bluetooth.md` | Por que o bluez 5 não falava com o BT da Samsung e como foi resolvido |
| `docs/design/dashboard-mock/` | Mockup zui das telas do Z-Watcher (referência visual) |
| `docs/superpowers/specs/` | Notas de design aprovadas (terminal, Config/Diagnóstico) |
| `docs/img/` | As imagens deste README |
| `kernel/` | Fragmento de config e patches do kernel (bateria, cmac) |
| `patches/backports/` | Patch do Bluetooth do backports 4.4.2 (btmrvl sem 0x911B, sem power-save) |
| `overlay/` | Tudo que vai por cima do rootfs: `init-stage3`, `etc/init.d/S*`, configs |
| `tools/bootimg.py` | (Des)empacotador de Android boot image, provado byte a byte |
| `tools/fbui/` | `fbtext`, o painel de status antigo (plano B, em `/root/boot-antigo/` no aparelho) |
| `tools/splash/` | Tela de abertura Z-WATCHER |
| `tools/zwatcher/` | `zwatcher`, o dono da tela: PIN, tela Dispositivo, Power, Voltar, tela apagada, alertas; terminal e Config como filhos |
| `tools/ztest/` | Testes de hardware e a tela de Configurações (`zfb.h`, `zhw`, `ztouch`, `zcfg`, `zgate`, `ztap`) |
| `tools/pty_ssh2.py` | Entrar no Android pelo SimpleSSHD (senha de uso único) |
| `firmware/mrvl/` | Firmware Marvell extraído DESTE aparelho (calibração específica) |
| `data/` | Partições, fatos de hardware, checksums de todos os artefatos |

</details>

<details>
<summary><b>Artefatos binários (fora do git)</b></summary>

Grandes demais pra versionar; checksums em `data/checksums.txt`.
- `~/t211-backup/`: `zImage`, `modules/` (kernel #3), `modules-bt4/` (kernel #4 + Bluetooth do backports), imagens de recovery (`stage1`, `stage2`, `stage3`, **`stage3-v2.img` = volta**, **`stage3-v4bt.img` = em uso**), `overlay-bin/` e `overlay-share/` (binários e telas), `firmware/`, `backup-t211/` (EFS/PARAM/RECOVERY/KERNEL).
- `/data/t211-build/`: fonte do kernel #3 (`lt02/`) e #4 (`lt02-bt/`), `backports/`, toolchain (`arm-eabi-4.8/`), `buildroot/`, `overlay/` (o rootfs real, com segredos) e `stage3/`.

</details>

<details>
<summary><b>Reconstruir</b> (detalhes em <code>docs/02-build.md</code>)</summary>

```sh
# Kernel #4, o que esta em uso (em /data/t211-build/lt02-bt; o #3 fica em lt02)
export ARCH=arm CROSS_COMPILE=/data/t211-build/arm-eabi-4.8/bin/arm-eabi-
make -j4 zImage modules            # -> arch/arm/boot/zImage + *.ko
# Rootfs (em /data/t211-build/buildroot)
make                               # -> output/images/rootfs.{tar,ext2}
# Bluetooth (backports 4.4.2; patch em patches/backports/)
cd /data/t211-build/backports/src-4.4.2/backports-4.4.2-1
make KLIB=/data/t211-build/lt02-bt KLIB_BUILD=/data/t211-build/lt02-bt defconfig-t211-bt && make
# Telas e testes (tools/ztest/README.md): musl estatico do Buildroot
```

</details>

### Operação do dia a dia
- **Ligar no nosso SO:** desligado → **Vol-CIMA + Home + Power**. Boot normal (só Power) = Android.
- **Entrar por SSH:** `t211` no z-server-01 (em `melchior-commands`), ou pelo endereço do tablet na tailnet.
- **Desligar:** segurar o Power 2 s. Um toque curto só apaga a tela (outro acende e pede o PIN).
- **Voltar ao painel antigo** (se a tela nova der problema): `ssh root@<tablet> sh /root/boot-antigo/voltar.sh` (`docs/04-testes.md`).

> [!WARNING]
> Não use `reboot` no nosso sistema: ele cai no Android. Pra voltar ao Z-Watcher, desligue e use o combo.

- **Desligar o Bluetooth sem regravar nada** (se travar o boot): criar `/data/T211_STAGE3/nobt` pelo Android.
- **Voltar pra imagem anterior:** gravar `stage3-v2.img` na RECOVERY (`docs/03-flash-e-boot.md`). Nunca gravar KERNEL nem MISC.

> [!IMPORTANT]
> **Segredos ficam fora do git:** senha do Wi-Fi (`wpa_supplicant.conf`), `authorized_keys`, MAC real
> (no repo é `${WIFI_MAC}`), nomes das redes e o endereço do tablet na tailnet.

---

<div align="center">
<sub>Feito no z-server-01 · parte do <b>z-one</b> · desenhado com o zui do z-cockpit</sub>
</div>
