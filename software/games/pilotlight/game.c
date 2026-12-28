// Pilot Light: turn, burn and fall, in a cave that is dark. The engine flame is the only light.
// The stick turns the ship, button 1 burns, button 2 throws the tow line. The rock gives off no light of its own:
// a wall is seen only where a light reaches it. The flame throws its light in a cone behind the ship, so a burn
// shows you where you have been, and to see where you are going you must turn your tail to it and brake.
// Each cave has lamps hanging dark in it. Throw the line to one and it lights; tow it out through the cave mouth
// and its part of the cave, and the way to it, is lit for good. ONE SHIP is seven caves alone, each larger or tighter than the last
// and the same every time, with a best time a cave and a best time for all seven in one go. TWO SHIPS is the
// same caves flown together, each ship lighting the way for the other, sharing the lamps and the spare ships.
// The computer flies any ship nobody has touched, and slows its hands when it has brought out more lamps than the person beside it.
// Gravity is gentle on purpose: a fall alone never ends a ship, rock touched slowly only scrapes, and only a hard
// hit under power breaks it.
//
// The light effects, and where each idea came from (research_notes, Coded effects for the cabinet):
//   1. Light cast as rays on a grid (classic_effects 25c, the radial ray march through the collision plane, after
//      Red Blob Games' visibility notes). Every light is a fan of rays walked across the rock map until they meet
//      rock; the cell a ray ends in is lit, brighter the nearer it is. So light does not pass through rock or go
//      round a corner, and the flame's cone is a real cone. This is the game, not a decoration.
//   2. A slow phosphor (classic_effects 12 and 29; modern_game_effects on Scanner Sombre's lit points kept in a
//      fading buffer). What a light has touched fades over a few seconds, so the player keeps a memory of the
//      shape and flies into it. It is kept in the cave's own cells and not in the kit's picture (K.persist),
//      because the picture scrolls and a memory has to stay on the rock.
//   3. Flame sparks that are lights themselves, and dust that shows only inside light (modern_game_effects, the
//      cave flyer line: flame particles as the only light; classic_effects 18, drifting motes, kept under a
//      quarter of full brightness as the Geometry Wars note advises). The dust draws the cone in the air, so the
//      player can see what the flame can and cannot reach.
//
// The rules are whole numbers: places and speeds are pixels times 256. The light is only looked at: the rules
// never read it, and it draws on the kit's second dice.
#include "kit.h"

typedef signed char s8;
#define CS 32                   // a cell of the cave, pixels
#define MAXW 96                 // the largest cave, in cells
#define MAXH 64
#define FS (MAXW + 1)           // the field has a value at every cell corner
#define SOLW (MAXW * 4)         // the rock map is in 8-pixel tiles
#define NNODE 20
#define NEDGE 24
#define NLAMP 6
#define NCAVE 7
#define GRAV 6                  // pixels/256 a frame, a frame: gentle
#define THR 20                  // the engine
#define VMAX (6 << 8)
#define CRASH 1000              // into rock faster than this ends the ship; a fall alone tops out below it
#define TURN 14                 // of 1024 to a turn, a frame
#define HIT 116                 // the field value at which the hull touches: 6 pixels from the ship's middle
#define REACH 124               // how far the tow line can be thrown
#define ROPE 84                 // and how long it is once it holds
#define LAMP_W 88               // the lamp's share of the weight on the line, of 256
#define GATE 168                // a lamp carried above this line in the mouth is out
#define SKY 56                  // pixels of night shown above the ground
#define SPARES 3
#define P_BURN (P_COL1 | P_COL3)
#define P_TOW P_COL2

enum { ST_TITLE, ST_PLAY };
enum { M_SOLO, M_DUO };
enum { PH_INTRO, PH_LIVE, PH_CLEAR, PH_END };
enum { L_DARK, L_TOW, L_LOOSE, L_HOME };   // a lamp: hanging unlit, on a tow line, dropped, or towed out and burning at its place for good

// ---- the seven caves. Each is a few rooms (a place and a radius) joined by tunnels; the rock is everything else.
// Places are in steps of 16 pixels, radii in pixels. Room 0 is the mouth and room 1 the first room under it. The computer flies from room to room.
typedef struct { s16 x, y, r; } Node;
typedef struct { const char *name; u8 w, h, nn, ne, nl, rough; Node n[NNODE]; u8 e[NEDGE][2]; u8 lamp[NLAMP]; } Cave;
static const Cave CAVES[NCAVE] = {
    { "THE PORCH", 30, 23, 4, 3, 2, 7,
      { { 30, 7, 56 }, { 30, 20, 120 }, { 11, 33, 76 }, { 49, 31, 76 } },
      { { 0, 1 }, { 1, 2 }, { 1, 3 } }, { 2, 3 } },
    { "THE ELBOW", 44, 30, 7, 6, 3, 8,
      { { 14, 7, 56 }, { 14, 22, 90 }, { 34, 30, 66 }, { 52, 22, 90 }, { 72, 14, 70 }, { 62, 44, 80 }, { 26, 48, 70 } },
      { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 3, 5 }, { 2, 6 } }, { 4, 5, 6 } },
    { "THE STAIR", 36, 50, 8, 7, 3, 8,
      { { 36, 7, 54 }, { 36, 20, 90 }, { 14, 30, 62 }, { 16, 48, 84 }, { 40, 54, 58 }, { 58, 42, 80 }, { 54, 74, 66 }, { 30, 86, 90 } },
      { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 4, 6 }, { 6, 7 } }, { 3, 5, 7 } },
    { "THE THROAT", 60, 34, 11, 11, 4, 7,
      { { 60, 7, 52 }, { 60, 20, 80 }, { 40, 26, 50 }, { 22, 20, 74 }, { 18, 44, 50 }, { 34, 54, 80 }, { 80, 28, 50 }, { 100, 22, 74 }, { 98, 46, 50 }, { 78, 54, 84 }, { 56, 50, 48 } },
      { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 1, 6 }, { 6, 7 }, { 7, 8 }, { 8, 9 }, { 5, 10 }, { 10, 9 } }, { 3, 5, 7, 9 } },
    { "THE WELL", 40, 60, 9, 8, 4, 7,
      { { 40, 7, 50 }, { 40, 24, 70 }, { 40, 50, 46 }, { 40, 78, 80 }, { 16, 40, 60 }, { 64, 58, 60 }, { 14, 84, 64 }, { 40, 104, 50 }, { 62, 108, 70 } },
      { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 1, 4 }, { 2, 5 }, { 3, 6 }, { 3, 7 }, { 7, 8 } }, { 4, 5, 6, 8 } },
    { "THE WARREN", 80, 46, 16, 18, 5, 7,
      { { 80, 7, 50 }, { 80, 22, 76 }, { 56, 30, 48 }, { 34, 24, 66 }, { 14, 36, 60 }, { 36, 48, 50 }, { 20, 68, 66 }, { 58, 62, 70 }, { 82, 50, 50 }, { 104, 30, 48 },
        { 126, 24, 66 }, { 146, 40, 60 }, { 124, 52, 50 }, { 140, 74, 66 }, { 104, 68, 70 }, { 82, 78, 60 } },
      { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 3, 5 }, { 5, 6 }, { 5, 7 }, { 7, 8 }, { 8, 1 }, { 1, 9 }, { 9, 10 }, { 10, 11 }, { 10, 12 }, { 12, 13 }, { 12, 14 }, { 14, 8 }, { 7, 15 }, { 14, 15 } },
      { 4, 6, 11, 13, 15 } },
    { "THE DEEP", 90, 60, 20, 22, 6, 6,
      { { 90, 7, 48 }, { 90, 22, 70 }, { 66, 32, 46 }, { 44, 24, 60 }, { 20, 32, 56 }, { 40, 52, 46 }, { 16, 66, 58 }, { 60, 70, 60 }, { 36, 96, 60 }, { 88, 56, 46 },
        { 88, 88, 64 }, { 66, 104, 50 }, { 114, 34, 46 }, { 138, 26, 60 }, { 164, 38, 56 }, { 140, 56, 46 }, { 160, 78, 58 }, { 118, 74, 60 }, { 140, 102, 60 }, { 112, 102, 46 } },
      { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 3, 5 }, { 5, 6 }, { 5, 7 }, { 7, 8 }, { 1, 9 }, { 9, 10 }, { 7, 10 }, { 10, 11 }, { 1, 12 }, { 12, 13 }, { 13, 14 }, { 13, 15 }, { 15, 16 },
        { 15, 17 }, { 17, 10 }, { 17, 19 }, { 19, 18 }, { 16, 18 } },
      { 4, 6, 8, 14, 16, 18 } },
};

