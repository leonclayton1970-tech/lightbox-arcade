// Gather: you are a dog in a field at dusk, with a flock that will not listen. You never touch a sheep. Each one
// moves away from your light, harder the nearer you are and the faster you go, so where you stand and how you get
// there is the only control you have. Walk, and the flock eases along in front of you. Run at it, or bark, and it
// scatters, and a sheep left alone is what the dark shapes at the edge of the field come in for.
// Bring the flock through the gate of the fold before its lamp burns down.
//   TOGETHER  two dogs and one flock, a run of fields that get harder. The computer takes a dog nobody has touched.
//   ALONE     one dog, the same run with a smaller flock, its own best.
//   RIVALS    a fold each, three fields. A dog in the other fold can drive its sheep back out through the gate.
//
// The stick walks the dog. A button tapped barks, which sends the nearest few sheep running and drives a shape back
// from further off than the dog's light does. The same button held breaks the dog into a run. I chose tap and hold
// on any button, and not a run button beside a bark button, because the game's one-page description says "the stick only,
// one button barks", and because a steady walk behind the flock is what a player does most: that has to be the
// stick alone. Running is for the way out and round, wide of the flock, and for reaching a stray in time.
//
// Light that means something, and where each idea came from (research notes, "Coded effects for the cabinet"):
//   The flock itself (classic effect 23, boids: keep near, keep apart, go the way the others go, with the notes'
//     fourth rule, away from the dog; buckets so each sheep looks only at those near it). A sheep's light is its
//     mood: dim when calm, bright and unsteady when frightened, so a push that is too hard shows before it splits
//     the flock.
//   The wake (the notes' own line for this game, "soft wake trails fading in the dark"; effects 12 and 29, a fading
//     plane, kept here as a coarse grid of the game's own since K.persist would smear the dogs and the words too).
//     The grass is a field of faint points that the wind runs through in bands. Where sheep have trodden it stays
//     lit for some seconds, so the flock's road and the place it split are written on the field.
//   Dusk (the notes on readability: ambient layers kept subdued, the eye on the play). The floor's own colour runs
//     from meadow green to night blue as the lamp burns, the grass goes out, a calm sheep far from a dog fades,
//     and the shapes see further. By the end the dogs' lights are most of what there is.
//   The fold's ring is the clock: the lit part of it burns round towards the gate as the lamp goes down, and the
//     lamp's glow shrinks with it.
//   The rule is drawn: a faint ring round each dog is how far its presence reaches (wider at a run, a ring thrown
//     out by a bark); a sheep alone long enough to be taken wears a mark; a shape that has chosen one shows a
//     dotted line to it, and a low note sounds that swells as it closes.
//
// The computer herds the way a shepherd's dog is taught to (collect, then drive): it finds the sheep furthest from
// its flock and walks round behind it, and when the flock is whole it gets behind the flock, as seen from the gate,
// and walks, wearing from side to side. It goes round wide and only runs when no sheep is near. It leaves the
// flock to stand between a stray and a shape. Its dial is Dog.lazy, 0 sharpest to 10 dullest: slower thought, a
// worse eye for where to stand, running nearer the sheep, seeing a shape later.
// The rules are whole numbers: places and speeds are pixels times 256, angles 1024 to a turn.
#include "kit.h"

#define FX0 20                  // the field, pixels
#define FX1 940
#define FY0 58
#define FY1 704
#define NS 144                  // the most sheep in a field
#define NSHAPE 6
#define NRUN 8                  // fields in the run before it comes round again, harder
#define QC 48                   // the coarse buckets a sheep reads its neighbours from: how many, where, which way
#define QW 20
#define QH 15
#define BC 16                   // the fine buckets, for keeping apart, and the grass
#define BW 60
#define BH 45
#define WALK 440                // a dog, pixels/256 a frame
#define RUN 960
#define HOLD_RUN 14             // a button held this many frames is a run; let go sooner and it is a bark
#define REACH0 64               // how far a standing dog's presence reaches, pixels
#define REACH_RUN 96            // and how much further at a full run
#define PRESS0 36               // how hard it pushes a sheep right beside it, standing
#define PRESS_RUN 120           // and how much harder at a full run
#define SEP_FREE 13             // sheep keep this far apart in the field
#define SEP_IN 11               // and this in the fold
#define BARK_N 7                // a bark sends this many running
#define BARK_R 150              // if they are this near
#define BARK_CD 40
#define GUARD 118               // a shape will not come this near a dog
#define BARK_SCARE 250          // nor stay this near a bark
#define ALONE_N 2               // a sheep with no more than this many others near it is alone
#define ALONE_T 50              // and after this many frames alone, it can be taken
#define STREAM_HW 13            // half a stream's width
#define DTRAIL 14
#define DIAL 5                  // how dull the computer is in RIVALS against a person at level scores (0 to 10): a guess
#define HELP 3                  // and as the second dog in TOGETHER: a guess
#define PX0 (FX0 - 8)           // the edge the shapes keep to
#define PY0 (FY0 - 8)
#define PX1 (FX1 + 8)
#define PY1 (FY1 + 8)
#define PERW (PX1 - PX0)
#define PERH (PY1 - PY0)
#define PER (2 * (PERW + PERH))

enum { ST_TITLE, ST_PLAY };
enum { M_PAIR, M_SOLO, M_RIVALS };
enum { PH_INTRO, PH_LIVE, PH_NIGHT, PH_DONE, PH_END };
enum { S_GONE, S_FREE, S_IN };
enum { H_OFF, H_LURK, H_HUNT, H_BACK };
enum { J_REST, J_DRIVE, J_COLLECT, J_GUARD, J_STEAL };
typedef struct { s32 x, y, vx, vy; s16 fear, alone, nxt, bolt; u8 st, fold, hid, side, grp, hunted; } Sheep;
typedef struct { s16 n; s32 sx, sy, svx, svy, sf; } Bucket;
typedef struct { int x, y, r, ga, gw, gx, gy; } Fold;      // ga: the way the gate faces; gw: half its width; (gx, gy): that way, of 4096
typedef struct { s32 x, y; int st, tgt, t, per, dir; } Shape;
typedef struct {
    s32 x, y, vx, vy; int on, human, ai, reach, press, sp, hold, bark_t, bark_cd, wet;
    int lazy, job, think, tx, ty, gait, bark_want, have, wx, wy, stall_t, stall_d, heel;      // the computer's own
    s16 hx[DTRAIL], hy[DTRAIL];
} Dog;
typedef struct { int n, cx, cy, far, fd, md, near, side, share, hid, hid_d2; } Grp;      // the sheep a dog is working: how many, their middle, the furthest out
typedef struct {
    const char *name;
    s16 fold_x, fold_y, gate_a, gate_w;
    s16 flock, secs, need_pc, shapes;
    s16 ax, ay, ar, bx, by;         // where the flock begins: a middle and a spread; a second middle (0 for none) takes half
    s16 stream_x, stream_amp, ford_y, ford_h;
    s16 wood[2][3];                 // x, y, radius
    s16 dusk;                       // how far gone the day is when the field begins, of 256
} FieldDef;
static const FieldDef RUNF[NRUN] = {
    { "THE MEADOW",      790, 380, 512, 40,  48, 100, 75, 1,  300, 380,  90,   0,   0,    0,  0,   0,  0, { { 0, 0, 0 }, { 0, 0, 0 } }, 0 },
    { "THE LONG FIELD",  820, 570, 640, 38,  60, 110, 75, 2,  230, 210, 110,   0,   0,    0,  0,   0,  0, { { 0, 0, 0 }, { 0, 0, 0 } }, 0 },
    { "THE FORD",        800, 500, 512, 38,  60, 125, 75, 2,  240, 430, 100,   0,   0,  520, 36, 230, 52, { { 0, 0, 0 }, { 0, 0, 0 } }, 0 },
    { "THE WOOD",        810, 360, 512, 36,  72, 125, 75, 3,  220, 340, 100,   0,   0,    0,  0,   0,  0, { { 480, 290, 96 }, { 0, 0, 0 } }, 20 },
    { "THE NARROW GATE", 480, 380,   0, 23,  84, 130, 80, 3,  200, 380, 105,   0,   0,    0,  0,   0,  0, { { 0, 0, 0 }, { 0, 0, 0 } }, 30 },
    { "TWO FLOCKS",      480, 590, 768, 34,  96, 135, 80, 4,  180, 190,  85, 780, 190,    0,  0,   0,  0, { { 0, 0, 0 }, { 0, 0, 0 } }, 40 },
    { "WOOD AND WATER",  820, 300, 512, 30, 108, 145, 80, 4,  200, 350, 115,   0,   0,  450, 44, 540, 48, { { 150, 170, 80 }, { 700, 612, 64 } }, 50 },
    { "THE LAST LIGHT",  480, 380, 256, 26, 120, 150, 85, 6,  170, 160,  90, 790, 600,    0,  0,   0,  0, { { 480, 170, 70 }, { 0, 0, 0 } }, 120 },
};
// RIVALS: violet's fold is given, green's is the same seen in a mirror, and so is every second sheep
static const FieldDef RIVF[3] = {
    { "OPEN GROUND",     120, 381,   0, 34,  72, 120, 0, 1,  480, 381, 120,   0,   0,    0,  0,   0,  0, { { 0, 0, 0 }, { 0, 0, 0 } }, 20 },
    { "THE THICKET",     120, 520,   0, 32,  84, 130, 0, 2,  400, 300, 110,   0,   0,    0,  0,   0,  0, { { 480, 300, 96 }, { 0, 0, 0 } }, 40 },
    { "THE WATER",       130, 381,   0, 32,  96, 140, 0, 2,  310, 381, 100,   0,   0,  480, 22, 381, 58, { { 0, 0, 0 }, { 0, 0, 0 } }, 60 },
};
static struct {
    int state, mode, phase, t, sel;
    int field, level, lamp, lamp0, dusk, dusk0, flock, need, home[2], lost, nfree, score, bonus, total[2], new_best, pass, solo_dog, human[2], dial;
    int bell_due[2], bell_n[2];
    int nfold, stream, sx, samp, ford_y, ford_h, nwood, wood[2][3], nshape, ns, cx, cy, warn, warn_x;
    const FieldDef *fd;
    Fold fold[2]; Dog dog[2]; Sheep sh[NS]; Shape shp[NSHAPE];
    s16 bhead[BW * BH]; Bucket q[QW * QH];
} G;
static struct { s32 best[2], far[2], won, played; } SV;           // kept beside the game file: TOGETHER and ALONE bests, RIVALS won against the computer
static u8 trail[BW * BH], tuft[BW * BH][3], tuft_on[BW * BH], gust[64];   // only looked at: the wake, the grass and the wind
static const int DCOL[2] = { C_VIOLET, C_GREEN };
static const char *DNAME[2] = { "VIOLET", "GREEN" };
static const int SCALE[16] = { 196, 220, 247, 294, 330, 392, 440, 494, 587, 659, 784, 880, 988, 1175, 1319, 1568 };   // G, five notes to the octave: the fold's bells climb it
static const u16 DAY[3] = { 150, 470, 250 }, NIGHT[3] = { 44, 90, 190 };
static const KTune T_TITLE = { 58, { 43, 48, 50, 43 }, { 0, 0, 0, 0 }, 0x0001, 0x1010, 0x0000, 0x0000, { 0, 2, 3, 2, 1, 2, 4, 2 }, 230, 140 };
static const KTune T_PAIR = { 70, { 43, 40, 48, 50 }, { 0, 1, 0, 0 }, 0x0101, 0x1110, 0x0000, 0x0000, { 0, 2, 1, 3, 2, 4, 2, 1 }, 190, 130 };
static const KTune T_SOLO = { 64, { 45, 41, 48, 43 }, { 1, 0, 0, 0 }, 0x0001, 0x0444, 0x0000, 0x0000, { 2, 0, 1, 2, 3, 2, 1, 0 }, 210, 130 };
static const KTune T_RIVALS = { 88, { 50, 43, 45, 50 }, { 0, 0, 0, 0 }, 0x0101, 0x2492, 0x0001, 0x0000, { 0, 2, 3, 4, 2, 1, 2, 3 }, 150, 140 };
static const KMenu MENU = { 5, { "1 PLAYER  TOGETHER WITH COMPUTER", "2 PLAYERS  TOGETHER", "1 PLAYER  ALONE", "1 PLAYER  RIVALS VS COMPUTER", "2 PLAYERS  RIVALS" },
    { "TWO DOGS, ONE FLOCK. THE COMPUTER WORKS THE OTHER DOG.", "TWO DOGS, ONE FLOCK. PLAYER 1 IS VIOLET. PLAYER 2 IS GREEN.", "ONE DOG AND A RUN OF FIELDS. HOW MANY CAN YOU BRING HOME?",
      "A FOLD EACH. FETCH THEM, OR DRIVE THEM OUT OF THE COMPUTER'S FOLD.", "A FOLD EACH. PLAYER 1 IS VIOLET. PLAYER 2 IS GREEN." },
    "THE STICK WALKS YOUR DOG. TAP A BUTTON TO BARK. HOLD IT TO RUN.", "SHEEP MOVE AWAY FROM YOU. WALK THEM HOME. RUN AND THEY SCATTER.", 40 };

