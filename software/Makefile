# Games for the cabinet, all on one kit. `make` builds every game's libretro core with a host C compiler and
# python3 (Pillow, for the letters). `make pendula` builds one.
# ARCH passes processor flags, for example  make ARCH="-mcpu=cortex-a7 -mfpu=neon-vfpv4"
ARCH ?=
CC ?= gcc
GAMES := $(notdir $(wildcard games/*))
CFLAGS := $(ARCH) -O3 -Wall -Wno-misleading-indentation -fPIC -fvisibility=hidden -fno-strict-aliasing -Ibuild -Ikit
KIT := kit/core.c kit/draw.c kit/fx.c kit/snd.c
all: $(GAMES) build/lrbench
$(GAMES): %: build/%_libretro.so build/%.game build/lrbench
build/font.h: tools/font.py art/fonts/Megrim.ttf ; python3 tools/font.py
.SECONDEXPANSION:
build/%_libretro.so: $$(wildcard games/%/*.c) $$(wildcard games/%/*.h) $(KIT) kit/kit.h kit/libretro.h build/font.h
	$(CC) $(CFLAGS) -Igames/$* -shared -o $@ $(wildcard games/$*/*.c) $(KIT) -lpthread -lm -Wl,--no-undefined
# the file the cabinet's menu starts a game with; nothing is read from it, and the save file is written beside it
build/%.game: ; mkdir -p build && echo "$*" > $@
# a small host that runs a core with no picture and no sound, for timing and for the test switches
build/lrbench: tools/lrbench.c kit/libretro.h ; mkdir -p build && $(CC) -O2 -Wall -Ikit -o $@ $< -ldl
# a whole core, picture and sound too, under the address and undefined-behaviour checkers:  make asan-pendula
asan-%: build/font.h
	mkdir -p build/asan
	$(CC) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wno-misleading-indentation -fPIC -fno-strict-aliasing -Ibuild -Ikit -Igames/$* -shared -o build/asan/$*_libretro.so $(wildcard games/$*/*.c) $(KIT) -lpthread -lm
	$(CC) -g -fsanitize=address,undefined -Ikit -o build/asan/lrbench tools/lrbench.c -ldl
# every mode played by the computer for 6000 frames, then the title, then random sticks, under the checkers:
#   make check-pendula MODES="0 1"
MODES ?= 0 1
check-%: asan-% %
	for m in $(MODES); do env K_MODE=$$m K_DEMO=1 K_LOG=/dev/null ASAN_OPTIONS=detect_leaks=0 build/asan/lrbench build/asan/$*_libretro.so build/$*.game 0 6000 | tail -1; done
	env K_DEMO=1 K_LOG=/dev/null ASAN_OPTIONS=detect_leaks=0 build/asan/lrbench build/asan/$*_libretro.so build/$*.game 0 4000 | tail -1
	for s in 1 2 3; do env K_FUZZ=1 K_SEED=$$s K_LOG=/dev/null ASAN_OPTIONS=detect_leaks=0 build/asan/lrbench build/asan/$*_libretro.so build/$*.game 0 20000 | tail -1; done
.PHONY: all $(GAMES)
