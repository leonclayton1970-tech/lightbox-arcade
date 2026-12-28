// Nightshoal's sounds in the one-voice manner (engine/dac.c). Every figure here is this game's own, set by reading
// the pictures tools/dacsheet.py draws of them, since the builder cannot hear. Rank: what the player must know
// (a little one in danger, the ship lost) outranks rewards (kills), which outrank the player's own gun.
#ifndef NS_SOUNDS_H
#define NS_SOUNDS_H
#include "eng.h"
enum { S_SHOT, S_BOLT, S_APPEAR, S_KILL_TAKER, S_KILL_HUNTER, S_KILL_POD, S_KILL_DART, S_DROP, S_LAND, S_TAKEN, S_CAUGHT, S_HOME, S_LOST, S_TIDE, S_PULSE, S_START, S_SHIP, S_COUNT };
static const u8 PL_BOLT[] = { 40, 44, 48, 54, 60, 68, 78, 90 };
static const u8 PL_HUNT[] = { 24, 26, 30, 36, 44, 54, 66, 80, 96 };
static const u8 PL_DROP[] = { 20, 22, 24, 27, 30, 34, 38 };
static const u8 PL_LAND[] = { 12, 12 };
static const u8 PL_TAKEN[] = { 28, 28, 38, 38 };
static const u8 PL_HOME[] = { 14, 11, 9, 7 };
static const u8 PL_LOST[] = { 30, 32, 34, 37, 40, 44, 48, 53, 58, 64, 71, 79, 88, 98, 110, 124 };
static const u8 PL_TIDE[] = { 20, 16, 13, 10, 13, 10, 8, 6 };
static const EDac SND_SHOT[] = { { D_PULSE, { 60, 120, 52, 102, 1, 600, 0, 0 }, 0, 0 } };
static const EDac SND_BOLT[] = { { D_PAT, { 3, 12, 0, 1, 2, 200 }, PL_BOLT, 8 } };
static const EDac SND_APPEAR[] = { { D_CRACKLE, { 900, -40, 100, 255, 400 }, 0, 0 } };
static const EDac SND_KILL_TAKER[] = { { D_CRACKLE, { 400, -22, 60, 255, 300 }, 0, 0 }, { D_SLIDE, { 90, 640, 260, 1, 4500, 255 }, 0, 0 } };
static const EDac SND_KILL_HUNTER[] = { { D_PAT, { 1, 24, 6, 4, 2, 255 }, PL_HUNT, 9 } };
static const EDac SND_KILL_POD[] = { { D_PULSE, { 300, 300, -40, -40, 1, 60, 6, -20 }, 0, 0 } };
static const EDac SND_KILL_DART[] = { { D_HISS, { 40, 6, 40, 230, 9 }, 0, 0 } };
static const EDac SND_DROP[] = { { D_PAT, { 0, 20, 0, 1, 2, 220 }, PL_DROP, 7 } };
static const EDac SND_LAND[] = { { D_PAT, { 4, 90, 0, 3, 1, 200 }, PL_LAND, 2 } };
static const EDac SND_TAKEN[] = { { D_PAT, { 0, 60, 0, 5, 3, 255 }, PL_TAKEN, 4 } };
static const EDac SND_CAUGHT[] = { { D_PULSE, { 400, 200, -16, -8, 1, 50, 1, -40 }, 0, 0 } };
static const EDac SND_HOME[] = { { D_PAT, { 4, 120, 0, 5, 3, 255 }, PL_HOME, 4 } };
static const EDac SND_LOST[] = { { D_PAT, { 2, 24, 8, 3, 2, 255 }, PL_LOST, 16 } };
static const EDac SND_TIDE[] = { { D_PAT, { 4, 70, 0, 3, 2, 255 }, PL_TIDE, 8 } };
static const EDac SND_PULSE[] = { { D_CRACKLE, { 700, -40, 30, 255, 500 }, 0, 0 }, { D_HISS, { 30, 10, 120, 255, 6 }, 0, 0 } };
static const EDac SND_START[] = { { D_PULSE, { 500, 500, -32, -32, 1, 80, 5, -60 }, 0, 0 } };
static const EDac SND_SHIP[] = { { D_CRACKLE, { 40, 30, 900, 255, 600 }, 0, 0 }, { D_SLIDE, { 120, 768, 500, 1, 11000, 255 }, 0, 0 } };
static const struct { const EDac *seq; int n, rank, loud; const char *name; } SOUND[S_COUNT] = {
    { SND_SHOT, 1, 1, 150, "shot" }, { SND_BOLT, 1, 1, 170, "bolt" }, { SND_APPEAR, 1, 2, 150, "appear" }, { SND_KILL_TAKER, 2, 3, 230, "kill-taker" }, { SND_KILL_HUNTER, 1, 3, 230, "kill-hunter" },
    { SND_KILL_POD, 1, 3, 230, "kill-pod" }, { SND_KILL_DART, 1, 3, 230, "kill-dart" }, { SND_DROP, 1, 4, 200, "drop" }, { SND_LAND, 1, 4, 200, "land" }, { SND_TAKEN, 1, 5, 255, "taken" },
    { SND_CAUGHT, 1, 5, 230, "caught" }, { SND_HOME, 1, 6, 255, "home" }, { SND_LOST, 1, 6, 255, "lost" }, { SND_TIDE, 1, 6, 255, "tide" }, { SND_PULSE, 2, 7, 255, "pulse" }, { SND_START, 1, 8, 240, "start" }, { SND_SHIP, 2, 8, 255, "ship-lost" } };
#endif