#define RIV (G.mode == M_RIVALS)
static int quiet(void) { return G.state == ST_TITLE; }
static int pan_of(int x) { return k_clamp(x * 256 / SW, 20, 236); }
static void snd(int type, int f, int f2, int ms, int gain, int x) { k_snd(type, f, f2, ms, quiet() ? gain / 4 : gain, pan_of(x)); }
static int adiff(int a, int b) { return ((a - b + 512) & 1023) - 512; }      // from heading b round to heading a, the short way
static int dist_px(int x0, int y0, int x1, int y1) { int dx = x1 - x0, dy = y1 - y0; return k_sqrt((s64)dx * dx + (s64)dy * dy); }
static int dist2(int x0, int y0, int x1, int y1) { int dx = x1 - x0, dy = y1 - y0; return dx * dx + dy * dy; }
static void unit(int dx, int dy, int *ux, int *uy) { int d = k_sqrt((s64)dx * dx + (s64)dy * dy); if (d < 1) { *ux = 256; *uy = 0; return; } *ux = dx * 256 / d; *uy = dy * 256 / d; }
static u32 hash2(u32 a, u32 b) { u32 h = a * 2654435761u ^ (b + 0x9e3779b9u) * 2246822519u; h ^= h >> 15; h *= 2654435761u; return h >> 8; }

// ---- the ground: a stream that runs down the field, the fold and its gate, the wood
static int stream_x(int y) { return G.sx + (k_sin(y * 3) * G.samp >> 12); }
static int in_ford(int y) { return k_abs(y - G.ford_y) < G.ford_h; }
static int in_gate(const Fold *F, int dx, int dy) { return dx * F->gx + dy * F->gy > 0 && k_abs(dx * F->gy - dy * F->gx) < F->gw * 4096; }   // (dx, dy) from the fold's middle
static int fold_side(const Fold *F) { return G.stream && F->x > stream_x(F->y); }
static int in_wood(int x, int y) { for (int w = 0; w < G.nwood; w++) if (dist2(x, y, G.wood[w][0], G.wood[w][1]) < G.wood[w][2] * G.wood[w][2]) return 1; return 0; }
static int spot_free(int x, int y) {
    for (int f = 0; f < G.nfold; f++) if (dist2(x, y, G.fold[f].x, G.fold[f].y) < (G.fold[f].r + 16) * (G.fold[f].r + 16)) return 0;
    if (G.stream && k_abs(x - stream_x(y)) < STREAM_HW + 10) return 0;
    return 1;
}
static void per_pos(int per, int *x, int *y) {                  // a place on the edge, counted in pixels round it from the top left
    per = ((per % PER) + PER) % PER;
    if (per < PERW) { *x = PX0 + per; *y = PY0; } else if (per < PERW + PERH) { *x = PX1; *y = PY0 + per - PERW; }
    else if (per < 2 * PERW + PERH) { *x = PX1 - (per - PERW - PERH); *y = PY1; } else { *x = PX0; *y = PY1 - (per - 2 * PERW - PERH); }
}
static int per_of(int x, int y) {                                // and the nearest place on the edge to a place in the field
    int dl = x - PX0, dr = PX1 - x, dt = y - PY0, db = PY1 - y, m = dl; x = k_clamp(x, PX0, PX1); y = k_clamp(y, PY0, PY1);
    if (dr < m) m = dr; if (dt < m) m = dt; if (db < m) m = db;
    if (m == dt) return x - PX0; if (m == dr) return PERW + y - PY0; if (m == db) return PERW + PERH + PX1 - x; return 2 * PERW + PERH + PY1 - y;
}

static void tree(int w, int j, int *x, int *y, int *r) {         // where a wood's trees stand: the same each time it is asked
    u32 h = hash2((u32)j * 7u + 1u, (u32)w + 5u), h2 = hash2((u32)w + 11u, (u32)j * 13u + 3u); int a = (int)(h % 1024u), rr = k_sqrt((int)(h2 % 1024u) * 1024) * (G.wood[w][2] - 8) / 1024;
    *x = G.wood[w][0] + (k_cos(a) * rr >> 12); *y = G.wood[w][1] + (k_sin(a) * rr >> 12); *r = 7 + (int)((h >> 12) % 6u);
}
// ---- a bark: the nearest few bolt straight away from the dog, and a shape near enough turns back
static void shape_back(Shape *h, int rest) {
    if (h->st == H_HUNT) { int x = h->x >> 8, y = h->y >> 8; k_boom(x, y, C_RED, 50); snd(6, 900, 200, 260, 60, x); }
    if (h->st != H_OFF) h->st = H_BACK;
    if (rest > h->t) h->t = rest;
}
static void bark(int k) {
    Dog *d = &G.dog[k]; if (d->bark_cd > 0) return;
    int px = d->x >> 8, py = d->y >> 8, bi[BARK_N], bd[BARK_N], n = 0;
    d->bark_cd = BARK_CD; d->bark_t = 24;
    for (int i = 0; i < G.ns; i++) { const Sheep *s = &G.sh[i]; if (!s->st || (s->st == S_IN && !(RIV && s->fold != k))) continue;   // a sheep in the fold heeds only the other side's dog
        int d2 = dist2(px, py, s->x >> 8, s->y >> 8), j; if (d2 >= BARK_R * BARK_R) continue;
        if (n < BARK_N) j = n++; else if (d2 < bd[BARK_N - 1]) j = BARK_N - 1; else continue;
        for (; j > 0 && bd[j - 1] > d2; j--) { bd[j] = bd[j - 1]; bi[j] = bi[j - 1]; }
        bd[j] = d2; bi[j] = i; }
    for (int j = 0; j < n; j++) { Sheep *s = &G.sh[bi[j]]; int ux, uy; unit((s->x >> 8) - px, (s->y >> 8) - py, &ux, &uy);
        s->vx += ux * 640 / 256; s->vy += uy * 640 / 256; s->fear = 255; s->bolt = 40; }
    for (int j = 0; j < G.nshape; j++) { Shape *h = &G.shp[j]; if (h->st == H_HUNT && dist2(px, py, h->x >> 8, h->y >> 8) < BARK_SCARE * BARK_SCARE) shape_back(h, 320); }
    snd(1, k ? 560 : 430, 170, 120, 170, px); snd(2, 0, 0, 50, 70, px); k_snd_after(7, 1, k ? 500 : 380, 150, 110, quiet() ? 30 : 120, pan_of(px));
    k_boom(px, py, DCOL[k], 190);
}

