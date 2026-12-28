# Licence for the pictures, and what comes from elsewhere

Copyright (c) 2026 Leon Clayton.

The picture sheets in `gpu/games/thrashold/art/raw` and `gpu/games/hulldown/art/raw`, the
files cut from them (`art.h`, and the `art.bin` the build makes) and the pictures in
`docs/screens` are licensed under the Creative Commons Attribution-NonCommercial 4.0
International licence (CC BY-NC 4.0). The full text is at
https://creativecommons.org/licenses/by-nc/4.0/legalcode

In short: you may copy, share and adapt this material for non-commercial purposes, as
long as you give credit and link to the licence. You may not sell it or anything built
from it. For anything commercial, ask first.

The source code, the songs and the sounds written in it are under the MIT licence, see
`LICENSE`.

## From elsewhere

- `libretro.h` (three copies, one beside each thing that is built against it) is the
  libretro API header, copyright The RetroArch team, under the MIT licence printed at its
  top.
- `software/art/fonts/Megrim.ttf` is the Megrim typeface, copyright Daniel Johnson, under
  the SIL Open Font License 1.1 in `OFL-Megrim.txt` beside it. `gpu/engine/font.h` and the
  `font.h` the software build makes are its letters drawn at the sizes the games use.
- `gl.h` (two copies) writes out by hand the few OpenGL ES 2.0 names the engine uses.
  The values and signatures are those of the Khronos header at
  https://registry.khronos.org/OpenGL/api/GLES2/gl2.h
