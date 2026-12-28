.DEFAULT_GOAL := all
CC := $(DEVKITPRO)/devkitARM/bin/arm-none-eabi-gcc
TOOLS := $(DEVKITPRO)/tools/bin
CTRU := $(DEVKITPRO)/libctru
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := -Ibuild-tools/tls  $(ARCH) -std=gnu11 -O2 -Wall -Wextra -D__3DS__ -DARM11 -I$(CTRU)/include -ffunction-sections -fdata-sections
LIBS := build-tools/tls/libbearssl.a  -L$(CTRU)/lib -lcitro2d -lcitro3d -lctru -lm
MAKEROM ?= makerom
BANNERTOOL ?= bannertool
SRC := $(wildcard source/*.c source/quirc/*.c)
DEPS := $(wildcard source/*.h source/quirc/*.h source/*.inc source/font.bin source/glyph.bin source/OFL.txt) sdk/api.h source/effects.def source/lang/ja.ini source/lang/en.ini $(wildcard assets/se/*.wav assets/se)

.PHONY: all cia clean
all: SaveEditHub.cia SaveEditHub.3dsx
cia: SaveEditHub.cia

build-tools/tls/trust.inc: tools/build_tls.py vendor/bearssl-0.6.tar.gz vendor/cacert.pem
	python3 tools/build_tls.py $(CC)

SaveEditHub.elf: build-tools/tls/trust.inc $(SRC) $(DEPS) source/score.S assets/menu.wav
	@test -n "$(DEVKITPRO)" || { echo "devkitPro 3ds-dev required"; exit 1; }
	$(CC) $(CFLAGS) -specs=3dsx.specs -Wl,--gc-sections $(SRC) source/score.S -o $@ $(LIBS)

SaveEditHub.smdh: assets/icon.png
	$(BANNERTOOL) makesmdh -s "SaveEditHub" -l "SaveEditHub セーブエディター" -p " " -i $< -o $@

SaveEditHub.bnr: assets/banner.png assets/home.wav
	$(BANNERTOOL) makebanner -i $< -a assets/home.wav -o $@

SaveEditHub.cia: SaveEditHub.elf SaveEditHub.rsf SaveEditHub.smdh SaveEditHub.bnr
	$(MAKEROM) -f cia -o $@ -target t -ver 1024 -rsf SaveEditHub.rsf -elf $< -icon SaveEditHub.smdh -banner SaveEditHub.bnr
	test -s $@

SaveEditHub.3dsx: SaveEditHub.elf SaveEditHub.smdh
	$(TOOLS)/3dsxtool $< $@ --smdh=SaveEditHub.smdh

clean:
	rm -f SaveEditHub.elf SaveEditHub.cia SaveEditHub.bnr SaveEditHub.smdh SaveEditHub.3dsx
