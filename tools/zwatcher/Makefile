MAKEFLAGS += --no-print-directory
CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -O1 -I. -I../zkbd
ARM = /data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc
# mesmas flags do tools/zkbd (softfp/vfpv3 no aparelho)
ARMFLAGS = -O2 -static -mfloat-abi=softfp -mfpu=vfpv3 -Wall -I. -I../zkbd
# sanitizers so nos testes de host (nunca no arm)
SANFLAGS = -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g

.PHONY: test arm clean

test: build/test_zsys
	./build/test_zsys && echo "todos os testes passaram"

arm: build/arm/zsys.o build/arm/zconf.o

build/test_zsys: test/test_zsys.c zsys.c zsys.h ../zkbd/zconf.c ../zkbd/zconf.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zsys.c zsys.c ../zkbd/zconf.c

build/arm/zsys.o: zsys.c zsys.h ../zkbd/zconf.h
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) -c -o $@ zsys.c

build/arm/zconf.o: ../zkbd/zconf.c ../zkbd/zconf.h
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) -c -o $@ ../zkbd/zconf.c

clean:
	rm -rf build
