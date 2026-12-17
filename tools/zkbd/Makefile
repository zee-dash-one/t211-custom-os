MAKEFLAGS += --no-print-directory
CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -O1 -I.
TESTS = test_zcalc test_zvar test_zgest

.PHONY: test clean

test: $(addprefix build/,$(TESTS))
	./build/test_zcalc && ./build/test_zvar $(CURDIR)/data/variants.conf $(CURDIR)/build/zvar_tmp.conf && ./build/test_zgest && echo "todos os testes passaram"

build/test_zcalc: test/test_zcalc.c zcalc.c zcalc.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ test/test_zcalc.c zcalc.c -lm

build/test_zvar: test/test_zvar.c zvar.c zvar.h data/variants.conf
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ test/test_zvar.c zvar.c

build/test_zgest: test/test_zgest.c zgest.c zgest.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ test/test_zgest.c zgest.c

clean:
	rm -rf build
