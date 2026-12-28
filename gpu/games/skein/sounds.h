// Skein's sounds in the one-voice manner (engine/dac.c). No tune and no background but the craft's own low hum:
// every sound has a cause the player can see. The cutter is heard several times a second, so it is short, low,
// round and quiet. Every figure is this
// game's own and a first guess, set by reading the pictures tools/dacsheet.py draws, since the builder cannot hear.
// Pitch of a wave step list entry p: round wave (0) 55,937 / p Hz; ringing wave (4) 27,969 / p Hz.
#ifndef SK_SOUNDS_H
#define SK_SOUNDS_H
#include "eng.h"
enum { S_CUT, S_TICK, S_STRIKE, S_KNOT, S_BURR, S_WIRE, S_ROUND, S_LOCK, S_BREAK, S_SKIN, S_SONG, S_TIRES, S_START, S_JOIN, S_OVER, S_COUNT };
static const u8 PL_CUT[] = { 184, 212, 244 };
static const u8 PL_TICK[] = { 100 };
static const u8 PL_STRIKE[] = { 236, 252 };
static const u8 PL_KNOT[] = { 68, 54 };
static const u8 PL_ROUND[] = { 72, 96 };
static const u8 PL_LOCK[] = { 56, 56, 45 };
static const u8 PL_SONG[] = { 168, 150, 126, 112, 84 };
static const u8 PL_BELL[] = { 88, 70, 59, 44 };
static const u8 PL_TIRES[] = { 118, 140, 166, 197, 234 };
static const u8 PL_START[] = { 80, 64, 53, 40 };
static const u8 PL_JOIN[] = { 108, 86, 72 };

static const EDac SND_CUT[] = { { D_PAT, { 0, 3, 0, 1, 2, 255 }, PL_CUT, 3 } };                           // the cutter: a short round drop, low and quiet
static const EDac SND_TICK[] = { { D_PAT, { 0, 5, 0, 1, 2, 255 }, PL_TICK, 1 } };                         // a cut lands on something that takes more than one
static const EDac SND_STRIKE[] = { { D_PAT, { 0, 14, 0, 1, 2, 255 }, PL_STRIKE, 2 } };                    // the cutter strikes the creature: two soft low notes, falling
static const EDac SND_KNOT[] = { { D_PAT, { 4, 22, 0, 2, 1, 255 }, PL_KNOT, 2 } };                        // a knot parts: two ringing notes up, higher for each knot on the same wire
static const EDac SND_BURR[] = { { D_CRACKLE, { 300, -16, 60, 210, 200 }, 0, 0 } };                       // a burr shot down
static const EDac SND_WIRE[] = { { D_HISS, { 50, 14, 44, 160, 11 }, 0, 0 } };                             // a wire comes away
static const EDac SND_ROUND[] = { { D_PAT, { 4, 40, 0, 1, 1, 255 }, PL_ROUND, 2 } };                      // the end of a pass: round again
static const EDac SND_LOCK[] = { { D_PAT, { 4, 36, 0, 2, 1, 255 }, PL_LOCK, 3 } };                        // a hook sets itself to dive: the moment to cut it or lean away
static const EDac SND_BREAK[] = { { D_CRACKLE, { 340, -18, 70, 230, 260 }, 0, 0 }, { D_SLIDE, { 100, 540, 230, 1, 3400, 230 }, 0, 0 } };      // a machine comes apart
static const EDac SND_SKIN[] = { { D_PULSE, { 380, 190, -12, -6, 1, 64, 2, -28 }, 0, 0 } };               // the craft loses a skin
static const EDac SND_SONG[] = { { D_PAT, { 0, 90, 0, 1, 2, 255 }, PL_SONG, 5 }, { D_PAT, { 4, 60, 0, 3, 1, 255 }, PL_BELL, 4 } };      // it goes free: five long round notes rising, its own voice, then bells
static const EDac SND_TIRES[] = { { D_PAT, { 0, 54, 0, 1, 2, 255 }, PL_TIRES, 5 } };                      // it tires and sinks: five notes falling
static const EDac SND_START[] = { { D_PAT, { 4, 22, 0, 2, 1, 255 }, PL_START, 4 } };
static const EDac SND_JOIN[] = { { D_PAT, { 0, 18, 0, 2, 1, 255 }, PL_JOIN, 3 } };
static const EDac SND_OVER[] = { { D_SLIDE, { 140, 380, 500, 0, 9000, 170 }, 0, 0 } };                    // the flight is over: a roar that darkens
static const struct { const EDac *seq; int n, rank, loud; const char *name; } SOUND[S_COUNT] = {
    { SND_CUT, 1, 1, 60, "cut" }, { SND_TICK, 1, 2, 110, "tick" }, { SND_STRIKE, 1, 2, 95, "strike" }, { SND_KNOT, 1, 3, 170, "knot" }, { SND_BURR, 1, 3, 150, "burr" },
    { SND_WIRE, 1, 4, 150, "wire" }, { SND_ROUND, 1, 4, 160, "round" }, { SND_LOCK, 1, 5, 180, "lock" }, { SND_BREAK, 2, 5, 200, "break" }, { SND_SKIN, 1, 7, 220, "skin" },
    { SND_SONG, 2, 8, 220, "song" }, { SND_TIRES, 1, 8, 200, "tires" }, { SND_START, 1, 8, 230, "start" }, { SND_JOIN, 1, 6, 200, "join" }, { SND_OVER, 1, 9, 220, "over" } };
#endif
