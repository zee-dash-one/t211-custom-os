MAKEFLAGS += --no-print-directory
CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -O1 -I.
ARM = /data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-gcc
# o toolchain e soft-float (musleabi): sem -mfpu toda conta em double vira chamada de biblioteca. O Cortex-A9 tem
# VFPv3 (Features: vfp vfpv3 neon); softfp usa o FPU com a mesma ABI da libc soft. Resultado IEEE igual (vfpv3 nao
# tem FMA fundido): as 513 capturas do teclado/popup deram iguais no aparelho, soft x vfp (I2).
ARMFLAGS = -O2 -static -mfloat-abi=softfp -mfpu=vfpv3 -Wall -I.
ARMSTRIP = /data/t211-build/buildroot/output/host/bin/arm-buildroot-linux-musleabi-strip
TESTS = test_zcalc test_zvar test_zgest test_zfont test_layout test_zkbd test_popup test_keymap test_cell test_zpin test_zsel test_znum test_macros test_zconf test_zui test_ztrava test_zfilho
ZFONT_SRC = zfont.c zui.c
# sanitizers so nos testes de host (nunca no arm)
SANFLAGS = -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g

.PHONY: test arm clean cfg-shots

test: $(addprefix build/,$(TESTS)) build/glyph_has build/host/zterm_filho_test
	./build/test_zcalc && ./build/test_zvar $(CURDIR)/data/variants.conf $(CURDIR)/build/zvar_tmp.conf && ./build/test_zgest && ./build/test_zkbd $(CURDIR)/data/variants.conf && ./build/test_popup $(CURDIR)/data/variants.conf $(CURDIR)/build/popup_vib0.conf && ./build/test_zfont && ./build/test_layout && ./build/test_keymap && ./build/test_cell && ./build/test_zpin && ./build/test_zsel && ./build/test_znum $(CURDIR)/build/znum_conf_tmp.conf && ./build/test_zconf && ./build/test_zui && ./build/test_ztrava && ./build/test_zfilho && ./build/test_macros $(CURDIR)/build/macros_tmp.conf $(CURDIR)/build && python3 -I test/test_zfilho_bin.py $(CURDIR)/build/host/zterm_filho_test $(CURDIR)/build/filho_tmp && python3 -I test/test_dev_guard.py && echo "todos os testes passaram"

arm: build/arm/dev_glyphs build/arm/zkbd_demo build/arm/zkbd-type build/arm/zterm build/arm/zcfg

# Config (tools/ztest): usa o zconf/numfmt/vibrar do zterm. zfb.h compartilhado (zhw, zgate) tem funcoes
# static nao usadas e a indentacao do zcfg/zfb.h e de antes: so esses avisos ficam fora deste alvo.
build/arm/zcfg: ../ztest/zcfg.c ../ztest/zfb.h znumst.c znumst.h zconf.c zconf.h zcalc.c zcalc.h zvib.c zvib.h ../zwatcher/zwconf.c ../zwatcher/zwconf.h
	@mkdir -p build/arm
	$(ARM) -O2 -static -Wall -Wno-misleading-indentation -Wno-unused-function -I. -I../ztest -I../zwatcher -o $@ ../ztest/zcfg.c znumst.c zconf.c zcalc.c zvib.c ../zwatcher/zwconf.c -lm
	$(ARMSTRIP) $@

build/arm/dev_glyphs: test/dev_glyphs.c $(ZFONT_SRC) zfont.h zui.h vendor/stb_truetype.h
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) -o $@ test/dev_glyphs.c $(ZFONT_SRC) -lm
	$(ARMSTRIP) $@

build/test_zcalc: test/test_zcalc.c zcalc.c zcalc.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ test/test_zcalc.c zcalc.c -lm

build/test_zvar: test/test_zvar.c zvar.c zvar.h data/variants.conf
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ test/test_zvar.c zvar.c

build/test_zgest: test/test_zgest.c zgest.c zgest.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ test/test_zgest.c zgest.c

build/test_zfont: test/test_zfont.c $(ZFONT_SRC) zfont.h zui.h vendor/stb_truetype.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zfont.c $(ZFONT_SRC) -lm

