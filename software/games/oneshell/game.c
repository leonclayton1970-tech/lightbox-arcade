// One Shell: a tank duel, seen from above. You own one shell. Fired, it bounces off five walls and then lies where it
// stops, and whoever drives over it owns it. A miss leaves you unarmed until you fetch one. Until its first bounce a
// shell is its owner's and hurts only the other tank; after that it turns amber and hurts anyone, its owner too.
// DUEL is first to five hits, a new arena each round, against a friend or the computer. One arena is dark: a tank
// shows there only by the light of a shell, a blast or its own gun. Twenty seconds into a round a spare shell is
// dropped in, and another at forty, so nobody wins by sitting on the only shell on the floor.
// LADDER is one player against a run of computer tanks, each sharper than the last, three lives, a best count kept.
//
// The stick: left and right turn the tank, up drives it forwards, down backwards; any button fires. I chose this over
// "push the stick the way you want to go" because the game is in the angle of the shot: with a stick that has eight
// directions, driving by direction leaves a tank only eight ways to aim, and a shot square on to a wall comes straight
// back. Turning gives every angle, and the dotted line shows the turn as it is made, so a newcomer sees what the
// stick does within a second.
//
// Light that means something, and where each idea came from (research notes, "Coded effects for the cabinet"):
//   The floor on springs (the kit's net; Geometry Wars' grid, as rebuilt in the Tuts+ article the notes cite). Every
//     bounce dents it and a blast throws it.
//   The freeze before the blast (Celeste freezes .05 to .1 s on a blow, read from its source; the notes suggest "a
//     3-frame freeze on hit, directional shake along the shot" for this game). The frame of the hit is held for a
//     tenth of a second, then the blast goes off, the picture is knocked along the line of the shot and the next
//     second runs slow.
//   Light that walls stop (classic effect 25, light and visibility, the cheap end of it: one sight line from each
//     shell to each tank). In the dark a shell lights a tank only if no wall stands between them. A tank that
//     moves there leaves faint tracks that fade in a second; one that stands still is gone.
//   The comet tail (effects 12 and 29, trails on a fading phosphor): the tail is the shell's last half second, and it
//     burns shorter with every bounce, so the tail's length is the bounces left. Each bounce also rings a note of a
//     five-note climb, so the count is heard.
// The computer drives through the same stick and button as a person. It fetches shells (going early to where one in
// flight will come to rest), gets off the road of a live one, steps off the other tank's dotted line, and aims
// straight or off one, two or three walls. Its dial is Tank.lazy, 0 sharpest to 22 dullest: slower thought, a longer
// held aim, a later start to a dodge, less lead on a moving tank and fewer walls deep. In the dark it knows only
// where the other tank was last lit. What winds a round up is patience(): the longer a round runs, the longer and
// more roundabout a shot the computer will take.
// The rules are whole numbers: places and speeds are pixels times 256, angles 1024 to a turn (kept sixteen times
// finer for a tank's heading). The walls never move, so a shell's whole way is worked out the moment it is fired;
// the dotted line, the computer's aim and the shell itself all come from the one function, trace().
#include "kit.h"

#define AX0 24                  // the arena's inside faces, pixels
#define AX1 936
#define AY0 60
#define AY1 700
#define TR 17                   // a tank, as the walls see it: a circle this big
#define SR 3                    // a shell
#define HITR 18                 // a shell this near a tank's middle has hit it
#define TAKE 28                 // a tank this near a spent shell takes it
#define SPEED 666               // a tank forwards, pixels/256 a frame
#define BACK 460                // and backwards
#define ACC 60
#define TURN0 10                // a turn starts this slow (sixteenths of an angle step a frame), for a fine aim
#define TURN1 150               // and builds to this
#define TURNUP 5
#define SHOT 1664               // a shell, pixels/256 a frame
#define MUZZLE 31               // a shell starts this far in front of the tank's middle
#define BOUNCES 5
#define SKID 46                 // a spent shell slides this far from its last wall
#define NSHELL 4
#define NWALL 16
#define TRAIL 32
#define SPARE 1200              // frames into a round when a spare shell is dropped in, and again at twice that
#define FREEZE 6                // frames the hit is held before the blast
#define CS 20                   // the floor as the computer sees it: cells this big, laid evenly about the middle
#define GW 46
#define GH 33
#define GX0 20
#define GY0 50
#define NARENA 6
#define LIVES 3
#define DIAL 12                 // how dull the computer is in a duel with a person at level scores (0 sharpest, 22 dullest): a guess
#define NMARK 12                // the tracks a tank leaves in the dark

enum { ST_TITLE, ST_PLAY };
enum { M_DUEL, M_LADDER };
enum { PH_INTRO, PH_LIVE, PH_HIT, PH_POINT, PH_END };
enum { S_NONE, S_LIVE, S_SPENT };
typedef struct { int x0, y0, x1, y1; } Rect;
// a shell's way: its start, then each wall it meets. Leg i runs from point i to point i + 1 along (dx, dy) of 4096.
typedef struct { s32 x[BOUNCES + 2], y[BOUNCES + 2], len[BOUNCES + 1]; int dx[BOUNCES + 1], dy[BOUNCES + 1], n; } Path;
typedef struct { int state, own, leg, age; s32 d, x, y, rx, ry; Path p; s16 tx[TRAIL], ty[TRAIL]; u8 tc[TRAIL]; } Shell;
typedef struct {
    s32 x, y; int v, a16, trate, tdir, alive, has, cool, human, ai, flash, lit, bumped;
    int seen_x, seen_y, seen_t;                                   // where it was last seen (in the dark that can be a while ago)
    // the computer's own
    int lazy, think, o_head, o_turn, o_drive, o_fire, hold, dodge, aim, aim_f, aim_leg, scan, mir, plan, plan_x, plan_y, roam_x, roam_y, roam_t;
    int stuck_t, stuck_x, stuck_y, unstick, undir;
} Tank;
typedef struct { const char *name; int dark; u16 base[3]; int sx, sy, sa, px, py, n; s16 w[4][4]; } Arena;
static struct {
    int state, mode, phase, t, sel, round, arena, clock, wins[2], rung, lives, side, new_best, first, replay;
    int struck, hx, hy, hdx, hdy, own_goal, kick, glow;
    Rect w[NWALL]; int nw;
    Tank tk[2]; Shell sh[NSHELL];
    struct { s16 x, y, t; } mark[2][NMARK]; int mark_n;
    u8 open[GW * GH]; u16 fld[2][GW * GH];
} G;
static struct { s32 best, won, played; } SV;                      // kept beside the game file
static const int RCOL[2] = { C_VIOLET, C_GREEN };
static const char *RNAME[2] = { "VIOLET", "GREEN" };
static const int NOTE[BOUNCES] = { 294, 349, 440, 523, 587 };     // D F A C D: each bounce rings the next, the fifth closes it
// Each arena is given as half its walls; the other half is the same turned half way round the middle, so neither
// side is favoured. sx, sy, sa: where violet starts and which way it faces. px, py: where a spare shell is dropped.
static const Arena ARENA[NARENA] = {
    { "FOUR POSTS", 0, { 56, 132, 196 }, 104, 380, 0, 480, 150, 3, { { 236, 196, 64, 64 }, { 236, 500, 64, 64 }, { 466, 296, 28, 168 } } },
    { "THE GATES", 0, { 40, 140, 170 }, 116, 380, 0, 480, 200, 4, { { 300, 60, 28, 180 }, { 300, 324, 28, 112 }, { 300, 520, 28, 180 }, { 452, 352, 56, 56 } } },
    { "THE CROSS", 0, { 76, 116, 200 }, 110, 160, 0, 400, 290, 3, { { 320, 366, 320, 28 }, { 466, 210, 28, 340 }, { 170, 490, 130, 28 } } },
    { "THE DARK", 1, { 12, 26, 44 }, 104, 380, 0, 480, 200, 3, { { 150, 236, 300, 28 }, { 444, 344, 72, 72 }, { 700, 180, 56, 56 } } },
    { "THE BARS", 0, { 50, 150, 150 }, 120, 200, 256, 480, 250, 2, { { 288, 60, 28, 400 }, { 420, 366, 120, 28 } } },
    { "THE KEEP", 0, { 90, 104, 190 }, 110, 200, 0, 480, 380, 4, { { 330, 236, 110, 28 }, { 520, 236, 110, 28 }, { 330, 264, 28, 76 }, { 330, 420, 28, 76 } } },
};
static const KTune T_TITLE = { 70, { 50, 48, 46, 45 }, { 1, 0, 0, 1 }, 0x0001, 0x0410, 0x0000, 0x0000, { 0, 2, 1, 2, 3, 2, 1, 0 }, 220, 120 };
static const KTune T_DUEL = { 104, { 50, 50, 46, 48 }, { 1, 1, 0, 0 }, 0x1111, 0x2484, 0x0101, 0x4444, { 0, 2, 3, 2, 0, 1, 2, 4 }, 120, 110 };
static const KTune T_LADDER = { 120, { 45, 48, 50, 43 }, { 1, 0, 1, 0 }, 0x5151, 0x8a22, 0x1111, 0x4444, { 2, 0, 1, 3, 2, 4, 1, 0 }, 110, 120 };
static const KMenu MENU = { 3, { "1 PLAYER  DUEL VS COMPUTER", "2 PLAYERS  DUEL", "1 PLAYER  LADDER" },
    { "FIRST TO FIVE HITS AGAINST THE COMPUTER.", "FIRST TO FIVE HITS. PLAYER 1 IS VIOLET. PLAYER 2 IS GREEN.", "ALONE. EACH TANK IS SHARPER THAN THE LAST. HOW HIGH?" },
    "LEFT AND RIGHT TURN. UP DRIVES. ANY BUTTON FIRES.", "ONE SHELL. MISS, THEN FETCH IT. AMBER HURTS YOU TOO.", 84 };