// ---- a dog: (ux, uy) is the way it is asked to go, of 256
static void dog_move(int k, int ux, int uy, int run) {
    Dog *d = &G.dog[k]; int px = d->x >> 8, py = d->y >> 8, top = run ? RUN : WALK;
    d->wet = G.stream && k_abs(px - stream_x(py)) < STREAM_HW && !in_ford(py);
    if (d->wet) top = top * 5 / 8;                                // a dog swims a stream anywhere, slowly
    d->vx += (ux * top / 256 - d->vx) / 5; d->vy += (uy * top / 256 - d->vy) / 5;
    d->x = k_clamp(d->x + d->vx, 8 * 256, (SW - 8) * 256); d->y = k_clamp(d->y + d->vy, (FY0 - 8) * 256, (SH - 8) * 256);
    int ax = k_abs(d->vx), ay = k_abs(d->vy); d->sp = ax > ay ? ax + (ay * 3 >> 3) : ay + (ax * 3 >> 3); if (d->sp > RUN) d->sp = RUN;
    d->reach += ((REACH0 + d->sp * REACH_RUN / RUN) * 16 - d->reach) / 6;     // its presence reaches further the faster it goes
    d->press = PRESS0 + d->sp * PRESS_RUN / RUN;
    if (d->bark_cd > 0) d->bark_cd--; if (d->bark_t > 0) d->bark_t--;
    for (int i = DTRAIL - 1; i > 0; i--) { d->hx[i] = d->hx[i - 1]; d->hy[i] = d->hy[i - 1]; }
    d->hx[0] = (s16)(d->x >> 8); d->hy[0] = (s16)(d->y >> 8);
    if (d->wet && d->sp > 120 && (K.tick & 3) == 0) { int a = k_vrr(0, 1023); k_spark(d->x, d->y, k_cos(a) >> 4, k_sin(a) >> 4, 22, C_BLUE, 0); }
}

// ---- the flock, one frame of it
static void sheep_enter(Sheep *s, int f) {
    s->st = S_IN; s->fold = (u8)f; s->fear /= 2; s->alone = 0; s->bolt = 0; G.home[f]++; G.bell_due[f]++;
    if (!RIV && G.state == ST_PLAY) G.score += 10;
    for (int j = 0; j < 3; j++) { int a = k_vrr(0, 1023); k_spark(s->x, s->y, k_cos(a) >> 4, k_sin(a) >> 4, 26, RIV ? DCOL[f] : C_AMBER, 0); }
}
static void sheep_walls(Sheep *s) {
    s->x = k_clamp(s->x, (FX0 + 4) * 256, (FX1 - 4) * 256); s->y = k_clamp(s->y, (FY0 + 4) * 256, (FY1 - 4) * 256);
    int px = s->x >> 8, py = s->y >> 8;
    for (int f = 0; f < G.nfold; f++) { const Fold *F = &G.fold[f]; int dx = px - F->x, dy = py - F->y, R = F->r;
        if (k_abs(dx) > R + 8 || k_abs(dy) > R + 8) continue;
        int d = k_sqrt(dx * dx + dy * dy), to = 0; if (d < 1) { d = 1; dx = 1; }
        if (s->st == S_FREE) { if (d < R - 5) { sheep_enter(s, f); return; } if (d < R + 6 && !in_gate(F, dx, dy)) to = R + 6; }      // the ring is a wall, but for the gate
        else if (s->fold == f && d > R - 7) {
            if (RIV && in_gate(F, dx, dy) && s->fear > 30) { if (d > R + 5) { s->st = S_FREE; s->alone = 0; G.home[f]--; return; } }   // driven out through the gate: anybody's again
            else to = R - 7; }
        if (to) { s->x = (F->x << 8) + dx * to * 256 / d; s->y = (F->y << 8) + dy * to * 256 / d;
            int vr = (s->vx * dx + s->vy * dy) / d; if (to > R ? vr < 0 : vr > 0) { s->vx -= vr * dx / d; s->vy -= vr * dy / d; } }
    }
    if (G.stream && s->st == S_FREE) { int xs = stream_x(py), sx = px - xs, lim = STREAM_HW + 3;        // a sheep will not cross water, but at the ford
        if (in_ford(py)) s->side = sx > 0;
        else if (s->side ? sx < lim : sx > -lim) { s->x = (xs + (s->side ? lim : -lim)) * 256; if (s->side ? s->vx < 0 : s->vx > 0) s->vx = 0; } }
}
static void flock_frame(void) {
    int n = 0, cx = 0, cy = 0, nfree = 0, pair = !RIV;
    memset(G.bhead, 0xff, sizeof G.bhead); memset(G.q, 0, sizeof G.q);
    for (int i = 0; i < G.ns; i++) { Sheep *s = &G.sh[i]; if (!s->st) continue;
        int px = s->x >> 8, py = s->y >> 8, b = (py / BC) * BW + px / BC; s->nxt = G.bhead[b]; G.bhead[b] = (s16)i;
        if (s->st != S_FREE) continue;
        Bucket *q = &G.q[(py / QC) * QW + px / QC]; q->n++; q->sx += px; q->sy += py; q->svx += s->vx; q->svy += s->vy; q->sf += s->fear; nfree++;
        if (!s->hid) { n++; cx += px; cy += py; } }
    if (n) { G.cx = cx / n; G.cy = cy / n; }
    G.nfree = nfree;
    for (int i = 0; i < G.ns; i++) { Sheep *s = &G.sh[i]; if (!s->st) continue;
        int px = s->x >> 8, py = s->y >> 8, fx = 0, fy = 0, ft = 0, free = s->st == S_FREE, bx = px / BC, by = py / BC;
        s->hid = (u8)(free && in_wood(px, py));
        if (free) {
            // those near it, read from the coarse buckets: keep near their middle, go the way they go, take fright from theirs
            int qx = px / QC, qy = py / QC, m = -1, sx = -px, sy = -py, svx = -s->vx, svy = -s->vy, sf = -s->fear;
            for (int v = qy - 1; v <= qy + 1; v++) for (int u = qx - 1; u <= qx + 1; u++) { if ((unsigned)u >= QW || (unsigned)v >= QH) continue;
                const Bucket *q = &G.q[v * QW + u]; m += q->n; sx += q->sx; sy += q->sy; svx += q->svx; svy += q->svy; sf += q->sf; }
            if (m > 0) { int calm = s->bolt ? 0 : 256 - s->fear;
                fx += k_clamp(sx / m - px, -40, 40) * calm * 3 / 4096; fy += k_clamp(sy / m - py, -40, 40) * calm * 3 / 4096;
                if (!s->bolt) { fx += (svx / m - s->vx) * 3 / 16; fy += (svy / m - s->vy) * 3 / 16; }
                ft = sf / m * 5 / 8; }
            if (m <= ALONE_N && !s->hid) { if (s->alone < 30000) s->alone++; } else s->alone = 0;
            if (s->fear < 40) {                                   // a calm sheep grazes, and ambles back towards the rest
                u32 h = hash2((u32)i, K.tick >> 6); int a = (int)(h & 1023); fx += k_cos(a) * 4 / 4096; fy += k_sin(a) * 4 / 4096;
                if (!s->hid && n > 1 && !(G.stream && (G.cx > stream_x(G.cy)) != s->side)) { int dx = G.cx - px, dy = G.cy - py, dd = k_abs(dx) > k_abs(dy) ? k_abs(dx) : k_abs(dy); if (dd > 70) { fx += dx * 3 / dd; fy += dy * 3 / dd; } }
                if (s->fear < 16) for (int w = 0; w < G.nwood; w++) { int dx = G.wood[w][0] - px, dy = G.wood[w][1] - py, r = G.wood[w][2], d2 = dx * dx + dy * dy;      // and a wood draws it in
                    if (d2 < (r + 34) * (r + 34) && d2 > r * r / 2) { int dd = k_sqrt(d2); fx += dx * 4 / dd; fy += dy * 4 / dd; } } }
            if (px < FX0 + 26) fx += (FX0 + 26 - px) * 3; if (px > FX1 - 26) fx -= (px - FX1 + 26) * 3;
            if (py < FY0 + 26) fy += (FY0 + 26 - py) * 3; if (py > FY1 - 26) fy -= (py - FY1 + 26) * 3;
            if (G.stream && !in_ford(py)) { int sx2 = px - stream_x(py), lim = STREAM_HW + 22; if (k_abs(sx2) < lim) fx += sx2 > 0 ? (lim - sx2) * 2 : -(lim + sx2) * 2; }
            for (int f = 0; f < G.nfold; f++) { const Fold *F = &G.fold[f]; int dx = px - F->x, dy = py - F->y, R = F->r + 36;     // in the mouth of a gate, a sheep goes in
                if (k_abs(dx) < R && k_abs(dy) < R && dx * dx + dy * dy < R * R && in_gate(F, dx, dy)) { fx -= dx * 16 / R; fy -= dy * 16 / R; } }
        } else { const Fold *F = &G.fold[s->fold]; fx += k_clamp(F->x - px, -30, 30) / 4; fy += k_clamp(F->y - py, -30, 30) / 4; }
        // away from a dog: harder the nearer it is and the faster it is going
        for (int k = 0; k < 2; k++) { const Dog *d = &G.dog[k]; if (!d->on || (!free && (pair || s->fold == k))) continue;
            int dx = px - (d->x >> 8), dy = py - (d->y >> 8), R = d->reach >> 4; if (k_abs(dx) >= R || k_abs(dy) >= R) continue;
            int d2 = dx * dx + dy * dy; if (d2 >= R * R) continue;
            int dd = k_sqrt(d2); if (dd < 1) { dd = 1; dx = 1; }
            int f = (R - dd) * d->press / R; if (s->hid) f /= 3;  // in a wood it hardly heeds a dog at all
            fx += dx * f / dd; fy += dy * f / dd; if (f * 5 / 2 > ft) ft = f * 5 / 2; }
        // apart from the ones right beside it, read from the fine buckets
        int sep = (free ? SEP_FREE + (i * 7 & 3) : SEP_IN) * 16, sep2 = sep * sep;      // some like more room than others
        for (int v = by - 1; v <= by + 1; v++) for (int u = bx - 1; u <= bx + 1; u++) { if ((unsigned)u >= BW || (unsigned)v >= BH) continue;
            for (int j = G.bhead[v * BW + u]; j >= 0; j = G.sh[j].nxt) { const Sheep *o = &G.sh[j]; if (j == i || o->st != s->st) continue;
                int dx = (s->x - o->x) / 16, dy = (s->y - o->y) / 16; if (k_abs(dx) >= sep || k_abs(dy) >= sep) continue;
                int d2 = dx * dx + dy * dy; if (d2 >= sep2) continue;
                if (!d2) dx = i > j ? 8 : -8;
                int w = (sep2 - d2) * 64 / sep2; fx += dx * w * 5 / 1024; fy += dy * w * 5 / 1024; } }
        if (ft > 255) ft = 255;
        if (ft > s->fear) s->fear += ft - s->fear > 14 ? 14 : ft - s->fear; else if (s->fear > 0) s->fear--;
        if (s->bolt > 0) s->bolt--;
        int drag = !free ? 200 : s->bolt ? 251 : 240 + (s->fear >> 5);      // a frightened sheep runs on
        s->vx = s->vx * drag / 256 + fx; s->vy = s->vy * drag / 256 + fy;
        int vmax = 120 + s->fear * 3; if (s->hid && !s->bolt) vmax /= 2;
        int ax = k_abs(s->vx), ay = k_abs(s->vy), sp = ax > ay ? ax + (ay * 3 >> 3) : ay + (ax * 3 >> 3);
        if (sp > vmax) { s->vx = s->vx * vmax / sp; s->vy = s->vy * vmax / sp; }
        s->x += s->vx; s->y += s->vy;
        sheep_walls(s);
    }
}

