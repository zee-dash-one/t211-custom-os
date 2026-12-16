# 03 — Acesso, flash e boot

## Acesso ao tablet (só rede — USB sem dados)
- App **SimpleSSHD** no tablet (porta **2222**), autenticação por **senha de uso único** mostrada na tela do app. Reconectar exige o Hil ler a senha nova a cada vez.
- IP do tablet na LAN: `192.168.2.46`. Servidor: `192.168.2.37`.
- Chave pública falhou (bug do app em reler `authorized_keys`); ficamos na senha de uso único.
- Sessão persistente: script `pty.fork()` em Python (mantém o prompt aberto; manda comandos por um FIFO). Uma conexão por vez — várias geram senhas novas e confundem.
- `su` dá root sem prompt (aparelho já modificado).

## Transferir arquivo grande PRO tablet
O push pela pty perde bytes (writer não-bloqueante) em blocos grandes. Em vez disso:
1. Servir no servidor: `python3 -m http.server 8765 --bind 192.168.2.37` (dir só com o arquivo).
2. Liberar firewall só p/ o tablet: `sudo ufw allow from 192.168.2.46 to any port 8765 proto tcp` (remover depois).
3. No tablet: `wget -O /data/local/tmp/arquivo http://192.168.2.37:8765/arquivo`, conferir `sha256sum`.
(Puxar DO tablet pro servidor via tar+base64 na pty é confiável; o problema é só o push.)

## Ferramenta de boot image — `tools/bootimg.py`
Android boot image **v0** (`ANDROID!`), sem trailer de assinatura Samsung neste aparelho.
Parâmetros deste device: `kernel_addr=0x10008000`, `ramdisk_addr=0x11000000`, `tags_addr=0x10000100`, `page_size=2048`, `dt_size=0`, cmdline vazio (o SBL injeta), `id`=SHA1 esquema **aosp6** (hash de kernel+ksz+ramdisk+rsz+second+ssz).
```sh
python3 -I tools/bootimg.py unpack <boot.img> <outdir>      # separa kernel/ramdisk/meta.json
IDSCHEME=aosp6 python3 -I tools/bootimg.py repack <dir> <out.img> [novo_kernel]
```
**Provado fiel**: repack do RECOVERY stock = byte-idêntico ao original (mesmo sha256), incluindo o `id`.

## Gravar na RECOVERY (via SSH, com dd) — procedimento seguro
> Grava-se **sempre na RECOVERY (mmcblk0p10)**, nunca na KERNEL (mmcblk0p9). Boot normal segue Android stock; se o teste falhar, Power→Android→SSH→restaurar.

1. Confirmar a partição por nome: `ls -l /dev/block/platform/*/by-name/ | grep -i recovery`.
2. Conferir que a partição atual == backup: `sha256sum /dev/block/mmcblk0p10` deve bater com `RECOVERY.img` (`9fbade63…`).
3. Transferir a imagem (HTTP+wget acima), conferir sha.
4. `dd if=/data/local/tmp/stage1.img of=/dev/block/mmcblk0p10 bs=4096 && sync`.
5. Ler de volta e conferir: `dd if=/dev/block/mmcblk0p10 bs=4096 count=<nblocos> | sha256sum` == sha da imagem.

## Entrar na recovery / resgate
- **Recovery**: desliga, segura **Vol-CIMA + Home + Power** (one-shot; não seta flag).
- **Download mode**: Vol-BAIXO + Home + Power (inútil aqui, USB sem dados).
- Se o kernel de teste travar: segura Power ~10s (desliga), liga normal → Android stock (KERNEL intacto).
- Reboot pra recovery por software (opcional): `setprop sys.powerctl reboot,recovery` (`reboot`/toolbox não têm o applet aqui).
- Log do boot anterior: `/proc/last_kmsg`.
