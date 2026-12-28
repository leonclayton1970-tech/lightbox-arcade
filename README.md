# Lightbox Arcade

Eighteen original games for a home arcade cabinet, written in C in December 2026. Each is
a libretro core. Eleven are drawn by the processor as soft light on a dark ground. Seven
are drawn on the cabinet's graphics chip: lights, lines in three dimensions, flat-shaded
halls and a pictured landscape.

The cabinet is a two-player machine with an Allwinner H3 board, about 199 MB of memory
and a Mali-400 graphics chip. Everything here was sized to that board, and the notes on
what it can and cannot do are part of the repository.

## The eleven drawn by the processor (`software/`)

Built on one small kit: a light engine in whole numbers, a synthesiser and the libretro
glue. Every picture is made of light written by code and every sound is made in the
core. A game plays the same on the PC and the cabinet, frame for frame.

| | | |
|---|---|---|
| ![One Shell](docs/screens/oneshell.png)<br>**One Shell.** A tank duel. One bouncing shell each; a spent shell lies where it stops and anyone may take it. | ![Counterflip](docs/screens/counterflip.png)<br>**Counterflip.** Pinball for two. Flippers at both ends and a floor that slopes away from the middle. | ![Pilot Light](docs/screens/pilotlight.png)<br>**Pilot Light.** Cave flying. The engine's flame is the only light. |
| ![Sounding](docs/screens/sounding.png)<br>**Sounding.** A submarine hunt. Nobody sees the submarine; a ping shows where it was. | ![Pendula](docs/screens/pendula.png)<br>**Pendula.** Rope swinging on one button. Hold to hook, let go to fly, race your own ghost. | ![Hourglass](docs/screens/hourglass.png)<br>**Hourglass.** Digging. Every grain of sand and drop of water is simulated. |
| ![Gather](docs/screens/gather.png)<br>**Gather.** Herding. The flock moves away from your light; you never touch it. | ![Pair](docs/screens/pair.png)<br>**Pair.** Rowing. One button an oar; timing beats hammering. | ![Groove](docs/screens/groove.png)<br>**Groove.** Racing. Riding lays rubber, rubber is grip, so the line builds itself. |
| ![Handhold](docs/screens/handhold.png)<br>**Handhold.** Climbing. The left stick is the left hand, the right stick the right. | ![Blackout](docs/screens/blackout.png)<br>**Blackout.** A fixed shooter. The marchers are the only light in the room and they move when a metal band, played by the game itself, strikes its guitar. | |

## The seven drawn on the graphics chip (`gpu/`)

Built on a second engine that asks the frontend for OpenGL ES 2.0 and links against no
graphics library.

| | | |
|---|---|---|
| ![Nightshoal](docs/screens/nightshoal.png)<br>**Nightshoal.** A side-scrolling rescue shooter over a ring of sea. Ten named little ones on a reef, and takers that come down from the dark for them. One voice of sound, no music. | ![Emberdeep](docs/screens/emberdeep.png)<br>**Emberdeep.** A generated dungeon of 192 screens for two players. Your light is your life, and ground you win back stays lit. | ![Gloamwing](docs/screens/gloamwing.png)<br>**Gloamwing.** Lead a flock of up to 1,500 birds home at dusk. Every bird flies by three rules. |
| ![Wirefell](docs/screens/wirefell.png)<br>**Wirefell.** A flight down a valley drawn in nothing but lines. Thread the gates, light the beacon at the end. | ![Skein](docs/screens/skein.png)<br>**Skein.** Seen from a craft that flies itself along the back of a great creature held down by wire snares. Cut the knots without striking it. | ![Thrashold](docs/screens/thrashold.png)<br>**Thrashold.** Five floors of flat-shaded halls, seen through the walker's eyes, with a metal band that follows the fight. |
| ![Hulldown](docs/screens/hulldown.png)<br>**Hulldown.** A tank seen from behind. One stick drives the hull, the other lays the gun. One mission so far: take the hill. | | |

The pictures above are frames of this repository's own build, with the computer playing.

The names are working titles. Some are ordinary words that other games also use; these
games have nothing to do with any other game of the same name.

## How it was made

One person and two AIs, over the Christmas holiday, for an arcade cabinet at home.