static int adiff(int a, int b) { return ((a - b + 512) & 1023) - 512; }      // from heading b round to heading a, the short way
static int quiet(void) { return G.state == ST_TITLE; }
static int pan_of(s32 x8) { return k_clamp(((x8 >> 8) - AX0) * 256 / (AX1 - AX0), 24, 232); }
static void snd(int type, int f, int f2, int ms, int gain, s32 x8) { k_snd(type, f, f2, ms, quiet() ? gain / 4 : gain, pan_of(x8)); }
static int dark_now(void) { return ARENA[G.arena].dark && G.phase == PH_LIVE; }

// ---- the walls, and the way a shell goes among them
static int blocked(s32 x, s32 y) {                                // would a tank's middle here be in a wall?
    for (int i = 0; i < G.nw; i++) { const Rect *r = &G.w[i]; if (x > (r->x0 - TR) * 256 && x < (r->x1 + TR) * 256 && y > (r->y0 - TR) * 256 && y < (r->y1 + TR) * 256) return 1; }
    return 0;
}
// does the straight line between two places (pixels) miss every wall, each wall grown by so much?
static int seg_clear(int x0, int y0, int x1, int y1, int grow) {
    int dx = x1 - x0, dy = y1 - y0;
    for (int i = 0; i < G.nw; i++) { const Rect *r = &G.w[i]; int X0 = r->x0 - grow, X1 = r->x1 + grow, Y0 = r->y0 - grow, Y1 = r->y1 + grow; s64 lo = 0, hi = 65536, a, b;
        if (dx == 0) { if (x0 <= X0 || x0 >= X1) continue; }
        else { a = (s64)(X0 - x0) * 65536 / dx; b = (s64)(X1 - x0) * 65536 / dx; if (a > b) { s64 s = a; a = b; b = s; } if (a > lo) lo = a; if (b < hi) hi = b; }
        if (dy == 0) { if (y0 <= Y0 || y0 >= Y1) continue; }
        else { a = (s64)(Y0 - y0) * 65536 / dy; b = (s64)(Y1 - y0) * 65536 / dy; if (a > b) { s64 s = a; a = b; b = s; } if (a > lo) lo = a; if (b < hi) hi = b; }
        if (lo < hi) return 0; }
    return 1;
}
// From a place along (dx, dy) to the first wall: how far, where, and which kind of face (0 upright, 1 level).
// A start within an eighth of a pixel of a face it is heading into counts as on it, so no rounding lets a shell through.
#define EPS 32
static s32 ray(s32 px, s32 py, int dx, int dy, int *axis, s32 *hx, s32 *hy) {
    s64 best = (s64)4000 * 256, t, o; int ax = -1; s32 face = 0;
    for (int i = 0; i < G.nw; i++) { const Rect *r = &G.w[i]; s32 X0 = (r->x0 - SR) * 256, X1 = (r->x1 + SR) * 256, Y0 = (r->y0 - SR) * 256, Y1 = (r->y1 + SR) * 256;
        if (dx > 0 && px < X0 + EPS) { t = (s64)(X0 - px) * 4096 / dx; if (t < 0) t = 0; o = py + dy * t / 4096; if (t < best && o >= Y0 && o <= Y1) { best = t; ax = 0; face = X0; } }
        if (dx < 0 && px > X1 - EPS) { t = (s64)(px - X1) * 4096 / -dx; if (t < 0) t = 0; o = py + dy * t / 4096; if (t < best && o >= Y0 && o <= Y1) { best = t; ax = 0; face = X1; } }
        if (dy > 0 && py < Y0 + EPS) { t = (s64)(Y0 - py) * 4096 / dy; if (t < 0) t = 0; o = px + dx * t / 4096; if (t < best && o >= X0 && o <= X1) { best = t; ax = 1; face = Y0; } }
        if (dy < 0 && py > Y1 - EPS) { t = (s64)(py - Y1) * 4096 / -dy; if (t < 0) t = 0; o = px + dx * t / 4096; if (t < best && o >= X0 && o <= X1) { best = t; ax = 1; face = Y1; } } }
    if (ax < 0) { *axis = 0; *hx = px; *hy = py; return 0; }       // the arena is closed, so this is never reached
    *hx = ax == 0 ? face : px + (s32)(dx * best / 4096); *hy = ax == 1 ? face : py + (s32)(dy * best / 4096); *axis = ax;
    return (s32)best;
}
// the way a shell fired from a place at a heading would go: so many legs of it
static void trace(Path *p, s32 x, s32 y, int a, int legs) {
    int dx = k_cos(a), dy = k_sin(a), axis; p->x[0] = x; p->y[0] = y; p->n = legs;
    for (int i = 0; i < legs; i++) { p->dx[i] = dx; p->dy[i] = dy; p->len[i] = ray(x, y, dx, dy, &axis, &x, &y); p->x[i + 1] = x; p->y[i + 1] = y; if (axis) dy = -dy; else dx = -dx; }
}
// how near a place comes to a stretch of line (all pixels), and how far along the stretch the nearest point is, of 256
static int seg_dist(int px, int py, int ax, int ay, int bx, int by, int *u) {
    int vx = bx - ax, vy = by - ay; s64 l2 = (s64)vx * vx + (s64)vy * vy, dot = (s64)(px - ax) * vx + (s64)(py - ay) * vy;
    int t = l2 == 0 || dot <= 0 ? 0 : dot >= l2 ? 256 : (int)(dot * 256 / l2), cx = ax + vx * t / 256, cy = ay + vy * t / 256;
    *u = t; return k_sqrt((s64)(px - cx) * (px - cx) + (s64)(py - cy) * (py - cy));
}

// ---- an arena: its walls, its light (drawn once and kept), and the cells of floor a tank can stand in
static void add_wall(int x, int y, int w, int h) { if (G.nw < NWALL) G.w[G.nw++] = (Rect){ x, y, x + w, y + h }; }
static void arena_set(int n) {
    const Arena *A = &ARENA[n]; int e = A->dark ? 56 : 128, f = A->dark ? 7 : 16;
    G.arena = n; G.nw = 0;
    add_wall(-200, -200, AX0 + 200, 1120); add_wall(AX1, -200, 200, 1120); add_wall(-200, -200, 1360, AY0 + 200); add_wall(-200, AY1, 1360, 200);
    for (int i = 0; i < A->n; i++) { int x = A->w[i][0], y = A->w[i][1], w = A->w[i][2], h = A->w[i][3], mx = SW - x - w, my = AY0 + AY1 - y - h;
        add_wall(x, y, w, h); if (mx != x || my != y) add_wall(mx, my, w, h); }
    for (int c = 0; c < 3; c++) K.base[c] = A->base[c];
    if (G.state == ST_TITLE) k_net_off(); else k_net_on(80);      // the floor on springs is the dearest thing in the frame (2.0 ms on the cabinet at 40, 1.3 at 80; it was 60 here):
                                                                  // coarse in play, and behind the menu the kit's plain lines stand in (docs/KIT.md, Speed)
    k_static_begin();
    for (int x = AX0 - 2; x <= AX1; x += 4) { k_cell(x, AY0 - 2, C_BLUE, e); k_cell(x, AY1, C_BLUE, e); }
    for (int y = AY0 - 2; y <= AY1; y += 4) { k_cell(AX0 - 2, y, C_BLUE, e); k_cell(AX1, y, C_BLUE, e); }
    for (int i = 4; i < G.nw; i++) { const Rect *r = &G.w[i];
        for (int y = r->y0 + 4; y < r->y1 - 2; y += 4) k_hrow(r->x0 + 4, r->x1 - 6, y, C_BLUE, f, 128);
        for (int x = r->x0; x < r->x1; x += 4) { k_cell(x, r->y0, C_BLUE, e); k_cell(x, r->y1 - 2, C_BLUE, e); }
        for (int y = r->y0 + 4; y < r->y1 - 2; y += 4) { k_cell(r->x0, y, C_BLUE, e); k_cell(r->x1 - 2, y, C_BLUE, e); } }
    k_static_end();
    for (int j = 0; j < GH; j++) for (int i = 0; i < GW; i++) G.open[j * GW + i] = !blocked((GX0 + i * CS + CS / 2) * 256, (GY0 + j * CS + CS / 2) * 256);
}