typedef struct { s32 x, y, vx, vy, fx, fy; int hx, hy, top, st, by, who, node; } Lamp;   // fx, fy: the last open air it was in; hx, hy: where it hangs; top: the roof above that; by: the ship towing it; who: the ship that brought it out
typedef struct {
    s32 x, y, vx, vy; int a, av, alive, burn, tow, wait, human, ai, pad, got, scrape, throw_t, tow_t;
    int at, goal, tx, ty, final, hover, ai_burn, ai_wait, patience, stuck_n, sx0, sy0, roam, lost;       // the computer's: the room it is in, the lamp it is after, where it is steering
} Ship;
static struct {
    int state, mode, phase, t, sel, start, title_n, lit_all, standin;
    const Cave *cv; int cave, W, H, WP, HP, mx, nx[NNODE], ny[NNODE], nr[NNODE], pd[NNODE][NNODE]; u8 hop[NNODE][NNODE];
    Lamp lamp[NLAMP]; int nl, lit; Ship s[2]; int ns;
    s32 camx, camy; int cex, cey, time, ships, lazy, new_best, run_t, whole;      // run_t: the time of the caves lit so far; whole: the run began at cave 1
} G;
static struct { s32 best[2][NCAVE], far[2], run[2]; } SV;   // kept beside the game file: the best time a cave (frames), the furthest cave reached and the best time for all seven, alone and together
static u8 FLD[FS * (MAXH + 1)], SOL[SOLW * MAXH * 4];        // how deep in rock each cell corner is (128 is the edge), and the rock as tiles
typedef struct { u8 n, x[2][2], y[2][2]; s8 ox, oy; } Cell;  // the rock's edge where it crosses a cell: up to two short lines, and which way is into the rock
static Cell CELL[MAXW * MAXH];
// the light. MEM is what each cell's rock has been shown by violet's flame, green's flame and the lamps, fading; PERM is what is lit for good.
static u8 MEM[3][MAXW * MAXH], PERM[MAXW * MAXH], PBLUE[MAXW * MAXH];
typedef struct { int x, y, a0, da, n, reach, bright, cone, col; u16 dep[48]; } Lite;      // a fan of n rays from a0, da apart; dep is how far each went
typedef struct { s32 x, y, vx, vy; int life, k; } Ember;
#define NEMB 56
#define NLITE 8
static struct { Lite lt[NLITE]; int nlt; Ember em[NEMB]; int en; struct { int x, y, reach, bright, ch; } fl[6]; int fn; s32 cx[NLAMP][3], cy[NLAMP][3], qx[NLAMP][3], qy[NLAMP][3]; int wake[NNODE], wn, wt; } V;      // wake: rooms waiting to be lit for good, the furthest first in the list
static const int PCOL[2] = { C_VIOLET, C_GREEN };
static const int WCOL[4] = { C_VIOLET, C_GREEN, C_BONE, C_BLUE };
static const KTune T_TITLE = { 60, { 38, 41, 36, 33 }, { 1, 0, 0, 1 }, 0x0001, 0x0101, 0x0000, 0x0000, { 0, 2, 4, 2, 1, 3, 2, 0 }, 256, 110 };
static const KTune T_SOLO = { 72, { 38, 34, 41, 36 }, { 1, 0, 0, 1 }, 0x0101, 0x1010, 0x0000, 0x0000, { 0, 2, 3, 2, 4, 2, 1, 2 }, 210, 110 };
static const KTune T_DUO = { 84, { 40, 36, 43, 38 }, { 1, 0, 0, 1 }, 0x0101, 0x1111, 0x0001, 0x0000, { 2, 0, 3, 2, 1, 4, 2, 0 }, 190, 120 };
static char hint0[80], hint1[80], hint2[96];
#define DUO_ROW (G.sel == 1 || G.sel == 2)                        // the pointer is on a row with two ships
static KMenu MENU = { 3, { "1 PLAYER", "1 PLAYER AND COMPUTER", "2 PLAYERS" }, { hint0, hint1, hint2 },
    "THE STICK TURNS THE SHIP. BUTTON 1 BURNS: THE FLAME IS YOUR ONLY LIGHT.", "BUTTON 2 THROWS THE TOW LINE. TOW EVERY LAMP OUT OF THE CAVE MOUTH.", 14 };

// ---- numbers
static u32 hsh(u32 a, u32 b) { u32 h = a * 2654435761u ^ b * 2246822519u; h ^= h >> 15; h *= 2654435761u; return h ^ h >> 13; }
static int adist(int x0, int y0, int x1, int y1) { int dx = x1 - x0, dy = y1 - y0; return k_sqrt((s64)dx * dx + (s64)dy * dy); }
static int SX(int wx) { return wx - G.cex; }
static int SY(int wy) { return wy - G.cey; }
static int pan_of(int wx) { return k_clamp((wx - G.cex) * 256 / SW, 0, 256); }
static int quiet(void) { return G.state == ST_TITLE; }
// how deep in rock a place is: under 128 is open air, over it is rock, and it changes by 2 a pixel near the edge
static int fld(int px, int py) {
    if (py < 0) py = 0;
    if (px < 0 || px >= G.WP || py >= G.HP) return 255;
    int fx = px & 31, fy = py & 31; const u8 *p = &FLD[(py >> 5) * FS + (px >> 5)];
    return ((p[0] * (32 - fx) + p[1] * fx) * (32 - fy) + (p[FS] * (32 - fx) + p[FS + 1] * fx) * fy) >> 10;
}
static int rock(int px, int py) { return px < 0 || py < 0 || px >= G.WP || py >= G.HP || SOL[(py >> 3) * SOLW + (px >> 3)]; }
// a ray from a place: how far it goes before rock, up to reach. The cell it ends in and the one before are left in ray_c.
static int ray_c[2];
static int ray(int x, int y, int ang, int reach) {
    int sx = k_cos(ang) / 2, sy = k_sin(ang) / 2, X = x * 256, Y = y * 256, n = reach >> 3, pc = -1;
    ray_c[0] = ray_c[1] = -1;
    for (int i = 1; i <= n; i++) {
        X += sx; Y += sy; int tx = X >> 11, ty = Y >> 11;
        if ((unsigned)tx >= (unsigned)(G.W * 4) || (unsigned)ty >= (unsigned)(G.H * 4)) return reach;       // out of the mouth, into the night
        int c = (ty >> 2) * MAXW + (tx >> 2);
        if (SOL[ty * SOLW + tx]) { ray_c[0] = c; ray_c[1] = pc; return i * 8; }
        pc = c;
    }
    return reach;
}
static int sees(int x0, int y0, int x1, int y1) { int d = adist(x0, y0, x1, y1); return d < 12 || ray(x0, y0, k_atan(y1 - y0, x1 - x0), d) >= d - 14; }
// is the straight line between two places open, with room to fly it? lim: how near rock it may pass (106 is 11 pixels, 84 is 22)
static int clear(int x0, int y0, int x1, int y1, int lim) {
    int dx = x1 - x0, dy = y1 - y0, n = (k_abs(dx) + k_abs(dy)) / 14 + 1;
    for (int i = 2; i < n; i++) if (fld(x0 + dx * i / n, y0 + dy * i / n) > lim) return 0;
    return 1;
}

// ---- light (only looked at)
static void put(int ch, int c, int b) { if (c >= 0 && b > MEM[ch][c]) MEM[ch][c] = (u8)(b > 255 ? 255 : b); }
static void lite_cast(Lite *L, int ch) {
    int half = L->n / 2, far = L->reach * 5 / 4;
    for (int i = 0; i < L->n; i++) {
        int j = k_vrr(-L->da / 2, L->da / 2), d = ray(L->x, L->y, L->a0 + i * L->da + j, L->reach); L->dep[i] = (u16)d;
        if (ray_c[0] < 0) continue;
        int w = L->cone ? 256 - k_abs(i - half) * 120 / half : 256, b = L->bright * w / 256 * (far - d) / far;
        put(ch, ray_c[0], b); put(ch, ray_c[1], b);
    }
}
// a light that stays: the mouth, and each lamp towed out
static void for_good(int x, int y, int reach, int blue) {
    for (int i = 0; i < 320; i++) {
        int d = ray(x, y, i * 16 / 5, reach), b = 70 + 185 * (reach - d) / reach;
        for (int j = 0; j < 2; j++) { int c = ray_c[j]; if (c < 0 || (PBLUE[c] && !blue)) continue; if (b > PERM[c]) { PERM[c] = (u8)b; PBLUE[c] = (u8)blue; } }      // the mouth keeps its own colour
    }
}
static void flash(int x, int y, int reach, int bright, int ch) { if (V.fn < 6) { V.fl[V.fn].x = x; V.fl[V.fn].y = y; V.fl[V.fn].reach = reach; V.fl[V.fn].bright = bright; V.fl[V.fn].ch = ch; V.fn++; } }

// ---- making a cave
static int tube_d(int px, int py, int ax, int ay, int ar, int bx, int by, int br) {      // how far a place is from the wall of a tunnel: negative inside
    int ex = bx - ax, ey = by - ay; s64 l2 = (s64)ex * ex + (s64)ey * ey, t = l2 ? ((s64)(px - ax) * ex + (s64)(py - ay) * ey) * 256 / l2 : 0;
    t = t < 0 ? 0 : t > 256 ? 256 : t;
    return adist(px, py, ax + (int)(ex * t / 256), ay + (int)(ey * t / 256)) - (ar + (int)((br - ar) * t / 256));
}
static void cell_build(int cx, int cy) {
    Cell *c = &CELL[cy * MAXW + cx]; const u8 *p = &FLD[cy * FS + cx]; int tl = p[0], tr = p[1], bl = p[FS], br = p[FS + 1];
    int k = (tl > 128) * 8 + (tr > 128) * 4 + (br > 128) * 2 + (bl > 128);
    // where the rock's edge crosses each side of the cell: top, right, bottom, left
    int ex[4] = { tr != tl ? (128 - tl) * CS / (tr - tl) : 0, CS, br != bl ? (128 - bl) * CS / (br - bl) : 0, 0 };
    int ey[4] = { 0, br != tr ? (128 - tr) * CS / (br - tr) : 0, CS, bl != tl ? (128 - tl) * CS / (bl - tl) : 0 };
    static const s8 TAB[16][4] = { { -1, -1, -1, -1 }, { 3, 2, -1, -1 }, { 2, 1, -1, -1 }, { 3, 1, -1, -1 }, { 0, 1, -1, -1 }, { 0, 1, 3, 2 }, { 0, 2, -1, -1 }, { 0, 3, -1, -1 },
        { 0, 3, -1, -1 }, { 0, 2, -1, -1 }, { 0, 3, 2, 1 }, { 0, 1, -1, -1 }, { 3, 1, -1, -1 }, { 2, 1, -1, -1 }, { 3, 2, -1, -1 }, { -1, -1, -1, -1 } };
    c->n = 0;
    for (int j = 0; j < 2; j++) { int a = TAB[k][j * 2], b = TAB[k][j * 2 + 1]; if (a < 0) break;
        c->x[j][0] = (u8)k_clamp(ex[a], 0, CS); c->y[j][0] = (u8)k_clamp(ey[a], 0, CS); c->x[j][1] = (u8)k_clamp(ex[b], 0, CS); c->y[j][1] = (u8)k_clamp(ey[b], 0, CS); c->n++; }
    int gx = tr + br - tl - bl, gy = bl + br - tl - tr, gl = k_sqrt((s64)gx * gx + (s64)gy * gy);
    c->ox = (s8)(gl ? gx * 6 / gl : 0); c->oy = (s8)(gl ? gy * 6 / gl : 0);
}
static void cave_build(int ci) {
    const Cave *cv = &CAVES[ci]; G.cv = cv; G.cave = ci; G.W = cv->w; G.H = cv->h; G.WP = G.W * CS; G.HP = G.H * CS;
    for (int i = 0; i < cv->nn; i++) { G.nx[i] = cv->n[i].x * 16; G.ny[i] = cv->n[i].y * 16; G.nr[i] = cv->n[i].r; }
    G.mx = G.nx[0];
    for (int cy = 0; cy <= G.H; cy++) for (int cx = 0; cx <= G.W; cx++) {
        int px = cx * CS, py = cy * CS, d = tube_d(px, py, G.mx, -200, G.nr[0], G.mx, G.ny[0], G.nr[0]);         // the mouth: a shaft up to the night
        for (int e = 0; e < cv->ne; e++) { int a = cv->e[e][0], b = cv->e[e][1], rr = (G.nr[a] > G.nr[b] ? G.nr[a] : G.nr[b]) + 90;
            if (px < (G.nx[a] < G.nx[b] ? G.nx[a] : G.nx[b]) - rr || px > (G.nx[a] > G.nx[b] ? G.nx[a] : G.nx[b]) + rr || py < (G.ny[a] < G.ny[b] ? G.ny[a] : G.ny[b]) - rr || py > (G.ny[a] > G.ny[b] ? G.ny[a] : G.ny[b]) + rr) continue;
            int t = tube_d(px, py, G.nx[a], G.ny[a], G.nr[a], G.nx[b], G.ny[b], G.nr[b]); if (t < d) d = t; }
        // the rock is rough: a little of its own dice at every corner, and a slow swell
        u32 h = hsh((u32)(cx + ci * 131), (u32)cy); int n = ((int)(h & 255) - 128) * cv->rough / 128; n += (k_sin(cx * 67 + ci * 200) + k_sin(cy * 89 + ci * 310)) * cv->rough / 8192;
        int f = 128 + (d + n) * 2; if (cx == 0 || cx == G.W || cy == G.H) f = 255;
        FLD[cy * FS + cx] = (u8)k_clamp(f, 0, 255);
    }
    memset(SOL, 1, sizeof SOL);
    for (int ty = 0; ty < G.H * 4; ty++) for (int tx = 0; tx < G.W * 4; tx++) SOL[ty * SOLW + tx] = fld(tx * 8 + 4, ty * 8 + 4) > 128;
    memset(CELL, 0, sizeof CELL);
    for (int cy = 0; cy < G.H; cy++) for (int cx = 0; cx < G.W; cx++) cell_build(cx, cy);
    // the way from every room to every other: how far, and which room comes next
    for (int i = 0; i < cv->nn; i++) for (int j = 0; j < cv->nn; j++) { G.pd[i][j] = i == j ? 0 : 1 << 24; G.hop[i][j] = (u8)j; }
    for (int e = 0; e < cv->ne; e++) { int a = cv->e[e][0], b = cv->e[e][1]; G.pd[a][b] = G.pd[b][a] = adist(G.nx[a], G.ny[a], G.nx[b], G.ny[b]); }
    for (int m = 0; m < cv->nn; m++) for (int i = 0; i < cv->nn; i++) for (int j = 0; j < cv->nn; j++) if (G.pd[i][m] + G.pd[m][j] < G.pd[i][j]) { G.pd[i][j] = G.pd[i][m] + G.pd[m][j]; G.hop[i][j] = G.hop[i][m]; }
}
static int near_node(int px, int py, int old) {       // the room a place is in: the nearest one it can fly straight to
    int best = old, bd = 1 << 30;
    for (int i = 0; i < G.cv->nn; i++) { int d = adist(px, py, G.nx[i], G.ny[i]); if (d < bd && (d < 40 || clear(px, py, G.nx[i], G.ny[i], 106))) { bd = d; best = i; } }
    return best;
}

