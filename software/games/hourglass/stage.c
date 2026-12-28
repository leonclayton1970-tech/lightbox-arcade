// Hourglass: the six stages. Each is a dune laid in strata, some rock, perhaps water held in it, and creatures
// asleep in the sand. Sand runs in at the necks at the top; a stage is lost when it has piled up to one.
#include "world.h"

const StageInfo STAGES[NSTAGE] = {       // name, frames a grain at each neck, necks, creatures, their speed in sand and in the open, first waking, gap
    { "FIRST SAND",   4, 1, { 120, 0 },   2, 40, 84, 240, 420 },
    { "THE CISTERN",  4, 1, { 64, 0 },    3, 48, 92, 200, 360 },
    { "LEDGES",       3, 1, { 120, 0 },   4, 56, 100, 180, 300 },
    { "THE WELL",     5, 2, { 52, 188 },  4, 64, 110, 150, 240 },
    { "RIBS",         4, 2, { 40, 200 },  5, 72, 120, 120, 200 },
    { "THE NARROWS",  3, 2, { 96, 150 },  6, 80, 130, 100, 160 },
};
static const s16 CPOS[NSTAGE][NCRE][2] = {
    { { 150, 128 }, { 70, 150 } },
    { { 60, 132 }, { 122, 156 }, { 196, 140 } },
    { { 64, 116 }, { 176, 136 }, { 120, 166 }, { 30, 160 } },
    { { 36, 142 }, { 204, 142 }, { 70, 104 }, { 176, 112 } },
    { { 40, 120 }, { 118, 150 }, { 200, 110 }, { 118, 104 }, { 204, 160 } },
    { { 120, 100 }, { 120, 150 }, { 40, 168 }, { 200, 168 }, { 100, 128 }, { 150, 166 } },
};
static void dune(int base, int a1, int f1, int a2, int f2) {      // sand under a rolling surface, in bands that wander
    for (int x = 1; x < GW - 1; x++) { int top = base + (k_sin(x * f1) * a1 >> 12) + (k_sin(x * f2 + 300) * a2 >> 12);
        for (int y = top; y < GH - 1; y++) { int band = (y + (k_sin(x * 7) * 5 >> 12) + (k_sin(x * 3 + y * 5) >> 10) + 40) / 5; sim_put(x, y, MK(SAND, (band * 5 + (band >> 2)) & 3)); } }
}
static void rect(int x0, int y0, int x1, int y1, int c) { for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) sim_put(x, y, c); }
static void blob(int cx, int cy, int rx, int ry, int c) {
    for (int y = -ry; y <= ry; y++) for (int x = -rx; x <= rx; x++) if (x * x * ry * ry + y * y * rx * rx <= rx * rx * ry * ry) sim_put(cx + x, cy + y, c);
}
void stage_build(int n) {
    sim_clear();
    switch (n) {
    case 0: dune(62, 5, 9, 2, 23); blob(52, 112, 13, 5, ROCK); blob(196, 96, 11, 5, ROCK); blob(118, 168, 16, 4, ROCK); break;
    case 1: dune(64, 6, 7, 2, 19);
        rect(140, 78, 143, 104, ROCK); rect(210, 78, 213, 104, ROCK); rect(140, 101, 168, 104, ROCK); rect(184, 101, 213, 104, ROCK);   // a rock cistern with a plug of sand in its floor
        rect(144, 82, 209, 100, WATER); blob(40, 124, 10, 4, ROCK); break;
    case 2: dune(60, 4, 11, 3, 29);
        rect(28, 102, 100, 105, ROCK); rect(140, 122, 212, 125, ROCK); rect(84, 152, 156, 155, ROCK);                       // creatures under ledges: a fall from above cannot reach them there
        rect(150, 84, 200, 92, WATER); break;
    case 3: dune(64, 5, 8, 3, 17);
        rect(108, 52, 111, 128, ROCK); rect(128, 52, 131, 128, ROCK); rect(112, 56, 127, 120, WATER); rect(112, 121, 127, 128, MK(SAND, 1));   // a well of rock, stopped with sand
        blob(60, 126, 14, 4, ROCK); blob(180, 130, 14, 4, ROCK); break;
    case 4: dune(62, 6, 6, 2, 31);
        rect(78, 74, 81, 150, ROCK); rect(156, 96, 159, 177, ROCK); rect(96, 80, 140, 90, WATER); rect(176, 126, 226, 134, WATER); blob(30, 146, 10, 4, ROCK); break;
    default: dune(62, 5, 10, 3, 21);
        blob(46, 118, 30, 14, ROCK); blob(196, 124, 28, 16, ROCK); rect(96, 82, 146, 85, ROCK); rect(96, 136, 150, 139, ROCK);
        rect(100, 70, 142, 80, WATER); rect(20, 142, 70, 150, WATER); break;
    }
    const StageInfo *s = &STAGES[n]; memset(W.c, 0, sizeof W.c);
    for (int i = 0; i < s->ncre; i++) { Crea *c = &W.c[i]; c->x = CPOS[n][i][0]; c->y = CPOS[n][i][1]; c->alive = 1; c->wake_t = (s->wake0 + i * s->wake_gap) >> W.lap; c->kind = i & 1; }
    sim_wake_all(); pic_all();
}
