# Building a game on the kit

Games for a home arcade cabinet (Allwinner H3, four Cortex-A7 cores, about 199 MB of memory, RetroArch, a 4:3 screen,
two players with one stick and six buttons each). Every game is a libretro core built from `kit/` plus one folder
under `games/`. The kit is Wardlight's light engine with the game taken out. `kit/kit.h` is the reference for every
call; `games/pendula/game.c` is the worked example; `games/kittest/game.c` shows the parts Pendula does not use.

## What a game is

One file, `games/<name>/game.c`, that defines `const KitGame kit_game` (name, file ending "game", and the callbacks).
Each frame the kit calls, in this order:

1. `frame()` the rules, one sixtieth of a second. Read `K.pad[k]`, `K.hit[k]` (newly pressed), call `k_snd`, `k_say`,
   `k_spark`, `k_boom`. Whole numbers only.
2. `lights()` write this frame's soft light: `k_blob`, `k_cell`, `k_hrow`, `k_line`, `k_rope`, `k_ring`, `k_emit`,
   `k_glow_text`. Everything written here glows. Places are screen pixels, 0 to 959 across and 0 to 719 down.
3. `sharp()` the crisp details and the words, drawn on the finished picture: `k_dot`, `k_flare`, `k_seg`, `k_core`,
   `k_circle`, `k_pip`, `k_px`, `k_text*`.

The kit draws sparks, rings, the banner (`k_say`) and the frame-time read-out itself.

## The look

Dark ground, few colours, everything made of light. Six colours: violet and green are the two players (player one
violet, player two green, always), amber and red warn or hurt, bone is neutral, blue is water and calm. A thing that
matters gets a soft light (lights) and a sharp heart (sharp); that pair is what makes it look lit and not drawn.
Floor settings in `K`: `base` (the floor's own colour), `grid` (floor lines, 0 for none), `smear` (light running down
the screen as a wet reflection), `persist` (light that fades slowly, like an old radar tube), `k_static_begin/end`
(light that stays, for walls that never move, drawn once), `k_net_on` (a floor grid on springs that a blast pushes),
`K.shake`, `K.view_x/y` (fine scroll). `k_plane` gives the light planes themselves, for a game that fills cells
wholesale (sand, water, fog).

Calm beats busy. One thing happens at a time; an effect is there because it tells the player something.

## Rules every game keeps

- Whole numbers in the rules, positions as pixels times 256. No floating point outside sound. The PC and the cabinet
  must play the same game frame for frame (`g_sum` is compared).
- Never two random draws in one expression or one call's arguments: `f(k_rr(..), k_rr(..))` is evaluated in a
  different order on x86 and ARM. One draw a statement. `k_rnd`/`k_rr` for the rules, `k_vrnd`/`k_vrr` for things
  only looked at.
- No shifting negative numbers left (`x * 256`, not `x << 8`); multiply through `s64` where a product can pass two
  thousand million. The checkers catch both.
- A title screen from `k_menu_frame`/`k_menu_lights`/`k_menu_sharp`, with the game playing itself behind it, a hint a
  mode, and two lines that say the controls in plain words. Someone who has read only those lines must be able to play.
- The mechanic explains itself in play: show where the rope will go, what the shell will do, which hold will crumble.
- One player and two players. In a two-player mode the computer takes any side nobody has touched, and a button
  press takes it over ("COMPUTER. TOUCH TO RIDE."). The computer's skill is a dial (Pendula's `G.lazy`), slower when
  it is well ahead.