// ---- finding the way: how many cells each cell of floor is from where a tank wants to be
static int cell_x(int c) { return GX0 + (c % GW) * CS + CS / 2; }
static int cell_y(int c) { return GY0 + (c / GW) * CS + CS / 2; }
static int walk_clear(int x0, int y0, int x1, int y1) { return seg_clear(x0, y0, x1, y1, TR - 2); }
static int near_open(int px, int py) {                            // the open cell nearest a place
    int ci = k_clamp((px - GX0) / CS, 0, GW - 1), cj = k_clamp((py - GY0) / CS, 0, GH - 1), best = -1, bd = 1 << 30;
    if (G.open[cj * GW + ci]) return cj * GW + ci;
    for (int j = cj - 2; j <= cj + 2; j++) for (int i = ci - 2; i <= ci + 2; i++) { if (i < 0 || j < 0 || i >= GW || j >= GH || !G.open[j * GW + i]) continue;
        int dx = cell_x(j * GW + i) - px, dy = cell_y(j * GW + i) - py, d = dx * dx + dy * dy; if (d < bd) { bd = d; best = j * GW + i; } }
    return best;
}
static void field_to(int k, int px, int py) {
    u16 *d = G.fld[k]; static u16 q[GW * GH]; int head = 0, tail = 0, c = near_open(px, py);
    memset(d, 0xff, sizeof G.fld[k]); if (c < 0) return;
    d[c] = 0; q[tail++] = (u16)c;
    while (head < tail) { int u = q[head++], i = u % GW, j = u / GW; u16 nd = (u16)(d[u] + 1);
        if (i > 0 && G.open[u - 1] && d[u - 1] == 0xffff) { d[u - 1] = nd; q[tail++] = (u16)(u - 1); }
        if (i < GW - 1 && G.open[u + 1] && d[u + 1] == 0xffff) { d[u + 1] = nd; q[tail++] = (u16)(u + 1); }
        if (j > 0 && G.open[u - GW] && d[u - GW] == 0xffff) { d[u - GW] = nd; q[tail++] = (u16)(u - GW); }
        if (j < GH - 1 && G.open[u + GW] && d[u + GW] == 0xffff) { d[u + GW] = nd; q[tail++] = (u16)(u + GW); } }
}
// the place to drive at now: as far down the way as the tank can go in a straight line
static int steer(int k, int gx, int gy, int *ox, int *oy) {
    const Tank *t = &G.tk[k]; const u16 *d = G.fld[k]; int mx = t->x >> 8, my = t->y >> 8, ci = k_clamp((mx - GX0) / CS, 0, GW - 1), cj = k_clamp((my - GY0) / CS, 0, GH - 1), cur = -1, f = k ? -1 : 1;
    // f: green looks at its cells in the opposite order, so that where two ways are as good each side makes the same choice seen from its own end
    for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) { int i = ci + f * u, j = cj + f * v, c = j * GW + i; if (i < 0 || j < 0 || i >= GW || j >= GH || d[c] == 0xffff) continue;
        if ((cur < 0 || d[c] < d[cur]) && walk_clear(mx, my, cell_x(c), cell_y(c))) cur = c; }
    if (cur < 0) return 0;
    for (int s = 0; s < 14 && d[cur]; s++) { int n = cur;
        for (int e = 0; e < 4; e++) { int i = cur % GW + (e < 2 ? f * (e ? 1 : -1) : 0), j = cur / GW + (e < 2 ? 0 : f * (e == 3 ? 1 : -1)); if (i >= 0 && j >= 0 && i < GW && j < GH && d[j * GW + i] < d[n]) n = j * GW + i; }
        if (n == cur || !walk_clear(mx, my, cell_x(n), cell_y(n))) break;
        cur = n; }
    if (d[cur] == 0 && walk_clear(mx, my, gx, gy)) { *ox = gx; *oy = gy; } else { *ox = cell_x(cur); *oy = cell_y(cur); }
    return 1;
}

// ---- shells
static void shell_at(const Shell *s, s32 *x, s32 *y) { *x = s->p.x[s->leg] + (s32)((s64)s->p.dx[s->leg] * s->d / 4096); *y = s->p.y[s->leg] + (s32)((s64)s->p.dy[s->leg] * s->d / 4096); }
static int shell_col(const Shell *s) { return s->state == S_SPENT ? C_BONE : s->leg == 0 ? RCOL[s->own] : C_AMBER; }
static void bounce(Shell *s) {                                    // the shell has just met the wall at the end of a leg
    int n = s->leg, last = n >= BOUNCES, x = s->p.x[n] >> 8, y = s->p.y[n] >> 8, col = last ? C_BONE : C_AMBER, back = k_atan(s->p.dy[n], s->p.dx[n]);
    snd(3, NOTE[n - 1], NOTE[n - 1] * 2, 380 + n * 70, 96, s->p.x[n]);
    k_boom(x, y, col, 64 + n * 6); k_net_push(x, y, 800, 100);
    for (int i = 0; i < 9; i++) { int a = back + k_vrr(-170, 170); int v = k_vrr(260, 1200); int life = k_vrr(12, 30); k_spark(s->p.x[n], s->p.y[n], k_cos(a) * v >> 12, k_sin(a) * v >> 12, life, i & 1 ? col : C_BONE, 0); }
    if (last) {                                                   // the fifth: it is spent, and slides to rest a little way off the wall
        s32 skid = k_clamp(s->p.len[n] - 8 * 256, 0, SKID * 256);
        s->state = S_SPENT; s->age = 0; s->x = s->p.x[n]; s->y = s->p.y[n]; s->rx = s->x + (s32)((s64)s->p.dx[n] * skid / 4096); s->ry = s->y + (s32)((s64)s->p.dy[n] * skid / 4096);
        snd(4, 587, 220, 300, 46, s->x);
    }
}
static void shell_step(Shell *s) {
    if (s->state == S_NONE) return;
    if (s->state == S_SPENT) { s->x += (s->rx - s->x) / 5; s->y += (s->ry - s->y) / 5; }
    else { s->d += SHOT;
        while (s->state == S_LIVE && s->d >= s->p.len[s->leg]) { s->d -= s->p.len[s->leg]; s->leg++; bounce(s); }
        if (s->state == S_LIVE) shell_at(s, &s->x, &s->y); }
    s->age++;
    for (int i = TRAIL - 1; i > 0; i--) { s->tx[i] = s->tx[i - 1]; s->ty[i] = s->ty[i - 1]; s->tc[i] = s->tc[i - 1]; }
    s->tx[0] = (s16)(s->x >> 8); s->ty[0] = (s16)(s->y >> 8); s->tc[0] = (u8)shell_col(s);
}
static int tail_of(const Shell *s) {                              // how much of the tail shows: less with every bounce
    int n = s->state == S_SPENT ? 6 - s->age : 6 + 5 * (BOUNCES - s->leg); if (n > s->age) n = s->age;
    return n < 0 ? 0 : n > TRAIL - 1 ? TRAIL - 1 : n;
}
static Shell *shell_new(void) { for (int i = 0; i < NSHELL; i++) if (G.sh[i].state == S_NONE) { memset(&G.sh[i], 0, sizeof G.sh[i]); return &G.sh[i]; } return 0; }
static void shoot(int k) {
    Tank *t = &G.tk[k]; Shell *s = shell_new(); if (!s) return;
    int a = t->a16 >> 4;
    trace(&s->p, t->x, t->y, a, BOUNCES + 1);
    s->state = S_LIVE; s->own = k; s->leg = 0; s->d = MUZZLE * 256 < s->p.len[0] ? MUZZLE * 256 : s->p.len[0]; shell_at(s, &s->x, &s->y);
    s->rx = s->p.x[BOUNCES]; s->ry = s->p.y[BOUNCES];
    for (int i = 0; i < TRAIL; i++) { s->tx[i] = (s16)(s->x >> 8); s->ty[i] = (s16)(s->y >> 8); s->tc[i] = (u8)RCOL[k]; }
    t->has = 0; t->cool = 24; t->flash = 9; t->v -= 260; if (t->v < -BACK) t->v = -BACK;          // the gun kicks the tank back
    k_net_push(s->x >> 8, s->y >> 8, 700, 90);
    for (int i = 0; i < 7; i++) { int sa = a + k_vrr(-90, 90); int v = k_vrr(500, 1500); k_spark(s->x, s->y, k_cos(sa) * v >> 12, k_sin(sa) * v >> 12, 14, C_BONE, 0); }
    snd(1, 260, 50, 200, 190, t->x); snd(6, 300, 1500, 150, 50, t->x);
    k_note("tank %d fires at heading %d, clock %d", k, a, G.clock);
}