// ---- the shapes at the edge
static void take(Sheep *s, int loud) {
    int x = s->x >> 8, y = s->y >> 8; s->st = S_GONE; G.lost++;
    for (int j = 0; j < 10; j++) { int a = k_vrr(0, 1023); int v = k_vrr(60, 260); k_spark(s->x, s->y, k_cos(a) * v >> 12, k_sin(a) * v >> 12, k_vrr(20, 44), C_RED, 0); }
    if (loud) { snd(1, 110, 48, 420, 200, x); k_boom(x, y, C_RED, 70); } else snd(1, 90, 50, 160, 70, x);
}
static void shapes_frame(void) {
    int warn = 0, wx = SW / 2, sight = 300 + G.dusk * 300 / 256 + G.level * 30, speed = 130 + G.dusk * 90 / 256 + G.level * 12;
    for (int i = 0; i < G.ns; i++) G.sh[i].hunted = 0;
    for (int j = 0; j < G.nshape; j++) if (G.shp[j].st == H_HUNT) G.sh[G.shp[j].tgt].hunted = 1;
    for (int j = 0; j < G.nshape; j++) { Shape *h = &G.shp[j]; int hx = h->x >> 8, hy = h->y >> 8;
        if (h->t > 0) h->t--;
        if (h->st == H_LURK) {
            if ((int)((K.tick + (u32)j) % 3) == 0) { h->per += h->dir; if (k_rr(0, 499) == 0) h->dir = -h->dir; per_pos(h->per, &hx, &hy); h->x = hx * 256; h->y = hy * 256; }      // it paces the edge
            if (!h->t && (K.tick + (u32)j * 3) % 8 == 0) { int best = -1, bd = sight * sight;
                for (int i = 0; i < G.ns; i++) { const Sheep *s = &G.sh[i]; if (s->st != S_FREE || s->alone < ALONE_T || s->hid || s->hunted) continue;
                    int sx = s->x >> 8, sy = s->y >> 8, d2 = dist2(hx, hy, sx, sy), lit = 0; if (d2 >= bd) continue;
                    for (int k = 0; k < 2; k++) if (G.dog[k].on && dist2(sx, sy, G.dog[k].x >> 8, G.dog[k].y >> 8) < (GUARD + 20) * (GUARD + 20)) lit = 1;
                    if (!lit) { bd = d2; best = i; } }
                if (best >= 0) { h->st = H_HUNT; h->tgt = best; G.sh[best].hunted = 1; k_note("shape %d goes for sheep %d, %d away", j, best, k_sqrt(bd)); } }
        } else if (h->st == H_HUNT) { Sheep *s = &G.sh[h->tgt]; int sx = s->x >> 8, sy = s->y >> 8, lit = 0;
            for (int k = 0; k < 2; k++) if (G.dog[k].on && dist2(hx, hy, G.dog[k].x >> 8, G.dog[k].y >> 8) < GUARD * GUARD) lit = 1;
            if (lit) { shape_back(h, 220); k_note("shape %d driven back", j); continue; }           // a dog's light turns it
            if (s->st != S_FREE || !s->alone || s->hid) { shape_back(h, 60); continue; }              // the sheep is back with the others
            int ux, uy, dd = dist_px(hx, hy, sx, sy); unit(sx - hx, sy - hy, &ux, &uy); h->x += ux * speed / 256; h->y += uy * speed / 256;
            if (300 - dd > warn) { warn = 300 - dd; wx = sx; }
            if (dd < 9) { take(s, 1); k_note("sheep %d taken by shape %d (%d lost)", h->tgt, j, G.lost); h->st = H_BACK; h->t = 300; }
        } else if (h->st == H_BACK) { int per = per_of(hx, hy), tx, ty, ux, uy; per_pos(per, &tx, &ty);
            if (dist2(hx, hy, tx, ty) < 16) { h->st = H_LURK; h->per = per; h->x = tx * 256; h->y = ty * 256; }
            else { unit(tx - hx, ty - hy, &ux, &uy); h->x += ux * 620 / 256; h->y += uy * 620 / 256; } }
    }
    G.warn = warn; G.warn_x = wx;                                // (the low note is sounded with the wind, in g_frame)
}

