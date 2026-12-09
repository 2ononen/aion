# SPDX-License-Identifier: GPL-3.0-only
# AION for the M-VAVE Pocket AMP: the host build (tests, WAVs, screens) and the browser player.
#
#   make            the engine's tests (ASan and UBSan)
#   make wav        the same, and the WAVs in build/wav/
#   make screens    the screens in build/screens/ (PNG), and each world's scene as a GIF
#   make gen        only the generated headers (build/pd_tables.h, build/gen/*.h): the firmware build needs them
#   make player     the browser player: build/player/aion.wasm and docs/index.html (clang + wasm-ld)
#   make strict     the engine and the app as a 32-bit target sees them, every warning an error; no float, no 64-bit

FS ?= 44118
CC ?= cc
BUILD := build
GEN := $(BUILD)/gen
WARN := -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
SAN := -fsanitize=address,undefined -fno-sanitize-recover=undefined
INC := -Isrc/dsp -Isrc/ui -Isrc/app -I$(BUILD) -I$(GEN) -Ihost
DSP := src/dsp/aion.c
APP := src/app/app.c src/ui/aion_ui.c
UI_HDR := $(GEN)/ui_fonts.h $(GEN)/ui_palettes.h $(GEN)/ui_keycaps.h $(GEN)/ui_icons.h

.PHONY: test wav screens gen player strict clean
test: $(BUILD)/test_aion
	$(BUILD)/test_aion

wav: $(BUILD)/test_aion
	mkdir -p $(BUILD)/wav
	$(BUILD)/test_aion $(BUILD)/wav

gen: $(BUILD)/pd_tables.h $(UI_HDR)

$(BUILD)/pd_tables.h: tools/gen_tables.py
	mkdir -p $(BUILD)
	python3 tools/gen_tables.py --fs $(FS) $@
$(GEN)/ui_fonts.h: tools/gen_aa_font.py tools/aa_raster.py
	mkdir -p $(GEN)
	python3 tools/gen_aa_font.py $@ --preset inter-tight
$(GEN)/ui_palettes.h: tools/gen_ui_palettes.py
	mkdir -p $(GEN)
	python3 tools/gen_ui_palettes.py $@
$(GEN)/ui_icons.h: tools/gen_icons.py tools/aa_raster.py
	mkdir -p $(GEN)
	python3 tools/gen_icons.py $@
$(GEN)/ui_keycaps.h: tools/gen_aa_keycaps.py tools/aa_raster.py
	mkdir -p $(GEN)
	python3 tools/gen_aa_keycaps.py $@

$(BUILD)/test_aion: $(DSP) src/dsp/aion.h tests/test_aion.c host/wav.c host/wav.h $(BUILD)/pd_tables.h
	$(CC) -std=c11 -O2 -g $(WARN) -Werror $(SAN) $(INC) -c $(DSP) -o $(BUILD)/aion_t.o
	$(CC) -std=gnu11 -O2 -g $(SAN) $(INC) -o $@ $(BUILD)/aion_t.o tests/test_aion.c host/wav.c -lm

$(BUILD)/aion_screens: $(DSP) $(APP) src/ui/ui.c src/ui/gfx.c tests/aion_screens.c gen
	$(CC) -std=c11 -O2 -g -Wall -Wextra -Wno-unused-function -Werror $(SAN) -DUI_POOL= -DAPP_POOL= $(INC) \
	    -o $@ $(DSP) $(APP) tests/aion_screens.c

screens: $(BUILD)/aion_screens
	rm -rf $(BUILD)/screens && mkdir -p $(BUILD)/screens
	$(BUILD)/aion_screens $(BUILD)/screens
	python3 tools/screens.py $(BUILD)/screens

# the firmware's sources as a 32-bit target sees them (int 32 bits, pointers 32 bits), every warning an error
strict: gen
	for f in $(DSP) src/app/app.c; do clang --target=i386-none-elf -ffreestanding -std=c11 -O2 -fsyntax-only $(WARN) \
	    -Wno-unused-function -Werror -DUI_POOL= -DAPP_POOL= $(INC) $$f || exit 1; done
	! grep -nE 'int64|long long|float|double' $(DSP) $(APP)

# the browser player: the same app, the same engine, the same screen, as WebAssembly in an AudioWorklet
PLAYER := $(BUILD)/player
$(PLAYER)/aion.wasm: $(DSP) $(APP) src/ui/ui.c src/ui/gfx.c web/player_api.c gen
	mkdir -p $(PLAYER)
	clang --target=wasm32 -std=c11 -O2 -ffreestanding -nostdlib -fno-builtin -Wall -Wno-unused-function \
	    -DUI_POOL= -DAPP_POOL= -DAION_FRAME_MS=33u $(INC) -Wl,--no-entry -Wl,--export-dynamic \
	    -Wl,--initial-memory=1048576 -Wl,-z,stack-size=131072 -o $@ $(DSP) $(APP) web/player_api.c
player: $(PLAYER)/aion.wasm
	python3 web/make_player.py $(PLAYER)/aion.wasm web/player.html docs/index.html

clean:
	rm -rf $(BUILD)