// ---- tanks
static void tank_put(int k) {
    const Arena *A = &ARENA[G.arena]; Tank *t = &G.tk[k]; int human = t->human, ai = t->ai, lazy = t->lazy;
    memset(t, 0, sizeof *t); t->human = human; t->ai = ai; t->lazy = lazy;
    t->x = (k ? SW - A->sx : A->sx) * 256; t->y = (k ? AY0 + AY1 - A->sy : A->sy) * 256; t->a16 = ((A->sa + k * 512) & 1023) * 16;
    t->alive = 1; t->has = 1; t->cool = 20; t->lit = 256; t->trate = TURN0; t->seen_x = t->x >> 8; t->seen_y = t->y >> 8;
    t->aim = -1; t->o_head = -1; t->think = k_rr(1, 12 + lazy); t->scan = k_rr(0, 1023); t->mir = k_rr(0, G.nw * 4 - 1); t->roam_x = t->x >> 8; t->roam_y = t->y >> 8; t->stuck_x = t->x >> 8; t->stuck_y = t->y >> 8;
}
static void tank_step(int k, int pad, int fire) {
    Tank *t = &G.tk[k]; if (!t->alive) return;
    int turn = (pad & P_RIGHT ? 1 : 0) - (pad & P_LEFT ? 1 : 0), want = pad & P_UP ? SPEED : pad & P_DOWN ? -BACK : 0, hit = 0;
    if (turn && turn == t->tdir) { t->trate += TURNUP; if (t->trate > TURN1) t->trate = TURN1; } else t->trate = TURN0;
    t->tdir = turn; t->a16 = (t->a16 + turn * t->trate) & 16383;
    t->v += k_clamp(want - t->v, -ACC, ACC);
    int a = t->a16 >> 4; s32 dx = k_cos(a) * t->v / 4096, dy = k_sin(a) * t->v / 4096;
    if (dx) { if (blocked(t->x + dx, t->y)) hit = 1; else t->x += dx; }
    if (dy) { if (blocked(t->x, t->y + dy)) hit = 1; else t->y += dy; }
    if (hit && !t->bumped && dark_now()) {                        // in the dark a tank that runs into a wall strikes a light
        t->lit = t->lit > 150 ? t->lit : 150; snd(2, 0, 0, 40, 50, t->x);
        for (int i = 0; i < 5; i++) { int sa = k_vrr(0, 1023); k_spark(t->x, t->y, k_cos(sa) * 500 >> 12, k_sin(sa) * 500 >> 12, 14, RCOL[k], 0); } }
    t->bumped = hit;
    if (t->cool > 0) t->cool--;
    if (t->flash > 0) t->flash--;
    if (fire && G.phase == PH_LIVE) { if (t->has && !t->cool) shoot(k); else if (!t->has && !t->ai) snd(2, 0, 0, 26, 44, t->x); }   // an empty gun clicks
}

