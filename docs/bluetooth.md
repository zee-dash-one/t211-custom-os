# Bluetooth — diagnóstico (16/12/2026)

## Estado
- Rádio ok: `hci0` sobe (btmrvl + btmrvl_sdio), rfkill desbloqueado.
- `bluetoothd` (bluez 5.79) **não funciona** com este kernel.

## Causa
O kernel Samsung lt02 tem duas pilhas Bluetooth, escolhidas por `CONFIG_BT_MGMT` (net/Makefile):

| Opção | Pilha | mgmt | Serve pro bluez 5? |
|---|---|---|---|
| `BT_MGMT=y` (atual) | `net/bluetooth_mgmt/` ("Android") | **0.1**, resposta sem byte de status | não — bluez 5 exige ≥ 1.0 e lê status em toda resposta |
| `BT_MGMT=n` | `net/bluetooth/` | diz 1.0, mas cabeçalho com opcodes pré-3.4 e struct sem `status` que o `mgmt.c` usa | não compila / opcodes incompatíveis |
| `BT_TIZEN` | referenciado nos `#ifdef`, **ausente** da árvore | — | — |

Além disso o canal de gerenciamento é `HCI_CHANNEL_CONTROL=1` (bluez 5 usa 3):
`patches/bluez5/0100-t211-mgmt-control-channel-1.patch` corrige isso, e com ele o bluetoothd
sobe e morre em `read_version_complete() Wrong size of read version response`.

Prova: `tools/mgmtprobe.c` (bind no canal 1 + READ_VERSION) responde
`01 00 ff ff 05 00 | 01 00 00 01 00` → opcode 1, versão 0, revisão 1, sem status.

## Caminhos
1. **HCI direto** (sem reflash): kernel tem `BT_HIDP=y`, L2CAP e RFCOMM. Um helper próprio no
   socket HCI cru faz inquiry, pareamento (PIN/SSP, guarda link keys) e `HIDPCONNADD` → teclado.
   Não dá áudio (bluealsa exige bluez 5) nem BLE prático.
2. **Pilha Bluetooth nova via backports** (1 reflash): kernel com `CONFIG_BT=n` + módulos
   bluetooth/btmrvl do projeto backports → mgmt moderno → bluez 5 completo (teclado, áudio, BLE).
   Trabalho grande e com risco.
3. **BlueZ 4.101** (raw HCI/hciops): teclado ok; áudio A2DP sem caminho simples.

## Decisão (16/12/2026): caminho 2, pilha nova via backports
Ver `patches/backports/README.md`. O patch de canal do bluez foi descartado (a pilha nova usa o canal 3 padrão).

## Funcionando (16-17/12/2026)
- **Chip = Bluetooth 3.0 (HCI versão 5), sem BLE** (bit LE desligado em `features`). Só enxerga aparelhos
  clássicos. Sensores BLE não dão com este chip. O teclado do Hil não aparece em busca nenhuma
  → provavelmente é só BLE.
- bluez 5.79 tinha sido compilado com `--disable-hid` e o binário no aparelho era anterior ao
  `PLUGINS_AUDIO` (pegadinha do Buildroot: opção nova exige `bluez5_utils-dirclean`). Recompilado com
  `BR2_PACKAGE_BLUEZ5_UTILS_PLUGINS_HID=y`: carrega a2dp, avrcp, input e hog.
- **Fone TWS:** pareado (SSP, bonded), conectado, A2DP/SBC 44,1 kHz estéreo. Tom de teste ouvido:
  `tone 440 1.5 | bluealsa-cli open /org/bluealsa/hci0/dev_XX/a2dpsrc/sink` (`tools/ztest/tone.c`).
- Boot: `S30hw` (BT em 2º plano) → reinicia `S40bluetoothd` → reinicia `S41bluealsa` (`-p a2dp-source`).