// ---- the camera: it follows the ships, a little ahead of where they are going
static void camera(int snap) {
    s64 fx = 0, fy = 0; int n = 0;
    for (int k = 0; k < G.ns; k++) if (G.s[k].alive) { fx += G.s[k].x + G.s[k].vx * 20; fy += G.s[k].y + G.s[k].vy * 20; n++; }
    if (n) { s32 wx = (s32)(fx / n) - 480 * 256, wy = (s32)(fy / n) - 372 * 256; if (snap) { G.camx = wx; G.camy = wy; } else { G.camx += (wx - G.camx) / 12; G.camy += (wy - G.camy) / 12; } }
    G.camx = k_clamp(G.camx, 0, (G.WP - SW) * 256); G.camy = k_clamp(G.camy, -SKY * 256, (G.HP - SH) * 256);
    int ex = (G.camx >> 8) & ~1, ey = (G.camy >> 8) & ~1;
    if (!snap && (ex != G.cex || ey != G.cey)) k_fx_scroll(ex - G.cex, ey - G.cey);
    G.cex = ex; G.cey = ey; K.view_x = (G.camx >> 8) & 1; K.view_y = (G.camy >> 8) & 1;
}

// ---- lamps and the tow line
static int lamp_free(const Lamp *l) { return l->st == L_DARK || l->st == L_LOOSE; }
static void drop(Ship *s) { if (s->tow < 0) return; Lamp *l = &G.lamp[s->tow]; l->st = L_LOOSE; l->by = -1; s->tow = -1; if (fld(l->x >> 8, l->y >> 8) > 120) { l->x = l->fx; l->y = l->fy; l->vx = l->vy = 0; } }
static void take(Ship *s, int k, int li) {
    Lamp *l = &G.lamp[li]; int was = l->st, x = l->x >> 8, y = l->y >> 8;
    l->st = L_TOW; l->by = k; s->tow = li; s->tow_t = 0; if (was == L_DARK) l->vx = l->vy = 0;
    for (int i = 0; i < 3; i++) { V.cx[li][i] = V.qx[li][i] = s->x + (l->x - s->x) * (i + 1) / 4; V.cy[li][i] = V.qy[li][i] = s->y + (l->y - s->y) * (i + 1) / 4; }
    k_boom(SX(x), SY(y), C_BONE, was == L_DARK ? 150 : 70);
    if (was == L_DARK) { k_snd(3, 196, 523, 1800, quiet() ? 40 : 130, pan_of(x)); flash(x, y, 300, 255, 2); k_note("ship %d lights lamp %d at %d s", k, li, G.time / 60); }   // a hollow bell: the lamp is lit
    else if (!quiet()) k_snd(6, 500, 1500, 120, 40, pan_of(x));
}
static int lamp_in_reach(const Ship *s) {
    int best = -1, bd = REACH + 1, px = s->x >> 8, py = s->y >> 8;
    for (int i = 0; i < G.nl; i++) { const Lamp *l = &G.lamp[i]; if (!lamp_free(l)) continue; int d = adist(px, py, l->x >> 8, l->y >> 8); if (d < bd && sees(px, py, l->x >> 8, l->y >> 8)) { bd = d; best = i; } }
    return best;
}
static void cave_clear(void);
static void deliver(int li) {
    Lamp *l = &G.lamp[li]; int x = l->x >> 8, y = l->y >> 8; char b[64], *e;
    if (l->by >= 0) { G.s[l->by].tow = -1; G.s[l->by].got++; }
    l->who = l->by; l->by = -1; l->st = L_HOME; l->x = l->hx * 256; l->y = l->hy * 256; l->vx = l->vy = 0; G.lit++;
    while (V.wn) { int n = V.wake[--V.wn]; for_good(G.nx[n], G.ny[n], V.wn ? 420 : 540, 0); }
    V.wt = 24; for (int n = G.cv->lamp[li]; n != 0 && V.wn < NNODE; n = G.hop[n][0]) V.wake[V.wn++] = n;      // its light runs back in from the mouth, room by room, to where it hung
    for (int i = 0; i < 26; i++) { int vx = k_vrr(-500, 500); int vy = k_vrr(-1500, -500); k_spark(SX(x) * 256, SY(y) * 256, vx, vy, k_vrr(30, 60), i & 1 ? C_BLUE : C_BONE, 0); }
    k_boom(SX(x), SY(y), C_BLUE, 220);
    static const int up[3] = { 294, 392, 587 }; k_snd_run(up, 3, 9, 1400, quiet() ? 34 : 100);
    k_note("lamp %d out at %d s (%d of %d)", li, G.time / 60, G.lit, G.nl);
    if (G.lit >= G.nl) { cave_clear(); return; }
    e = k_num(k_put(b, "ITS PART OF THE CAVE IS LIT FOR GOOD. "), G.lit); e = k_num(k_put(e, " OF "), G.nl);
    if (!quiet()) k_say("LAMP OUT", b, 170, C_BONE);
}
// a lamp off its hook falls, and slides on rock without harm. ghost: the tow line is across a corner of rock, and
// the lamp is let through it sooner than have it catch there
static void lamp_move(Lamp *l, int ghost) {
    l->vy += GRAV; l->vx -= l->vx >> 6; l->vy -= l->vy >> 6; l->x += l->vx; l->y += l->vy;
    int px = l->x >> 8, py = l->y >> 8, f = fld(px, py);
    if (f <= 112) { l->fx = l->x; l->fy = l->y; }
    else if (!ghost) {
        int gx = fld(px + 6, py) - fld(px - 6, py), gy = fld(px, py + 6) - fld(px, py - 6), gl = k_sqrt((s64)gx * gx + (s64)gy * gy);
        if (!gl) { l->x -= l->vx; l->y -= l->vy; l->vx = l->vy = 0; return; }
        l->x -= gx * (f - 112) * 128 / gl; l->y -= gy * (f - 112) * 128 / gl;
        int vn = (l->vx * gx + l->vy * gy) / gl; if (vn > 0) { l->vx -= gx * (vn + vn / 4) / gl; l->vy -= gy * (vn + vn / 4) / gl; l->vx -= l->vx >> 3; l->vy -= l->vy >> 3; }
    }
}
// the line itself: three points between ship and lamp, each hung from the last. Only looked at.
static void chain(int li, const Ship *s, const Lamp *l) {
    s32 X[5], Y[5]; X[0] = s->x; Y[0] = s->y; X[4] = l->x; Y[4] = l->y;
    for (int i = 0; i < 3; i++) { s32 nx = V.cx[li][i] + (V.cx[li][i] - V.qx[li][i]) * 15 / 16, ny = V.cy[li][i] + (V.cy[li][i] - V.qy[li][i]) * 15 / 16 + 14;
        V.qx[li][i] = V.cx[li][i]; V.qy[li][i] = V.cy[li][i]; X[i + 1] = nx; Y[i + 1] = ny; }
    for (int it = 0; it < 4; it++) for (int j = 0; j < 4; j++) {
        s64 dx = X[j + 1] - X[j], dy = Y[j + 1] - Y[j]; int d = k_sqrt(dx * dx + dy * dy), len = ROPE * 256 / 4; if (d <= len || d < 1) continue;
        s32 cx = (s32)(dx * (d - len) / d), cy = (s32)(dy * (d - len) / d); int fa = j > 0, fb = j < 3;      // the ends are held
        if (fa && fb) { X[j] += cx / 2; Y[j] += cy / 2; X[j + 1] -= cx / 2; Y[j + 1] -= cy / 2; } else if (fa) { X[j] += cx; Y[j] += cy; } else { X[j + 1] -= cx; Y[j + 1] -= cy; }
    }
    for (int i = 0; i < 3; i++) { V.cx[li][i] = X[i + 1]; V.cy[li][i] = Y[i + 1]; }
}
static void lamps_frame(void) {
    for (int i = 0; i < G.nl; i++) { Lamp *l = &G.lamp[i];
        if (l->st != L_TOW && l->st != L_LOOSE) continue;
        lamp_move(l, l->st == L_TOW && !sees(G.s[l->by].x >> 8, G.s[l->by].y >> 8, l->x >> 8, l->y >> 8));
        if (l->st == L_TOW) {                                    // the line holds: ship and lamp share what each was doing along it
            Ship *s = &G.s[l->by]; s64 dx = l->x - s->x, dy = l->y - s->y; int d = k_sqrt(dx * dx + dy * dy);
            if (s->tow_t < 8) s->tow_t++;
            if (d > ROPE * 256) {
                int ux = (int)(dx * 256 / d), uy = (int)(dy * 256 / d), ex = d - ROPE * 256;
                s->x += ux * ex / 256 * LAMP_W / 256; s->y += uy * ex / 256 * LAMP_W / 256; l->x -= ux * ex / 256 * (256 - LAMP_W) / 256; l->y -= uy * ex / 256 * (256 - LAMP_W) / 256;
                int vr = ((l->vx - s->vx) * ux + (l->vy - s->vy) * uy) / 256;
                if (vr > 0) { s->vx += ux * vr / 256 * LAMP_W / 256; s->vy += uy * vr / 256 * LAMP_W / 256; l->vx -= ux * vr / 256 * (256 - LAMP_W) / 256; l->vy -= uy * vr / 256 * (256 - LAMP_W) / 256; }
            }
            chain(i, s, l);
        } else if ((K.tick & 15) == 0) l->node = near_node(l->x >> 8, l->y >> 8, l->node);
        if ((l->y >> 8) < GATE && k_abs((l->x >> 8) - G.mx) < G.nr[0] + 40 && G.phase == PH_LIVE) deliver(i);
    }
}