build/test_layout: test/test_layout.c layout_gen.h zkbd.h zkbd.c zgest.c zvar.c zvib.c zkbd_draw.c zui.c zfont.c zui.h zfont.h vendor/stb_truetype.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_layout.c zkbd.c zgest.c zvar.c zvib.c zkbd_draw.c zui.c zfont.c -lm

build/glyph_has: test/glyph_has.c $(ZFONT_SRC) zfont.h zui.h vendor/stb_truetype.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ test/glyph_has.c $(ZFONT_SRC) -lm

build/arm/zkbd_demo: test/zkbd_demo.c zkbd.c zgest.c zvar.c zvib.c zkbd_draw.c layout_gen.h zkbd.h $(ZFONT_SRC) zfont.h zui.h vendor/stb_truetype.h
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) -o $@ test/zkbd_demo.c zkbd.c zgest.c zvar.c zvib.c zkbd_draw.c $(ZFONT_SRC) -lm
	$(ARMSTRIP) $@

KBD_SRC = zkbd.c zgest.c zvar.c zvib.c zkbd_draw.c

build/test_popup: test/test_popup.c $(KBD_SRC) $(ZFONT_SRC) zkbd.h zvar.h zvib.h zgest.h layout_gen.h zfont.h zui.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_popup.c $(KBD_SRC) $(ZFONT_SRC) -lm

build/test_zkbd: test/test_zkbd.c zinput.c $(KBD_SRC) zinput.h zkbd.h zgest.h layout_gen.h $(ZFONT_SRC) zfont.h zui.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zkbd.c zinput.c $(KBD_SRC) $(ZFONT_SRC) -lm

build/arm/zkbd-type: zkbd_type.c zinput.c zvar.c zvib.c zkbd.c zgest.c zkbd_draw.c zkbd.h zvar.h zvib.h zinput.h layout_gen.h $(ZFONT_SRC) zfont.h zui.h vendor/stb_truetype.h
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) -o $@ zkbd_type.c zinput.c $(KBD_SRC) $(ZFONT_SRC) -lm
	$(ARMSTRIP) $@

build/test_zpin: test/test_zpin.c zpin.c zpin.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zpin.c zpin.c

build/test_znum: test/test_znum.c znumst.c znumst.h zconf.c zconf.h zcalc.c zcalc.h $(ZFONT_SRC) zfont.h zui.h vendor/stb_truetype.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_znum.c znumst.c zconf.c zcalc.c $(ZFONT_SRC) -lm

build/test_zui: test/test_zui.c $(ZFONT_SRC) zfont.h zui.h vendor/stb_truetype.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zui.c $(ZFONT_SRC) -lm

build/test_zfilho: test/test_zfilho.c zfilho.c zfilho.h ztrava.c ztrava.h zconf.c zconf.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zfilho.c zfilho.c ztrava.c zconf.c

build/test_ztrava: test/test_ztrava.c ztrava.c ztrava.h zconf.c zconf.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_ztrava.c ztrava.c zconf.c

build/test_zconf: test/test_zconf.c zconf.c zconf.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zconf.c zconf.c

build/test_zsel: test/test_zsel.c zsel.c zsel.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_zsel.c zsel.c

build/test_macros: test/test_macros.c zmacros.c zmacros.h zgest.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_macros.c zmacros.c

build/test_keymap: test/test_keymap.c keymap.c keymap.h zkbd.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test/test_keymap.c keymap.c

