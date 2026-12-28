// Wirefell's sounds in the one-voice manner (engine/dac.c). No tune and no background but the craft's own rumble:
// every sound has a cause the player can see. The shot is heard several times a second, so it is short, low, round
// and quiet. Every figure is this game's own
// and a first guess, set by reading the pictures tools/dacsheet.py draws, since the builder cannot hear.
// Pitch of a wave step list entry p: round wave (0) 55,937 / p Hz; ringing wave (4) 27,969 / p Hz.
#ifndef WF_SOUNDS_H
#define WF_SOUNDS_H
#include "eng.h"
enum { S_SHOT, S_TICK, S_GATE, S_MISS, S_BREAK, S_HURT, S_DOWN, S_CRY, S_HARROW, S_SNAP, S_LOCK, S_PIECE, S_KEEPER, S_BEACON, S_START, S_JOIN, S_OVER, S_COUNT };
static const u8 PL_SHOT[] = { 176, 204, 236 };
static const u8 PL_TICK[] = { 96 };
static const u8 PL_GATE[] = { 74, 59 };
static const u8 PL_MISS[] = { 150, 190 };
static const u8 PL_DOWN[] = { 60, 68, 77, 87, 98, 111, 125, 141, 160, 181, 205, 232 };
static const u8 PL_CRY[] = { 28, 30, 33, 36, 40, 44, 49, 54, 60, 67, 75 };
static const u8 PL_HARROW[] = { 210, 210, 250 };
static const u8 PL_LOCK[] = { 54, 54, 43 };
static const u8 PL_PIECE[] = { 62, 49, 41 };
static const u8 PL_BEACON[] = { 84, 67, 56, 42, 33 };
static const u8 PL_START[] = { 76, 60, 50, 38 };
static const u8 PL_JOIN[] = { 104, 83, 69 };

static const EDac SND_SHOT[] = { { D_PAT, { 0, 3, 0, 1, 2, 255 }, PL_SHOT, 3 } };                         // the shot: a short round drop, low and quiet
static const EDac SND_TICK[] = { { D_PAT, { 0, 5, 0, 1, 2, 255 }, PL_TICK, 1 } };                         // a shot lands on something that takes more than one
static const EDac SND_GATE[] = { { D_PAT, { 4, 24, 0, 2, 1, 255 }, PL_GATE, 2 } };                        // through a gate: two ringing notes up, higher as the chain grows
static const EDac SND_MISS[] = { { D_PAT, { 0, 22, 0, 1, 2, 255 }, PL_MISS, 2 } };                        // the chain breaks: two low notes down
static const EDac SND_BREAK[] = { { D_CRACKLE, { 340, -18, 70, 230, 260 }, 0, 0 }, { D_SLIDE, { 100, 560, 220, 1, 3600, 230 }, 0, 0 } };      // something comes apart: a crackle that quickens, then a short roar
static const EDac SND_HURT[] = { { D_PULSE, { 360, 180, -12, -6, 1, 60, 2, -30 }, 0, 0 } };               // the craft is struck
static const EDac SND_DOWN[] = { { D_PAT, { 0, 10, 16, 2, 1, 255 }, PL_DOWN, 12 } };                      // a craft is lost: a long fall
static const EDac SND_CRY[] = { { D_PAT, { 0, 11, 0, 1, 2, 255 }, PL_CRY, 11 } };                         // a stoop starts its drop: a whistle falling
static const EDac SND_HARROW[] = { { D_PAT, { 0, 26, 0, 1, 2, 255 }, PL_HARROW, 3 } };                    // a harrow comes into sight: three low notes
static const EDac SND_SNAP[] = { { D_HISS, { 60, 16, 50, 170, 12 }, 0, 0 } };                             // its wire parts
static const EDac SND_LOCK[] = { { D_PAT, { 4, 38, 0, 2, 1, 255 }, PL_LOCK, 3 } };                        // the keeper takes aim: the moment to move
static const EDac SND_PIECE[] = { { D_PAT, { 4, 14, -2, 2, 1, 255 }, PL_PIECE, 3 } };                     // a piece of the keeper comes away
static const EDac SND_KEEPER[] = { { D_CRACKLE, { 60, 26, 800, 255, 500 }, 0, 0 }, { D_SLIDE, { 130, 700, 420, 1, 9000, 255 }, 0, 0 } };      // the keeper falls: a rattle that slows, then a long roar
static const EDac SND_BEACON[] = { { D_PAT, { 4, 60, 0, 3, 1, 255 }, PL_BEACON, 5 } };                    // the beacon lights: five bell notes climbing, three times over
static const EDac SND_START[] = { { D_PAT, { 4, 22, 0, 2, 1, 255 }, PL_START, 4 } };
static const EDac SND_JOIN[] = { { D_PAT, { 0, 18, 0, 2, 1, 255 }, PL_JOIN, 3 } };
static const EDac SND_OVER[] = { { D_SLIDE, { 140, 380, 500, 0, 9000, 170 }, 0, 0 } };                    // the flight is over: a roar that darkens
static const struct { const EDac *seq; int n, rank, loud; const char *name; } SOUND[S_COUNT] = {
    { SND_SHOT, 1, 1, 70, "shot" }, { SND_TICK, 1, 2, 110, "tick" }, { SND_GATE, 1, 3, 170, "gate" }, { SND_MISS, 1, 3, 150, "miss" }, { SND_BREAK, 2, 4, 200, "break" },
    { SND_HURT, 1, 6, 220, "hurt" }, { SND_DOWN, 1, 8, 235, "down" }, { SND_CRY, 1, 5, 190, "cry" }, { SND_HARROW, 1, 3, 160, "harrow" }, { SND_SNAP, 1, 4, 150, "snap" },
    { SND_LOCK, 1, 5, 180, "lock" }, { SND_PIECE, 1, 5, 210, "piece" }, { SND_KEEPER, 2, 7, 235, "keeper" }, { SND_BEACON, 1, 8, 235, "beacon" }, { SND_START, 1, 8, 230, "start" },
    { SND_JOIN, 1, 6, 200, "join" }, { SND_OVER, 1, 9, 220, "over" } };
#endif