// ---- the computer's dog
// which sheep a dog is working. Its own flock is the free sheep near the one it chose last time; a second dog takes
// sheep the first has not got if there are any, and shares its flock if there are none. Sheep across the water
// from the fold come first.
static int grp_ok(const Sheep *s, int pass, int nfar, int fside, int ob, int ofar) {
    if (s->st != S_FREE) return 0;
    int farok = !nfar || s->side != fside, mine = !(s->grp & ob);
    return pass == 0 ? mine && (ofar ? s->side == fside : farok) : pass == 1 ? mine : pass == 2 ? farok : 1;      // the other dog is at the far side already: take home the ones that are over
}
static void pick_group(int k, Grp *g) {
    Dog *d = &G.dog[k]; const Dog *o = &G.dog[!k]; int px = d->x >> 8, py = d->y >> 8, bit = 1 << k, ob = (!RIV && o->on) ? 3 - bit : 0;
    const Fold *F = &G.fold[RIV ? k : 0]; int fside = fold_side(F), nfar = 0, near2 = 1 << 30, seed = -1, pass = 0, ofar = 0;
    int mx = F->x + F->gx * F->r / 4096, my = F->y + F->gy * F->r / 4096;
    memset(g, 0, sizeof *g);
    for (int i = 0; i < G.ns; i++) { Sheep *s = &G.sh[i]; s->grp &= (u8)~bit; if (s->st != S_FREE) continue;
        if (G.stream && !RIV && s->side != fside) { nfar++; if (s->grp & ob) ofar = 1; }      // (RIVALS: the near side first)
        int d2 = dist2(px, py, s->x >> 8, s->y >> 8); if (d2 < near2) near2 = d2; }
    g->near = k_sqrt(near2);
    for (; pass < 4; pass++) { s64 best = (s64)1 << 60;
        for (int i = 0; i < G.ns; i++) { const Sheep *s = &G.sh[i]; if (!grp_ok(s, pass, nfar, fside, ob, ofar)) continue;
            int sx = s->x >> 8, sy = s->y >> 8; s64 c = d->have ? dist2(sx, sy, d->wx, d->wy) : RIV ? (s64)dist2(sx, sy, mx, my) + dist2(sx, sy, px, py) / 4 : dist2(sx, sy, px, py);
            if (c < best) { best = c; seed = i; } }
        if (seed >= 0) break; }
    if (seed < 0) { d->have = 0; return; }
    const Sheep *sd = &G.sh[seed]; int sx0 = sd->x >> 8, sy0 = sd->y >> 8, n = 0, ax = 0, ay = 0, r1 = RIV ? 80 : 150, r2 = RIV ? 100 : 190;      // in RIVALS a dog cuts out a part of the flock and takes that
    for (int i = 0; i < G.ns; i++) { const Sheep *s = &G.sh[i]; if (grp_ok(s, pass, nfar, fside, ob, ofar) && dist2(sx0, sy0, s->x >> 8, s->y >> 8) < r1 * r1) { ax += s->x >> 8; ay += s->y >> 8; n++; } }
    int c0x = ax / n, c0y = ay / n; n = 0; ax = ay = 0;
    for (int i = 0; i < G.ns; i++) { Sheep *s = &G.sh[i]; if (grp_ok(s, pass, nfar, fside, ob, ofar) && dist2(c0x, c0y, s->x >> 8, s->y >> 8) < r2 * r2) { s->grp |= (u8)bit; ax += s->x >> 8; ay += s->y >> 8; n++; } }
    if (!n) { G.sh[seed].grp |= (u8)bit; ax = sx0; ay = sy0; n = 1; }
    g->n = n; g->cx = ax / n; g->cy = ay / n; g->side = sd->side; g->share = pass >= 2 && ob; g->far = seed;
    int fd = -1, md = 0; g->hid_d2 = 1 << 30;
    for (int i = 0; i < G.ns; i++) { const Sheep *s = &G.sh[i]; if (s->st != S_FREE || !(s->grp & bit)) continue; int dd = dist_px(g->cx, g->cy, s->x >> 8, s->y >> 8); md += dd; if (dd > fd) { fd = dd; g->far = i; }
        if (s->hid) { int d2 = dist2(px, py, s->x >> 8, s->y >> 8); g->hid++; if (d2 < g->hid_d2) g->hid_d2 = d2; } }
    g->fd = fd; g->md = md / n; d->have = 1; d->wx = g->cx; d->wy = g->cy;
}
// where a flock at (cx, cy) should be pushed to next, to end up through this fold's gate: round the ring to the
// front of the gate if it is behind the fold, then to the gate's mouth, then in
static void goal(const Fold *F, int cx, int cy, int *gx, int *gy) {
    int mx = F->x + F->gx * (F->r + 40) / 4096, my = F->y + F->gy * (F->r + 40) / 4096, dx = cx - F->x, dy = cy - F->y, da = adiff(k_atan(dy, dx), F->ga);
    if (k_abs(da) > 215) { int a = k_atan(dy, dx) - (da > 0 ? 150 : -150); *gx = F->x + k_cos(a) * (F->r + 105) / 4096; *gy = F->y + k_sin(a) * (F->r + 105) / 4096; }
    else if (dist2(cx, cy, mx, my) < 30 * 30 || (in_gate(F, dx, dy) && dx * dx + dy * dy < (F->r + 84) * (F->r + 84))) { *gx = F->x; *gy = F->y; }
    else { *gx = mx; *gy = my; }
}
// a flock is not walked through a wood: if one lies on the way, the way goes round it
static void route(int cx, int cy, int *gx, int *gy) {
    for (int w = 0; w < G.nwood; w++) { int wx = G.wood[w][0], wy = G.wood[w][1], r = G.wood[w][2], dx = *gx - cx, dy = *gy - cy, len = k_sqrt(dx * dx + dy * dy); if (len < 1) continue;
        int t = ((wx - cx) * dx + (wy - cy) * dy) / len, off = ((wx - cx) * -dy + (wy - cy) * dx) / len, sgn = off > 0 ? -1 : 1;
        if (t <= 0 || t >= len + r || k_abs(off) > r + 56 || dist2(cx, cy, wx, wy) < (r + 16) * (r + 16)) continue;
        *gx = k_clamp(wx + -dy * sgn * (r + 100) / len, FX0 + 30, FX1 - 30); *gy = k_clamp(wy + dx * sgn * (r + 100) / len, FY0 + 30, FY1 - 30); }
}
static void ai_think(int k) {
    Dog *d = &G.dog[k]; const Dog *o = &G.dog[!k]; int px = d->x >> 8, py = d->y >> 8, me = RIV ? k : 0;
    const Fold *F = &G.fold[me]; int mx = F->x + F->gx * (F->r + 40) / 4096, my = F->y + F->gy * (F->r + 40) / 4096;
    d->bark_want = 0;
    // a sheep a shape has chosen comes first, for whichever dog is nearer
    int gj = -1, gd = 1 << 30;
    for (int j = 0; j < G.nshape; j++) { const Shape *h = &G.shp[j]; if (h->st != H_HUNT) continue;
        const Sheep *s = &G.sh[h->tgt]; int sx = s->x >> 8, sy = s->y >> 8;
        if (dist_px(h->x >> 8, h->y >> 8, sx, sy) > 460 - d->lazy * 34) continue;              // a dull dog sees it late
        int dme = dist_px(px, py, sx, sy), dot = o->on ? dist_px(o->x >> 8, o->y >> 8, sx, sy) : 1 << 20;
        if (o->on && dot < dme && (o->ai || dot < 220)) continue;
        if (RIV && dme > 240) continue;
        if (dme < gd) { gd = dme; gj = j; } }
    if (gj >= 0) { const Shape *h = &G.shp[gj]; const Sheep *s = &G.sh[h->tgt];
        d->tx = ((s->x >> 8) * 2 + (h->x >> 8)) / 3; d->ty = ((s->y >> 8) * 2 + (h->y >> 8)) / 3; d->gait = gd > 140 ? 2 : 1; d->job = J_GUARD; d->have = 0; return; }      // (and afterwards it brings that one in)
    Grp g; if (RIV) d->have = 0;                                 // RIVALS: always the sheep nearest home, so a few sent running by a bark are followed in
    pick_group(k, &g);
    if (!g.n) {                                                    // none left in the field
        const Fold *R = &G.fold[!k];
        if (RIV && G.home[!k] > 0 && G.lamp > 480 && G.home[k] < G.home[!k] + 10 && d->lazy <= 7) {      // RIVALS: into the other fold, to its back wall, and bark them out of the gate
            d->tx = R->x - R->gx * (R->r - 18) / 4096; d->ty = R->y - R->gy * (R->r - 18) / 4096; d->job = J_STEAL;
            int dt = dist_px(px, py, d->tx, d->ty); d->gait = dt < 8 ? 0 : dt > 150 ? 2 : 1; if (dt < 30) d->bark_want = 1;
        } else { d->tx = RIV ? mx : mx - F->gy * 70 / 4096 * (k ? -1 : 1); d->ty = RIV ? my : my + F->gx * 70 / 4096 * (k ? -1 : 1); d->job = J_REST; d->gait = dist2(px, py, d->tx, d->ty) < 100 ? 0 : 1; }
        return; }
    // where this flock is to go: the ford first if water lies between it and the fold
    int gx, gy, far = G.stream && g.side != fold_side(F);
    if (far) { int level = in_ford(g.cy), xs = stream_x(G.ford_y), toward = fold_side(F) ? 1 : -1; gx = xs + (level ? toward * 90 : -toward * 70); gy = G.ford_y; }
    else goal(F, g.cx, g.cy, &gx, &gy);
    route(g.cx, g.cy, &gx, &gy);
    if (g.hid && g.hid_d2 < 100 * 100) d->bark_want = 1;          // in a wood only a bark will shift them
    int thr = 38 + 8 * k_sqrt(g.n), ux, uy, ox, oy, ext, back, lat = 0;
    const Sheep *fs = &G.sh[g.far]; int fxp = fs->x >> 8, fyp = fs->y >> 8;
    if (g.n > 1 && g.fd > thr) {                                  // collect: behind the furthest one, as seen from the rest
        int tox = g.cx, toy = g.cy; if (G.stream && fs->side != (g.cx > stream_x(g.cy))) { tox = stream_x(G.ford_y); toy = G.ford_y; }
        unit(fxp - tox, fyp - toy, &ux, &uy); ox = fxp; oy = fyp; ext = 0; back = 40; d->job = J_COLLECT;
    } else {                                                      // drive: behind the flock, as seen from where it is to go
        unit(g.cx - gx, g.cy - gy, &ux, &uy); ox = g.cx; oy = g.cy; ext = g.md * 3 / 2; back = ext + 40;
        if (g.share && o->on) { int side = k ? -1 : 1;             // two dogs on one flock: a flank each
            if (!o->ai) { int cr = ((o->x >> 8) - ox) * -uy + ((o->y >> 8) - oy) * ux; side = cr > 0 ? -1 : 1; }
            lat = side * ext * 7 / 10 + (k_sin((int)K.tick * 5) * 18 >> 12); }
        else { int amp = ext < 64 ? ext : 64; lat = k_sin((int)K.tick * 4 + k * 512) * amp >> 12; }      // one dog wears from side to side
        if (RIV && o->on && g.near < 90 && dist2(o->x >> 8, o->y >> 8, ox, oy) < 220 * 220 && (px - ox) * ux + (py - oy) * uy > 0) d->bark_want = 1;   // RIVALS, and the other dog is leaning on the same sheep: a bark sends a few home
        if (d->job != J_DRIVE) { d->job = J_DRIVE; d->stall_t = 0; }
        int left = dist_px(g.cx, g.cy, gx, gy);
        if (d->stall_t == 0) d->stall_d = left;
        if (++d->stall_t > 300 / (8 + d->lazy * 3)) { if (left > d->stall_d - 12 && dist2(px, py, ox, oy) < (ext + 110) * (ext + 110)) d->bark_want = 1; d->stall_t = 0; }      // nothing has moved for a while: a bark
    }
    int vx = px - ox, vy = py - oy, along = (vx * ux + vy * uy) / 256, across = (vx * -uy + vy * ux) / 256, tx, ty;
    d->heel = 0;
    if (along < ext / 3) {                                        // in front of them or beside them: go round, wide
        int sgn = across > 0 ? 1 : across < 0 ? -1 : k ? -1 : 1, wide = ext + (d->job == J_COLLECT ? 96 : 150), fwd = k_clamp(along + 130, -wide, back);
        tx = ox + (-uy * sgn * wide + ux * fwd) / 256; ty = oy + (ux * sgn * wide + uy * fwd) / 256;
    } else if (k_abs(across - lat) > ext / 2 + 30) { tx = ox + (ux * back - uy * lat) / 256; ty = oy + (uy * back + ux * lat) / 256; }      // behind them, but not yet in line
    else { tx = ox + -uy * lat / 256; ty = oy + ux * lat / 256; d->heel = 46 - d->lazy * 3; }      // in line: walk at them, and they walk on ahead (ai_frame holds it off their heels)
    if (d->lazy) { int e = k_rr(-d->lazy * 5, d->lazy * 5); tx += e; e = k_rr(-d->lazy * 5, d->lazy * 5); ty += e; }
    d->tx = k_clamp(tx, FX0, FX1); d->ty = k_clamp(ty, FY0, FY1);
    int dt = dist_px(px, py, d->tx, d->ty); d->gait = dt < 8 ? 0 : dt > 120 ? 2 : 1;
}
static void ai_frame(int k) {
    Dog *d = &G.dog[k];
    if (--d->think <= 0) { ai_think(k); d->think = 8 + d->lazy * 3; }
    if (d->bark_want && !d->bark_cd) { bark(k); d->bark_want = 0; d->bark_cd = 110; }
    int dx = d->tx - (d->x >> 8), dy = d->ty - (d->y >> 8), dd = k_sqrt(dx * dx + dy * dy);
    int run = d->gait == 2, safe = d->job == J_STEAL ? 60 : d->job == J_GUARD ? 170 : 205 - d->lazy * 11, heel = d->job == J_DRIVE || d->job == J_COLLECT ? d->heel : 0, near2 = 1 << 30;
    for (int i = 0; i < G.ns; i++) if (G.sh[i].st == S_FREE) { int d2 = dist2(d->x >> 8, d->y >> 8, G.sh[i].x >> 8, G.sh[i].y >> 8); if (d2 < near2) near2 = d2; }
    if (near2 < safe * safe) run = 0;                             // it does not run near sheep, nor tread on their heels (a dull one does both more)
    if (dd < 5 || !d->gait || near2 < heel * heel) dog_move(k, 0, 0, 0);
    else { int e = dd < 24 ? dd * 256 / 24 : 256; dog_move(k, dx * e / dd, dy * e / dd, run); }
}

