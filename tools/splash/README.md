# splash — tela de abertura Z-Watcher

- `logo.png` — arte fonte (1536x1024 RGBA).
- `gen_splash.py` — decodifica o logo (PNG puro, sem PIL), redimensiona (area) e
  compoe sobre preto -> `splash_base.raw` (1024x600 BGRX) + `splash_preview.png`.
  Rodar: `python3 -I gen_splash.py`. `LOGO_H` controla o tamanho do logo.
- `splash.c` — programa leve: desenha o fundo e anima 3 pontinhos em sequencia
  (.  .. ...) ate aparecer `/run/splash.stop`. Compilar com o toolchain musl:
  `arm-buildroot-linux-musleabi-gcc -O2 -static -o splash splash.c`

No aparelho: `/usr/bin/splash` + `/usr/share/splash/splash_base.raw`.
`overlay/etc/init.d/S01splash` sobe cedo no boot; `S90panel` encerra ao assumir.
`splash_base.raw` e o binario sao gerados (fora do git).