- Start held for a second and a half returns to the title (`k_held_start`). The coin button is the kit's (frame time).
- Best scores and the like go in a save block (`KitGame.save`); `k_save()` writes it. Nothing is saved in a demo.
- `demo(mode, arg)` starts each mode with the computer on every stick, for tests and pictures (`K_MODE`, `K_ARG`).
- Sound: `k_snd` for events, `k_hum` for a continuous voice, `k_music` with a `KTune` a mode. Keep it sparse.
  A game that needs its own instruments sets `k_snd_game` to a function that adds stereo floats into the kit's mix before
  the limiter (Blackout's band, `games/blackout/synth.c`). It runs on the sound thread, so it reads only what `frame()`
  posted for it and never touches the rules; its time shows as `sound` in the frame log and counts on the cabinet.
- Words on screen: capitals, digits and `. : , ' - ! ? + /` only (that is all the typeface has). Short, plain, UK
  spelling. No dashes used as punctuation.
- Original work only: the kind of play, never another game's name, characters, look, levels or music.
- Comments in plain words, in the style of Pendula's.

## Speed

The cabinet has 16.7 ms a frame, but the game does not get all of it. Measured on 24 Dec 2026 from 512 ten-second
windows of real play in the games' own logs (`/home/arcade/roms/GAME/GAME.game.log` on the cabinet): RetroArch takes
about 8 ms of every frame after the core returns (6.8 to 9.2 in the windows that ran slow) to put the picture on the
screen and hand over the sound. So a game's own frame has about 8.7 ms. Averaging 8 ms or less, frames come every
16.67 ms with under one late frame in 600; from 8 to 10 ms some are late; at 10 ms and over every window runs slow,
by 4 to 10%. A slow frame is not seen, but it is heard: each frame carries exactly 735 samples, so a game running 4%
slow feeds the sound card 4% too little and RetroArch's 96 ms buffer empties every two or three seconds (its rate
control only bends the rate by 0.5%, `audio_rate_control_delta` in
https://github.com/libretro/RetroArch/blob/master/retroarch.cfg). Real play is not the same as a run on the cabinet with no screen (`build/lrbench`): Blackout ran 1.2 ms a frame
slower in play, Pendula 1.3 slower, Hourglass and Pilot Light a little faster (a person's game is not the computer's). **Pass mark: 7 ms a frame or less with no screen on the cabinet, in the busiest
mode, and after a person has played it the log's "frames every" figure must read 16.67 to 16.70.**
Two things in the kit guard against it since 24 Dec 2026. Words are kept ready: `k_text` lists a line's lit pixels
the first time it is drawn and walks only that list afterwards (same picture to the pixel; a start menu's letters cost
about 2 ms a frame before; part of what is left is the picture not fitting the cache, so it asks for rows ahead). And the sound can follow the clock: with the word `elastic` in the game file
(`/home/arcade/roms/GAME/GAME.game`), a frame that comes late is given that much more sound, so the card is never left
short; the log line then ends "sound topped up N times". It is off unless the game file says so, and a frame on time
is 735 samples either way. `K_IV=18.5 K_ELASTIC=1` pretends every frame is late, to test it on the PC.
The kit's own passes take about 5 ms there whatever the game does (wide glow 1.5,
full-size pass 3.1 to 3.6, sound 0.5 on a spare core), which leaves a game about 3 ms for all it adds. The floor net
(`k_net_on`) alone costs 1.3 ms at a spacing of 80 and 2.0 ms at 40. What a game adds is `frame`, `lights` and `sharp`. This PC is roughly
twenty times faster than the cabinet, so on the PC a game's rules + writing lights + sharp details should total
under about 0.25 ms (read `K_LOG`). Memory is the slow part on the cabinet (about 450 MB a second copied): touch as
few bytes a frame as you can, and never loop over every pixel of the screen. Per texel work over the whole 488 x 368
plane is affordable once a frame if it is simple; per pixel work is not.

## Building and testing

    make pendula                         # build/pendula_libretro.so, build/pendula.game, build/lrbench
    K_MODE=0 python3 tools/sheet.py pendula out.png 300 900 2400    # pictures of those frames, the computer playing
    K_DEMO=1 K_MODE=1 K_NOTE=1 K_LOG=/dev/null build/lrbench build/pendula_libretro.so build/pendula.game 0 9000
    K_DEMO=1 K_MODE=0 K_LOG=t.log build/lrbench ... 0 3600 ; tail -1 t.log     # where the time goes
    make check-pendula MODES="0 1"       # every mode, the title and random sticks under ASan and UBSan

Test switches (environment): `K_DEMO=1` computer on the sticks and no save, `K_MODE=n K_ARG=n` start in a mode,
`K_SEED=n`, `K_FUZZ=1` random sticks, `K_TRACE=file` a checksum a frame, `K_SHOT=frame:file`, `K_LOG=file`,
`K_WAV=file` the sound as raw 16-bit stereo, `K_NOTE=1` the game's own `k_note()` lines, `K_THREADS=n`.
Look at the pictures. A rule that reads well in code can look like nothing on the screen.
