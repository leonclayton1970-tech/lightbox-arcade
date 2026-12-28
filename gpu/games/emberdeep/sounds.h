// Emberdeep's sounds in the one-voice manner (engine/dac.c). Every figure is this game's own and a first guess, set
// by reading the pictures tools/dacsheet.py draws, since the builder cannot hear. Rank: what the player must know
// (light going out, a nest out, the way opening) outranks rewards, which outrank the player's own shots and kills.
#ifndef ED_SOUNDS_H
#define ED_SOUNDS_H
#include "eng.h"
enum { S_LANCE, S_FAN, S_MAUL, S_ARC, S_KILL, S_HUSK, S_NESTHIT, S_TREASURE, S_BITE, S_FUEL, S_WICK, S_SNUFF, S_NEST_OUT, S_GATE, S_FLARE, S_START, S_OUT, S_COUNT };
static const u8 PL_LANCE[] = { 70, 84, 100 };
static const u8 PL_FAN[] = { 90, 104 };
static const u8 PL_MAUL[] = { 150, 180, 210 };
static const u8 PL_ARC[] = { 60, 50, 60 };
static const u8 PL_KILL[] = { 46, 36 };
static const u8 PL_HUSK[] = { 40, 48, 58, 70, 84, 100 };
static const u8 PL_NESTHIT[] = { 90 };
static const u8 PL_TREASURE[] = { 20, 15, 20, 15 };
static const u8 PL_FUEL[] = { 18, 14, 11, 9 };
static const u8 PL_SNUFF[] = { 220, 230, 240, 250 };
static const u8 PL_GATE[] = { 28, 21, 28, 21, 14, 14, 10, 10 };
// The four shots: calm. Each is a short, low,
// round note that falls a little, at well under half the loudness of anything else, since it is heard many times a second.
static const EDac SND_LANCE[] = { { D_PAT, { 0, 8, 0, 1, 2, 255 }, PL_LANCE, 3 } };
static const EDac SND_FAN[] = { { D_PAT, { 0, 10, 0, 1, 2, 255 }, PL_FAN, 2 } };
static const EDac SND_MAUL[] = { { D_PAT, { 0, 4, 0, 1, 2, 255 }, PL_MAUL, 3 } };
static const EDac SND_ARC[] = { { D_PAT, { 4, 6, 0, 1, 2, 255 }, PL_ARC, 3 } };
static const EDac SND_KILL[] = { { D_PAT, { 0, 20, 0, 1, 2, 150 }, PL_KILL, 2 } };
static const EDac SND_HUSK[] = { { D_PAT, { 2, 10, 4, 2, 2, 230 }, PL_HUSK, 6 } };
static const EDac SND_NESTHIT[] = { { D_PAT, { 1, 30, 0, 1, 2, 180 }, PL_NESTHIT, 1 } };
static const EDac SND_TREASURE[] = { { D_PAT, { 0, 30, 0, 1, 2, 200 }, PL_TREASURE, 4 } };
static const EDac SND_BITE[] = { { D_PULSE, { 200, 200, 30, 30, 1, 500, 0, 0 }, 0, 0 } };
static const EDac SND_FUEL[] = { { D_PAT, { 4, 60, 0, 2, 2, 240 }, PL_FUEL, 4 } };
static const EDac SND_WICK[] = { { D_PULSE, { 300, 150, -12, -6, 1, 60, 2, -30 }, 0, 0 } };
static const EDac SND_SNUFF[] = { { D_PAT, { 2, 8, 6, 3, 1, 255 }, PL_SNUFF, 4 } };
static const EDac SND_NEST_OUT[] = { { D_CRACKLE, { 500, -30, 40, 255, 400 }, 0, 0 }, { D_SLIDE, { 110, 700, 400, 1, 9000, 255 }, 0, 0 } };
static const EDac SND_GATE[] = { { D_PAT, { 4, 60, 0, 3, 2, 255 }, PL_GATE, 8 } };
static const EDac SND_FLARE[] = { { D_CRACKLE, { 900, -50, 40, 255, 500 }, 0, 0 }, { D_HISS, { 24, 14, 60, 255, 9 }, 0, 0 } };
static const EDac SND_START[] = { { D_PULSE, { 600, 600, -36, -36, 1, 90, 4, -70 }, 0, 0 } };
static const EDac SND_OUT[] = { { D_CRACKLE, { 30, 24, 1100, 255, 700 }, 0, 0 }, { D_SLIDE, { 140, 800, 600, 1, 9000, 255 }, 0, 0 } };
static const struct { const EDac *seq; int n, rank, loud; const char *name; } SOUND[S_COUNT] = {
    { SND_LANCE, 1, 1, 60, "lance" }, { SND_FAN, 1, 1, 60, "fan" }, { SND_MAUL, 1, 1, 85, "maul" }, { SND_ARC, 1, 1, 60, "arc" }, { SND_KILL, 1, 1, 85, "kill" },
    { SND_HUSK, 1, 2, 220, "husk" }, { SND_NESTHIT, 1, 2, 190, "nest-hit" }, { SND_TREASURE, 1, 3, 200, "treasure" }, { SND_BITE, 1, 4, 240, "bite" }, { SND_FUEL, 1, 4, 240, "fuel" },
    { SND_WICK, 1, 4, 230, "wick" }, { SND_SNUFF, 1, 5, 255, "snuff" }, { SND_NEST_OUT, 2, 6, 255, "nest-out" }, { SND_GATE, 1, 6, 255, "gate" }, { SND_FLARE, 2, 7, 255, "flare" },
    { SND_START, 1, 8, 240, "start" }, { SND_OUT, 2, 8, 255, "light-out" } };
#endif