// ---- the computer in a tank
// How near the shells that can hurt tank k will pass to a place within so many frames, and when. With aim set, the
// other tank's gun counts as a shell about to be fired.
static int danger(int k, int x, int y, int frames, int aim, int *when) {
    int best = 9999, u; *when = 9999;
    for (int i = 0; i < NSHELL; i++) { const Shell *s = &G.sh[i]; if (s->state != S_LIVE) continue;
        s32 reach = frames * SHOT, gone = 0;
        for (int leg = s->leg; leg < BOUNCES && reach > 0; leg++) { s32 from = leg == s->leg ? s->d : 0, to = s->p.len[leg]; if (to - from > reach) to = from + reach;
            if (leg > 0 || s->own != k) {
                int ax = (s->p.x[leg] + (s32)((s64)s->p.dx[leg] * from / 4096)) >> 8, ay = (s->p.y[leg] + (s32)((s64)s->p.dy[leg] * from / 4096)) >> 8;
                int bx = (s->p.x[leg] + (s32)((s64)s->p.dx[leg] * to / 4096)) >> 8, by = (s->p.y[leg] + (s32)((s64)s->p.dy[leg] * to / 4096)) >> 8, d = seg_dist(x, y, ax, ay, bx, by, &u);
                if (d < best) { best = d; *when = (int)((gone + (s64)(to - from) * u / 256) / SHOT); } }
            gone += to - from; reach -= to - from; } }
    const Tank *foe = &G.tk[1 - k];
    if (aim && foe->alive && foe->has && foe->lit > 50) { Path p; s32 gone = 0; trace(&p, foe->x, foe->y, foe->a16 >> 4, 2);
        for (int i = 0; i < 2; i++) { int d = seg_dist(x, y, p.x[i] >> 8, p.y[i] >> 8, p.x[i + 1] >> 8, p.y[i + 1] >> 8, &u);
            if (d < best) { best = d; *when = 6 + (int)((gone + (s64)p.len[i] * u / 256) / SHOT); } gone += p.len[i]; } }
    return best;
}
// Would a shell fired now at this heading reach the other tank? 0 for no, else the leg it lands on, counted from 1,
// and how many frames it takes. A way that comes back through the firing tank first is no way at all.
static int try_shot(int k, int a, int legs, int slack, int *frames) {
    const Tank *me = &G.tk[k], *foe = &G.tk[1 - k]; Path p; int mx = me->x >> 8, my = me->y >> 8, u, lead = foe->lit > 50 ? 256 - me->lazy * 10 : 0; s32 gone = 0;
    s32 vx = k_cos(foe->a16 >> 4) * foe->v / 4096, vy = k_sin(foe->a16 >> 4) * foe->v / 4096;
    trace(&p, me->x, me->y, a, legs);
    for (int i = 0; i < legs; i++) { int ax = p.x[i] >> 8, ay = p.y[i] >> 8, bx = p.x[i + 1] >> 8, by = p.y[i + 1] >> 8, f = (int)((gone + p.len[i] / 2) / SHOT), d = 0;
        for (int pass = 0; pass < 2; pass++) {                    // where the other tank will be when the shell gets there, near enough
            int fx = foe->seen_x + (int)((s64)vx * f * lead / 65536), fy = foe->seen_y + (int)((s64)vy * f * lead / 65536);
            d = seg_dist(fx, fy, ax, ay, bx, by, &u); f = (int)((gone + (s64)p.len[i] * u / 256) / SHOT); }
        if (d < HITR - 5 + slack) { if (i > 0 && seg_dist(mx, my, ax, ay, ax + (bx - ax) * u / 256, ay + (by - ay) * u / 256, &u) < TR + 8) return 0; *frames = f; return i + 1; }
        if (i > 0 && seg_dist(mx, my, ax, ay, bx, by, &u) < TR + 8) return 0;
        gone += p.len[i]; }
    return 0;
}
static int legs_of(const Tank *t) { return t->lazy <= 4 ? 4 : t->lazy <= 10 ? 3 : t->lazy <= 16 ? 2 : 1; }   // how many walls deep it can think
// How long a shot it will take, in frames of flight. Early in a round only a short straight one; the longer the
// round has run, the longer the shot and the more walls it may go by way of. This is what winds a round up.
static int patience(const Tank *t, const Tank *foe, int leg) { int lim = leg == 1 ? 50 + G.clock / 16 : leg == 2 ? 56 + G.clock / 12 : 36 + G.clock / 8; (void)t; return foe->has ? lim : lim * 3 / 4; }
static void consider(int k, int a, int legs) {
    Tank *t = &G.tk[k]; int f, r = try_shot(k, a & 1023, legs, 0, &f); if (!r) return;
    f += k_abs(adiff(a, t->a16 >> 4)) / 6;                        // the turn takes time too
    if (t->aim < 0 || f + 6 < t->aim_f) { t->aim = a & 1023; t->aim_f = f; t->aim_leg = r; }
}
static void find_shot(int k, int legs) {
    Tank *t = &G.tk[k]; const Tank *foe = &G.tk[1 - k]; int mx = t->x >> 8, my = t->y >> 8, f;
    if (t->aim >= 0) {                                            // is the way found before still there, or just beside where it was?
        static const signed char TRY[9] = { 0, -3, 3, -6, 6, -10, 10, -15, 15 }; int ok = 0;
        for (int i = 0; i < 9 && !ok; i++) { int a = (t->aim + TRY[i]) & 1023, r = try_shot(k, a, legs, 0, &f); if (r) { t->aim = a; t->aim_f = f + k_abs(adiff(a, t->a16 >> 4)) / 6; t->aim_leg = r; ok = 1; } }
        if (!ok) t->aim = -1; }
    consider(k, k_atan(foe->seen_y - my, foe->seen_x - mx), legs);                       // straight at it
    if (legs > 1) for (int i = 0; i < 6; i++) {                   // off one wall: aim at the other tank's reflection in a face
        const Rect *r = &G.w[t->mir / 4]; int face = t->mir % 4, ix = foe->seen_x, iy = foe->seen_y; t->mir = (t->mir + 1) % (G.nw * 4);
        if (face == 0) ix = 2 * (r->x0 - SR) - ix; else if (face == 1) ix = 2 * (r->x1 + SR) - ix; else if (face == 2) iy = 2 * (r->y0 - SR) - iy; else iy = 2 * (r->y1 + SR) - iy;
        consider(k, k_atan(iy - my, ix - mx), legs); }
    if (legs > 2) for (int i = 0; i < 6; i++) { consider(k, t->scan, legs); t->scan = (t->scan + 67) & 1023; }   // off two or three: sweep every heading in time
}
static const signed char OT[7] = { 0, 0, -1, 1, -1, 1, 0 }, OD[7] = { 1, -1, 1, 1, -1, -1, 0 };   // ways to get out of the way: turn, drive
static int dodge_pick(int k, int when, int aim) {
    const Tank *t = &G.tk[k]; int T = k_clamp(when, 8, 44), best = 6, bs = -1, w;
    for (int o = 0; o < 7; o++) { s32 x = t->x, y = t->y; int v = t->v, a16 = t->a16, rate = TURN0, want = OD[o] > 0 ? SPEED : OD[o] < 0 ? -BACK : 0;
        for (int f = 0; f < T; f++) { if (OT[o]) { a16 = (a16 + OT[o] * rate) & 16383; rate = rate + TURNUP > TURN1 ? TURN1 : rate + TURNUP; }
            v += k_clamp(want - v, -ACC, ACC); s32 dx = k_cos(a16 >> 4) * v / 4096, dy = k_sin(a16 >> 4) * v / 4096;
            if (!blocked(x + dx, y)) x += dx; if (!blocked(x, y + dy)) y += dy; }
        int d = danger(k, x >> 8, y >> 8, 90, aim, &w); if (d > TR + 44) d = TR + 44;
        int s = d * 8 - (OT[o] ? 3 : 0) + (o == t->dodge ? 4 : 0);
        if (s > bs) { bs = s; best = o; } }
    return best;
}
static void ai_think(int k) {
    Tank *t = &G.tk[k]; const Tank *foe = &G.tk[1 - k]; int mx = t->x >> 8, my = t->y >> 8, when, d, gx, gy, ox, oy;
    t->o_head = -1; t->o_turn = 0; t->o_drive = 0; t->o_fire = 0;
    if (t->unstick > 0) { t->o_turn = t->undir; t->o_drive = -1; return; }
    // a shell is on its way here: get off its road
    d = danger(k, mx, my, 80, 0, &when);
    if (d < TR + 12 && when <= 52 - t->lazy * 2) { t->dodge = dodge_pick(k, when, 0); t->o_turn = OT[t->dodge]; t->o_drive = OD[t->dodge]; return; }
    // a shell to fire: is there a way to the other tank, straight or off the walls?
    if (t->has && foe->alive && foe->seen_t < 150) { find_shot(k, legs_of(t)); if (t->aim >= 0 && t->aim_f <= patience(t, foe, t->aim_leg)) { t->o_head = t->aim; t->o_fire = 1; return; } }
    else t->aim = -1;
    // the other tank's gun is on me: step off its line
    if (t->lazy <= 12 && (d = danger(k, mx, my, 80, 1, &when)) < TR + 6) { t->dodge = dodge_pick(k, when, 1); t->o_turn = OT[t->dodge]; t->o_drive = OD[t->dodge]; return; }
    t->dodge = -1;
    // somewhere to go: with a shell, after the other tank; without, to the nearest shell on the floor, or where one in flight will come to rest
    if (t->has) {
        if (foe->seen_t < 240) { gx = foe->seen_x; gy = foe->seen_y; }
        else { if (--t->roam_t <= 0) { int c = k_rr(0, GW * GH - 1); if (G.open[c]) { t->roam_x = cell_x(c); t->roam_y = cell_y(c); t->roam_t = 60; } } gx = t->roam_x; gy = t->roam_y; }   // lost in the dark: go looking
    } else { int bd = 1 << 30; gx = mx; gy = my;
        for (int i = 0; i < NSHELL; i++) { const Shell *s = &G.sh[i]; if (s->state == S_NONE) continue;
            int sx = s->rx >> 8, sy = s->ry >> 8, dd = k_abs(sx - mx) + k_abs(sy - my) + (s->state == S_LIVE ? 200 : 0); if (dd < bd) { bd = dd; gx = sx; gy = sy; } } }
    if (--t->plan <= 0 || k_abs(gx - t->plan_x) + k_abs(gy - t->plan_y) > 50) { field_to(k, gx, gy); t->plan = 10; t->plan_x = gx; t->plan_y = gy; }
    if (t->has && foe->seen_t < 30 && k_abs(gx - mx) + k_abs(gy - my) < 230 && seg_clear(mx, my, gx, gy, 0)) { t->o_head = k_atan(gy - my, gx - mx); return; }   // near enough: stand and aim
    if (steer(k, gx, gy, &ox, &oy) && k_abs(ox - mx) + k_abs(oy - my) > 5) { t->o_head = k_atan(oy - my, ox - mx); t->o_drive = 1; }
}
static int ai_pad(int k, int *fire) {
    Tank *t = &G.tk[k]; const Tank *foe = &G.tk[1 - k]; int pad = 0, a = t->a16 >> 4, f;
    *fire = 0;
    if (t->unstick > 0) t->unstick--;
    if (--t->think <= 0) { t->think = 2 + t->lazy / 3 + k_rr(0, 1); ai_think(k); }
    if (t->o_head >= 0) { int df = adiff(t->o_head, a);
        if (df > 1) pad |= P_RIGHT; else if (df < -1) pad |= P_LEFT;
        if (t->o_drive > 0 && k_abs(df) < 190) pad |= P_UP; }
    else { if (t->o_turn > 0) pad |= P_RIGHT; else if (t->o_turn < 0) pad |= P_LEFT; if (t->o_drive > 0) pad |= P_UP; else if (t->o_drive < 0) pad |= P_DOWN; }
    // the gun: fire when the shell would land, having held the aim for as long as its hands are slow
    if (t->o_fire && t->has && !t->cool && G.phase == PH_LIVE) { int r = try_shot(k, a, legs_of(t), t->lazy / 2, &f);
        if (r && f <= patience(t, foe, r)) { if (++t->hold > t->lazy) *fire = 1; } else if (t->hold > 0) t->hold--; }
    else t->hold = 0;
    // driving and going nowhere: back off and turn
    if (++t->stuck_t >= 70) { int mx = t->x >> 8, my = t->y >> 8;
        if ((pad & (P_UP | P_DOWN)) && k_abs(mx - t->stuck_x) + k_abs(my - t->stuck_y) < 12 && t->unstick <= 0) { t->unstick = 26; t->undir = k_rr(0, 1) ? 1 : -1; t->think = 0; k_note("tank %d is stuck at %d %d, backs off", k, mx, my); }
        t->stuck_t = 0; t->stuck_x = mx; t->stuck_y = my; }
    return pad;
}