// ---- a field made ready
static void field_build(const FieldDef *f, int level) {
    int rivals = RIV, solo = G.mode == M_SOLO, flock = f->flock + level * 12;
    if (solo) flock = flock * 2 / 3;
    flock = k_clamp(flock & ~1, 8, NS);
    G.fd = f; G.level = level; G.nfold = rivals ? 2 : 1; G.ns = G.flock = flock; G.need = flock * f->need_pc / 100;
    G.lamp0 = G.lamp = f->secs * 60 * (100 - (level > 4 ? 4 : level) * 6) / 100;
    G.dusk0 = G.dusk = f->dusk; G.home[0] = G.home[1] = 0; G.lost = 0; G.bonus = 0; G.warn = 0;
    G.bell_due[0] = G.bell_due[1] = 0; G.bell_n[0] = G.bell_n[1] = 0;
    G.stream = f->stream_x != 0; G.sx = f->stream_x; G.samp = f->stream_amp; G.ford_y = f->ford_y; G.ford_h = f->ford_h;
    G.nwood = 0; for (int w = 0; w < 2; w++) if (f->wood[w][2]) { for (int c = 0; c < 3; c++) G.wood[G.nwood][c] = f->wood[w][c]; G.nwood++; }
    for (int i = 0; i < G.nfold; i++) { Fold *F = &G.fold[i];
        F->x = i ? SW - f->fold_x : f->fold_x; F->y = f->fold_y; F->ga = i ? (512 - f->gate_a) & 1023 : f->gate_a; F->gw = f->gate_w - (level > 2 ? 4 : level * 2);
        F->r = k_sqrt((rivals ? flock * 3 / 4 : flock) * 56) + 8; F->gx = k_cos(F->ga); F->gy = k_sin(F->ga); }
    memset(G.sh, 0, sizeof G.sh); memset(G.shp, 0, sizeof G.shp); memset(trail, 0, sizeof trail); k_fx_clear();
    for (int i = 0; i < flock; i++) { Sheep *s = &G.sh[i]; s->st = S_FREE;
        if (rivals && (i & 1)) { s->x = (SW << 8) - G.sh[i - 1].x; s->y = G.sh[i - 1].y; }
        else { int two = f->bx && (i & 2), cx = two ? f->bx : f->ax, cy = two ? f->by : f->ay, x = cx, y = cy;
            for (int t = 0; t < 30; t++) { int a = k_rr(0, 1023); int r = k_sqrt(k_rr(0, f->ar * f->ar));
                x = k_clamp(cx + (k_cos(a) * r >> 12), FX0 + 12, FX1 - 12); y = k_clamp(cy + (k_sin(a) * r >> 12), FY0 + 12, FY1 - 12); if (spot_free(x, y)) break; }
            s->x = x * 256; s->y = y * 256; }
        s->side = (u8)(G.stream && (s->x >> 8) > stream_x(s->y >> 8)); }
    for (int k = 0; k < 2; k++) { Dog *d = &G.dog[k]; const Fold *F = &G.fold[rivals ? k : 0]; int human = d->human, lazy = d->lazy, on = d->on, side = rivals ? 0 : k ? -1 : 1;
        memset(d, 0, sizeof *d); d->human = human; d->lazy = lazy; d->on = on; d->ai = !human; d->reach = REACH0 * 16;
        d->x = (F->x + (F->gx * (F->r + 44) - F->gy * side * 46) / 4096) * 256; d->y = (F->y + (F->gy * (F->r + 44) + F->gx * side * 46) / 4096) * 256;
        for (int i = 0; i < DTRAIL; i++) { d->hx[i] = (s16)(d->x >> 8); d->hy[i] = (s16)(d->y >> 8); } d->think = 1 + k * 4; }
    G.nshape = k_clamp(f->shapes + level, 0, NSHAPE);
    for (int j = 0; j < G.nshape; j++) { Shape *h = &G.shp[j]; int x, y; h->st = H_LURK; h->per = PER * j / G.nshape + k_rr(0, 300); h->dir = (j & 1) ? 1 : -1; h->t = 240; per_pos(h->per, &x, &y); h->x = x * 256; h->y = y * 256; }
    for (int cy = 0; cy < BH; cy++) for (int cx = 0; cx < BW; cx++) { u32 h = hash2((u32)cx, (u32)cy + 77u); int i = cy * BW + cx, x = cx * BC + (int)(h % 13u), y = cy * BC + (int)((h >> 4) % 13u);
        tuft[i][0] = (u8)(h % 13u); tuft[i][1] = (u8)((h >> 4) % 13u); tuft[i][2] = (u8)(h >> 9);
        tuft_on[i] = x > FX0 && x < FX1 && y > FY0 && y < FY1 && spot_free(x, y) ? (in_wood(x, y) ? 2 : 1) : 0; }
    k_note("field %d (%s) level %d: %d sheep, need %d, lamp %d s, %d shapes", G.field, f->name, level, flock, G.need, G.lamp / 60, G.nshape);
}