- **The ask.** Leon Clayton owns the cabinet. He asked for ten new games in ten different
  kinds of play, then for a game with a metal band, then for an engine that used the
  graphics chip, and so on. He played each one on the cabinet and said what was wrong.
- **Design and code.** Claude (Anthropic's Claude Code) proposed the games and wrote all
  of it in C: the kit, the second engine, the eighteen games, the synthesisers and songs,
  the test hosts and the tools. There is no game engine and no third-party library in a
  core. The files from elsewhere are listed in `LICENSE-ASSETS.md`.
- **Art.** The eleven kit games and five of the chip games (Nightshoal, Emberdeep,
  Gloamwing, Wirefell, Skein) have no art files: what you see is light and lines
  written by code. Thrashold's figures and Hulldown's tank, land, buildings and smoke
  were generated with ChatGPT. The sheets are in each game's `art/raw` as they came
  back, the prompts are in `art/prompts.txt`, and `art/cut.py` only finds, cuts and packs
  what is on the sheets.
- **Sound.** Everything is made in the core. No recording or sample is used. Blackout
  and Thrashold have a band (two guitars, bass, drums, lead) synthesised in C with songs
  written as note data in the source. The chip games otherwise use one voice, in the
  manner of early arcade boards that had no sound chip.
- **Testing.** Each game has a computer player. The kit games are run under the address
  and undefined-behaviour checkers with the computer playing and with random sticks, and
  their frame checksums are compared between the PC and the cabinet.

Each game is original work in its kind of play. None uses another game's name,
characters, levels, pictures or music.

## Building

Built and tested on Ubuntu 24.04 with GCC 13.3, GNU Make 4.3 and Python 3 with Pillow
(and NumPy for Hulldown's art). Linux only.

    cd software && make            # eleven cores in software/build, and a small test host
    cd gpu && make                 # seven cores in gpu/build, the timing tests and an off-screen host

The off-screen host for the chip games needs Mesa's EGL library (`libEGL.so.1`).

For the cabinet's processor pass `ARCH`:

    make ARCH="-mcpu=cortex-a7 -mfpu=neon-vfpv4"

## Trying one without a screen

    cd software
    K_MODE=0 python3 tools/sheet.py pendula out.png 300 900 2400      # three frames of the computer playing
    make check-pendula MODES="0 1"                                    # every mode under the checkers

    cd gpu
    make look-wirefell             # frames to gpu/build/look, the computer flying

## Playing

These are libretro cores, made for RetroArch 1.20.0 on the cabinet. A kit game is started
with its core and the small file the build writes beside it (`build/pendula.game`). A
chip game is started with its core and any file whose name ends as the game expects
(`.shoal`, `.deep`, `.dusk`, `.fell`, `.skein`, `.thrash`, `.hull`); it keeps its best
scores beside that file.

On a desktop PC the cores have been run only through the test hosts in this repository.
A desktop RetroArch should load them, but that has not been tried.

Each title screen says the controls in two lines. A game is played with one stick and a
few buttons a player; Hulldown and Handhold use both sticks.

## What the board taught

- `software/docs/KIT.md` is the guide to the kit, with the rules every game keeps and
  the cabinet's real frame budget (a game's own frame has about 8 ms of the 16.7, and a
  late frame is heard before it is seen).
- `gpu/docs/CHIP.md` is what the Mali-400 under the Lima driver held at 60 frames a
  second: how many lights, lines, faces and pictures, what costs it, and the traps.

## Licence

The code is under the MIT licence (`LICENSE`). The picture sheets and the pictures cut
from them are under CC BY-NC 4.0, and the files that come from elsewhere keep their own
licences (`LICENSE-ASSETS.md`).

## The cabinet and its other games

- [Cthulhu Arcade](https://github.com/leonclayton1970-tech/cthulhu-arcade), the open
  system the cabinet runs.
- [Dungeonheart](https://github.com/leonclayton1970-tech/dungeonheart), a twin-stick
  dungeon game for the same cabinet.
- [Cthulhu The Last Thought](https://github.com/leonclayton1970-tech/cthulhu-the-last-thought),
  a Neo Geo game for the same cabinet.

The kit in `software/kit` grew out of Wardlight, an earlier light-trail game for the
cabinet that is not in this repository.
