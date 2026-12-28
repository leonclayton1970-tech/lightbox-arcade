// Hourglass: the diggers, the creatures and the stage they are in.
#ifndef WORLD_H
#define WORLD_H
#include "hg.h"

#define BH 3                    // a digger or a creature fills a box of cells this far each way from its middle (7 x 7)
#define NCRE 8
#define NPROP 24
#define NPOP 6
#define NSTAGE 6
#define NLAP 2                  // the six dunes are played twice, the second time with quicker creatures and sand
#define FULL_ROW 12             // packed sand this high under a neck: the glass is full
#define PROP_HALF 6             // a prop's beam reaches this far each way
#define BREATH 210              // frames a digger lasts under water
typedef struct {
    int x, y, acc, dx, dy, mx, my;                  // cells; the part of a cell built up; facing; the way it last stepped
    int alive, human, ai, props, lives, breath, bury, safe, wait, falling, fell, wet;
    int a_mode, a_tgt, a_dir, a_t, a_pad, a_think, a_gx, a_det, a_det_t, a_lx, a_ly, a_still, a_rest;   // the computer's hands
} Digger;
typedef struct { int x, y, acc, dx, dy, alive, awake, wake_t, bury, drown, inside, falling, kind;
    int commit, cx, cy; } Crea;                     // going round rock: steps left of it, and the way it wanted to go
typedef struct { const char *name; int pour, nneck, neck[2], ncre, cs, co, wake0, wake_gap; } StageInfo;
typedef struct { s16 x0, x1, y, on; } Prop;
typedef struct { int x, y, t, col; char s[16]; } Pop;
typedef struct {
    int stage, lap, t, score, chain, chain_t, left, two, lazy, quiet;   // stage counts on through the second time round; lap is which time
    int full, room, room0, out, lost_t;               // the glass is full; rows left under the fullest neck, and at the start
    int hiss, rumble, wsound;
    Digger d[2]; Crea c[NCRE]; Prop prop[NPROP]; Pop pop[NPOP];
    const StageInfo *si;
} World;
extern World W;
extern const StageInfo STAGES[NSTAGE];

void stage_build(int n);                              // lay the dune out and put the creatures in it
void world_start(int stage, int two);                 // a stage begins: the dune, the creatures, the diggers dropped in
void world_frame(int live);                           // one frame of everything
void digger_drop(int k);
int headroom(void);
static inline int kind_at(int x, int y) { return (unsigned)x < GW && (unsigned)(y + 1) < GH + 2 ? KIND(cell[y * GW + x]) : ROCK; }
#endif
