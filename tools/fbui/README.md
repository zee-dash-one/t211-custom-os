# fbui — painel de status no framebuffer

`fbtext` desenha um arquivo de texto no `/dev/fb0` (le o formato do fb em
runtime via ioctl; fonte 8x16 do kernel, escalavel). Sem X11/Wayland/fbcon.

## Build (toolchain musl do Buildroot, binario estatico)

    GCC=/data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc
    $GCC -O2 -static -o fbtext fbtext.c
    arm-buildroot-linux-musleabi-strip fbtext

Resultado: ELF ARM estatico (~46 KB). Vai em `/usr/bin/fbtext` no rootfs
(o binario fica fora do git; ver `~/t211-backup/overlay-bin/fbtext`).

## Markup por linha (lido pelo coletor overlay/etc/init.d/S90panel)

    [big]                       linha em escala maior (titulo)
    [white|gray|green|amber|red|cyan|blue]   cor da linha
    [rule]                      divisoria fina horizontal

`font8x16.h` extraido de `lt02/drivers/video/console/font_8x16.c` (GPL, kernel).