// ---- the world, one frame of it
static void light_tanks(void) {                                   // how well each tank shows: all the way, except in the dark
    int dark = dark_now(), u;
    for (int k = 0; k < 2; k++) { Tank *t = &G.tk[k]; int want = 256, mx = t->x >> 8, my = t->y >> 8;
        if (dark) { want = t->flash ? 256 : 0;
            for (int i = 0; i < NSHELL; i++) { const Shell *s = &G.sh[i]; if (s->state == S_NONE) continue;
                int sx = s->x >> 8, sy = s->y >> 8, d = seg_dist(mx, my, sx, sy, sx, sy, &u), w = s->state == S_LIVE ? k_clamp((210 - d) * 2, 0, 256) : (80 - d) * 2;
                if (w > want && seg_clear(mx, my, sx, sy, 0)) want = w; } }
        if (want > t->lit) t->lit += (want - t->lit + 1) / 2; else t->lit -= (t->lit - want + 13) / 14;
        if (t->lit > 50 || !t->alive) { t->seen_x = mx; t->seen_y = my; t->seen_t = 0; } else t->seen_t++; }
}
static void world_step(int live) {
    int dark = dark_now(), fire;
    for (int n = 0; n < 2; n++) { int k = n ^ (int)(K.tick & 1); Tank *t = &G.tk[k]; if (!t->alive) continue;   // turn about, so neither side always moves first
        int pad = t->ai ? ai_pad(k, &fire) : (fire = (K.hit[k] & P_ANY) != 0, K.pad[k]);
        tank_step(k, pad, fire);
        if (dark && k_abs(t->v) > 200 && K.tick % 5 == 0) { int m = G.mark_n++ % NMARK; G.mark[k][m].x = (s16)(t->x >> 8); G.mark[k][m].y = (s16)(t->y >> 8); G.mark[k][m].t = 70; } }   // a tank moving in the dark leaves tracks that fade
    for (int k = 0; k < 2; k++) for (int m = 0; m < NMARK; m++) if (G.mark[k][m].t > 0) G.mark[k][m].t--;
    Tank *a = &G.tk[0], *b = &G.tk[1];
    if (a->alive && b->alive) { s32 dx = b->x - a->x, dy = b->y - a->y; int d = k_sqrt((s64)dx * dx + (s64)dy * dy), min = 2 * TR * 256;   // two tanks cannot share a place
        if (d < min) { if (d < 256) { dx = 256; dy = 0; d = 256; } s32 px = (s32)((s64)dx * ((min - d) / 2 + 1) / d), py = (s32)((s64)dy * ((min - d) / 2 + 1) / d);
            if (!blocked(a->x - px, a->y - py)) { a->x -= px; a->y -= py; } if (!blocked(b->x + px, b->y + py)) { b->x += px; b->y += py; } } }
    for (int i = 0; i < NSHELL; i++) { Shell *s = &G.sh[i]; shell_step(s);
        if (s->state == S_LIVE && live) for (int k = 0; k < 2; k++) { Tank *t = &G.tk[k]; if (!t->alive || (s->leg == 0 && s->own == k)) continue;
            s64 dx = (s->x - t->x) >> 8, dy = (s->y - t->y) >> 8;
            if (dx * dx + dy * dy < HITR * HITR) { G.struck |= 1 << k; G.own_goal = s->own == k; G.hx = t->x >> 8; G.hy = t->y >> 8; G.hdx = s->p.dx[s->leg]; G.hdy = s->p.dy[s->leg]; s->state = S_NONE; break; } }
        if (s->state == S_SPENT) { int who = -1; s64 bd = TAKE * TAKE;                // a spent shell goes to the unarmed tank that drives over it
            for (int k = 0; k < 2; k++) { Tank *t = &G.tk[k]; s64 dx = (s->x - t->x) >> 8, dy = (s->y - t->y) >> 8; if (t->alive && !t->has && dx * dx + dy * dy < bd) { bd = dx * dx + dy * dy; who = k; } }
            if (who >= 0) { Tank *t = &G.tk[who]; t->has = 1; t->cool = 14; t->aim = -1; s->state = S_NONE; k_boom(t->x >> 8, t->y >> 8, RCOL[who], 60); snd(4, 440, 880, 130, 90, t->x); snd(2, 0, 0, 30, 50, t->x); } } }
    light_tanks();
    if (live) { G.clock++;
        if ((G.clock == SPARE || G.clock == 2 * SPARE) && !quiet()) { Shell *s = shell_new(); const Arena *A = &ARENA[G.arena];
            if (s) { int flip = k_rr(0, 1); s->state = S_SPENT; s->x = s->rx = (flip ? SW - A->px : A->px) * 256; s->y = s->ry = (flip ? AY0 + AY1 - A->py : A->py) * 256; s->age = 20;
                k_boom(s->x >> 8, s->y >> 8, C_BONE, 150); k_net_push(s->x >> 8, s->y >> 8, 1200, 140); snd(3, 880, 1320, 700, 100, s->x); k_note("a spare shell at %d", G.clock); } } }
}
static void blast(void) {                                         // the held frame is let go
    int a = k_atan(G.hdy, G.hdx);
    for (int k = 0; k < 2; k++) { Tank *t = &G.tk[k]; if (!(G.struck >> k & 1)) continue;
        int x = t->x >> 8, y = t->y >> 8; t->alive = 0;
        k_burst(x, y, RCOL[k], 60, 1900); k_burst(x, y, C_BONE, 26, 1000);
        for (int i = 0; i < 26; i++) { int sa = a + k_vrr(-110, 110); int v = k_vrr(900, 2800); int life = k_vrr(24, 52); k_spark(t->x, t->y, k_cos(sa) * v >> 12, k_sin(sa) * v >> 12, life, i & 1 ? C_AMBER : RCOL[k], 0); }   // most of it goes on the way the shell was going
        k_boom(x, y, RCOL[k], 256); k_boom(x, y, C_AMBER, 140); k_net_push(x, y, quiet() ? 1800 : 3400, 280);
        snd(5, 170, 38, 800, 290, t->x); snd(6, 200, 2400, 500, 110, t->x); }
    G.glow = 40; if (!quiet()) { K.shake = 16; G.kick = 12; }
}