// ---- the game round it
static void bells(void) {                                         // each sheep through a gate rings the next note up
    for (int f = 0; f < G.nfold; f++) if (G.bell_due[f] > 0 && (K.tick + (u32)f * 2) % 5 == 0) {
        int top = RIV ? G.flock / 2 : G.need > 0 ? G.need : G.flock, n = G.bell_n[f]++ * 15 / (top > 1 ? top - 1 : 1); G.bell_due[f]--;
        if (n > 15) n = 14 + (G.bell_n[f] & 1);
        snd(3, SCALE[n], SCALE[n] * 2, 520, 84, G.fold[f].x); }
}
static void world_frame(int live) {
    for (int k = 0; k < 2; k++) { Dog *d = &G.dog[k]; if (!d->on) continue;
        if (!live) { dog_move(k, 0, 0, 0); continue; }
        if (d->ai) { ai_frame(k); continue; }
        int p = K.pad[k], ux = ((p & P_RIGHT) ? 1 : 0) - ((p & P_LEFT) ? 1 : 0), uy = ((p & P_DOWN) ? 1 : 0) - ((p & P_UP) ? 1 : 0), s = ux && uy ? 181 : 256;
        if (p & P_ANY) d->hold++; else { if (d->hold > 0 && d->hold < HOLD_RUN) bark(k); d->hold = 0; }      // tapped: a bark. Held: a run
        dog_move(k, ux * s, uy * s, d->hold >= HOLD_RUN);
        if ((int)(K.tick & 15) == k) { Grp g; d->have = 0; pick_group(k, &g); } }      // which sheep a person is working, so the computer's dog can take the others
    flock_frame();
    if (live) { shapes_frame(); int p = (G.lamp0 - G.lamp) * 256 / G.lamp0; G.dusk = G.dusk0 + (256 - G.dusk0) * p * p / 65536; }      // dusk comes slowly, then all at once
    bells();
}
static void set_dogs(int a, int b, int ha, int hb, int la, int lb) {
    memset(G.dog, 0, sizeof G.dog); G.dog[0].on = a; G.dog[1].on = b; G.dog[0].human = ha; G.dog[1].human = hb; G.dog[0].lazy = la; G.dog[1].lazy = lb;
}
static void title_field(void) { G.mode = M_PAIR; G.field = k_rr(0, 5); set_dogs(1, 1, 0, 0, 2, 2); field_build(&RUNF[G.field], 0); G.phase = PH_LIVE; G.t = 0; }
static void title_enter(void) { G.state = ST_TITLE; K.msg_t = 0; G.score = 0; title_field(); k_music(&T_TITLE); }
static void field_start(void) {
    char b[64], *e; const FieldDef *f; int level = 0;
    if (RIV) f = &RIVF[G.field % 3];
    else if (G.field < NRUN) f = &RUNF[G.field];
    else { f = &RUNF[2 + (G.field - 2) % (NRUN - 2)]; level = 1 + (G.field - NRUN) / (NRUN - 2); }
    field_build(f, level); G.phase = PH_INTRO; G.t = 0;
    if (RIV) { e = k_num(k_put(b, "FIELD "), G.field + 1); k_put(e, " OF 3. MOST SHEEP IN YOUR OWN FOLD."); }
    else { e = k_num(k_put(b, "BRING "), G.need); e = k_num(k_put(e, " OF "), G.flock); k_put(e, " HOME BEFORE THE LAMP BURNS DOWN"); }
    k_say(f->name, b, 165, C_BONE);
}
static void start(int mode, int who, int field, int two) {        // two: a person on each dog from the start
    G.state = ST_PLAY; G.mode = mode; G.field = field; G.score = 0; G.total[0] = G.total[1] = 0; G.new_best = 0; G.solo_dog = who;
    int h0 = !K.demo && (two || who == 0), h1 = !K.demo && (two || who == 1), d = G.dial ? G.dial - 1 : K.demo ? 2 : mode == M_RIVALS ? DIAL : HELP;
    if (mode == M_SOLO) set_dogs(who == 0, who == 1, h0, h1, d, d); else set_dogs(1, 1, h0, h1, d, d);
    k_music(mode == M_PAIR ? &T_PAIR : mode == M_SOLO ? &T_SOLO : &T_RIVALS); field_start();
}
static void field_over(int night) {
    char b[64], *e; G.phase = PH_DONE; G.t = 0;
    if (RIV) {
        G.total[0] += G.home[0]; G.total[1] += G.home[1]; int w = G.home[0] > G.home[1] ? 0 : G.home[1] > G.home[0] ? 1 : -1;
        e = k_num(k_put(b, "VIOLET "), G.home[0]); k_num(k_put(e, "   GREEN "), G.home[1]);
        k_say(w < 0 ? "LEVEL" : w ? "GREEN'S FIELD" : "VIOLET'S FIELD", b, 250, w < 0 ? C_BONE : DCOL[w]); snd(3, 392, 784, 900, 110, SW / 2);
        k_note("rivals field %d over: violet %d green %d lost %d, %d s left", G.field, G.home[0], G.home[1], G.lost, G.lamp / 60);
        return; }
    int all = G.home[0] == G.flock; G.pass = G.home[0] >= G.need; G.bonus = G.pass && !night ? G.lamp / 60 * 5 + (all ? 200 : 0) : 0; G.score += G.bonus;
    if (all) { e = k_num(k_put(b, "NONE LOST. "), G.bonus); k_put(e, " FOR THE LIGHT LEFT."); k_say("ALL HOME", b, 250, C_AMBER); }
    else if (G.pass) { e = k_num(b, G.home[0]); e = k_num(k_put(e, " HOME, "), G.lost); e = k_put(e, " LOST."); if (G.bonus) { e = k_num(k_put(e, " "), G.bonus); k_put(e, " FOR THE LIGHT LEFT."); } k_say("ENOUGH", b, 250, C_BONE); }
    else { e = k_num(b, G.home[0]); e = k_num(k_put(e, " HOME. "), G.need); k_put(e, " WERE NEEDED."); k_say("NOT ENOUGH", b, 250, C_RED); }
    static const int up[5] = { 392, 494, 587, 784, 988 }, down[4] = { 392, 330, 247, 196 };
    if (!quiet()) { if (G.pass) k_snd_run(up, all ? 5 : 3, 9, 900, 100); else k_snd_run(down, 4, 14, 1300, 100); }
    k_note("field %d over: %d home of %d (need %d), %d lost, %d s left, bonus %d, score %d", G.field, G.home[0], G.flock, G.need, G.lost, G.lamp / 60, G.bonus, G.score);
}
static void run_over(void) {
    char b[64], *e; int m = G.mode == M_SOLO; G.phase = PH_END; G.t = 0;
    if (!K.demo && (G.dog[0].human || G.dog[1].human)) { if (G.score > SV.best[m]) { SV.best[m] = G.score; G.new_best = 1; } if (G.field + 1 > SV.far[m]) SV.far[m] = G.field + 1; k_save(); }
    e = k_num(k_put(b, "SCORE "), G.score); e = k_num(k_put(e, ". FIELD "), G.field + 1); k_put(e, ".");
    k_say(G.new_best ? "A NEW BEST" : "THE RUN ENDS", b, 600, G.new_best ? C_AMBER : C_BONE);
    k_note("run over at field %d, score %d", G.field + 1, G.score);
}
static void match_over(void) {
    char b[64], *e; int w = G.total[0] > G.total[1] ? 0 : G.total[1] > G.total[0] ? 1 : -1; G.phase = PH_END; G.t = 0;
    if (!K.demo && G.dog[0].human != G.dog[1].human) { SV.played++; if (w >= 0 && G.dog[w].human) SV.won++; k_save(); }
    e = k_num(k_put(b, "VIOLET "), G.total[0]); k_num(k_put(e, "   GREEN "), G.total[1]);
    k_say(w < 0 ? "ALL SQUARE" : w ? "GREEN WINS" : "VIOLET WINS", b, 600, w < 0 ? C_BONE : DCOL[w]);
    static const int fan[6] = { 392, 494, 587, 784, 988, 1175 }; k_snd_run(fan, 6, 8, 1000, 110);
    k_note("match over: violet %d green %d", G.total[0], G.total[1]);
}
static void play_frame(void) {
    G.t++;
    for (int k = 0; k < 2; k++) { Dog *d = &G.dog[k]; if (d->on && !K.demo && !d->human && (K.hit[k] & P_ANY)) { d->human = 1; d->ai = 0; d->hold = HOLD_RUN; } }   // a person takes the computer's dog
    if (RIV && !K.demo && !G.dial) { int c = G.dog[0].ai ? 0 : 1, lead = G.total[c] + G.home[c] - G.total[!c] - G.home[!c];                                    // the computer eases off when well ahead
        G.dog[c].lazy = !G.dog[c].ai ? 0 : lead > 8 ? DIAL + 3 : lead < -8 ? DIAL - 2 : DIAL; }
    switch (G.phase) {
    case PH_INTRO:
        world_frame(0);
        if (G.t == 45 || G.t == 85 || G.t == 125) snd(3, G.t == 45 ? 392 : G.t == 85 ? 494 : 587, 1174, 500, 90, SW / 2);
        if (G.t >= 165) { G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; snd(3, 784, 1568, 900, 110, SW / 2); for (int f = 0; f < G.nfold; f++) k_boom(G.fold[f].x, G.fold[f].y, C_AMBER, 200); }
        break;
    case PH_LIVE:
        world_frame(1);
        if (G.t % 600 == 0) k_note("%d s: free %d home %d %d lost %d, lamp %d s", G.t / 60, G.nfree, G.home[0], G.home[1], G.lost, G.lamp / 60);
        if (G.nfree == 0) { field_over(0); break; }
        if (--G.lamp <= 0) { G.phase = PH_NIGHT; G.t = 0; G.dusk = 256; k_say("THE LAMP IS OUT", "", 110, C_RED); snd(1, 150, 40, 1200, 200, SW / 2); break; }
        if (G.lamp == 1800 || G.lamp == 600) { snd(4, 988, 988, 120, 70, SW / 2); k_snd_after(9, 4, 988, 988, 120, 70, 128); }
        break;
    case PH_NIGHT:                                                // the dark takes whatever is still out
        world_frame(0);
        if (G.t % 4 == 0) for (int i = 0; i < G.ns; i++) if (G.sh[i].st == S_FREE) { take(&G.sh[i], 0); break; }
        if (G.nfree == 0 && G.t > 90) field_over(1);
        break;
    case PH_DONE:
        world_frame(0);
        if (G.t >= 270) {
            if (RIV) { if (++G.field >= 3) match_over(); else field_start(); }
            else if (G.pass) { G.field++; field_start(); } else run_over(); }
        break;
    default:
        world_frame(0);
        if (G.t > 600 || (G.t > 120 && ((K.hit[0] | K.hit[1]) & (P_ANY | P_START)))) title_enter();
    }
}
static void g_init(void) {
    K.grid = 0; K.smear = 0;
    for (int i = 0; i < 64; i++) { int v = (k_sin(i * 16) + 4096) >> 5; gust[i] = (u8)(v * v >> 8 > 255 ? 255 : v * v >> 8); }
    title_enter();
}
static void g_frame(void) {
    if (G.state == ST_TITLE) {
        G.t++; world_frame(1);
        if (G.lamp > 0) G.lamp--;
        if (G.nfree == 0 || G.lamp <= 0 || G.t > 5400) title_field();
        int c = k_menu_frame(&MENU, &G.sel), who = (K.hit[1] & (P_ANY | P_START)) && !(K.hit[0] & (P_ANY | P_START)) ? 1 : 0;
        if (c >= 0 && c < 5) { static const int ROW_MODE[5] = { M_PAIR, M_PAIR, M_SOLO, M_RIVALS, M_RIVALS }; start(ROW_MODE[c], who, 0, c == 1 || c == 4); }
    } else { if (k_held_start()) { title_enter(); return; } play_frame(); }
    // the wind, which rises as the light goes, and the low note of a shape closing on a sheep
    int gu = gust[(K.tick / 2) & 63], q = quiet() ? 3 : 1;
    k_hum(2, 420 + gu * 3, (8 + (gu * 14 >> 8) + G.dusk / 12) / q, 128);
    int wg = G.warn > 0 && G.phase == PH_LIVE ? (30 + G.warn / 2) / q : 0;
    k_hum(0, 82, wg, pan_of(G.warn_x)); k_hum(1, 87, wg * 2 / 3, pan_of(G.warn_x));
}
static void g_demo(int mode, int arg) { G.dial = arg / 100; start(mode == 1 ? M_SOLO : mode == 2 ? M_RIVALS : M_PAIR, 0, arg % 100, 0); }   // K_ARG: the field to begin at, plus 100 times (the computer's dial + 1)
static u32 g_sum(void) {
    u32 h = K.rng ^ (u32)(G.lamp * 31 + G.home[0] * 7 + G.home[1] * 5 + G.lost * 3 + G.score);
    for (int k = 0; k < 2; k++) { h = h * 31 + (u32)G.dog[k].x; h = h * 31 + (u32)G.dog[k].y; }
    for (int i = 0; i < G.ns; i++) { const Sheep *s = &G.sh[i]; h = h * 31 + (u32)s->x; h = h * 31 + (u32)s->y + s->st; }
    for (int j = 0; j < G.nshape; j++) { h = h * 31 + (u32)G.shp[j].x; h = h * 31 + (u32)G.shp[j].y; }
    return h;
}