// ---- a ship
static void spawn(Ship *s, int k) {
    int human = s->human, ai = s->ai, got = s->got; const Ship *o = &G.s[1 - k];
    memset(s, 0, sizeof *s); s->human = human; s->ai = ai; s->got = got; s->a = 768; s->alive = 1; s->tow = s->goal = -1;
    s->x = (G.mx + (G.ns == 2 ? (k ? 24 : -24) : 0)) * 256; s->y = 110 * 256;
    if (G.ns == 2 && o->alive && G.phase != PH_INTRO) { s->x = o->x; s->y = o->y - (fld(o->x >> 8, (o->y >> 8) - 30) < 100 ? 30 * 256 : 0); s->at = o->at; }   // a new ship comes in beside its partner
    s->tx = s->x >> 8; s->ty = s->y >> 8;
    if (G.phase != PH_INTRO) { k_boom(SX(s->x >> 8), SY(s->y >> 8), PCOL[k], 120); if (!quiet()) k_snd(4, 330, 660, 300, 70, pan_of(s->x >> 8)); }
}
static void crash(Ship *s, int k) {
    int wx = s->x >> 8, wy = s->y >> 8, x = SX(wx), y = SY(wy);
    k_note("ship %d lost at %d,%d speed %d, %d s", k, wx, wy, k_sqrt((s64)s->vx * s->vx + (s64)s->vy * s->vy), G.time / 60);
    drop(s); s->alive = 0; s->wait = 110; s->burn = 0;
    k_burst(x, y, C_RED, 40, 1400); k_burst(x, y, PCOL[k], 24, 900); k_boom(x, y, C_RED, 180); flash(wx, wy, 460, 255, 2);     // the cave is seen for a moment by the light of it
    if (!quiet()) { k_snd(5, 170, 38, 750, 260, pan_of(wx)); K.shake = 14; }
}
static void ship_step(Ship *s, int k, int pad, int safe) {
    int hit = pad & ~s->pad; s->pad = pad;
    int want = ((pad & P_RIGHT) ? 1 : 0) - ((pad & P_LEFT) ? 1 : 0);
    if (want) { s->av = want * s->av < 0 ? want * 3 : k_clamp(s->av + want * 3, -TURN, TURN); s->a = (s->a + s->av) & 1023; } else s->av = 0;
    if (pad & P_BURN) { s->burn = s->burn + 6 > 256 ? 256 : s->burn + 6; s->vx += k_cos(s->a) * THR / 4096; s->vy += k_sin(s->a) * THR / 4096; }
    else s->burn = s->burn > 8 ? s->burn - 8 : 0;
    s->vy += GRAV; s->vx -= s->vx >> 7; s->vy -= s->vy >> 7;
    if (G.ns == 2 && G.s[1 - k].alive) {                         // two ships are held to one screen, as if by a band between them
        const Ship *o = &G.s[1 - k]; int dx = (o->x - s->x) / 256, dy = (o->y - s->y) / 256, ex = k_abs(dx) - (SW - 190), ey = k_abs(dy) - (SH - 190);
        if (ex > 0) s->vx += (dx > 0 ? ex : -ex) / 2; if (ey > 0) s->vy += (dy > 0 ? ey : -ey) / 2;
    }
    int sp = k_sqrt((s64)s->vx * s->vx + (s64)s->vy * s->vy);
    if (sp > VMAX) { s->vx = (s32)((s64)s->vx * VMAX / sp); s->vy = (s32)((s64)s->vy * VMAX / sp); sp = VMAX; }
    s->x += s->vx; s->y += s->vy;
    if (s->y < 22 * 256) { s->y = 22 * 256; if (s->vy < 0) s->vy = 0; }      // the night above the mouth pushes back
    if (s->scrape > 0) s->scrape--;
    if (s->throw_t > 0) s->throw_t--;
    int px = s->x >> 8, py = s->y >> 8, f = fld(px, py);
    if (f > HIT) {
        int gx = fld(px + 6, py) - fld(px - 6, py), gy = fld(px, py + 6) - fld(px, py - 6), gl = k_sqrt((s64)gx * gx + (s64)gy * gy);
        if (!gl) { s->x -= s->vx; s->y -= s->vy; s->vx = s->vy = 0; return; }
        int vn = (s->vx * gx + s->vy * gy) / gl;                   // how fast it is going into the rock
        if (vn > CRASH && !safe) { crash(s, k); return; }
        s->x -= gx * (f - HIT) * 128 / gl; s->y -= gy * (f - HIT) * 128 / gl;
        if (vn > 0) { s->vx -= gx * (vn + vn * 3 / 8) / gl; s->vy -= gy * (vn + vn * 3 / 8) / gl; s->vx -= s->vx >> 5; s->vy -= s->vy >> 5; }
        if (sp > 200 && vn > 20) {                               // a scrape: sparks, and a little light on the rock from them
            int n = vn > 300 ? 5 : 2; for (int i = 0; i < n; i++) { int a = k_atan(-gy, -gx) + k_vrr(-190, 190); int v = k_vrr(300, 500 + vn); k_spark(SX(px) * 256, SY(py) * 256, k_cos(a) * v >> 12, k_sin(a) * v >> 12, k_vrr(12, 30), C_AMBER, 30); }
            if (!s->scrape) { flash(px, py, 90, 110 + vn / 6, 2);
                if (!quiet()) { if (vn > 300) k_snd(1, 130, 50, 170, 60 + vn / 6, pan_of(px)); else k_snd(2, 0, 0, 50, 26 + sp / 20, pan_of(px)); }
                s->scrape = vn > 300 ? 12 : 6; }
        }
    }
    if (hit & P_TOW) {
        if (s->tow >= 0) { if (s->tow_t >= 8) { drop(s); if (!quiet()) k_snd(6, 900, 300, 110, 30, pan_of(px)); } }
        else { int li = lamp_in_reach(s); if (li >= 0) take(s, k, li); else { s->throw_t = 26; if (!quiet()) k_snd(2, 0, 0, 24, 44, pan_of(px)); } }
    }
}

