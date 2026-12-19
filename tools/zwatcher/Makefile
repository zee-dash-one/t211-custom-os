MAKEFLAGS += --no-print-directory
CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -O1 -I. -I../zkbd
ARM = /data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc
# mesmas flags do tools/zkbd (softfp/vfpv3 no aparelho)
ARMFLAGS = -O2 -static -mfloat-abi=softfp -mfpu=vfpv3 -Wall -I. -I../zkbd
# sanitizers so nos testes de host (nunca no arm)
SANFLAGS = -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g

.PHONY: test arm shots clean

test: build/test_zsys build/test_cabecalhos build/test_zestado build/test_zhome build/test_zpingate
	./build/test_cabecalhos && ./build/test_zsys && ./build/test_zestado && ./build/test_zhome && ./build/test_zpingate && echo "todos os testes passaram"

arm: build/arm/zsys.o build/arm/zconf.o build/arm/zestado.o build/arm/zhome.o build/arm/zpingate.o

# telas de exemplo para revisao (PNG em build/shots); roda no host
shots: build/zhome_shot
	@mkdir -p build/shots && ./build/zhome_shot build/shots && for f in build/shots/*.raw; do python3 ../zkbd/test/fb2png.py $$f $${f%.raw}.png; done

build/test_zsys: test/test_zsys.c zsys.c zsys.h ../zkbd/zconf.c ../zkbd/zconf.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zsys.c zsys.c ../zkbd/zconf.c

build/test_zestado: test/test_zestado.c zestado.c zestado.h zsys.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zestado.c zestado.c

# compila junto com o zkbd.h (zsys.h nao pode colidir com os nomes dele)
build/test_cabecalhos: test/test_cabecalhos.c zsys.h ../zkbd/zkbd.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ test/test_cabecalhos.c

build/arm/zsys.o: zsys.c zsys.h ../zkbd/zconf.h
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) -c -o $@ zsys.c

build/arm/zestado.o: zestado.c zestado.h zsys.h
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) -c -o $@ zestado.c

build/test_zhome: test/test_zhome.c zhome.c zhome.h zsys.c zsys.h ../zkbd/zconf.c ../zkbd/zconf.h ../zkbd/zui.c ../zkbd/zui.h ../zkbd/zfont.c ../zkbd/zfont.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zhome.c zhome.c zsys.c ../zkbd/zconf.c ../zkbd/zui.c ../zkbd/zfont.c -lm

build/zhome_shot: test/zhome_shot.c zhome.c zhome.h zsys.c zsys.h ../zkbd/zconf.c ../zkbd/zui.c ../zkbd/zfont.c
	@mkdir -p build
	$(CC) $(CFLAGS) -O2 -o $@ test/zhome_shot.c zhome.c zsys.c ../zkbd/zconf.c ../zkbd/zui.c ../zkbd/zfont.c -lm

build/arm/zhome.o: zhome.c zhome.h zsys.h ../zkbd/zui.h ../zkbd/zfont.h
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) -c -o $@ zhome.c

build/arm/zconf.o: ../zkbd/zconf.c ../zkbd/zconf.h
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) -c -o $@ ../zkbd/zconf.c

# zpingate: nucleo + E/S do PIN (zpin, zinput, zkbd, zui); o teste linka o mesmo conjunto do zkbd
PG_SRC = ../zkbd/zpin.c ../zkbd/zinput.c ../zkbd/zkbd.c ../zkbd/zgest.c ../zkbd/zvar.c ../zkbd/zvib.c ../zkbd/zkbd_draw.c ../zkbd/zui.c ../zkbd/zfont.c
build/test_zpingate: test/test_zpingate.c zpingate.c zpingate.h $(PG_SRC) ../zkbd/zpin.h ../zkbd/zinput.h ../zkbd/zkbd.h ../zkbd/zui.h ../zkbd/zfont.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zpingate.c zpingate.c $(PG_SRC) -lm

build/arm/zpingate.o: zpingate.c zpingate.h ../zkbd/zpin.h ../zkbd/zinput.h ../zkbd/zkbd.h ../zkbd/zui.h
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) -c -o $@ zpingate.c

clean:
	rm -rf build
