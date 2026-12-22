CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -O1 -I.
BUILD = build
# o toolchain e soft-float (musleabi); softfp com vfpv3 como no zkbd
ARM = /data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc
ARMFLAGS = -O2 -static -mfloat-abi=softfp -mfpu=vfpv3 -Wall -I.
ARMSTRIP = /data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-strip
# sanitizers so nos testes de host (nunca no arm)
SANFLAGS = -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g

.PHONY: test arm

test: $(BUILD)/test_zhl $(BUILD)/test_zhl_asan $(BUILD)/test_zvermodelo $(BUILD)/test_zvermodelo_asan $(BUILD)/zver_host
	$(BUILD)/test_zhl
	$(BUILD)/test_zhl_asan
	$(BUILD)/test_zvermodelo
	$(BUILD)/test_zvermodelo_asan
	python3 -I test/test_zver_programa.py $(CURDIR)/$(BUILD)/zver_host
	@echo "zver: todos os testes passaram"

$(BUILD)/test_zhl: zhl.c zhl.h test/test_zhl.c | $(BUILD)
	$(CC) $(CFLAGS) zhl.c test/test_zhl.c -o $@

$(BUILD)/test_zhl_asan: zhl.c zhl.h test/test_zhl.c | $(BUILD)
	$(CC) $(CFLAGS) -g -fsanitize=address,undefined -fno-sanitize-recover=all zhl.c test/test_zhl.c -o $@

$(BUILD)/test_zvermodelo: zvermodelo.c zvermodelo.h zhl.c zhl.h test/test_zvermodelo.c | $(BUILD)
	$(CC) $(CFLAGS) zvermodelo.c test/test_zvermodelo.c zhl.c -o $@

$(BUILD)/test_zvermodelo_asan: zvermodelo.c zvermodelo.h zhl.c zhl.h test/test_zvermodelo.c | $(BUILD)
	$(CC) $(CFLAGS) $(SANFLAGS) zvermodelo.c test/test_zvermodelo.c zhl.c -o $@

# programa inteiro no host, com ASan/UBSan (o teste pty roda este binario)
$(BUILD)/zver_host: zver.c zvermodelo.c zvermodelo.h zhl.c zhl.h | $(BUILD)
	$(CC) -std=c99 -Wall -Wextra -O1 $(SANFLAGS) -I. zver.c zvermodelo.c zhl.c -o $@

# binario ARM estatico, o que vai para /usr/bin/zver
arm: $(BUILD)/arm/zver

$(BUILD)/arm/zver: zver.c zvermodelo.c zvermodelo.h zhl.c zhl.h
	@mkdir -p $(BUILD)/arm
	$(ARM) $(ARMFLAGS) -o $@ zver.c zvermodelo.c zhl.c
	$(ARMSTRIP) $@

$(BUILD):
	mkdir -p $@
