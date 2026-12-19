# zwatcher — Tela Dispositivo

Dono da tela do T211: PIN ao ligar, tela inicial (CPU, RAM, disco, bateria, rede, ligado há, temperatura, tailnet),
Power (toque curto apaga/acende e pede o PIN; 2 s desliga), Voltar, tela apagada (`tela_min`), alertas graves que
acendem a tela. O terminal (`zterm --filho`) e a Config (`zcfg`) são filhos. Spec:
`docs/superpowers/specs/2026-12-18-tela-dispositivo-design.md`; plano: `docs/superpowers/plans/2026-12-18-tela-dispositivo.md`.

| Arquivo | O que é |
|---|---|
| `zsys.[ch]` | coleta de `/proc` e `/sys` e limiares (`/etc/zwatcher.conf`) |
| `zestado.[ch]` | máquina de estados pura (bloqueado, início, terminal, Config, apagado) |
| `zhome.[ch]` | desenho da tela Dispositivo (repinta só o cartão que muda) |
| `zpingate.[ch]` | tela de PIN (desbloquear, criar, trocar), mesmo `zpin` e mesmo bloqueio do terminal |
| `zwpuro.[ch]` | decisões puras do laço (bytes do zterm, resultado do PIN, Wi-Fi, coletor, brilho, `tela_min`) |
| `zwatcher.c` | o programa: E/S, filhos, brilho, Power, coletor de BT/Wi-Fi/tailnet com prazo |

- `make -j4 test` (servidor, com ASan/UBSan) e `make arm` (`build/arm/zwatcher` e `zwatcher-test`).
- `zwatcher` (produto) não aceita argumentos. `zwatcher-test` exige `--pin-dir /tmp/...` e `--desliga CMD`, e aceita
  `--raiz` (coleta de uma pasta falsa), `--conf`, `--zterm`, `--zcfg`, `--log`.
- No aparelho: `test/dev_zwatcher.sh` (roteiro completo; ver `docs/04-testes.md`). Boot: `overlay/etc/init.d/S90zwatcher`
  (vigia com recuo e plano B). Volta ao painel antigo: `sh /root/boot-antigo/voltar.sh`.
- Log: `/var/log/zwatcher.log` (sem PIN). Brilho guardado ao apagar em `/run/zwatcher.brilho`.
