.DEFAULT_GOAL := all
CC := $(DEVKITPRO)/devkitARM/bin/arm-none-eabi-gcc
TOOLS := $(DEVKITPRO)/tools/bin
CTRU := $(DEVKITPRO)/libctru
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := $(ARCH) -std=gnu11 -O2 -Wall -Wextra -D__3DS__ -DARM11 -I$(CTRU)/include -ffunction-sections -fdata-sections
LIBS := -L$(CTRU)/lib -lcitro2d -lcitro3d -lctru -lm
MAKEROM ?= makerom
BANNERTOOL ?= bannertool
SRC := $(wildcard source/*.c source/*/*.c)
DEPS := $(wildcard source/*.h source/*/*.h source/*.inc source/*/*.inc source/*.bin source/OFL.txt) source/editors.def source/effects.def source/lang/ja.ini source/lang/en.ini $(wildcard assets/se/*.wav assets/se)

.PHONY: all cia clean modules
modules:
	python3 tools/pack_modules.py
all: SaveEditHub.cia SaveEditHub.3dsx modules
cia: SaveEditHub.cia modules

SaveEditHub.elf: $(SRC) $(DEPS) source/score.S assets/menu.wav
	@test -n "$(DEVKITPRO)" || { echo "devkitPro 3ds-dev required"; exit 1; }
	$(CC) $(CFLAGS) -specs=3dsx.specs -Wl,--gc-sections $(SRC) source/score.S -o $@ $(LIBS)

SaveEditHub.smdh: assets/icon.png
	$(BANNERTOOL) makesmdh -s "SaveEditHub" -l "SaveEditHub セーブエディター" -p " " -i $< -o $@

SaveEditHub.bnr: assets/banner.png assets/home.wav
	$(BANNERTOOL) makebanner -i $< -a assets/home.wav -o $@

SaveEditHub.cia: SaveEditHub.elf SaveEditHub.rsf SaveEditHub.smdh SaveEditHub.bnr
	$(MAKEROM) -f cia -o $@ -target t -desc app:4 -rsf SaveEditHub.rsf -elf $< -icon SaveEditHub.smdh -banner SaveEditHub.bnr
	test -s $@

SaveEditHub.3dsx: SaveEditHub.elf SaveEditHub.smdh
	$(TOOLS)/3dsxtool $< $@ --smdh=SaveEditHub.smdh

clean:
	rm -f SaveEditHub.elf SaveEditHub.cia SaveEditHub.bnr SaveEditHub.smdh SaveEditHub.3dsx
