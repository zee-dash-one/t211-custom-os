CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -O1 -I.
BUILD = build

.PHONY: test arm

test: $(BUILD)/test_zhl $(BUILD)/test_zhl_asan
	$(BUILD)/test_zhl
	$(BUILD)/test_zhl_asan

$(BUILD)/test_zhl: zhl.c zhl.h test/test_zhl.c | $(BUILD)
	$(CC) $(CFLAGS) zhl.c test/test_zhl.c -o $@

$(BUILD)/test_zhl_asan: zhl.c zhl.h test/test_zhl.c | $(BUILD)
	$(CC) $(CFLAGS) -g -fsanitize=address,undefined -fno-sanitize-recover=all zhl.c test/test_zhl.c -o $@

$(BUILD):
	mkdir -p $@

arm:
	@:
