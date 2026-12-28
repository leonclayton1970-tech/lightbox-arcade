# The engine that draws on the cabinet's graphics chip, its games, and the timing tests that came first.
#   make                 everything for this PC: the timing test, the off-screen host, and each game's core
#   make nightshoal      build/nightshoal_libretro.so
#   make look-nightshoal run it off screen on this PC, computer flying, and save frames to build/look/ (PPM)
#   make run             the timing test off screen on this PC (figures to build/pc.log)
#   make lines           the line timing test (what a vector engine would cost) off screen on this PC
# Hulldown's pictures are cut from the sheets in games/hulldown/art/raw first (python3 with Pillow and numpy).
CC ?= gcc
CFLAGS := $(ARCH) -O2 -Wall -Wextra -fPIC -fvisibility=default -Ispike
GFLAGS := $(ARCH) -O2 -Wall -Wextra -Wno-misleading-indentation -Wno-missing-field-initializers -fPIC -fno-strict-aliasing -Iengine
ENGINE := engine/eng.c engine/snd.c engine/dac.c
GAMES := nightshoal emberdeep gloamwing facetest wirefell skein halltest thrashold hulldown
comma := ,
LOOKS = 300:build/look/$*-300.ppm$(comma)900:build/look/$*-900.ppm$(comma)1800:build/look/$*-1800.ppm$(comma)3000:build/look/$*-3000.ppm

all: build/gpuspike_libretro.so build/host $(GAMES)

$(GAMES): %: build/%_libretro.so
build/%_libretro.so: games/%/game.c $(ENGINE) engine/eng.h engine/gl.h engine/font.h
	@mkdir -p build
	$(CC) $(GFLAGS) -Igames/$* -shared -o $@ games/$*/game.c $(ENGINE) -lm -Wl,--no-undefined

# Hulldown takes its pictures in whole from art.bin, which the cutter makes from the image AI's sheets
build/hulldown_libretro.so: games/hulldown/art.bin
games/hulldown/art.bin: games/hulldown/art/cut.py $(wildcard games/hulldown/art/raw/*.png)
	python3 games/hulldown/art/cut.py

look-%: build/%_libretro.so build/host
	@mkdir -p build/look
	EGL_PLATFORM=surfaceless E_DEMO=1 E_LOG=build/look/$*.log E_SHOT=$(or $(SHOTS),$(LOOKS)) build/host build/$*_libretro.so $(or $(FRAMES),3001)

build/gpuspike_libretro.so: spike/spike.c spike/gl.h spike/libretro.h
	@mkdir -p build
	$(CC) $(CFLAGS) -shared -o $@ spike/spike.c -Wl,--no-undefined

build/linespike_libretro.so: spike/lines.c spike/gl.h spike/libretro.h
	@mkdir -p build
	$(CC) $(CFLAGS) -shared -o $@ spike/lines.c -lm -Wl,--no-undefined

# the line timing test off screen on this PC, with a frame saved from the stages that ask for one (build/lines-NN.ppm)
lines: build/linespike_libretro.so build/host
	EGL_PLATFORM=surfaceless LINES_FINISH=1 LINES_LOG=build/lines-pc.log LINES_SHOT=build/lines build/host build/linespike_libretro.so 6320
	EGL_PLATFORM=surfaceless LINES_FINISH=1 LINES_SET=2 LINES_LOG=build/lines-pc-set2.log build/host build/linespike_libretro.so 4220

build/host: spike/host.c spike/gl.h spike/libretro.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ spike/host.c -l:libEGL.so.1 -ldl

run: all
	EGL_PLATFORM=surfaceless SPIKE_FINISH=1 SPIKE_LOG=build/pc.log build/host build/gpuspike_libretro.so 5100 5050 build/pc.ppm

clean:
	rm -rf build
.PHONY: all run lines clean $(GAMES)