// ---- the picture
static void fold_lights(const Fold *F, int f) {
    int R = F->r, n = R * 5 / 4, col = RIV ? DCOL[f] : C_AMBER, left = G.phase == PH_INTRO ? G.t * 1024 / 165 : G.lamp0 ? (int)((s64)G.lamp * 1024 / G.lamp0) : 0;
    for (int j = 0; j < n; j++) { int a = F->ga + j * 1024 / n, dx = k_cos(a) * R / 4096, dy = k_sin(a) * R / 4096; if (in_gate(F, dx, dy)) continue;
        k_cell(F->x + dx, F->y + dy, col, j * 1024 / n < left ? 150 : 34); }       // the lit part of the ring is the lamp's time left
    int fl = left < 200 ? k_vrr(0, 90) : k_vrr(0, 24);
    k_blob(F->x, F->y, C_AMBER, 90 + left / 6 + fl, 3 + left * 9 / 1024);
}
static void g_lights(void) {
    int day = 256 - G.dusk, rivals = RIV, ph = (int)K.tick / 2;
    for (int c = 0; c < 3; c++) K.base[c] = (u16)((DAY[c] * day + NIGHT[c] * G.dusk) >> 8);      // dusk: the floor's own colour, meadow green to night blue
    // the wake: where sheep have gone the grass stays lit a while
    if (K.tick % 12 == 0) for (int i = 0; i < BW * BH; i++) trail[i] = (u8)(trail[i] - (trail[i] >> 5) - (trail[i] > 0));
    for (int i = 0; i < G.ns; i++) { const Sheep *s = &G.sh[i]; if (s->st != S_FREE) continue; int sp = k_abs(s->vx) + k_abs(s->vy); if (sp < 110) continue;
        u8 *t = &trail[((s->y >> 8) / BC) * BW + (s->x >> 8) / BC]; int v = *t + 2 + sp / 160; *t = (u8)(v > 150 ? 150 : v); }
    // the grass: faint points the wind runs through in bands
    for (int cy = FY0 / BC; cy < BH; cy++) for (int cx = 1; cx < BW - 1; cx++) { int i = cy * BW + cx; if (!tuft_on[i]) continue;
        int x = cx * BC + tuft[i][0], y = cy * BC + tuft[i][1], g = gust[((x * 3 + y * 2) / 8 + ph + tuft[i][2]) & 63];
        int a = ((12 + (g * 50 >> 8)) * (64 + day * 3 / 4) >> 8) + (trail[i] * 3 >> 2); if (tuft_on[i] == 2) continue;
        if (a > 5) k_emit(x, y, C_BONE, a);
        if (trail[i] > 10) { int t = trail[i]; k_emit(x + 6, y + 4, C_BONE, t / 2); k_emit(x - 5, y + 7, C_BONE, t / 3); k_emit(x + 2, y - 6, C_BONE, t / 3); } }      // trodden grass: more of it lit
    // the stream, and light moving down it
    if (G.stream) for (int y = FY0 - 8; y < FY1 + 12; y += 8) { int x = stream_x(y), g = gust[(y / 3 - (int)K.tick / 3) & 63];
        if (in_ford(y)) k_hrow(x - 12, x + 12, y, C_BLUE, 9, 256); else k_hrow(x - 11, x + 11, y, C_BLUE, 34 + (g * 34 >> 8), 256); }      // shallow at the ford
    for (int f = 0; f < G.nfold; f++) fold_lights(&G.fold[f], f);
    // the flock: a sheep's light is its mood, and at dusk a calm one shows best near a dog
    for (int i = 0; i < G.ns; i++) { const Sheep *s = &G.sh[i]; if (!s->st) continue; int x = s->x >> 8, y = s->y >> 8;
        if (s->st == S_IN) { k_cell(x, y, rivals ? DCOL[s->fold] : C_AMBER, 100 + s->fear / 2); continue; }
        int lit = 0; for (int k = 0; k < 2; k++) if (G.dog[k].on) { int dx = k_abs(x - (G.dog[k].x >> 8)), dy = k_abs(y - (G.dog[k].y >> 8)), dd = dx > dy ? dx + dy / 2 : dy + dx / 2; if (150 - dd > lit) lit = 150 - dd; }
        int a = 34 + (86 * day >> 8) + (lit * G.dusk >> 8) + s->fear * 2 / 3; if (s->fear > 90) a += k_vrr(0, s->fear / 2) - s->fear / 4;
        if (s->hid) a = a * 2 / 5;
        k_cell(x, y, C_BONE, a); }
    for (int w = 0; w < G.nwood; w++) for (int j = 0; j < G.wood[w][2] / 2; j++) { int x, y, r; tree(w, j, &x, &y, &r); k_cell(x, y, C_BONE, 26 + (16 * day >> 8)); }      // a wood: the crowns of its trees, seen from above
    for (int j = 0; j < G.nshape; j++) { const Shape *h = &G.shp[j]; if (!h->st) continue; int x = h->x >> 8, y = h->y >> 8, hunt = h->st == H_HUNT;
        k_ring(x, y, 10, C_RED, hunt ? 150 + (k_sin((int)K.tick * 24) * 50 >> 12) : 60); if (hunt) k_blob(x, y, C_RED, 60, 4); }
    for (int k = 0; k < 2; k++) { const Dog *d = &G.dog[k]; if (!d->on) continue; int x = d->x >> 8, y = d->y >> 8;
        for (int i = DTRAIL - 1; i >= 1; i--) k_cell(d->hx[i], d->hy[i], DCOL[k], 150 * (DTRAIL - i) / DTRAIL * d->sp / RUN);
        k_blob(x, y, DCOL[k], 520, 5);
        k_ring(x, y, d->reach >> 4, DCOL[k], 30 + d->sp * 60 / RUN); }               // how far its presence reaches
    if (G.state == ST_TITLE) k_menu_lights("GATHER");
}
static void g_sharp(void) {
    char b[64], *e; int rivals = RIV, day = 256 - G.dusk;
    for (int w = 0; w < G.nwood; w++) for (int j = 0; j < G.wood[w][2] / 2; j++) { int x, y, r; tree(w, j, &x, &y, &r); k_circle(x, y, r, C_BONE, 34 + (22 * day >> 8)); }
    if (G.stream) {                                               // the ford: stones
        for (int j = 0; j < 12; j++) { u32 h = hash2((u32)(j + 9), 3u); int y = G.ford_y - G.ford_h + 8 + (int)(h % (u32)(2 * G.ford_h - 16)); k_dot(stream_x(y) + (int)((h >> 8) % 27u) - 13, y, C_BONE, 150 + (int)((h >> 14) % 80u)); } }
    for (int f = 0; f < G.nfold; f++) { const Fold *F = &G.fold[f]; int col = rivals ? DCOL[f] : C_AMBER, R = F->r, need = rivals ? 0 : G.need;
        int px = -F->gy * F->gw / 4096, py = F->gx * F->gw / 4096, in = k_sqrt(R * R - F->gw * F->gw), bx = F->x + F->gx * in / 4096, by = F->y + F->gy * in / 4096;
        k_dot(bx + px, by + py, col, 256); k_dot(bx - px, by - py, col, 256);                             // the gate's two posts
        k_flare(F->x, F->y, C_AMBER, G.phase == PH_NIGHT ? 0 : 110 + (G.lamp0 ? G.lamp * 120 / G.lamp0 : 0));   // the lamp
        e = k_num(b, G.home[f]); if (need) k_num(k_put(e, "/"), need);
        k_text(0, F->x - k_text_w(0, b) / 2, F->y - R - 34 > FY0 ? F->y - R - 34 : F->y + R + 8, b, col, need && G.home[f] >= need ? 255 : 190); }
    for (int i = 0; i < G.ns; i++) { const Sheep *s = &G.sh[i]; if (!s->st) continue; int x = s->x >> 8, y = s->y >> 8;
        if (s->st == S_IN) { k_dot(x, y, rivals ? DCOL[s->fold] : C_AMBER, 170); continue; }
        int lit = 0; for (int k = 0; k < 2; k++) if (G.dog[k].on) { int dx = k_abs(x - (G.dog[k].x >> 8)), dy = k_abs(y - (G.dog[k].y >> 8)), dd = dx > dy ? dx + dy / 2 : dy + dx / 2; if (150 - dd > lit) lit = 150 - dd; }
        int a = 56 + (104 * day >> 8) + (lit * G.dusk >> 8) + s->fear / 2; if (s->hid) a = a * 2 / 5;
        k_dot(x, y, C_BONE, a > 255 ? 255 : a);
        if (s->hunted) { int r = 9 + (int)((K.tick >> 2) & 3); k_circle(x, y, r, C_RED, 255); k_circle(x, y, r + 1, C_RED, 140); }      // chosen by a shape
        else if (s->alone >= ALONE_T) { int m = 150 + (k_sin((int)K.tick * 20 + i * 90) * 70 >> 12); k_circle(x, y, 9, C_AMBER, m); k_circle(x, y, 10, C_AMBER, m / 2); } }   // alone: it can be taken
    for (int j = 0; j < G.nshape; j++) { const Shape *h = &G.shp[j]; if (!h->st) continue; int x = h->x >> 8, y = h->y >> 8;
        k_px(x - 3, y - 1, 255, 60, 50); k_px(x + 3, y - 1, 255, 60, 50); k_px(x - 2, y - 1, 120, 20, 20); k_px(x + 2, y - 1, 120, 20, 20);
        if (h->st == H_HUNT) { const Sheep *s = &G.sh[h->tgt]; int sx = s->x >> 8, sy = s->y >> 8, n = dist_px(x, y, sx, sy) / 12;      // a dotted line to the one it has chosen
            for (int i = 1; i < n; i++) { int u = i * 12 + (int)(K.tick / 2 % 12); if (u < n * 12 - 8) k_dot(x + (sx - x) * u / (n * 12), y + (sy - y) * u / (n * 12), C_RED, 120); } } }
    for (int k = 0; k < 2; k++) { const Dog *d = &G.dog[k]; if (!d->on) continue; int x = d->x >> 8, y = d->y >> 8;
        k_flare(x, y, DCOL[k], 256); k_circle(x, y, d->reach >> 4, DCOL[k], 40 + d->sp * 60 / RUN); }
    if (G.state == ST_TITLE) { k_menu_sharp(&MENU, G.sel);
        e = k_num(k_put(b, "TOGETHER BEST "), SV.best[0]); k_text(0, 30, 14, b, C_BONE, 130);
        e = k_num(k_put(b, "ALONE BEST "), SV.best[1]); k_text_right(0, SW - 30, 14, b, C_BONE, 130); return; }
    int top = 14, bot = SH - 40, Lx = 30, Rx = SW - 30, sec = (G.lamp + 59) / 60;
    k_time(b, G.lamp); k_text_mid(1, top - 8, b, sec <= 15 ? C_AMBER : C_BONE, 220);
    if (rivals) {
        for (int k = 0; k < 2; k++) { e = k_num(k_put(k_put(b, DNAME[k]), " "), G.home[k]); if (G.field || G.phase >= PH_DONE) { e = k_num(k_put(e, "  MATCH "), G.total[k]); }
            if (k) k_text_right(0, Rx, top, b, DCOL[k], 230); else k_text(0, Lx, top, b, DCOL[k], 230); }
    } else {
        e = k_num(k_put(b, "HOME "), G.home[0]); e = k_num(k_put(e, " OF "), G.flock); k_text(0, Lx, top, b, C_BONE, 220);
        if (G.lost) { int w = k_text_w(0, b); e = k_num(k_put(b, "LOST "), G.lost); k_text(0, Lx + w + 24, top, b, C_RED, 220); }
        e = k_num(k_put(b, "SCORE "), G.score); k_text_right(0, Rx, top, b, C_BONE, 220);
        e = k_num(k_put(b, "FIELD "), G.field + 1); k_text_mid(0, bot, b, C_BONE, 110);
    }
    for (int k = 0; k < 2; k++) if (G.dog[k].on && !G.dog[k].human && !K.demo) { if (k) k_text_right(0, Rx, bot, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", DCOL[k], 110); else k_text(0, Lx, bot, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", DCOL[k], 110); }
    (void)e;
}
const KitGame kit_game = { "Gather", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, &SV, sizeof SV };