// ---- the computer at the stick. It knows the rooms and flies from one to the next; it plays through the same
// stick and buttons as a person. G.lazy is how slow it is: a slower cruise, later hands, and more patience before
// it takes a lamp its partner could have.
static void ai_think(Ship *s, int k) {
    Ship *o = &G.s[1 - k]; int both = G.ns == 2 && o->alive, px = s->x >> 8, py = s->y >> 8;
    s->at = near_node(px, py, s->at);
    if (both && !o->ai) o->at = near_node(o->x >> 8, o->y >> 8, o->at);
    // whose errand the pair is on: a person's if there is one, else the one with a lamp in tow, else violet's
    const Ship *ref = both && (!o->ai || (o->tow >= 0 && s->tow < 0) || (k == 1 && (o->tow >= 0) == (s->tow >= 0))) ? o : s;
    int gl = -1, bd = 1 << 30, close = 0;
    if (s->tow < 0) {
        for (int i = 0; i < G.nl; i++) { const Lamp *l = &G.lamp[i]; if (!lamp_free(l)) continue;
            int d = G.pd[ref->at][l->node] + adist(ref->x >> 8, ref->y >> 8, l->x >> 8, l->y >> 8) / 4; if (d < bd) { bd = d; gl = i; } }
        bd = 280;
        for (int i = 0; i < G.nl; i++) { const Lamp *l = &G.lamp[i]; if (!lamp_free(l)) continue;       // one close by is worth the detour
            int d = adist(px, py, l->x >> 8, l->y >> 8); if (d < bd && sees(px, py, l->x >> 8, l->y >> 8)) { bd = d; gl = i; close = 1; } }
        if (both && o->tow >= 0 && !close) gl = -1;                // the other is on its way out: go with it
    }
    s->goal = gl; s->hover = 0;
    int gn = 0, gx = G.mx, gy = 60, tx, ty, final = 1;
    if (gl >= 0) { gn = G.lamp[gl].node; gx = G.lamp[gl].x >> 8; gy = (G.lamp[gl].y >> 8) - 24; }
    else if (s->tow < 0 && both && o->tow >= 0) { gn = 1; gx = G.nx[1]; gy = G.ny[1]; }      // seeing a lamp out: as far as the room under the mouth, and no further
    else if (s->tow < 0 && !(both && o->tow >= 0)) { gn = s->at; gx = px; gy = py; s->hover = 1; }     // nothing to fetch: wait here
    tx = gx; ty = gy;
    if (s->lost > 0) { s->lost--; tx = G.nx[s->at]; ty = G.ny[s->at]; final = 0; }
    else if (s->at != gn) {
        int n1 = G.hop[s->at][gn], n2 = n1 == gn ? -1 : G.hop[n1][gn]; final = 0;
        // straight for the next room if the way is wide open, or it is already well on its way there; else back to the middle of this one first
        if (clear(px, py, G.nx[n1], G.ny[n1], 84)) { if (n2 >= 0 && clear(px, py, G.nx[n2], G.ny[n2], 84)) n1 = n2; }
        else if (!clear(px, py, G.nx[n1], G.ny[n1], 106) || adist(px, py, G.nx[n1], G.ny[n1]) > G.pd[s->at][n1] - 40) n1 = s->at;
        tx = G.nx[n1]; ty = G.ny[n1];
        if (n1 == gn && sees(px, py, gx, gy)) { tx = gx; ty = gy; final = 1; }
    } else if (!sees(px, py, gx, gy)) { tx = G.nx[gn]; ty = G.ny[gn]; }
    if (both && !o->ai && adist(px, py, o->x >> 8, o->y >> 8) > 330 && G.pd[s->at][gn] <= G.pd[o->at][gn]) { tx = px; ty = py; final = 1; s->hover = 1; }   // ahead of a person: wait for them
    if (both) { tx = k_clamp(tx, G.cex + 90, G.cex + SW - 90); ty = k_clamp(ty, G.cey + 90, G.cey + SH - 90); }
    if (final && adist(px, py, tx, ty) < 70) s->hover = 1;
    s->tx = tx; s->ty = ty; s->final = final;
    int far = adist(px, py, s->sx0, s->sy0); if (far > s->roam || s->hover) s->roam = s->hover ? 99 : far;
    if (++s->stuck_n >= 40) {                                     // four seconds and it has gone nowhere: back to the middle of the room and try again
        if (s->roam < 26) { s->lost = 16; k_note("ship %d stuck at %d,%d room %d: tow %d goal %d steering to %d,%d final %d", k, px, py, s->at, s->tow, s->goal, tx, ty, final); }
        s->sx0 = px; s->sy0 = py; s->stuck_n = 0; s->roam = 0;
    }
}
static int ai_pad(Ship *s, int k) {
    if (((int)K.tick + k * 3) % 6 == 0) ai_think(s, k);
    int px = s->x >> 8, py = s->y >> 8, dx = s->tx - px, dy = s->ty - py, d = adist(0, 0, dx, dy);
    int cruise = (610 - (s->ai ? G.lazy : 4) * 32) * (s->tow >= 0 ? 3 : 4) / 4, sp = s->final && 50 + d * 4 < cruise ? 50 + d * 4 : cruise;
    int ax = -s->vx / 14, ay = -s->vy / 14 - GRAV;                // the push it wants: towards the speed it would like, and against the fall
    if (d > 3) { ax += dx * sp / d / 14; ay += dy * sp / d / 14; }
    for (int j = 0; j < 2; j++) {                                // and away from rock, here and where it will be in a third of a second
        int qx = px + (j ? s->vx * 20 / 256 : 0), qy = py + (j ? s->vy * 20 / 256 : 0), f = fld(qx, qy); if (f <= 66) continue;
        int gx = fld(qx + 8, qy) - fld(qx - 8, qy), gy = fld(qx, qy + 8) - fld(qx, qy - 8), gl = k_sqrt((s64)gx * gx + (s64)gy * gy); if (!gl) continue;
        ax -= gx * (f - 66) / gl / 2; ay -= gy * (f - 66) / gl / 2;
    }
    const Ship *o = &G.s[1 - k];
    if (G.ns == 2 && o->alive) { int ox = px - (o->x >> 8), oy = py - (o->y >> 8), od = adist(0, 0, ox, oy); if (od < 80) { if (!od) { ox = k ? 1 : -1; od = 1; } ax += ox * (80 - od) / od / 3; ay += oy * (80 - od) / od / 3; } }   // and not on top of its partner
    int need = k_sqrt((s64)ax * ax + (s64)ay * ay), diff = ((k_atan(ay, ax) - s->a + 512) & 1023) - 512, bits = diff > 10 ? P_RIGHT : diff < -10 ? P_LEFT : 0;
    int want = need > (s->ai_burn ? 8 : 14) && k_abs(diff) < 100;
    if (want != s->ai_burn) { if (++s->ai_wait > G.lazy / 3) { s->ai_burn = want; s->ai_wait = 0; } } else s->ai_wait = 0;      // slow hands
    if (s->ai_burn) bits |= P_B1;
    if (s->tow < 0 && s->goal >= 0) {                            // the tow line: thrown when the lamp is in reach, but a person is given first go
        const Lamp *l = &G.lamp[s->goal];
        if (lamp_free(l) && adist(px, py, l->x >> 8, l->y >> 8) < REACH - 14 && sees(px, py, l->x >> 8, l->y >> 8)) {
            int polite = G.ns == 2 && o->alive && !o->ai && o->tow < 0 && s->got >= o->got;
            if (++s->patience > (polite ? 120 + G.lazy * 40 : 6 + G.lazy * 3)) { bits |= P_B2; s->patience = 0; }
        } else s->patience = 0;
    }
    return bits;
}

// ---- the world, one frame of it. live: 0 held still, 1 flying, 2 flying and nothing can break
static void world_frame(int live) {
    if (live) {
        for (int k = 0; k < G.ns; k++) { Ship *s = &G.s[k];
            if (!s->alive) { if (s->wait > 0 && --s->wait == 0 && live == 1) { if (quiet() || G.ships > 0) { if (!quiet()) G.ships--; spawn(s, k); } } continue; }
            int pad = s->ai || (G.standin && k == 0) ? ai_pad(s, k) : G.mode == M_SOLO ? (K.pad[0] | K.pad[1]) : K.pad[k];
            ship_step(s, k, pad, live == 2);
        }
        lamps_frame();
    }
    camera(0);
}

