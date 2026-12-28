// Gloamwing's sounds in the one-voice manner (engine/dac.c). No tune and no background: every sound here has a cause
// the player can see. The two heard many times a second
// (the flock harrying a hunter, birds settling in the reeds) are short, low, round and quiet.
// Every figure is this game's own and a first guess, set by reading the pictures
// tools/dacsheet.py draws, since the builder cannot hear.
// Pitch of a wave step list entry p: round wave (0) 55,937 / p Hz; ringing wave (4) 27,969 / p Hz.
#ifndef GW_SOUNDS_H
#define GW_SOUNDS_H
#include "eng.h"
enum { S_JOIN, S_MOB, S_SETTLE, S_PECK, S_GALE, S_SCATTER, S_CRY, S_OWL, S_LOCK, S_STOOP, S_TAKEN, S_DRIVEN, S_SUNSET, S_START, S_NIGHT, S_OVER, S_COUNT };
static const u8 PL_JOIN[] = { 110, 88, 70 };
static const u8 PL_MOB[] = { 125 };
static const u8 PL_SETTLE[] = { 165, 140 };
static const u8 PL_PECK[] = { 200, 240 };
static const u8 PL_CRY[] = { 34, 31, 29, 31, 35, 40 };
static const u8 PL_HOOT1[] = { 230 };
static const u8 PL_HOOT2[] = { 255 };       // (the list holds bytes, so 255 is the lowest note a list can name)
static const u8 PL_LOCK[] = { 48, 48, 38 };
static const u8 PL_STOOP[] = { 36, 40, 44, 49, 54, 60, 66, 73, 81, 90, 100, 111, 123, 137 };
static const u8 PL_THUMP[] = { 180, 215, 255 };
static const u8 PL_DRIVEN[] = { 56, 44, 37, 28 };
static const u8 PL_SUNSET[] = { 40, 53 };
static const u8 PL_START[] = { 70, 56, 47, 35 };
static const u8 PL_NIGHT[] = { 35, 47, 56, 70 };
static const u8 PL_OVER[] = { 80, 90, 101, 113, 127, 143, 160, 180, 202, 227, 255 };

static const EDac SND_JOIN[] = { { D_PAT, { 0, 18, 0, 2, 1, 255 }, PL_JOIN, 3 } };                       // strays joining: three soft rising notes and their echo
static const EDac SND_MOB[] = { { D_PAT, { 0, 5, 0, 1, 2, 255 }, PL_MOB, 1 } };                          // the flock harrying a hunter: one low tick
static const EDac SND_SETTLE[] = { { D_PAT, { 0, 3, 0, 1, 2, 255 }, PL_SETTLE, 2 } };                    // birds dropping into the reeds: a tiny rising chirp
static const EDac SND_PECK[] = { { D_PAT, { 0, 4, 0, 1, 2, 255 }, PL_PECK, 2 } };                        // the owl takes a bird: one soft low knock, never the rattle (it can come several times a second)
static const EDac SND_GALE[] = { { D_SLIDE, { 120, 420, 600, 0, 8000, 150 }, 0, 0 } };                   // the gale arriving: a soft roar that darkens
static const EDac SND_SCATTER[] = { { D_HISS, { 90, 20, 60, 150, 14 }, 0, 0 } };                         // the flock bursting apart: a short dark rush of wings (late on it is heard every couple of seconds, so it is kept low and soft)
static const EDac SND_CRY[] = { { D_PAT, { 0, 18, 0, 1, 2, 255 }, PL_CRY, 6 }, { D_REST, { 45 }, 0, 0 }, { D_PAT, { 0, 18, 0, 1, 2, 255 }, PL_CRY, 6 }, { D_REST, { 45 }, 0, 0 }, { D_PAT, { 0, 18, 0, 1, 2, 255 }, PL_CRY, 6 } };      // the falcon takes aim: three high calls
static const EDac SND_OWL[] = { { D_PAT, { 0, 36, 0, 1, 2, 255 }, PL_HOOT1, 1 }, { D_REST, { 90 }, 0, 0 }, { D_PAT, { 0, 50, 0, 1, 2, 255 }, PL_HOOT2, 1 } };       // the owl: two low notes
static const EDac SND_LOCK[] = { { D_PAT, { 0, 40, 0, 2, 1, 255 }, PL_LOCK, 3 } };                       // the line sets: the moment to move. Long enough to be heard as a warning, over before the shortest wait ends
static const EDac SND_STOOP[] = { { D_PAT, { 0, 12, 0, 1, 2, 255 }, PL_STOOP, 14 } };                    // the dive: a whistle falling
static const EDac SND_TAKEN[] = { { D_PAT, { 0, 4, 0, 1, 2, 255 }, PL_THUMP, 3 }, { D_CRACKLE, { 120, 24, 700, 230, 300 }, 0, 0 } };      // birds taken: a thump and a rattle that slows
static const EDac SND_DRIVEN[] = { { D_PAT, { 4, 26, -2, 3, 1, 255 }, PL_DRIVEN, 4 } };                  // a hunter driven off: four ringing notes climbing, three times, each fainter and higher
static const EDac SND_SUNSET[] = { { D_PAT, { 4, 70, 0, 4, 1, 255 }, PL_SUNSET, 2 } };                   // sunset: two bell notes, falling, four times over
static const EDac SND_START[] = { { D_PAT, { 4, 22, 0, 2, 1, 255 }, PL_START, 4 } };
static const EDac SND_NIGHT[] = { { D_PAT, { 4, 40, 2, 2, 1, 255 }, PL_NIGHT, 4 } };                     // the flock is home: four notes coming down
static const EDac SND_OVER[] = { { D_PAT, { 0, 9, 20, 2, 1, 255 }, PL_OVER, 11 } };                      // too few came home: a long fall
static const struct { const EDac *seq; int n, rank, loud; const char *name; } SOUND[S_COUNT] = {
    { SND_JOIN, 1, 2, 110, "join" }, { SND_MOB, 1, 1, 80, "mob" }, { SND_SETTLE, 1, 1, 70, "settle" }, { SND_PECK, 1, 2, 110, "peck" }, { SND_GALE, 1, 1, 90, "gale" }, { SND_SCATTER, 1, 3, 130, "scatter" },
    { SND_CRY, 5, 4, 150, "cry" }, { SND_OWL, 3, 4, 170, "owl" }, { SND_LOCK, 1, 5, 170, "lock" }, { SND_STOOP, 1, 5, 190, "stoop" }, { SND_TAKEN, 2, 6, 190, "taken" },
    { SND_DRIVEN, 1, 7, 235, "driven-off" }, { SND_SUNSET, 1, 8, 180, "sunset" }, { SND_START, 1, 8, 230, "start" }, { SND_NIGHT, 1, 8, 220, "night" }, { SND_OVER, 1, 9, 235, "over" } };
#endif