// ---- a match
static void round_start(void) {
    const Arena *A; char b[24];
    if (quiet()) G.arena = (G.arena + 1) % NARENA, G.arena += ARENA[G.arena].dark;                // the title leaves the dark out: there is nothing to see in it
    else G.arena = (G.round - 1 + G.first) % NARENA;
    arena_set(G.arena % NARENA); A = &ARENA[G.arena];
    k_fx_clear(); memset(G.sh, 0, sizeof G.sh); memset(G.mark, 0, sizeof G.mark); tank_put(0); tank_put(1);
    G.phase = PH_INTRO; G.t = 0; G.clock = 0; G.struck = 0; G.own_goal = 0; G.kick = 0; G.glow = 0; G.replay = 0;
    if (quiet()) return;
    if (G.mode == M_LADDER) k_num(k_put(b, "RUNG "), G.rung); else k_num(k_put(b, "ROUND "), G.round);
    k_say(b, A->dark ? "THE DARK. A TANK SHOWS ONLY BY SHELL LIGHT." : G.mode == M_DUEL && (G.wins[0] == 4 || G.wins[1] == 4) ? "MATCH POINT" : A->name, 110, C_BONE);
    k_music(A->dark ? 0 : G.mode == M_LADDER ? &T_LADDER : &T_DUEL);      // in the dark the tune stops: the engines and the shells are all there is to hear
    int cut = 0; field_to(0, A->sx, A->sy); for (int c = 0; c < GW * GH; c++) cut += G.open[c] && G.fld[0][c] == 0xffff;      // floor no tank can reach would be a fault in the arena
    k_note("round %d, arena %s, lazy %d %d, %d cells cut off", G.round, A->name, G.tk[0].lazy, G.tk[1].lazy, cut);
}
static void title_enter(void) {
    memset(G.tk, 0, sizeof G.tk); G.state = ST_TITLE; G.mode = M_DUEL; K.msg_t = 0; K.view_x = K.view_y = 0;
    for (int k = 0; k < 2; k++) { G.tk[k].ai = 1; G.tk[k].lazy = 4; }
    round_start(); G.t = 80; k_music(&T_TITLE);
}
static void start_duel(int who, int two) {                        // two: a person on each tank from the start
    memset(G.tk, 0, sizeof G.tk); G.state = ST_PLAY; G.mode = M_DUEL; G.wins[0] = G.wins[1] = 0; G.round = 1; G.first = 0;
    for (int k = 0; k < 2; k++) { G.tk[k].human = !K.demo && (two || k == who); G.tk[k].ai = !G.tk[k].human; G.tk[k].lazy = K.demo ? 4 : DIAL; }
    round_start();
}
static int rung_lazy(int rung) { return rung >= 11 ? 0 : 22 - rung * 2; }      // the ladder's dial: rung 1 is slow and thinks one wall deep, rung 11 is as sharp as it gets
static void start_ladder(int who) {
    memset(G.tk, 0, sizeof G.tk); G.state = ST_PLAY; G.mode = M_LADDER; G.rung = 1; G.lives = LIVES; G.side = who; G.round = 1; G.first = 0; G.new_best = 0;
    for (int k = 0; k < 2; k++) { G.tk[k].human = !K.demo && k == who; G.tk[k].ai = !G.tk[k].human; G.tk[k].lazy = k == who ? 8 : rung_lazy(1); }
    round_start();
}
static void fanfare(int up) {
    static const int win[7] = { 294, 440, 587, 440, 587, 698, 880 }, lose[5] = { 440, 349, 294, 220, 147 };
    if (up) k_snd_run(win, 7, 8, 1000, 110); else k_snd_run(lose, 5, 12, 1400, 110);
}
static void score(void) {                                         // the blast has had its moment: who gets what
    char b[48], *e; int w = G.struck == 1 ? 1 : 0;
    G.phase = PH_POINT; G.t = 0;
    if (quiet()) { G.t = 50; return; }
    if (G.struck == 3) { G.replay = 1; k_say("BOTH HIT", "NO POINT", 100, C_BONE); return; }
    k_note("tank %d is hit at clock %d%s", 1 - w, G.clock, G.own_goal ? " by its own shell" : "");
    if (G.mode == M_DUEL) {
        G.wins[w]++; e = k_num(k_put(b, "VIOLET "), G.wins[0]); k_num(k_put(e, "   GREEN "), G.wins[1]);
        if (G.wins[w] >= 5) { G.phase = PH_END; k_say(w ? "GREEN WINS" : "VIOLET WINS", b, 600, RCOL[w]); fanfare(1); k_note("match over %d %d at tick %d", G.wins[0], G.wins[1], (int)K.tick);
            if (!K.demo && G.tk[0].human != G.tk[1].human) { SV.played++; SV.won += G.tk[w].human; k_save(); } }
        else { k_say(G.own_goal ? (w ? "VIOLET'S OWN SHELL" : "GREEN'S OWN SHELL") : (w ? "GREEN SCORES" : "VIOLET SCORES"), b, 100, RCOL[w]); k_snd(3, 587, 1174, 900, 120, 128); }
    } else if (w == G.side) {
        k_num(k_put(k_put(b, "RUNG "), ""), G.rung); k_put(b + strlen(b), " CLEARED"); k_say(b, G.own_goal ? "IT SHOT ITSELF" : "A HARDER TANK NEXT", 100, RCOL[w]); k_snd(3, 587, 1174, 900, 120, 128); G.rung++;
    } else if (--G.lives > 0) { k_num(k_put(b, "LIVES LEFT "), G.lives); k_say(G.own_goal ? "YOUR OWN SHELL" : "HIT", b, 100, C_AMBER); k_snd(3, 294, 588, 900, 120, 128); }
    else { int n = G.rung - 1; G.phase = PH_END; k_note("ladder over, %d rungs at tick %d", n, (int)K.tick);
        if (!K.demo && n > SV.best) { SV.best = n; G.new_best = 1; k_save(); }
        k_num(k_put(b, G.new_best ? "A NEW BEST " : "RUNGS CLIMBED "), n); k_say("THE LADDER ENDS", b, 600, C_BONE); fanfare(G.new_best); }
}
static void play_frame(void) {
    G.t++;
    for (int k = 0; k < 2; k++) { Tank *t = &G.tk[k];             // a second player takes the computer's tank, at any moment of a duel
        if (!quiet() && !K.demo && G.mode == M_DUEL && !t->human && (K.hit[k] & (P_ANY | P_START))) { t->human = 1; t->ai = 0; K.hit[k] = 0; } }
    if (G.phase == PH_INTRO) {
        light_tanks();
        if (quiet()) { if (G.t >= 110) { G.phase = PH_LIVE; G.t = 0; } return; }
        if (G.t == 30 || G.t == 60 || G.t == 90) k_snd(4, 440, 440, 140, 100, 128);
        if (G.t >= 120) { G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; k_snd(4, 880, 880, 400, 110, 128); }
    } else if (G.phase == PH_LIVE) {
        for (int k = 0; k < 2; k++) { Tank *t = &G.tk[k];
            // the computer's dial in a duel with a person: duller when it is well ahead, sharper when it trails
            if (!quiet() && !K.demo && G.mode == M_DUEL && t->ai) t->lazy = k_clamp(DIAL + (G.wins[k] - G.wins[1 - k]) * 2, DIAL - 5, DIAL + 5);
            if (G.mode == M_LADDER && k != G.side) t->lazy = rung_lazy(G.rung); }
        world_step(1);
        if (G.struck) { G.phase = PH_HIT; G.t = 0; snd(7, 1400, 300, 90, 120, G.hx * 256); }
    } else if (G.phase == PH_HIT) {                               // held still, then the blast, then a second of slow time
        if (G.t == FREEZE) blast();
        else if (G.t > FREEZE && (G.t - FREEZE) % 3 == 0) world_step(0);
        if (G.t >= FREEZE + 48) score();
    } else if (G.phase == PH_POINT) {
        if (G.t % 3 == 0) world_step(0);
        if (G.t >= 110) { if (!G.replay) G.round++; round_start(); if (quiet()) G.t = 80; }
    } else { if (G.t % 3 == 0) world_step(0);                     // the end: the winner has the floor, in slow time
        if (G.t > 600 || (G.t > 120 && ((K.hit[0] | K.hit[1]) & (P_ANY | P_START)))) title_enter(); }
}
static void g_init(void) { K.smear = 0; K.grid = 0; G.arena = NARENA - 1; title_enter(); }
static void g_frame(void) {
    if (G.state == ST_TITLE) {
        play_frame();
        int c = k_menu_frame(&MENU, &G.sel), who = (K.hit[1] & (P_ANY | P_START)) && !(K.hit[0] & (P_ANY | P_START)) ? 1 : 0;
        if (c == 0 || c == 1) start_duel(who, c == 1); else if (c == 2) start_ladder(who);
    } else { if (k_held_start()) { title_enter(); return; } play_frame(); }
    if (G.kick > 0) { G.kick--; K.view_x = G.hdx * G.kick / (4 * 4096); K.view_y = G.hdy * G.kick / (4 * 4096); } else K.view_x = K.view_y = 0;   // knocked along the line of the shot
    if (G.glow > 0) G.glow--;
    for (int k = 0; k < 2; k++) { const Tank *t = &G.tk[k]; int v = k_abs(t->v);                  // each engine: a low note that rises with speed
        k_hum(k, 62 + k * 9 + v / 14, t->alive && !quiet() && G.phase != PH_END ? 10 + v / (dark_now() ? 14 : 40) : 0, pan_of(t->x)); }   // louder in the dark, where it is a clue
}
// K_MODE 0 a duel, 1 the ladder. K_ARG, to measure the dial: its last figure is the arena to begin in (1 to 6), the two
// before it how dull violet is, the two before those how dull green is (left out, the same as violet).
static void g_demo(int mode, int arg) {
    if (mode == 1) start_ladder(0); else start_duel(0, 0);
    if (arg % 10) { G.first = arg % 10 - 1; round_start(); }
    if (arg / 10) { G.tk[0].lazy = arg / 10 % 100; G.tk[1].lazy = arg / 1000 ? arg / 1000 : G.tk[0].lazy; }
}
static u32 g_sum(void) {
    u32 h = K.rng ^ (u32)(G.phase * 7919 + G.clock);
    for (int k = 0; k < 2; k++) { const Tank *t = &G.tk[k]; h = h * 31 + (u32)t->x; h = h * 31 + (u32)t->y; h = h * 31 + (u32)t->a16; h = h * 31 + (u32)t->v; h = h * 31 + (u32)(t->alive * 4 + t->has * 2 + (t->lit > 50)); }
    for (int i = 0; i < NSHELL; i++) { const Shell *s = &G.sh[i]; h = h * 31 + (u32)s->state; if (s->state) { h = h * 31 + (u32)s->x; h = h * 31 + (u32)s->y; h = h * 31 + (u32)s->leg; } }
    return h + (u32)(G.wins[0] * 5 + G.wins[1]) * 13u + (u32)(G.rung * 3 + G.lives);
}