// ---- the title, with the computer exploring behind it
static void cave_start(int ci) {
    cave_build(ci); memset(G.lamp, 0, sizeof G.lamp); G.nl = G.cv->nl; G.lit = 0; G.time = 0; G.phase = PH_INTRO; G.t = 0; G.new_best = 0;
    memset(MEM, 0, sizeof MEM); memset(PERM, 0, sizeof PERM); memset(PBLUE, 0, sizeof PBLUE); memset(&V, 0, sizeof V); k_fx_clear();
    for (int i = 0; i < G.nl; i++) { Lamp *l = &G.lamp[i]; int n = G.cv->lamp[i], t; l->hx = G.nx[n]; l->hy = G.ny[n]; l->x = l->fx = l->hx * 256; l->y = l->fy = l->hy * 256; l->st = L_DARK; l->by = l->who = -1; l->node = n;
        for (t = l->hy; t > 0 && !rock(l->hx, t); t -= 8) {} l->top = t; }
    for (int k = 0; k < 2; k++) { G.s[k].got = 0; G.s[k].alive = 0; }
    for (int k = 0; k < G.ns; k++) spawn(&G.s[k], k);
    for_good(G.mx, 60, 360, 1);                                   // the night at the mouth: the one place always seen
    if (G.lit_all) for (int i = 0; i < G.cv->nn; i++) for_good(G.nx[i], G.ny[i], 600, 0);
    camera(1);
    k_note("cave %d %s: %d by %d, %d lamps", ci + 1, G.cv->name, G.WP, G.HP, G.nl);
    if (G.lit_all == 2) for (int cy = 0; cy < G.H; cy++) { char row[MAXW + 1]; for (int cx = 0; cx < G.W; cx++) { row[cx] = rock(cx * CS + 16, cy * CS + 16) ? '#' : '.';
            for (int i = 0; i < G.cv->nn; i++) if (G.nx[i] / CS == cx && G.ny[i] / CS == cy) row[cx] = (char)('a' + i); } row[G.W] = 0; k_note("%s", row); }
}
static void title_enter(void) {
    memset(&G.s, 0, sizeof G.s); G.state = ST_TITLE; G.mode = M_DUO; G.ns = 2; G.lazy = 2; G.standin = 0; K.msg_t = 0;
    G.s[0].ai = G.s[1].ai = 1; cave_start(G.title_n++ % 4); G.phase = PH_LIVE; k_music(&T_TITLE);
}
static void start_game(int mode, int who, int two) {              // two: a person in each ship from the start
    memset(&G.s, 0, sizeof G.s); G.state = ST_PLAY; G.mode = mode; G.ns = mode == M_DUO ? 2 : 1; G.ships = SPARES; G.lazy = 6;
    for (int k = 0; k < G.ns; k++) { G.s[k].human = !K.demo && (mode == M_SOLO || two || k == who); G.s[k].ai = !G.s[k].human; }
    G.start = k_clamp(G.start, 1, NCAVE); G.run_t = 0; G.whole = G.start == 1;
    cave_start(G.start - 1); k_music(mode == M_DUO ? &T_DUO : &T_SOLO);
}
static void say_cave(void) {
    char a[24], b[64], *e; k_num(k_put(a, "CAVE "), G.cave + 1); e = k_put(k_put(b, G.cv->name), ". "); e = k_num(e, G.nl); k_put(e, " LAMPS TO TOW OUT.");
    k_say(a, b, 150, C_BONE);
    if (!K.demo && G.cave + 1 > SV.far[G.mode]) { SV.far[G.mode] = G.cave + 1; k_save(); }
}
static void cave_clear(void) {
    char b[64], *e; G.phase = PH_CLEAR; G.t = 0;
    k_note("cave %d clear in %d s, ships left %d", G.cave + 1, G.time / 60, G.ships);
    if (quiet()) return;
    s32 *best = &SV.best[G.mode][G.cave];
    if (!K.demo && (*best == 0 || G.time < *best)) { *best = G.time; G.new_best = 1; k_save(); }
    e = k_time(k_put(b, "EVERY LAMP IS OUT. TIME "), G.time); k_put(e, G.new_best ? ". A NEW BEST." : "."); G.run_t += G.time;
    if (G.cave == NCAVE - 1 && G.whole) {                         // the whole run, from the first cave to the last
        s32 *run = &SV.run[G.mode]; int nb = !K.demo && (*run == 0 || G.run_t < *run); if (nb) { *run = G.run_t; k_save(); }
        e = k_time(k_put(b, "SEVEN CAVES IN "), G.run_t); k_put(e, nb ? ". A NEW BEST." : "."); }
    k_say(G.cave == NCAVE - 1 ? "ALL SEVEN CAVES LIT" : "CAVE LIT", b, G.cave == NCAVE - 1 ? 600 : 250, C_BONE);
    static const int up[7] = { 294, 392, 440, 587, 784, 880, 1175 }; k_snd_run(up, G.new_best ? 7 : 5, 8, 1200, 100);
}
static void play_frame(void) {
    G.t++;
    if (G.phase == PH_INTRO) {
        if (G.t == 1) say_cave();
        world_frame(0); if (G.t == 60 || G.t == 90 || G.t == 120) k_snd(4, 440, 440, 140, 90, 128);
        if (G.t >= 150) { G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; k_snd(4, 880, 880, 400, 100, 128); }
        return;
    }
    if (G.phase == PH_END) { world_frame(0); if (G.t > 600 || (G.t > 120 && ((K.hit[0] | K.hit[1]) & (P_ANY | P_START)))) title_enter(); return; }
    if (G.phase == PH_CLEAR) {
        world_frame(2);
        if (G.cave == NCAVE - 1) { if (G.t > 600 || (G.t > 150 && ((K.hit[0] | K.hit[1]) & (P_ANY | P_START)))) title_enter(); }
        else if (G.t >= 270) { if (G.ships < SPARES + 1) G.ships++; cave_start(G.cave + 1); }                   // a cave lit earns a spare ship
        return;
    }
    if (G.mode == M_DUO) for (int k = 0; k < 2; k++) if (!K.demo && !G.s[k].human && (K.hit[k] & P_ANY)) { G.s[k].human = 1; G.s[k].ai = 0; }   // a second player takes the computer's ship
    // the computer's hands: quick in a demo; beside a person slower, and slower still once it has brought out more lamps than they have
    if (!K.demo || G.standin) { int h = G.s[0].ai ? 1 : 0, c = !h; G.lazy = G.s[c].got > G.s[h].got ? 9 : G.s[c].got < G.s[h].got ? 4 : 6; }
    world_frame(1); G.time++;
    if (G.phase != PH_LIVE) return;
    if (G.time % 1800 == 0) k_note("%d s: %d of %d lamps, ships left %d", G.time / 60, G.lit, G.nl, G.ships);
    int out = 0; for (int k = 0; k < G.ns; k++) if (!G.s[k].alive && G.s[k].wait < 30) out++;
    if (out == G.ns && G.ships == 0) {
        char b[64], *e; e = k_num(k_put(b, "CAVE "), G.cave + 1); e = k_num(k_put(e, ". "), G.lit); e = k_num(k_put(e, " OF "), G.nl); k_put(e, " LAMPS OUT.");
        G.phase = PH_END; G.t = 0; k_say("NO SHIPS LEFT", b, 600, C_RED); k_note("over in cave %d, %d of %d lamps", G.cave + 1, G.lit, G.nl);
        static const int down[5] = { 440, 349, 294, 220, 147 }; k_snd_run(down, 5, 12, 1400, 100);
    }
}
static void menu_words(void) {
    int far = k_clamp(SV.far[DUO_ROW], 1, NCAVE); char *e;
    G.start = k_clamp(G.start, 1, far);
    for (int m = 0; m < 3; m++) { char *h = m == 2 ? hint2 : m ? hint1 : hint0;
        e = k_put(h, m == 2 ? "TWO SHIPS. PLAYER 1 IS VIOLET. PLAYER 2 IS GREEN." : m ? "TWO SHIPS. THE COMPUTER FLIES BESIDE YOU AND LIGHTS YOUR WAY." : "ONE SHIP. SEVEN DARK CAVES ALONE. TOW OUT EVERY LAMP.");
        if (far > 1 && m == G.sel) { e = k_num(k_put(h, "START AT CAVE "), G.start); k_put(e, ". LEFT AND RIGHT CHANGE IT."); } }
}
static void g_init(void) { K.grid = 0; K.smear = 0; K.persist = 0; K.base[0] = 16; K.base[1] = 20; K.base[2] = 30; G.start = 1; title_enter(); }
static void g_frame(void) {
    if (G.state == ST_TITLE) {
        G.t++;
        if (G.phase == PH_CLEAR) { world_frame(2); if (G.t > 200) title_enter(); } else { world_frame(1); G.time++; if (G.time > 5400) title_enter(); }
        int hit = K.hit[0] | K.hit[1], far = k_clamp(SV.far[DUO_ROW], 1, NCAVE);
        if (G.sel < 3 && far > 1) { if (hit & P_LEFT) G.start = G.start > 1 ? G.start - 1 : far; if (hit & P_RIGHT) G.start = G.start < far ? G.start + 1 : 1; }
        int c = k_menu_frame(&MENU, &G.sel); menu_words();
        int who = (K.hit[1] & (P_ANY | P_START)) && !(K.hit[0] & (P_ANY | P_START)) ? 1 : 0;
        if (c == 0) start_game(M_SOLO, who, 0); else if (c == 1 || c == 2) start_game(M_DUO, who, c == 2);
    } else {
        if (k_held_start()) { title_enter(); return; }
        play_frame();
    }
    if (V.wn && --V.wt <= 0) { int n = V.wake[--V.wn]; V.wt = 14; for_good(G.nx[n], G.ny[n], V.wn ? 420 : 540, 0); k_boom(SX(G.nx[n]), SY(G.ny[n]), C_BONE, V.wn ? 120 : 256);
        if (!quiet()) k_snd(3, 392 + (6 - (V.wn > 6 ? 6 : V.wn)) * 49, 1175, 500, 36, pan_of(G.nx[n])); }
    // the burn: a soft roar that rises while the button is held. Under it the cave: a low drone, and water dripping somewhere
    int b = 0, pan = 128; for (int k = 0; k < G.ns; k++) if (G.s[k].alive && G.s[k].burn > b) { b = G.s[k].burn; pan = pan_of(G.s[k].x >> 8); }
    k_hum(2, 200 + b * 4, quiet() ? b / 8 : 20 + b * 2 / 5, pan); if (!b) k_hum(2, 200, 0, pan);
    k_hum(3, 49, quiet() ? 10 : 24, 128);
    if (k_vrr(0, 259) == 0) { int f = k_vrr(1300, 2700); int p = k_vrr(20, 236); k_snd(4, f, f * 3 / 4, 70, quiet() ? 9 : 22, p); }
}
// K_MODE: 0 one ship, 1 two ships, 2 two ships with violet counted as a person (the computer flies it, but its partner treats it as one: to watch how the computer keeps company).
// K_ARG: the cave to start in (1 to 7); add 10 times how slow the computer's hands are; add 100 to light every room, 200 to print the cave as well
static void g_demo(int mode, int arg) {
    G.lit_all = arg / 100; G.start = arg % 10 ? arg % 10 : 1; G.standin = mode == 2; start_game(mode ? M_DUO : M_SOLO, 0, 0); G.lazy = (arg / 10) % 10 ? (arg / 10) % 10 : 2;
    if (G.standin) { G.s[0].human = 1; G.s[0].ai = 0; }
}
static u32 g_sum(void) {
    u32 h = K.rng ^ (u32)(G.cave * 7919 + G.lit * 31 + G.ships) ^ (u32)G.time * 13u;
    for (int k = 0; k < 2; k++) { const Ship *s = &G.s[k]; h = h * 31 + (u32)s->x; h = h * 31 + (u32)s->y; h = h * 31 + (u32)s->vx; h = h * 31 + (u32)s->vy; h = h * 31 + (u32)(s->a * 4 + s->alive * 2 + (s->tow >= 0)); }
    for (int i = 0; i < G.nl; i++) { const Lamp *l = &G.lamp[i]; h = h * 31 + (u32)l->x; h = h * 31 + (u32)l->y; h = h * 31 + (u32)l->st; }
    return h;
}