# libvterm (vendorizado): avisos de gcc do proprio codigo de terceiros ficam so nesses objetos
VT_SRC = $(wildcard vendor/libvterm/src/*.c)
VT_OBJ = $(patsubst vendor/libvterm/src/%.c,build/arm/vt/%.o,$(VT_SRC))
build/arm/vt/%.o: vendor/libvterm/src/%.c
	@mkdir -p build/arm/vt
	$(ARM) $(ARMFLAGS) -Wno-maybe-uninitialized -Ivendor/libvterm/include -Ivendor/libvterm/src -c -o $@ $<

# zpingate (nucleo do PIN) mora em ../zwatcher: o zwatcher e o dono da tela de PIN
ZPG_SRC = ../zwatcher/zpingate.c
ZPG_INC = -I../zwatcher
ZTERM_SRC = zterm.c keymap.c zinput.c zvar.c zvib.c zkbd.c zgest.c zkbd_draw.c zpin.c zsel.c znum.c znumst.c zconf.c zcalc.c zmacros.c ztrava.c zfilho.c $(ZFONT_SRC) $(ZPG_SRC)
ZTERM_DEPS = $(ZTERM_SRC) $(VT_OBJ) keymap.h zkbd.h zinput.h zui.h zfont.h zvar.h zvib.h zpin.h zsel.h zcell.h znum.h znumst.h zconf.h zcalc.h zmacros.h ztrava.h zfilho.h layout_gen.h vendor/stb_truetype.h ../zwatcher/zpingate.h
# produto: sem --shell (so o shell padrao, depois do PIN)
build/arm/zterm: $(ZTERM_DEPS)
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) $(ZPG_INC) -Ivendor/libvterm/include -o $@ $(ZTERM_SRC) $(VT_OBJ) -lm
	$(ARMSTRIP) $@
# teste no aparelho (dev_exec/dev_pin): mesmo codigo, com --shell; nunca vai para o produto
zterm-test: build/arm/zterm-test
build/arm/zterm-test: $(ZTERM_DEPS)
	@mkdir -p build/arm
	$(ARM) $(ARMFLAGS) $(ZPG_INC) -DZTERM_TEST -Ivendor/libvterm/include -o $@ $(ZTERM_SRC) $(VT_OBJ) -lm
	$(ARMSTRIP) $@

HOST_VT_OBJ = $(patsubst vendor/libvterm/src/%.c,build/host/vt/%.o,$(VT_SRC))
# zterm --filho no host (teste de pipes, sem aparelho): mesmo codigo, -DZTERM_TEST, fb em memoria (ZTERM_TESTE_FB_MEM)
build/host/zterm_filho_test: $(ZTERM_DEPS) $(HOST_VT_OBJ)
	@mkdir -p build/host
	$(CC) -std=c99 -O1 -Wall -Wextra $(SANFLAGS) -DZTERM_TEST -I. $(ZPG_INC) -Ivendor/libvterm/include -o $@ $(ZTERM_SRC) $(HOST_VT_OBJ) -lm
# libvterm para o teste de host (com ASan/UBSan; avisos do codigo de terceiros suprimidos so aqui)
build/host/vt/%.o: vendor/libvterm/src/%.c
	@mkdir -p build/host/vt
	$(CC) -std=c99 -O1 -w $(SANFLAGS) -Ivendor/libvterm/include -Ivendor/libvterm/src -c -o $@ $<

build/test_cell: test/test_cell.c zcell.h $(HOST_VT_OBJ)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SANFLAGS) -Ivendor/libvterm/include -o $@ test/test_cell.c $(HOST_VT_OBJ)

clean:
	rm -rf build

# Config no host (revisao do botao TELA): fundos e fonte de CFG_SHARE (copia do /usr/share/ztest do aparelho)
CFG_SHARE ?= /home/melchior/t211-backup/overlay-share/ztest/
cfg-shots: ../ztest/zcfg_shot.c ../ztest/zcfg.c ../ztest/zfb.h znumst.c zconf.c zcalc.c zvib.c ../zwatcher/zwconf.c
	@mkdir -p build/cfgshots
	$(CC) -O1 -Wall -Wno-misleading-indentation -Wno-unused-function -DZFB_HOST -DSHARE='"$(CFG_SHARE)"' -I. -I../ztest -I../zwatcher -o build/zcfg_shot ../ztest/zcfg_shot.c znumst.c zconf.c zcalc.c zvib.c ../zwatcher/zwconf.c -lm
	printf '# teste\ntela_min=5\n' > build/cfgshots/zwatcher.conf
	./build/zcfg_shot build/cfgshots $(CURDIR)/build/cfgshots/zwatcher.conf
	for f in build/cfgshots/*.raw; do python3 -I test/fb2png.py $$f $${f%.raw}.png; done