// ---- the picture
static void tank_pt(const Tank *t, int lx, int ly, int *ox, int *oy) {      // a point of the tank's own shape, turned to its heading
    int a = t->a16 >> 4, c = k_cos(a), s = k_sin(a); *ox = (t->x >> 8) + ((c * lx - s * ly + 2048) >> 12); *oy = (t->y >> 8) + ((s * lx + c * ly + 2048) >> 12);
}
static int shows(const Tank *t) { return t->alive && t->lit > 6; }
static void g_lights(void) {
    for (int i = 0; i < NSHELL; i++) { const Shell *s = &G.sh[i]; if (s->state == S_NONE) continue;
        int n = tail_of(s), x = s->x >> 8, y = s->y >> 8;
        for (int j = n; j >= 1; j--) k_cell(s->tx[j], s->ty[j], s->tc[j], 24 + 150 * (n - j) / n);
        if (s->state == S_LIVE) k_blob(x, y, shell_col(s), 560, 4);
        else { int p = k_sin((int)K.tick * 16 + i * 250); k_blob(x, y, C_BONE, 230 + (p * 110 >> 12), 3); k_ring(x, y, 15 + (p * 5 >> 12), C_BONE, 150 + (p * 70 >> 12)); } }   // a spent shell beats, to be found
    for (int k = 0; k < 2; k++) { const Tank *t = &G.tk[k]; int x = t->x >> 8, y = t->y >> 8, p[4][2], mx, my;
        if (G.phase == PH_HIT && G.t <= FREEZE && (G.struck >> k & 1)) k_blob(x, y, C_BONE, 500 + G.t * 150, 8);          // the held frame: white hot
        if (!shows(t)) continue;
        k_blob(x, y, RCOL[k], (t->has ? 230 : 100) * t->lit >> 8, 7);
        tank_pt(t, 20, 14, &p[0][0], &p[0][1]); tank_pt(t, 20, -14, &p[1][0], &p[1][1]); tank_pt(t, -20, -14, &p[2][0], &p[2][1]); tank_pt(t, -20, 14, &p[3][0], &p[3][1]);
        for (int j = 0; j < 4; j++) k_line(p[j][0], p[j][1], p[(j + 1) & 3][0], p[(j + 1) & 3][1], RCOL[k], (t->has ? 170 : 90) * t->lit >> 8);
        tank_pt(t, MUZZLE, 0, &mx, &my);
        if (t->has) k_rope(x, y, mx, my, RCOL[k], 150 * t->lit >> 8);
        if (t->flash) k_blob(mx, my, C_BONE, t->flash * 90, 6); }
    for (int k = 0; k < 2; k++) for (int m = 0; m < NMARK; m++) if (G.mark[k][m].t > 0) k_cell(G.mark[k][m].x, G.mark[k][m].y, C_BLUE, G.mark[k][m].t * 3 / 5);
    if (G.glow) k_blob(G.hx, G.hy, C_AMBER, G.glow * 16, 11);    // what is left of a blast
    if (G.state == ST_TITLE) k_menu_lights("ONE SHELL");
    else if (G.phase == PH_INTRO && G.t >= 30 && G.t < 120) { char d[2] = { (char)('3' - (G.t - 30) / 30), 0 }; int f = 30 - (G.t - 30) % 30; k_glow_text(400, d, C_BONE, 80 + f * 6); }
}
static void dot2(int x, int y, int col, int a) { int r = k_col8(col, 0) * a >> 8, g = k_col8(col, 1) * a >> 8, b = k_col8(col, 2) * a >> 8; k_px(x, y, r, g, b); k_px(x + 1, y, r, g, b); k_px(x, y + 1, r, g, b); k_px(x + 1, y + 1, r, g, b); }
// The dotted line: where a shell fired now would go. Its owner's colour as far as the first wall, amber after it
// (from there it would hurt its owner too), on to the second wall and a little beyond. The dots run the way it would.
static void aim_line(const Tank *t, int k) {
    Path p; int run = (int)(K.tick / 2) % 14, lit = t->lit;
    trace(&p, t->x, t->y, t->a16 >> 4, 3);
    for (int i = 0; i < 3; i++) { int len = p.len[i] >> 8, col = i ? C_AMBER : RCOL[k], a = (i == 0 ? 230 : i == 1 ? 180 : 130) * lit >> 8, end = i == 2 && len > 90 ? 90 : len;
        for (int d = (i ? 0 : MUZZLE + 4) + run; d < end; d += 14) dot2((p.x[i] >> 8) + (p.dx[i] * d >> 12), (p.y[i] >> 8) + (p.dy[i] * d >> 12), col, i == 2 ? a * (end - d) / end : a);
        if (i < 2) k_circle(p.x[i + 1] >> 8, p.y[i + 1] >> 8, 5, C_AMBER, a); }
}
static void hud_side(int k, const char *s, int pips, int full, int a) {      // a name in a top corner, a row of pips beside it, and a word when that tank has no shell
    int w = k_text_w(0, s), x = k ? SW - 30 : 30, d = k ? -1 : 1, e = x + d * (w + 34 + pips * 20);
    if (k) k_text_right(0, x, 12, s, RCOL[k], a); else k_text(0, x, 12, s, RCOL[k], a);
    for (int i = 0; i < pips; i++) k_pip(x + d * (w + 24 + i * 20), 30, RCOL[k], i < full);
    if (G.tk[k].alive && !G.tk[k].has && G.phase == PH_LIVE) { if (k) k_text_right(0, e, 12, "NO SHELL", C_AMBER, 200); else k_text(0, e, 12, "NO SHELL", C_AMBER, 200); }
}
static void g_sharp(void) {
    char b[64], *e;
    for (int k = 0; k < 2; k++) { const Tank *t = &G.tk[k]; if (shows(t) && t->has && (G.phase == PH_LIVE || G.phase == PH_INTRO)) aim_line(t, k); }
    for (int i = 0; i < NSHELL; i++) { const Shell *s = &G.sh[i]; if (s->state == S_NONE) continue;
        int n = tail_of(s), x = s->x >> 8, y = s->y >> 8; if (n > 12) n = 12;
        for (int j = n; j >= 1; j--) k_core(s->tx[j], s->ty[j], s->tx[j - 1], s->ty[j - 1], s->tc[j], 40 + 200 * (n - j) / n);
        if (s->state == S_LIVE) k_flare(x, y, shell_col(s), 256);
        else { int p = k_sin((int)K.tick * 16 + i * 250); k_dot(x, y, C_BONE, 256); k_circle(x, y, 8 + (p * 3 >> 12), C_BONE, 170 + (p * 80 >> 12)); } }
    for (int k = 0; k < 2; k++) { const Tank *t = &G.tk[k]; int x = t->x >> 8, y = t->y >> 8, p[8][2], a; if (!shows(t)) continue;
        a = (t->has ? 255 : 150) * t->lit >> 8;
        tank_pt(t, 20, 14, &p[0][0], &p[0][1]); tank_pt(t, 20, -14, &p[1][0], &p[1][1]); tank_pt(t, -20, -14, &p[2][0], &p[2][1]); tank_pt(t, -20, 14, &p[3][0], &p[3][1]);
        tank_pt(t, 20, 8, &p[4][0], &p[4][1]); tank_pt(t, 20, -8, &p[5][0], &p[5][1]); tank_pt(t, -20, -8, &p[6][0], &p[6][1]); tank_pt(t, -20, 8, &p[7][0], &p[7][1]);
        for (int j = 0; j < 4; j++) k_seg(p[j][0], p[j][1], p[(j + 1) & 3][0], p[(j + 1) & 3][1], RCOL[k], a);
        k_seg(p[4][0], p[4][1], p[7][0], p[7][1], RCOL[k], a / 2); k_seg(p[5][0], p[5][1], p[6][0], p[6][1], RCOL[k], a / 2);   // the tracks
        k_circle(x, y, 7, RCOL[k], a);
        if (t->has) { int mx, my, bx, by; tank_pt(t, MUZZLE, 0, &mx, &my); tank_pt(t, 8, 0, &bx, &by); k_core(bx, by, mx, my, RCOL[k], t->lit * 255 >> 8); k_flare(x, y, RCOL[k], t->lit * 200 >> 8); }   // armed: a gun, and the shell white hot in it
        else { int nx, ny; tank_pt(t, 27, 0, &nx, &ny); k_seg(p[4][0], p[4][1], nx, ny, RCOL[k], a); k_seg(p[5][0], p[5][1], nx, ny, RCOL[k], a); } }                                          // unarmed: an empty ring and a bare nose
    if (G.state == ST_TITLE) { k_menu_sharp(&MENU, G.sel);
        e = k_num(k_put(b, "LADDER BEST "), SV.best); k_text(0, 30, 12, b, C_BONE, 130);
        if (SV.played) { e = k_num(k_put(b, "DUELS WON "), SV.won); k_num(k_put(e, " OF "), SV.played); k_text_right(0, SW - 30, 12, b, C_BONE, 130); }
        return; }
    if (G.mode == M_DUEL) {
        for (int k = 0; k < 2; k++) { hud_side(k, RNAME[k], 5, G.wins[k], 230);
            if (!G.tk[k].human && !K.demo) { if (k) k_text_right(0, SW - 34, SH - 56, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[k], 110); else k_text(0, 34, SH - 56, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[k], 110); } }
        e = k_num(k_put(b, "ROUND "), G.round); k_text_mid(0, 12, b, C_BONE, 150);
    } else {
        e = k_num(k_put(b, "RUNG "), G.rung); hud_side(G.side, "LIVES", LIVES, G.lives, 230); k_text_mid(0, 12, b, C_BONE, 230);
        e = k_num(k_put(b, "BEST "), SV.best); if (G.side) k_text(0, 30, 12, b, C_BONE, 150); else k_text_right(0, SW - 30, 12, b, C_BONE, 150);
    }
    (void)e;
}
const KitGame kit_game = { "One Shell", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, &SV, sizeof SV };
