# What the cabinet's graphics chip can do

Measured on the cabinet these games were made for, 25 to 27 December 2026, with the timing
tests in `spike/` and `games/facetest`, `games/halltest`, and with the games themselves.
Every figure is from that one board. Nothing here was measured on any other.

The board: Allwinner H3 (four Cortex-A7 cores), about 199 MB of memory, Mali-400 MP2
graphics under Mesa 25.0.7's Lima driver (OpenGL ES 2.0 only), RetroArch 1.20.0 drawing
with gl on kms at 1024 x 768, kernel 6.18. The chip's clock was at 576 MHz under load.
A frame has 16.67 ms. "On time" below means frames came every 16.67 ms with at most a few
late in 600.

## Budgets

| What is drawn | On time | Not on time |
|---|---|---|
| Soft lights with a two-pass glow at 1024 x 768 | 8,000 | 20,000 |
| Small points, no glow | 20,000 | not found |
| Full-screen blended layers | 4 | 8 (about 47 frames a second) |
| Plain lines | 8,000 | 12,000 |
| Lines with the engine's glow | 3,000 | 4,000 is on the edge |
| Lines with glow and an afterglow kept in the half-size glow | 2,000 | 3,000 unless the driver's tiling is left on |
| Lines with black faces that hide what is behind (glow and trail on) | about 1,150 lines and 1,150 faces | 1,745 lines and 1,870 faces |
| Flat-coloured faces | 2,000 (4,500 nearly) | 10,000 |
| Pictures standing in flat-shaded halls | 150 (57 in view) | not found |

A vector game should plan for 2,000 to 3,000 glowing lines a frame, which costs 3 to
4.5 ms of processor. The sums for the lines are cheap (about 0.2 ms a thousand); the
chip's fill is the limit.

## What costs the chip

- The cost is the dots filled times what each dot does. A dot that reads two pictures
  costs about as much as two dots. Halving the ground's triangles saved about 1 ms where
  drawing at 800 x 600 in place of 1024 x 768 saved about 3.5 ms. The size of a picture on
  its sheet made no difference.
- The engine's soft light (a half-size picture, four blur passes at quarter size and one
  blended pass over the whole screen) costs about 8 ms of the 16.7. Games of lines have
  the room for it. Games of filled faces and pictures do not: they set `E.no_glow` and
  place soft discs in the world with `e_halo3`.
- Changing program many times a frame is dear. Mixed and plain ground cells interleaved
  cost 1.4 ms more of processor than the same cells in two batches.
- Melting one ground into another costs 3 to 4 ms a frame however it is drawn. Hulldown's
  cutter bakes the in-between tiles into the art, so the land reads one picture a dot.
- A full 80-face tank close to the eye costs about a millisecond. Far tanks are drawn as
  17 faces.

## Traps

- Mipmaps smear under Lima, whether the chip makes them or the engine does, and the
  cut-out parts of a sheet go missing. The engine offers none; the cutter steps the
  ground tiles down itself.
- A core's pointers to the graphics functions must be hidden symbols. With names such as
  `glClear` left visible, RetroArch's loader binds them to its own and the core crashes
  at its first call.
- Write `gl_FragColor` once, as one whole vec4, and clear every target before drawing
  into it.
- RetroArch drops to its own menu when a core asks to close unless
  `load_dummy_on_core_shutdown` is off.
- `LIMA_DEBUG=notiling` saves about 2.4 ms a frame for a core that hands RetroArch a
  finished picture (the software games in `software/`), because RetroArch's upload of that
  picture costs 4.8 ms a frame with tiling and 2.5 ms without. The same switch makes
  frames late for a core that draws into a picture and reads it back in a later pass, so
  Wirefell and Skein are started without it.
- Sound sized by the clock (a late frame is given more sound) can feed on itself after a
  stall: the extra sound fills RetroArch's buffer, RetroArch waits, and the wait makes the
  next frame late. It is off in this engine.
- Brightest-of blending (`GL_EXT_blend_minmax`) works on the chip and is what keeps a
  still line from piling up to white under an afterglow. Cutting see-through dots away
  with `discard` works too.
- The board has about 199 MB of memory. A debugger does not fit.