// ---- the picture
// dust in the air, seen only where a light reaches it: it shows the shape of the light
static void motes(const Lite *L) {
    int g = 44, half = L->n / 2, far = 0, x0 = L->x, x1 = L->x, y0 = L->y, y1 = L->y;
    for (int i = 0; i < L->n; i++) if (L->dep[i] > far) far = L->dep[i];       // only the box the light fills is walked: as far as its longest ray, and for a cone only the side it points
    if (L->cone) for (int j = 0; j <= 4; j++) { int a = L->a0 + L->da * L->n * j / 4, ex = L->x + (k_cos(a) * (far + far / 16 + 8) >> 12), ey = L->y + (k_sin(a) * (far + far / 16 + 8) >> 12);
        if (ex < x0) x0 = ex; if (ex > x1) x1 = ex; if (ey < y0) y0 = ey; if (ey > y1) y1 = ey; }
    else { x0 -= far; x1 += far; y0 -= far; y1 += far; }
    x0 = (x0 < 0 ? 0 : x0) / g; y0 = (y0 < 0 ? 0 : y0) / g; x1 = (x1 < 0 ? 0 : x1) / g; y1 = (y1 < 0 ? 0 : y1) / g;
    for (int gy = y0; gy <= y1; gy++) for (int gx = x0; gx <= x1; gx++) {
        u32 h = hsh((u32)gx, (u32)gy + 7777u);
        int mx = gx * g + (int)(h >> 4 & 31) + (k_sin((int)K.tick * 2 + (int)(h >> 9 & 1023)) * 7 >> 12), my = gy * g + (int)(h >> 16 & 31) + (k_sin((int)K.tick * 3 + (int)(h >> 20 & 1023)) * 6 >> 12);
        int dx = mx - L->x, dy = my - L->y, d2 = dx * dx + dy * dy; if (d2 >= L->reach * L->reach || d2 < 100) continue;
        int i = ((k_atan(dy, dx) - L->a0 + L->da / 2) & 1023) / L->da; if (i >= L->n) continue;
        int d = k_sqrt(d2); if (d >= L->dep[i]) continue;
        int v = 50 * (L->reach - d) / L->reach + 12; if (L->cone) v = v * (256 - k_abs(i - half) * 120 / half) >> 8;
        int sx = SX(mx), sy = SY(my), r = k_col8(L->col, 0) * v >> 8, gg = k_col8(L->col, 1) * v >> 8, b = k_col8(L->col, 2) * v >> 8;
        k_px(sx, sy, r, gg, b); if (h & 1) k_px(sx + 1, sy, r, gg, b);
    }
}
static void rope_pts(int li, const Ship *s, const Lamp *l, int pt[5][2]) {
    pt[0][0] = SX(s->x >> 8); pt[0][1] = SY(s->y >> 8); pt[4][0] = SX(l->x >> 8); pt[4][1] = SY(l->y >> 8);
    for (int i = 0; i < 3; i++) { pt[i + 1][0] = SX(V.cx[li][i] >> 8); pt[i + 1][1] = SY(V.cy[li][i] >> 8); }
    if (s->tow_t < 8) for (int i = 1; i <= 4; i++) { pt[i][0] = pt[0][0] + (pt[i][0] - pt[0][0]) * s->tow_t / 8; pt[i][1] = pt[0][1] + (pt[i][1] - pt[0][1]) * s->tow_t / 8; }   // the line is still on its way out
}
static int towing(void) { for (int k = 0; k < G.ns; k++) if (G.s[k].alive && G.s[k].tow >= 0) return 1; return 0; }
// where on the edge of the screen the mouth is marked, when a lamp is in tow and the mouth is out of sight
static int exit_mark(int *x, int *y) {
    int gx = SX(G.mx), gy = SY(GATE - 60);
    if (!towing() || (gx > 20 && gx < SW - 20 && gy > 20 && gy < SH - 20)) return 0;
    *x = k_clamp(gx, 34, SW - 34); *y = k_clamp(gy, 96, SH - 34); return 1;
}
// a wall lit in more than one colour: a colour far fainter than the brightest there adds nothing that can be seen, so it is left out
static int wall_low(const int v[4]) { int top = v[0]; for (int q = 1; q < 4; q++) if (v[q] > top) top = v[q]; return top / 3 > 5 ? top / 3 : 5; }
// the glow of a lit wall: soft squares every 5 pixels along it, whichever way it runs, and the far end left to the next line.
// The kit's k_rope spaces them by the longer side and draws both ends: this is the same look for about a quarter less work.
static void wall_glow(int x0, int y0, int x1, int y1, int col, int a) {
    int dx = x1 - x0, dy = y1 - y0, n = k_sqrt(dx * dx + dy * dy) / 5 + 1;
    for (int i = 0; i < n; i++) k_cell(x0 + dx * i / n, y0 + dy * i / n, col, a);
}
static void g_lights(void) {
    int pt[5][2], ex, ey;
    // what was lit fades, a little every other frame
    if (K.tick & 1) for (int ch = 0; ch < 3; ch++) for (int cy = 0; cy < G.H; cy++) { u8 *m = &MEM[ch][cy * MAXW]; for (int cx = 0; cx < G.W; cx++) { u8 v = m[cx]; m[cx] = (u8)(v - (v >> 6) - (v != 0)); } }
    // this frame's lights, each a fan of rays: a small one round every ship (the pilot light), the flame's cone behind it, and every lit lamp
    V.nlt = 0;
    for (int k = 0; k < G.ns; k++) { const Ship *s = &G.s[k]; if (!s->alive) continue; int px = s->x >> 8, py = s->y >> 8;
        Lite P = { px, py, 0, 1024 / 20, 20, 80 + s->burn / 6, 96 + s->burn / 3, 0, PCOL[k], { 0 } }; lite_cast(&P, k);
        if (s->burn > 8) { Lite *L = &V.lt[V.nlt++]; int fl = k_vrr(-10, 10); L->x = px - (k_cos(s->a) * 10 >> 12); L->y = py - (k_sin(s->a) * 10 >> 12); L->n = quiet() ? 32 : 48; L->da = 480 / L->n; L->a0 = s->a + 512 - 240;
            L->reach = 200 + s->burn * 240 / 256 + fl; L->bright = 205 + s->burn * 50 / 256; L->cone = 1; L->col = PCOL[k]; lite_cast(L, k);
            int roll = k_vrr(0, 255);                             // sparks off the flame: each is a small light of its own
            if (roll < 70 + s->burn / 2) { Ember *e = &V.em[V.en++ % NEMB]; int a = s->a + 512 + k_vrr(-70, 70); int v = k_vrr(700, 1400); e->x = L->x * 256; e->y = L->y * 256; e->vx = s->vx / 2 + (k_cos(a) * v >> 12); e->vy = s->vy / 2 + (k_sin(a) * v >> 12); e->life = k_vrr(26, 50); e->k = k; } } }
    for (int i = 0; i < G.nl; i++) { const Lamp *l = &G.lamp[i]; if ((l->st != L_TOW && l->st != L_LOOSE) || V.nlt >= NLITE) continue;
        Lite *L = &V.lt[V.nlt++]; L->x = l->x >> 8; L->y = (l->y >> 8) - 3; L->n = 36; L->da = 1024 / 36; L->a0 = 0; L->reach = l->st == L_TOW ? 210 : 150; L->bright = 235; L->cone = 0; L->col = C_BONE; lite_cast(L, 2); }
    for (int i = 0; i < V.fn; i++) { Lite F = { V.fl[i].x, V.fl[i].y, 0, 1024 / 48, 48, V.fl[i].reach, V.fl[i].bright, 0, C_BONE, { 0 } }; lite_cast(&F, V.fl[i].ch); }
    V.fn = 0;
    for (int i = 0; i < NEMB; i++) { Ember *e = &V.em[i]; if (e->life <= 0) continue;
        e->life--; e->vy += 3; e->vx -= e->vx / 24; e->vy -= e->vy / 24; e->x += e->vx; e->y += e->vy; int px = e->x >> 8, py = e->y >> 8;
        if (rock(px, py)) { if (px >= 0 && py >= 0 && px < G.WP && py < G.HP) put(e->k, (py >> 5) * MAXW + (px >> 5), 120 + e->life * 2); e->life = 0; continue; }
        for (int j = 0; j < 4; j++) { int qx = px + (j == 0 ? 15 : j == 1 ? -15 : 0), qy = py + (j == 2 ? 15 : j == 3 ? -15 : 0); if (qx >= 0 && qy >= 0 && qx < G.WP && qy < G.HP) put(e->k, (qy >> 5) * MAXW + (qx >> 5), 40 + e->life * 2); }
        k_emit(SX(px), SY(py), PCOL[e->k], 60 + e->life * 5);
    }
    // the rock: only the cells some light has reached, each as bright as that light left it
    int cx0 = k_clamp((G.cex - 8) / CS, 0, G.W - 1), cx1 = k_clamp((G.cex + SW + 8) / CS, 0, G.W - 1), cy0 = k_clamp((G.cey - 8) / CS, 0, G.H - 1), cy1 = k_clamp((G.cey + SH + 8) / CS, 0, G.H - 1);
    for (int cy = cy0; cy <= cy1; cy++) for (int cx = cx0; cx <= cx1; cx++) {
        int i = cy * MAXW + cx; const Cell *c = &CELL[i]; if (!c->n) continue;
        int v[4] = { MEM[0][i], MEM[1][i], MEM[2][i], 0 }; if (PBLUE[i]) v[3] = PERM[i]; else if (PERM[i] > v[2]) v[2] = PERM[i];
        if (!(v[0] | v[1] | v[2] | v[3])) continue;
        if (quiet()) for (int q = 0; q < 4; q++) v[q] = v[q] * 7 >> 4;       // behind the title the cave is kept dim, so the words are read first
        int low = wall_low(v);
        for (int j = 0; j < c->n; j++) { int x0 = SX(cx * CS + c->x[j][0]) + c->ox, y0 = SY(cy * CS + c->y[j][0]) + c->oy, x1 = SX(cx * CS + c->x[j][1]) + c->ox, y1 = SY(cy * CS + c->y[j][1]) + c->oy;
            for (int q = 0; q < 4; q++) if (v[q] > low) wall_glow(x0, y0, x1, y1, WCOL[q], v[q] * (q < 2 ? 240 : 180) >> 8); }
    }
    // the ground above, either side of the mouth, and the line in the mouth a lamp has to cross
    if (G.cey < 0) { int r = G.nr[0]; k_hrow(0, SX(G.mx - r) - 8, SY(-3), C_BLUE, 44, 128); k_hrow(SX(G.mx + r) + 8, SW - 1, SY(-3), C_BLUE, 44, 128); }
    if (SY(GATE) > -8 && SY(GATE) < SH) { int tow = towing(), p = tow ? 80 + (k_sin((int)K.tick * 14) * 40 >> 12) : 34;
        for (int x = G.mx - G.nr[0] - 30; x <= G.mx + G.nr[0] + 30; x += 8) if (!rock(x, GATE)) k_cell(SX(x), SY(GATE), C_BLUE, p); }
    // the lamps
    for (int i = 0; i < G.nl; i++) { const Lamp *l = &G.lamp[i]; int x = SX(l->x >> 8), y = SY(l->y >> 8); if (x < -40 || x > SW + 40 || y < -40 || y > SH + 40) continue;
        if (l->st == L_DARK) { k_emit(x, y, C_BONE, 70 + (k_sin((int)K.tick * 9 + i * 300) * 50 >> 12)); continue; }      // a dark lamp is a glint, no more
        int p = 230 + (k_sin((int)K.tick * 7 + i * 200) * 26 >> 12); k_blob(x, y, C_BONE, l->st == L_HOME ? p : p + 90, l->st == L_HOME ? 5 : 4); }
    for (int k = 0; k < G.ns; k++) { const Ship *s = &G.s[k]; if (!s->alive) continue; int x = SX(s->x >> 8), y = SY(s->y >> 8), hx = k_cos(s->a), hy = k_sin(s->a);
        if (s->tow >= 0) { rope_pts(s->tow, s, &G.lamp[s->tow], pt); for (int i = 0; i < 4; i++) k_rope(pt[i][0], pt[i][1], pt[i + 1][0], pt[i + 1][1], PCOL[k], 60); }
        k_blob(x, y, PCOL[k], 80, 2);                             // the ship itself: a dim mark when it coasts, so it is never lost
        if (s->burn > 0) { int len = 10 + s->burn * 22 / 256 + k_vrr(0, 4); k_blob(x - (hx * 15 >> 12), y - (hy * 15 >> 12), PCOL[k], 160 + s->burn * 2, 4); k_blob(x - (hx * (12 + len) >> 12), y - (hy * (12 + len) >> 12), PCOL[k], 70 + s->burn, 3); }
        // the tow line's reach, shown when a lamp is near enough to matter, and the lamp it would take
        if (s->human || quiet() || K.demo) { int li = lamp_in_reach(s), near = 0;
            if (s->tow < 0) for (int i = 0; i < G.nl; i++) if (lamp_free(&G.lamp[i]) && adist(s->x >> 8, s->y >> 8, G.lamp[i].x >> 8, G.lamp[i].y >> 8) < REACH * 2) near = 1;
            if (s->tow < 0 && (near || s->throw_t)) k_ring(x, y, REACH, PCOL[k], li >= 0 ? 110 : 36 + s->throw_t * 6);
            if (s->tow < 0 && li >= 0) k_ring(SX(G.lamp[li].x >> 8), SY(G.lamp[li].y >> 8), 22 + k * 5, PCOL[k], 190); }
    }
    if (exit_mark(&ex, &ey)) k_blob(ex, ey, C_BLUE, 150 + (k_sin((int)K.tick * 14) * 60 >> 12), 3);
    if (G.state == ST_TITLE) k_menu_lights("PILOT LIGHT");
    else if (G.phase == PH_INTRO && G.t >= 60 && G.t < 150) { char d[2] = { (char)('3' - (G.t - 60) / 30), 0 }; int f = 30 - (G.t - 60) % 30; k_glow_text(400, d, C_BONE, 80 + f * 6); }
}
static void g_sharp(void) {
    int pt[5][2], ex, ey; char b[64], *e;
    // the night over the mouth
    if (G.cey < 0) for (int i = 0; i < 40; i++) { u32 h = hsh((u32)i, 99u); int x = (int)(h % (u32)G.WP), y = -4 - (int)((h >> 12) % 54u), v = 40 + (int)((h >> 20) % 70u); k_px(SX(x), SY(y), v, v, v + 20); }
    for (int i = 0; i < V.nlt; i++) if (V.lt[i].cone || !quiet()) motes(&V.lt[i]);       // behind the title only the flames' dust is drawn, and no grain: the words cost enough
    // the rock's edge, drawn sharp where it is lit
    int cx0 = k_clamp((G.cex - 8) / CS, 0, G.W - 1), cx1 = k_clamp((G.cex + SW + 8) / CS, 0, G.W - 1), cy0 = k_clamp((G.cey - 8) / CS, 0, G.H - 1), cy1 = k_clamp((G.cey + SH + 8) / CS, 0, G.H - 1);
    for (int cy = cy0; cy <= cy1; cy++) for (int cx = cx0; cx <= cx1; cx++) {
        int i = cy * MAXW + cx; const Cell *c = &CELL[i]; if (!c->n) continue;
        int v[4] = { MEM[0][i], MEM[1][i], MEM[2][i], 0 }; if (PBLUE[i]) v[3] = PERM[i]; else if (PERM[i] > v[2]) v[2] = PERM[i];
        if (!(v[0] | v[1] | v[2] | v[3])) continue;
        if (quiet()) for (int q = 0; q < 4; q++) v[q] = v[q] * 7 >> 4;
        int low = wall_low(v);
        for (int j = 0; j < c->n; j++) { int x0 = SX(cx * CS + c->x[j][0]), y0 = SY(cy * CS + c->y[j][0]), x1 = SX(cx * CS + c->x[j][1]), y1 = SY(cy * CS + c->y[j][1]);
            int top = 0; for (int q = 1; q < 4; q++) if (v[q] > v[top]) top = q;
            for (int q = 0; q < 4; q++) if (v[q] > low) k_seg(x0, y0, x1, y1, WCOL[q], v[q]);
            u32 h = hsh((u32)i, (u32)j + 31u);                    // the grain of the rock behind the edge: a few specks, so it is plain which side is stone
            for (int g = quiet() ? 5 : 0; g < 5; g++, h = h * 1664525u + 1013904223u) { int t = (int)(h >> 8 & 31), dp = 4 + (int)(h >> 14 & 15), a = v[top] * (30 - dp) / 34, col = WCOL[top];
                k_px(x0 + (x1 - x0) * t / 32 + c->ox * dp / 6, y0 + (y1 - y0) * t / 32 + c->oy * dp / 6, k_col8(col, 0) * a >> 8, k_col8(col, 1) * a >> 8, k_col8(col, 2) * a >> 8); } }
    }
    for (int i = 0; i < NEMB; i++) { const Ember *m = &V.em[i]; if (m->life <= 0) continue; int a = m->life > 20 ? 255 : m->life * 12, x = SX(m->x >> 8), y = SY(m->y >> 8), c = PCOL[m->k];
        k_px(x, y, k_col8(c, 0) * a >> 8, k_col8(c, 1) * a >> 8, k_col8(c, 2) * a >> 8); k_px(x + 1, y, k_col8(c, 0) * a >> 9, k_col8(c, 1) * a >> 9, k_col8(c, 2) * a >> 9); }
    for (int i = 0; i < G.nl; i++) { const Lamp *l = &G.lamp[i]; int x = SX(l->x >> 8), y = SY(l->y >> 8); if (x < -40 || x > SW + 40 || y < -40 || y > SH + 40) continue;
        if (l->st == L_DARK) { int a = 110 + (k_sin((int)K.tick * 9 + i * 300) * 70 >> 12); k_dot(x, y, C_BONE, a); continue; }
        if (l->st == L_HOME) k_seg(x, SY(l->top), x, y - 6, C_BONE, 70);                  // each lamp towed out hangs where it was found, on a thread from the roof
        k_dot(x, y, C_BONE, 256); k_circle(x, y, 5, C_BONE, 200); }
    for (int k = 0; k < G.ns; k++) { const Ship *s = &G.s[k]; if (!s->alive) continue;
        int x = SX(s->x >> 8), y = SY(s->y >> 8), hx = k_cos(s->a), hy = k_sin(s->a), c = PCOL[k];
        if (s->tow >= 0) { rope_pts(s->tow, s, &G.lamp[s->tow], pt); for (int i = 0; i < 4; i++) k_core(pt[i][0], pt[i][1], pt[i + 1][0], pt[i + 1][1], c, 150); }
        // a dart: nose, two fins and the engine between them
        int nx = x + (hx * 16 >> 12), ny = y + (hy * 16 >> 12), tx = x - (hx * 5 >> 12), ty = y - (hy * 5 >> 12);
        int lx = x + (k_cos(s->a + 400) * 14 >> 12), ly = y + (k_sin(s->a + 400) * 14 >> 12), rx = x + (k_cos(s->a - 400) * 14 >> 12), ry = y + (k_sin(s->a - 400) * 14 >> 12);
        k_core(nx, ny, lx, ly, c, 255); k_core(lx, ly, tx, ty, c, 200); k_core(tx, ty, rx, ry, c, 200); k_core(rx, ry, nx, ny, c, 255); k_dot(nx, ny, c, 256);
        if (s->burn > 0) { int len = 10 + s->burn * 22 / 256 + k_vrr(0, 5); k_core(tx, ty, x - (hx * (6 + len) >> 12), y - (hy * (6 + len) >> 12), c, 255); k_flare(x - (hx * 15 >> 12), y - (hy * 15 >> 12), c, 70 + s->burn * 130 / 256); }
        // which way it is drifting, and how fast: amber when rock met at that speed would break it
        int sp = k_sqrt((s64)s->vx * s->vx + (s64)s->vy * s->vy);
        if (sp > 150 && (s->human || quiet() || K.demo)) { int ux = s->vx * 256 / sp, uy = s->vy * 256 / sp, l0 = 24, l1 = 24 + sp / 20, hot = sp > CRASH;
            k_seg(x + (ux * l0 >> 8), y + (uy * l0 >> 8), x + (ux * l1 >> 8), y + (uy * l1 >> 8), hot ? C_AMBER : c, hot ? 230 : 110); }
        if (s->tow < 0 && (s->human || quiet() || K.demo)) { int li = lamp_in_reach(s); if (li >= 0) k_circle(SX(G.lamp[li].x >> 8), SY(G.lamp[li].y >> 8), 12 + k * 3, c, 170); }
        if (x < 0 || x >= SW || y < 0 || y >= SH) k_pip(k_clamp(x, 14, SW - 14), k_clamp(y, 14, SH - 14), c, 1);       // off the screen: a mark at the edge
    }
    if (exit_mark(&ex, &ey)) {                                    // the way out: an arrow at the edge of the screen
        int a = k_atan(SY(GATE - 60) - ey, SX(G.mx) - ex), tx = ex + (k_cos(a) * 16 >> 12), ty = ey + (k_sin(a) * 16 >> 12);
        for (int j = -1; j <= 1; j += 2) { int bx = ex + (k_cos(a + j * 330) * 14 >> 12), by = ey + (k_sin(a + j * 330) * 14 >> 12); k_core(tx, ty, bx, by, C_BLUE, 255); }
        k_dot(tx, ty, C_BLUE, 256); k_text(0, k_clamp(ex - 26, 12, SW - 70), ey > SH - 80 ? ey - 44 : ey + 14, "OUT", C_BLUE, 200); }
    if (G.state == ST_TITLE) {
        k_menu_sharp(&MENU, G.sel);
        int m = DUO_ROW, far = SV.far[m];                      // the bests of the mode the pointer is on
        if (far > 0) { e = k_num(k_put(b, "FURTHEST CAVE "), far); k_text(0, 30, 22, b, C_BONE, 130); }
        if (SV.run[m]) { e = k_time(k_put(b, "ALL SEVEN IN "), SV.run[m]); k_text_right(0, SW - 30, 22, b, C_BONE, 130); }
        return;
    }
    int top = 22, bot = SH - 50, Lx = 30, Rx = SW - 30;
    e = k_num(k_put(b, "CAVE "), G.cave + 1); k_text(0, Lx, top, b, C_BONE, 230);
    for (int i = 0; i < G.nl; i++) { const Lamp *l = &G.lamp[i]; k_pip(Lx + 8 + i * 20, top + 46, l->st == L_HOME && l->who >= 0 && G.mode == M_DUO ? PCOL[l->who] : C_BONE, l->st == L_HOME); }   // a pip a lamp: full when it is out
    k_time(b, G.time); k_text_mid(1, top - 8, b, C_BONE, 230);
    s32 best = SV.best[G.mode][G.cave]; if (best) { e = k_time(k_put(b, "BEST "), best); k_text_right(0, Rx, top, b, C_BONE, 150); }
    for (int i = 0; i < G.ships; i++) k_pip(Rx - 8 - i * 20, top + 46, G.mode == M_SOLO ? C_VIOLET : C_BONE, 1);                    // spare ships
    if (G.mode == M_DUO && !K.demo) for (int k = 0; k < 2; k++) if (!G.s[k].human) { if (k) k_text_right(0, Rx, bot, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", PCOL[k], 110); else k_text(0, Lx, bot, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", PCOL[k], 110); }
    (void)e;
}
const KitGame kit_game = { "Pilot Light", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, &SV, sizeof SV };
