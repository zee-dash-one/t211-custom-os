MAKEFLAGS += --no-print-directory
CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -Werror -O2
ARM = /data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc
ARMFLAGS = -std=c99 -O2 -static -mfloat-abi=softfp -mfpu=vfpv3 -Wall -Wextra -Werror

.PHONY: host arm clean

host: build/zpowerd-host

arm: build/zpowerd-arm

build/zpowerd-host: zpowerd.c
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ zpowerd.c

build/zpowerd-arm: zpowerd.c
	@mkdir -p build
	$(ARM) $(ARMFLAGS) -o $@ zpowerd.c

clean:
	rm -rf build
