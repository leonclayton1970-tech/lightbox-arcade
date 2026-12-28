// Groove: motorbike racing with the whole circuit on one screen, and a track that remembers.
// Wherever a bike rides it lays rubber, and rubber is grip. The first lap is on dust and the tenth is on rails.
// The rubber is drawn as the track's own light, a dark amber line that brightens lap by lap, so the fast line
// draws itself: you see the line you have made, and you ride it. Rain washes it away and it has to be laid again.
// TEN LAPS is one rider against the clock, with the ghost of the best lap ever ridden on that circuit beside them.
// RACE is two riders over eight laps on a line that belongs to both; the computer rides any bike nobody has touched.
//
// Controls. Stick left and right leans the bike, as its rider sees it. Button 1 (either button of the first column) is
// the throttle and button 2 (the second column) the brake. The third column and stick up and down do nothing, so a
// diagonal on the stick can never brake by accident. Start held leaves.
//
// The bike. The lean asks the tyre for a turn; the brake and the engine ask it too, and are served first. What the tyre
// can give is the rubber under it, less in the wet. Ask for more and the bike slides: it runs wide, scrubs speed, and
// the slide stands it up until tyre and lean agree again. It is caught, never a spin. Off the road is slow dust.
// So the fast way is the rider's way: brake in a straight line, let the brake go as the lean goes on, hold the rubber
// through the bend, and feed the throttle as the bike comes up. All the figures of it are whole numbers and guesses.
//
// The effects, what and why (from the research notes, Coded effects for the cabinet):
//   Rubber as light that stays. modern_game_effects.md names it for this very game, a glowing line kept in a buffer
//     that builds and slowly fades, and says the method is unsourced; software_rendering_on_arm.md part 5 (kept decal
//     layers, redraw only what changed) is how it is paid for. Here the grip map is the picture: one number a texel,
//     written into the kit's kept planes only where a tyre touched it or the rain thinned it. It is the rule made
//     visible, so it is the one effect the game cannot do without.
//   Sparks from a sliding tyre, dust off the road, spray in the wet, wheelspin off the line: classic_effects.md 21,
//     particles (Reeves 1983). Each one says what the tyre is doing at that moment, which is what a rider needs to know.
//   Rain as streaks, rings on the road (classic_effects.md 14, water ripples, here only as rings since nothing needs
//     the full surface), a floor that turns from dust to blue, and the kit's smear so that lights stand in the wet.
//     It has to be seen coming and seen ending, because it changes what every corner will take.
//   A short tail behind each bike (the trail idea in modern_game_effects.md): on a small light it shows heading and
//     speed at a glance. A red light behind when the brake is on, and the ghost turns red where it braked.
//   Kerbs lit on the inside of each bend, braking boards before the sharp ones, five red lamps at the start.
// Not used: K.persist (the rubber is the lasting light, and a smeared screen would blur it), bloom tricks beyond the
//   kit's own, anything that covers the track.
//
// The computer rides the same bike through the same stick. Its dial is how dull it is, 0 sharpest to 10 dullest: how
// early it brakes, how much of the grip it dares use, how its line wanders and how slow its hands are. Against a
// person it starts at DIAL and eases off when well ahead, sharpens when behind. The setting is a guess until someone plays it.
#include "kit.h"

#define FP 65536                // places are pixels times this, speeds pixels times this a frame
#define HMASK (1024 * FP - 1)   // a heading is 1024 to a turn, times FP
#define STEP 4                  // the middle of the road is a point every so many pixels
#define NMAX 1024
#define NDENSE 24000
#define NCIRC 3
#define NVERT 16
#define NSEC 8                  // a lap counts only if its eight parts were ridden in order
#define TRAIL 14
#define NGH 1100                // a ghost: a place every other frame
#define SOLO_LAPS 10
#define RACE_LAPS 8
#define RAIN_LAP 4              // alone, the rain comes as this lap ends: the same run for everyone
#define RAIN_LEN 1080           // frames a shower lasts
#define DIAL 5                  // how dull the computer is against a person at level pegging (0 sharpest, 10 dullest): a guess
#define NTL 90000
#define NRIP 10
#define NLAMP 5

// ---- the bike. Pulls are pixels times FP a frame, a frame.
#define G_FULL 4915             // what a tyre can hold on a full line of rubber
#define G_DUST 2850             // and on bare track
#define G_OFF 2000              // and off the track
#define WETK 80                 // of 256: how much of it the rain takes
#define A_LEAN 4770             // the turn a bike at full lean asks for
#define R_MIN 14                // at a crawl it turns on the bars: no tighter than this many pixels
#define A_BRAKE 5400
#define A_ENG 3600              // the engine's push at low speed
#define POWER 558000000         // above that, its push is this over the speed
#define DRAGK 46                // the air
#define COAST 700               // the engine with the throttle shut
#define OFFK 660                // the drag of the dust beside the track
#define ROLL 104                // lean a frame while the stick is held (full lean is 1024)
#define FLICK 180               // picking it up from the other side
#define RET 128                 // standing up when the stick is let go
#define PUSHK 640               // a slide stands the bike up
#define Q0 300                  // rubber laid a texel ridden, upright
#define Q1 1750                 // and more with the tyre working
#define WASHK 14

enum { ST_TITLE, ST_PLAY };
enum { M_SOLO, M_RACE };
enum { PH_GRID, PH_LIVE, PH_END };
typedef struct { const char *name, *hint; int halfw, n, start, bx, by; s16 v[NVERT][3]; } Circuit;
typedef struct {
    int on, human, ai, lazy;
    s32 x, y, v, h, px, py; int lean, slide, spin, grip, lvl, thr, brk;
    int idx, sec, lap, lap_t, last, best, fin, wrong, line_t[SOLO_LAPS + 2];
    int gear, rev, st_off, st_slide, st_vmax, st_was;                       // counted for the tuning notes only
    int ai_ph, ai_hold, ai_steer, ai_side;
    int bd_t, bd_lap, bd_d, bd_has, bd_new;                        // the lap time shown as the line is crossed
    s16 tx[TRAIL], ty[TRAIL]; int tn;
} Bike;
static struct {
    int state, mode, phase, t, sel, circ, laps, go_at, run_t, solo, winner, new_run, dirty;
    Bike b[2];
    int rain, rain_t, rain_in, wet, rain_lap, rained;
    int msg_t, msg_col; const char *msg, *sub;                     // a word on the circuit's board
    u32 rsum;
    struct { s16 x, y, t; } rip[NRIP]; int rip_n;
} G;
static struct { s32 lap[NCIRC], run[NCIRC], gn[NCIRC], circ; s16 gx[NCIRC][NGH], gy[NCIRC][NGH]; } SV;      // kept beside the game file
static s16 cur_gx[NGH], cur_gy[NGH];
// the circuit in use: the middle of the road (x, y), which way it runs (tx, ty of 4096), how sharply it bends (kc),
// and the line the computer rides (lx, ly, its bend lk and the texel under it lt)
static struct { int n, halfw; s32 x[NMAX], y[NMAX], lx[NMAX], ly[NMAX], lo[NMAX], lt[NMAX]; s16 tx[NMAX], ty[NMAX], kc[NMAX]; u32 lk[NMAX]; int lampx[NLAMP], lampy[NLAMP]; } TR;
static s32 DX[NDENSE], DY[NDENSE], QX[NMAX], QY[NMAX]; static int dn;
// the track's memory: a grid as fine as the kit's light (2-pixel texels). rub is the rubber down, 0 to 65535.
static u16 near_[TW * TH], d2_[TW * TH], rub[TW * TH]; static u8 trk[TW * TH], BASE[3][TW * TH], RL[256][3];
static int GL[256]; static u32 tl[NTL]; static int tln; static u8 *Tp[3], *Sp[3];
static int hands;                                                // K_ARG: the computer's hands made this many frames slow, to try the bike as a person would hold it
static const int RCOL[2] = { C_VIOLET, C_GREEN };
static const char *RNAME[2] = { "VIOLET", "GREEN" };
// A circuit is a ring of corners: where each is, and the radius it is rounded to. The road between is straight.
static const Circuit CIRC[NCIRC] = {
    { "THE RIBBON", "FLOWING. ONE CURVE RUNS INTO THE NEXT.", 28, 12, 260, 470, 440,
      { { 150, 640, 100 }, { 800, 640, 100 }, { 880, 420, 140 }, { 760, 300, 90 }, { 820, 150, 80 }, { 640, 110, 80 }, { 520, 260, 90 }, { 360, 230, 90 }, { 260, 110, 80 }, { 90, 170, 80 }, { 150, 380, 120 }, { 70, 520, 100 } } },
    { "THE KNOT", "TIGHT. HAIRPINS AND SHORT STRAIGHTS.", 24, 15, 300, 430, 420,
      { { 110, 640, 40 }, { 850, 640, 48 }, { 850, 540, 48 }, { 650, 540, 45 }, { 650, 440, 45 }, { 850, 440, 48 }, { 850, 130, 60 }, { 640, 130, 50 }, { 560, 230, 50 }, { 420, 230, 50 }, { 340, 130, 50 }, { 110, 130, 55 }, { 110, 330, 50 }, { 230, 440, 50 }, { 120, 560, 40 } } },
    { "LONG ACRE", "A LONG STRAIGHT INTO A HAIRPIN. BRAKE ON THE RUBBER.", 28, 11, 120, 400, 440,
      { { 80, 640, 60 }, { 880, 640, 45 }, { 880, 550, 45 }, { 700, 550, 80 }, { 700, 390, 80 }, { 850, 390, 60 }, { 850, 120, 70 }, { 480, 120, 140 }, { 300, 230, 140 }, { 90, 230, 60 }, { 90, 450, 90 } } },
};
static const KTune T_TITLE = { 72, { 52, 48, 45, 47 }, { 1, 0, 1, 1 }, 0x0101, 0x1010, 0x0000, 0x0000, { 0, 2, 3, 2, 4, 2, 1, 2 }, 220, 130 };
static const KTune T_SOLO = { 108, { 45, 45, 41, 43 }, { 1, 1, 0, 0 }, 0x0101, 0x4924, 0x0000, 0x4444, { 0, 2, 3, 1, 2, 4, 2, 0 }, 120, 90 };    // in play no drum and little bass: the engines are the low notes
static const KTune T_RACE = { 126, { 52, 50, 48, 50 }, { 1, 0, 0, 0 }, 0x1111, 0xa4a4, 0x0000, 0x4444, { 2, 0, 3, 2, 1, 3, 4, 2 }, 110, 100 };
static char circ_item[40];
static KMenu MENU = { 4, { "1 PLAYER  TEN LAPS", "1 PLAYER  RACE VS COMPUTER", "2 PLAYERS  RACE", circ_item },
    { "ALONE, WITH THE GHOST OF YOUR BEST LAP. RAIN COMES ONCE.", "YOU AND THE COMPUTER, ONE LINE, EIGHT LAPS.", "PLAYER 1 IS VIOLET. PLAYER 2 IS GREEN. ONE LINE, EIGHT LAPS.", 0 },
    "STICK LEFT AND RIGHT LEANS THE BIKE. BUTTON 1 THROTTLE, BUTTON 2 BRAKE.", "RIDING LAYS RUBBER AND RUBBER IS GRIP. RIDE THE BRIGHT LINE.", 44 };

static int quiet(void) { return G.state == ST_TITLE; }
static int adiff(int a, int b) { return ((a - b + 512) & 1023) - 512; }      // from heading b round to heading a, the short way
static int fsin(s32 h) { int a = (h >> 16) & 1023, f = h & 65535, s0 = k_sin(a), s1 = k_sin(a + 1); return s0 + (int)(((s64)(s1 - s0) * f) >> 16); }   // a sine between the kit's 1024 steps
static int fcos(s32 h) { return fsin((h + 256 * FP) & HMASK); }
static int pan_of(s32 x) { return k_clamp((x >> 16) * 256 / SW, 24, 232); }
static void snd(int type, int f, int f2, int ms, int gain, int pan) { k_snd(type, f, f2, ms, quiet() ? gain / 4 : gain, pan); }
static void board(const char *msg, const char *sub, int frames, int col) { G.msg = msg; G.sub = sub; G.msg_t = frames; G.msg_col = col; }

// ---- the rubber
static void paint(int i) {                                        // a texel of track as it now looks: the road, and the rubber on it
    const u8 *l = RL[rub[i] >> 8];
    for (int c = 0; c < 3; c++) { int v = BASE[c][i] + l[c]; u8 q = (u8)(v > 255 ? 255 : v); Tp[c][i] = q; Sp[c][i] = q; }
}
static const u8 KB[7] = { 1, 3, 6, 8, 6, 3, 1 };
static void lay(s32 x, s32 y, int amt) {                          // a soft dab of rubber, seven texels across
    int tx = ((x >> 16) + MARGIN) >> 1, ty = ((y >> 16) + MARGIN) >> 1;
    if (tx < 3 || ty < 3 || tx >= TW - 3 || ty >= TH - 3) return;
    for (int v = 0; v < 7; v++) for (int u = 0; u < 7; u++) { int i = (ty + v - 3) * TW + tx + u - 3; if (!trk[i]) continue;
        u32 o = rub[i], n = o + (u32)(amt * KB[u] * KB[v] >> 6); if (n > 65535) n = 65535;
        rub[i] = (u16)n; G.rsum += n - o; if ((n >> 8) != (o >> 8)) paint(i); }
}
static int wet_by(int g, int w) { return g * (256 - WETK * w / 256) >> 8; }
static int wet_of(int g) { return wet_by(g, G.wet); }
static int grip_at(s32 x, s32 y, int *lvl) {                      // the pull the ground can give here, and the rubber down (-1 off the track)
    int tx = k_clamp(((x >> 16) + MARGIN) >> 1, 1, TW - 2), ty = k_clamp(((y >> 16) + MARGIN) >> 1, 1, TH - 2), i = ty * TW + tx;
    if (!trk[i]) { *lvl = -1; return wet_of(G_OFF); }
    int l = (2 * rub[i] + rub[i - 1] + rub[i + 1] + rub[i - TW] + rub[i + TW]) / 6 >> 8; *lvl = l; return wet_of(GL[l]);
}
static void rain_step(void) {
    if (G.rain_in > 0 && --G.rain_in == 0) { G.rain_t = RAIN_LEN; G.rained = 1; }
    if (G.rain_t > 0) { G.rain_t--; G.rain += 3; if (G.rain > 256) G.rain = 256; } else if (G.rain > 0) { G.rain -= 2; if (G.rain < 0) G.rain = 0; }
    if (G.wet < G.rain) { G.wet += 2; if (G.wet > G.rain) G.wet = G.rain; } else if (G.wet > G.rain && (K.tick & 1)) G.wet--;
    if (G.rain <= 0) return;
    for (int k = (int)(K.tick & 31); k < tln; k += 32) { int i = (int)tl[k]; u32 o = rub[i]; if (!o) continue;      // the wash: a thirty-second of the track a frame
        u32 d = (o * (u32)G.rain >> 8) / WASHK + 40, n = o > d ? o - d : 0; rub[i] = (u16)n; G.rsum -= o - n; if ((n >> 8) != (o >> 8)) paint(i); }
}

// ---- building a circuit
typedef struct { s32 ax, ay, bx, by, ox, oy; int r; } Fillet;
static int unit(s64 dx, s64 dy, int *ux, int *uy) {               // a direction of 16384, and its length in pixels times 256
    int l = k_sqrt((dx * dx + dy * dy) * 65536); if (l < 1) l = 1;
    *ux = (int)(dx * 16384 * 256 / l); *uy = (int)(dy * 16384 * 256 / l); return l;
}
static int fillet(const Circuit *C, int i, Fillet *f) {           // the round of one corner: where it leaves the straight, where it joins the next, its middle
    int n = C->n, ux, uy, wx, wy; const s16 *P = C->v[(i + n - 1) % n], *Q = C->v[i], *N = C->v[(i + 1) % n];
    int lu = unit(Q[0] - P[0], Q[1] - P[1], &ux, &uy); unit(N[0] - Q[0], N[1] - Q[1], &wx, &wy);
    int cr = (ux * wy - uy * wx) / 16384, dot = (ux * wx + uy * wy) / 16384, sg = cr < 0 ? -1 : 1, r = Q[2];
    s64 t = (s64)r * FP * k_abs(cr) / (16384 + dot + 1);
    f->ax = Q[0] * FP - (s32)(ux * t / 16384); f->ay = Q[1] * FP - (s32)(uy * t / 16384);
    f->bx = Q[0] * FP + (s32)(wx * t / 16384); f->by = Q[1] * FP + (s32)(wy * t / 16384);
    f->ox = f->ax - sg * uy * r * 4; f->oy = f->ay + sg * ux * r * 4; f->r = r;
    (void)lu; return (int)(t >> 16);
}
static void dput(s32 x, s32 y) { if (dn < NDENSE) { DX[dn] = x; DY[dn] = y; dn++; } }
static void arc(const Fillet *f) {
    s64 ax = f->ax - f->ox, ay = f->ay - f->oy, bx = f->bx - f->ox, by = f->by - f->oy, R = (s64)f->r * FP, cx = (bx - ax) / 256, cy = (by - ay) / 256;
    int m = (k_sqrt(cx * cx + cy * cy) >> 8) * 3 + 4;
    for (int j = 1; j <= m; j++) { s64 px = ax + (bx - ax) * j / m, py = ay + (by - ay) * j / m; int l = k_sqrt(px * px + py * py); if (l < 1) l = 1;
        dput(f->ox + (s32)(px * R / l), f->oy + (s32)(py * R / l)); }
}
static int seglen(int m) { s64 dx = ((s64)DX[m + 1] - DX[m]) / 256, dy = ((s64)DY[m + 1] - DY[m]) / 256; return k_sqrt(dx * dx + dy * dy); }
static void st_add(int i, int col, int a, int wide) {
    for (int c = 0; c < 3; c++) { int v = k_col8(col, c) * 96 / 255 * a >> 8, q = Sp[c][i] + v; Sp[c][i] = (u8)(q > 255 ? 255 : q); if (wide) k_plane_wide(i % TW, i / TW, c, v * wide >> 8); }
}
static void line_pt(int i) { TR.lx[i] = TR.x[i] + (s32)((s64)-TR.ty[i] * TR.lo[i] / 16); TR.ly[i] = TR.y[i] + (s32)((s64)TR.tx[i] * TR.lo[i] / 16); }
static void circuit_load(int c) {
    const Circuit *C = &CIRC[c]; Fillet f; int n, hw = C->halfw * 16;
    // the middle of the road: straights and rounded corners, then a point every four pixels of it
    dn = 0; fillet(C, 0, &f); dput(f.bx, f.by);
    for (int i = 1, tp = fillet(C, 0, &f); i <= C->n; i++) { const s16 *P = C->v[i - 1], *Q = C->v[i % C->n]; int t0 = fillet(C, i % C->n, &f), len = k_sqrt((s64)(Q[0] - P[0]) * (Q[0] - P[0]) + (s64)(Q[1] - P[1]) * (Q[1] - P[1]));
        if (tp + t0 > len) k_note("corners %d and %d of %s are too round for the road between them: %d + %d over %d", i - 1, i % C->n, C->name, tp, t0, len);
        dput(f.ax, f.ay); arc(&f); tp = t0; }
    s64 tot = 0, acc = 0; for (int m = 0; m < dn - 1; m++) tot += seglen(m);
    n = (int)((tot / 256 + STEP / 2) / STEP); if (n > NMAX) n = NMAX;
    for (int m = 0, k = 0; m < dn - 1 && k < n; m++) { s64 l = seglen(m); if (l == 0) continue;
        while (k < n && tot * k / n <= acc + l) { s64 u = tot * k / n - acc; QX[k] = DX[m] + (s32)(((s64)DX[m + 1] - DX[m]) * u / l); QY[k] = DY[m] + (s32)(((s64)DY[m + 1] - DY[m]) * u / l); k++; }
        acc += l; }
    TR.n = n; TR.halfw = C->halfw;
    for (int k = 0, s0 = C->start / STEP; k < n; k++) { TR.x[k] = QX[(k + s0) % n]; TR.y[k] = QY[(k + s0) % n]; }
    for (int k = 0; k < n; k++) { s64 dx = TR.x[(k + 1) % n] - TR.x[(k + n - 1) % n], dy = TR.y[(k + 1) % n] - TR.y[(k + n - 1) % n]; int l = k_sqrt(dx * dx + dy * dy); if (l < 1) l = 1;
        TR.tx[k] = (s16)(dx * 4096 / l); TR.ty[k] = (s16)(dy * 4096 / l); }
    for (int k = 0; k < n; k++) { int a = (k + n - 1) % n, b = (k + 1) % n; TR.kc[k] = (s16)((TR.tx[a] * TR.ty[b] - TR.ty[a] * TR.tx[b]) / 4096); }   // above nought it bends to the right
    // which point of the middle each texel is nearest, and from that what is road
    memset(near_, 0xff, sizeof near_); memset(d2_, 0xff, sizeof d2_); memset(trk, 0, sizeof trk); memset(rub, 0, sizeof rub); tln = 0; G.rsum = 0;
    for (int k = 0, R = C->halfw + 10; k < n; k += 2) { int cx = TR.x[k] >> 16, cy = TR.y[k] >> 16;
        int x0 = k_clamp((cx - R + MARGIN) >> 1, 0, TW - 1), x1 = k_clamp((cx + R + MARGIN) >> 1, 0, TW - 1), y0 = k_clamp((cy - R + MARGIN) >> 1, 0, TH - 1), y1 = k_clamp((cy + R + MARGIN) >> 1, 0, TH - 1);
        for (int ty = y0; ty <= y1; ty++) for (int tx = x0; tx <= x1; tx++) { int px = tx * 2 - MARGIN + 1 - cx, py = ty * 2 - MARGIN + 1 - cy, d = px * px + py * py, j = ty * TW + tx; if (d < d2_[j]) { d2_[j] = (u16)d; near_[j] = (u16)k; } } }
    // the picture of it, drawn once and kept: the road a shade lighter than the dust, a pale edge, a striped kerb on the
    // inside of each bend, the line. The rubber is added to this as it is laid.
    k_static_begin(); for (int k = 0; k < 3; k++) Sp[k] = k_plane(k);
    for (int ty = 2; ty < TH - 2; ty++) for (int tx = 2; tx < TW - 2; tx++) { int i = ty * TW + tx, s = near_[i]; if (s == 0xffff) continue;
        int dx = (tx * 2 - MARGIN + 1) * 16 - (TR.x[s] >> 12), dy = (ty * 2 - MARGIN + 1) * 16 - (TR.y[s] >> 12), lat = (TR.tx[s] * dy - TR.ty[s] * dx) / 4096, al = (TR.tx[s] * dx + TR.ty[s] * dy) / 4096;
        if (k_abs(lat) > hw) continue;
        trk[i] = 1; if (tln < NTL) tl[tln++] = (u32)i;
        Sp[0][i] = 4; Sp[1][i] = 4; Sp[2][i] = 5;
        int kc = TR.kc[s], in = kc > 0 ? lat : -lat;
        if (k_abs(kc) > 150 && in > hw - 104) st_add(i, (s / 3) & 1 ? C_RED : C_BONE, 150, 200);
        else if (k_abs(lat) > hw - 40) st_add(i, C_BONE, 44, 0);
        if (s == 0) st_add(i, C_BONE, (((lat + 4096) / 88) + (al > 0)) & 1 ? 150 : 20, 0); }
    // boards on the outside before each sharp bend that ends a straight: three bars, two, one, at 144, 96 and 48 pixels
    for (int s = 0; s < n; s++) { int ok = k_abs(TR.kc[s]) > 300 && k_abs(TR.kc[(s + n - 1) % n]) <= 300, side = TR.kc[s] > 0 ? -1 : 1;
        for (int j = 4; ok && j < 44; j++) if (k_abs(TR.kc[(s + n - j) % n]) > 80) ok = 0;
        for (int j = 1; ok && j <= 3; j++) for (int t = 0; t < j; t++) { int q = (s + 2 * n - 12 * j - t * 2) % n, a = (C->halfw + 6) * side, b = (C->halfw + 15) * side;
            k_line((TR.x[q] - TR.ty[q] * a * 16) >> 16, (TR.y[q] + TR.tx[q] * a * 16) >> 16, (TR.x[q] - TR.ty[q] * b * 16) >> 16, (TR.y[q] + TR.tx[q] * b * 16) >> 16, C_BONE, 150); } }
    for (int j = 0; j < NLAMP; j++) { int s = 8 % n, lat = (j * 2 - (NLAMP - 1)) * (C->halfw - 4) / (NLAMP - 1); TR.lampx[j] = (TR.x[s] - TR.ty[s] * lat * 16) >> 16; TR.lampy[j] = (TR.y[s] + TR.tx[s] * lat * 16) >> 16; }
    k_static_end(); for (int k = 0; k < 3; k++) { Tp[k] = k_plane(k); memcpy(BASE[k], Sp[k], TW * TH); }
    // the line the computer rides: the middle of the road pulled as straight as the road's width lets it be (each
    // point moved to where the bend through its neighbours is least), worked coarse to fine
    static const int KS[3] = { 16, 8, 4 }, IT[3] = { 24, 24, 20 }; int lim = (C->halfw - 8) * 256;
    for (int k = 0; k < n; k++) { TR.lo[k] = 0; line_pt(k); }
    for (int p = 0; p < 3; p++) for (int it = 0; it < IT[p]; it++) for (int i = 0; i < n; i++) { int K2 = KS[p], a = (i + 2 * n - 2 * K2) % n, b = (i + n - K2) % n, d = (i + K2) % n, e = (i + 2 * K2) % n;
        s64 gx = ((s64)4 * TR.lx[b] + (s64)4 * TR.lx[d] - TR.lx[a] - TR.lx[e]) / 6, gy = ((s64)4 * TR.ly[b] + (s64)4 * TR.ly[d] - TR.ly[a] - TR.ly[e]) / 6;
        gx = (gx * 7 + ((s64)TR.lx[b] + TR.lx[d]) / 2) / 8; gy = (gy * 7 + ((s64)TR.ly[b] + TR.ly[d]) / 2) / 8;
        int off = (int)((-(gx - TR.x[i]) * TR.ty[i] + (gy - TR.y[i]) * TR.tx[i]) / 4096 / 256);
        TR.lo[i] = k_clamp(TR.lo[i] + (off - TR.lo[i]) / 2, -lim, lim); line_pt(i); }
    for (int i = 0; i < n; i++) { int a = (i + n - 3) % n, b = (i + 3) % n;                                     // how sharply the line bends: one over its radius, times 2^20
        s64 ux = (TR.lx[i] - TR.lx[a]) / 4096, uy = (TR.ly[i] - TR.ly[a]) / 4096, vx = (TR.lx[b] - TR.lx[i]) / 4096, vy = (TR.ly[b] - TR.ly[i]) / 4096, cr = ux * vy - uy * vx;
        s64 la = k_sqrt(ux * ux + uy * uy), lb = k_sqrt(vx * vx + vy * vy), lc = k_sqrt((ux + vx) * (ux + vx) + (uy + vy) * (uy + vy)), den = la * lb * lc; if (cr < 0) cr = -cr;
        QX[i] = den > 0 ? (s32)(cr * 2 * 16 * 1048576 / den) : 0; }
    for (int i = 0; i < n; i++) { TR.lk[i] = (u32)((QX[(i + n - 2) % n] + QX[(i + n - 1) % n] + QX[i] + QX[(i + 1) % n] + QX[(i + 2) % n]) / 5);
        TR.lt[i] = k_clamp(((TR.ly[i] >> 16) + MARGIN) >> 1, 2, TH - 3) * TW + k_clamp(((TR.lx[i] >> 16) + MARGIN) >> 1, 2, TW - 3); }
    memset(G.rip, 0, sizeof G.rip); G.rain = G.rain_t = G.rain_in = G.wet = G.rained = 0;
    k_put(k_put(circ_item, "CIRCUIT: "), C->name); MENU.hint[3] = C->hint;
    k_note("circuit %s: %d points, %d pixels round, %d texels of road", C->name, n, (int)(tot / 256), tln);
}

// ---- a bike
static void bike_put(int k, int back, int lat) {                  // on the grid: so many points behind the line, so many pixels right of the middle
    Bike *b = &G.b[k]; int n = TR.n, s = (n - back) % n, human = b->human, ai = b->ai, lazy = b->lazy;
    memset(b, 0, sizeof *b); b->human = human; b->ai = ai; b->lazy = lazy; b->on = 1;
    b->x = b->px = TR.x[s] - TR.ty[s] * lat * 16; b->y = b->py = TR.y[s] + TR.tx[s] * lat * 16; b->h = k_atan(TR.ty[s], TR.tx[s]) * FP;
    b->idx = s; b->sec = NSEC - 1; b->lap = -1; b->ai_ph = k * 300;
}
static void bike_step(Bike *b, int steer, int thr, int brk) {
    int lvl, g = grip_at(b->x, b->y, &lvl), on = lvl >= 0, sg, cap, amax, T, alat, slide = 0, spin = 0; s32 L, used;
    b->lvl = lvl; b->grip = g; b->thr = thr; b->brk = brk; b->px = b->x; b->py = b->y;
    // the lean follows the stick; quicker when the bike is picked up from the other side
    int rate = !steer ? RET : b->lean * steer < 0 ? FLICK : ROLL; b->lean += k_clamp(steer * 1024 - b->lean, -rate, rate);
    // along the bike: the brake and the engine ask the tyre for grip first, and what they take is not there for the turn
    if (brk) { L = b->v ? -(A_BRAKE < g ? A_BRAKE : g) : 0; used = -L * 3 / 4; }
    else if (thr) { s32 e = b->v > 100000 ? POWER / b->v : A_ENG; if (e > A_ENG) e = A_ENG; L = e < g * 13 / 16 ? e : g * 13 / 16; used = L * 5 / 8; spin = e > L + 300 && b->v < 200000; }
    else { L = -COAST; used = 0; }
    cap = k_sqrt((s64)g * g - (s64)used * used);
    // across it: the lean asks for a turn. Up to what the tyre has left, the bike takes it. Past that it slides: it
    // turns less than was asked, scrubs speed, and the slide stands it up until tyre and lean agree again.
    s64 crawl = (s64)b->v * b->v / (R_MIN * FP); amax = crawl < A_LEAN ? (int)crawl : A_LEAN; if (amax < 1) amax = 1;
    sg = b->lean < 0 ? -1 : 1; T = k_abs(b->lean) * amax >> 10; alat = T;
    if (T > cap) { slide = T - cap; alat = cap - slide / 4; if (alat < cap / 2) alat = cap / 2;
        int up = slide * PUSHK / amax; if (up > k_abs(b->lean)) up = k_abs(b->lean); b->lean -= sg * up; }
    if (!on && b->st_was) k_note("bike off the road at point %d of %d: speed %d, lean %d, wet %d, rain %d, brake %d, throttle %d, side %d", b->idx, TR.n, b->v * 100 / FP, b->lean, G.wet, G.rain, brk, thr, b->ai_side);
    b->st_was = on; b->slide = slide; b->spin = spin; b->st_off += !on; b->st_slide += slide > 250; if (b->v > b->st_vmax) b->st_vmax = b->v;
    s32 drag = (s32)((((s64)b->v * b->v) >> 16) * DRAGK >> 16) + (on ? 0 : (s32)(((s64)b->v * OFFK) >> 16));
    b->v += L - drag - slide / 2; if (b->v < 0) b->v = 0;
    if (b->v > 0) { s32 vd = b->v > 8192 ? b->v : 8192; b->h = (b->h + sg * (s32)((s64)alat * 10680707 / vd)) & HMASK; }
    b->x += (s32)(((s64)fcos(b->h) * b->v) >> 12); b->y += (s32)(((s64)fsin(b->h) * b->v) >> 12);
    b->x = k_clamp(b->x, 8 * FP, 951 * FP); b->y = k_clamp(b->y, 58 * FP, 711 * FP);
    // the rubber it leaves: a little upright, a lot when the tyre is working near all the ground will give, most in a slide.
    // None sticks to a wet road.
    if (on && b->v > 4096) { int work = k_clamp((alat + slide + (thr || brk ? k_abs(L) * 5 / 8 : 0)) * 256 / g, 0, 320), amt = (int)(((s64)b->v * (Q0 + Q1 * work / 256)) >> 17) * (256 - G.wet) >> 8;
        if (b->v > 160000) { lay(b->px + (b->x - b->px) / 2, b->py + (b->y - b->py) / 2, amt / 2); lay(b->x, b->y, amt - amt / 2); } else lay(b->x, b->y, amt); }
}
// where it is round the circuit: the nearest point of the middle line. Returns 1 as it crosses the line.
static int bike_where(Bike *b) {
    int n = TR.n, bx = b->x >> 12, by = b->y >> 12, tx = k_clamp(((b->x >> 16) + MARGIN) >> 1, 0, TW - 1), ty = k_clamp(((b->y >> 16) + MARGIN) >> 1, 0, TH - 1), s = near_[ty * TW + tx], best = -1; s64 bd = (s64)1 << 60;
    if (s != 0xffff && (s - b->idx + n + 30) % n > 80) s = 0xffff;                // it must lie near where the bike was: no hopping to another part of the road
    if (s != 0xffff) { for (int j = -1; j <= 1; j++) { int q = (s + j + n) % n; s64 dx = bx - (TR.x[q] >> 12), dy = by - (TR.y[q] >> 12), d = dx * dx + dy * dy; if (d < bd) { bd = d; best = q; } } }
    else { for (int j = -8; j <= 20; j++) { int q = (b->idx + j + n) % n; s64 dx = bx - (TR.x[q] >> 12), dy = by - (TR.y[q] >> 12), d = dx * dx + dy * dy; if (d < bd) { bd = d; best = q; } }
        if (bd > (s64)1900 * 1900 && (K.tick & 15) == 0) for (int q = 0; q < n; q++) { s64 dx = bx - (TR.x[q] >> 12), dy = by - (TR.y[q] >> 12), d = dx * dx + dy * dy; if (d < bd) { bd = d; best = q; } } }   // lost: look everywhere
    b->idx = best;
    int dot = (fcos(b->h) * TR.tx[best] + fsin(b->h) * TR.ty[best]) / 4096; b->wrong = dot < -2000 && b->v > 40000 ? b->wrong + 1 : 0;
    int sec = best * NSEC / n; if (sec != (b->sec + 1) % NSEC) return 0;
    b->sec = sec; return sec == 0;
}
static void nudge(void) {                                         // two bikes cannot share a place: they push apart, and each gives up a little speed
    Bike *a = &G.b[0], *b = &G.b[1]; if (!a->on || !b->on) return;
    s64 dx = ((s64)b->x - a->x) / 256, dy = ((s64)b->y - a->y) / 256; int d = k_sqrt(dx * dx + dy * dy), min = 9 * 256;
    if (d >= min) return; if (d < 16) { dx = 256; dy = 0; d = 256; }
    s32 px = (s32)(dx * (min - d) / d) * 128, py = (s32)(dy * (min - d) / d) * 128;
    a->x -= px; a->y -= py; b->x += px; b->y += py; a->v -= a->v >> 6; b->v -= b->v >> 6;
    if ((K.tick & 7) == 0) { snd(2, 0, 0, 30, 60, pan_of(a->x)); int s = k_vrr(0, 1023); k_spark(a->x / 256 + px / 512, a->y / 256 + py / 512, k_cos(s) * 300 >> 12, k_sin(s) * 300 >> 12, 12, C_BONE, 0); }
}

// ---- the computer on a bike. It rides through the same stick and buttons as a person.
// Speed: for every point of its line ahead, the rubber there says how fast that bend can be taken, and the distance
// to it says how late the brake can go on. Steering: it leans for a point of the line a little way ahead.
// The dial (lazy): a dull rider trusts the grip less, brakes earlier, wanders off the line and has slower hands.
static void ai_ride(Bike *b, int k, int *steer, int *thr, int *brk) {
    int n = TR.n, i = b->idx, lz = b->lazy, look = 6 + (int)(((s64)b->v * b->v) >> 30), ck = 236 - lz * 7;
    int pw = G.rain_t > 0 || (G.rain_in > 0 && G.rain_in < 100) ? 256 : G.wet, ab = wet_by(b->lvl < 0 ? G_OFF : GL[b->lvl], pw) * (225 - lz * 9) >> 8;      // it sees the rain coming and rides for a wet road
    s64 v2 = (s64)b->v * b->v, lim = (s64)1 << 62, slow = (s64)(b->fin ? 150000 : 120000) * (b->fin ? 150000 : 120000);
    for (int j = 0; j <= look; j++) { int s = (i + j) % n; u32 kap = TR.lk[s]; if (kap < 700) continue;
        s64 al = (((s64)wet_by(GL[rub[TR.lt[s]] >> 8], pw) << 36) / kap * ck >> 8) + (s64)2 * ab * j * STEP * FP; if (al < lim) lim = al; }
    if ((b->fin || b->lvl < 0) && lim > slow) lim = slow;                         // the race is run, or it is off in the dust: gently
    // the other bike just ahead and in the way: go round it
    Bike *o = &G.b[1 - k]; int side = 0;
    if (o->on) { int dd = (o->idx - i + n) % n; if (dd > 0 && dd < 12 && o->v < b->v + 30000) { int q = o->idx, lat = (int)(((s64)TR.tx[q] * ((o->y - TR.y[q]) >> 8) - (s64)TR.ty[q] * ((o->x - TR.x[q]) >> 8)) / 4096) - TR.lo[q];
            side = k_clamp(TR.lo[q] / 256 + (lat > 0 ? -14 : 14), -(TR.halfw - 6), TR.halfw - 6) - TR.lo[q] / 256; } }
    b->ai_side += k_clamp(side - b->ai_side, -1, 1);
    int la = 3 + (b->lvl < 0 ? 0 : b->v * 3 >> 16), s = (i + la) % n, off = (k_sin(b->ai_ph) * lz >> 13) + b->ai_side; b->ai_ph = (b->ai_ph + 5 + k) & 1023;
    // where the rubber lies thicker a little to one side of its line, it leans that way: it will ride your line if yours is the better
    { int ux = -TR.ty[s] * 4 / 4096, uy = TR.tx[s] * 4 / 4096, q = TR.lt[s], qa = q + uy * TW + ux, qb = q - uy * TW - ux;
        if (qa > 0 && qa < TW * TH && qb > 0 && qb < TW * TH) { if (rub[qa] > rub[q] + 2048 && rub[qa] > rub[qb]) off += 5; else if (rub[qb] > rub[q] + 2048) off -= 5; } }
    s32 gx = TR.lx[s] - TR.ty[s] * off * 16, gy = TR.ly[s] + TR.tx[s] * off * 16;
    int dx = (gx - b->x) / 256, dy = (gy - b->y) / 256, e = adiff(k_atan(dy, dx), b->h >> 16), d = k_sqrt((s64)dx * dx + (s64)dy * dy) >> 8, want, bs = 0, be = 1 << 30; if (d < 6) d = 6;
    s64 crawl = v2 / ((s64)R_MIN * FP), amax = crawl < A_LEAN ? crawl : A_LEAN, ad = (v2 >> 16) * 2 * k_sin(e) / ((s64)4096 * d); if (amax < 1) amax = 1;
    ad = ad * 1024 / amax; want = k_abs(e) > 200 ? (e > 0 ? 1024 : -1024) : ad > 1024 ? 1024 : ad < -1024 ? -1024 : (int)ad;
    for (int st = -1; st <= 1; st++) { int rate = !st ? RET : b->lean * st < 0 ? FLICK : ROLL, er = k_abs(b->lean + k_clamp(st * 1024 - b->lean, -rate, rate) - want); if (er < be) { be = er; bs = st; } }
    // the buttons. A rider who is asking for more turn than the tyre has does not open the throttle; one who is pointing
    // well wide of where the road goes, and sliding, is in too fast and brakes
    if (v2 > lim || (b->slide > 250 && k_abs(e) > 80 && b->v > 80000)) *brk = 1;
    else if (v2 + (v2 >> 5) < lim && !(b->slide > 250 && k_abs(want) > k_abs(b->lean) + 100)) *thr = 1;
    if (b->ai_hold > 0) b->ai_hold--; else { b->ai_steer = bs; b->ai_hold = lz / 4 > hands ? lz / 4 : hands; }
    *steer = b->ai_steer;
}

// ---- a run and a race
static char *put_time(char *p, int fr) {                         // seconds and hundredths, with the minutes when there are any
    int h = fr * 5 / 3, m = h / 6000, s = h / 100 % 60; if (m) { p = k_num(p, m); *p++ = ':'; if (s < 10) *p++ = '0'; }
    p = k_num(p, s); *p++ = '.'; if (h % 100 < 10) *p++ = '0'; return k_num(p, h % 100);
}
static char *put_delta(char *p, int d) { int h = k_abs(d) * 5 / 3; *p++ = d < 0 ? '-' : '+'; p = k_num(p, h / 100); *p++ = '.'; if (h % 100 < 10) *p++ = '0'; return k_num(p, h % 100); }
static void fanfare(int up) {
    static const int win[7] = { 330, 494, 659, 494, 659, 784, 988 }, lose[5] = { 494, 392, 330, 247, 165 };
    if (up) k_snd_run(win, 7, 8, 1000, 110); else k_snd_run(lose, 5, 12, 1400, 110);
}
static void lap_done(int k) {
    Bike *b = &G.b[k]; int t = b->lap_t, c = G.circ; char *e; static char res[2][48];
    b->last = t; b->lap++; b->lap_t = 0; if (b->lap <= SOLO_LAPS) b->line_t[b->lap] = G.run_t;
    if (quiet() || b->fin) return;
    if (!b->best || t < b->best) b->best = t;
    b->bd_t = 170; b->bd_lap = t; b->bd_has = b->bd_new = 0;
    k_note("bike %d lap %d in %d frames (%d.%02d s), wet %d, off the road %d, sliding %d, top speed %d", k, b->lap, t, t / 60, t % 60 * 100 / 60, G.wet, b->st_off, b->st_slide, b->st_vmax * 100 / FP);
    b->st_off = b->st_slide = b->st_vmax = 0;
    if (G.mode == M_SOLO) {
        int old = SV.lap[c];
        if (old) { b->bd_has = 1; b->bd_d = t - old; }
        if (!old || t < old) { SV.lap[c] = t; b->bd_new = 1; G.dirty = 1;                               // a best lap: it is the ghost from now on
            if (t / 2 + 1 < NGH) { SV.gn[c] = t / 2 + 1; memcpy(SV.gx[c], cur_gx, sizeof cur_gx); memcpy(SV.gy[c], cur_gy, sizeof cur_gy); }
            static const int up[4] = { 659, 784, 988, 1319 }; k_snd_run(up, 4, 5, 700, 120); }
        else snd(3, 494, 988, 500, 80, 128);
        if (b->lap >= G.laps) {
            b->fin = 1; G.phase = PH_END; G.t = 0; G.new_run = !SV.run[c] || G.run_t < SV.run[c]; if (G.new_run) SV.run[c] = G.run_t;
            put_time(k_put(res[0], G.new_run ? "A NEW BEST RUN " : "TEN LAPS IN "), G.run_t);
            k_say("THE FLAG", res[0], 720, C_BONE); fanfare(G.new_run); SV.circ = c; k_save(); G.dirty = 0;
            k_note("run over: %d frames, best lap %d", G.run_t, b->best);
        } else if (b->lap == G.laps - 1) { board("LAST LAP", 0, 150, C_BONE); k_snd_after(20, 4, 988, 988, 120, 90, 128); k_snd_after(30, 4, 988, 988, 120, 90, 128); }
        else if (b->lap == RAIN_LAP) { G.rain_in = 150; board("RAIN", "THE LINE WILL WASH AWAY", 240, C_BLUE); snd(6, 300, 900, 900, 70, 128); }
    } else {
        Bike *o = &G.b[1 - k]; snd(3, k ? 587 : 494, k ? 1174 : 988, 500, 80, k ? 176 : 80);
        if (o->lap >= b->lap) { b->bd_has = 1; b->bd_d = G.run_t - o->line_t[b->lap]; }                // behind: by how much, at the line
        if (b->lap >= G.laps) { b->fin = 1;
            if (G.winner < 0) { G.winner = k; G.phase = PH_END; G.t = 0; k_say(k ? "GREEN WINS" : "VIOLET WINS", "", 720, RCOL[k]); fanfare(1); k_note("race over: bike %d wins in %d frames, laps %d %d", k, G.run_t, G.b[0].lap, G.b[1].lap); }
            else { e = put_delta(k_put(k_put(res[1], RNAME[k]), " "), b->bd_d); k_put(e, " SECONDS");
                k_say(G.winner ? "GREEN WINS" : "VIOLET WINS", res[1], K.msg_t > 300 ? K.msg_t : 300, RCOL[G.winner]); } }
        else if (b->lap == G.laps - 1 && o->lap < G.laps - 1) { board("LAST LAP", 0, 150, RCOL[k]); k_snd_after(20, 4, 988, 988, 120, 90, 128); k_snd_after(30, 4, 988, 988, 120, 90, 128); }
        else if (b->lap == G.rain_lap && !G.rained && !G.rain_in) { G.rain_in = 150; board("RAIN", "THE LINE WILL WASH AWAY", 240, C_BLUE); snd(6, 300, 900, 900, 70, 128); }
    }
}
static void fx(Bike *b, int k) {                                  // what flies off a bike: only looked at
    s32 x8 = b->x / 256, y8 = b->y / 256; int back = ((b->h >> 16) + 512) & 1023, out = ((b->h >> 16) + (b->lean > 0 ? -256 : 256)) & 1023;
    if (b->slide > 250 && b->v > 50000) {                         // the grip has given: sparks of rubber thrown to the outside of the bend
        int a = out + k_vrr(-90, 90); int s = 300 + b->slide / 3 + k_vrr(0, 300); int life = k_vrr(8, 18);
        if (b->slide > 900 || (K.tick & 1)) k_spark(x8, y8, k_cos(a) * s >> 12, k_sin(a) * s >> 12, life, b->lvl < 0 ? C_BONE : C_AMBER, 0); }
    if (b->spin && b->lvl >= 0 && (K.tick & 1)) { int a = back + k_vrr(-60, 60); int s = k_vrr(300, 900); k_spark(x8, y8, k_cos(a) * s >> 12, k_sin(a) * s >> 12, 12, C_BONE, 0); }   // more push than the ground will take: the back tyre spins
    if (b->lvl < 0 && b->v > 50000 && (K.tick & 1)) { int a = back + k_vrr(-110, 110); int s = k_vrr(100, 500); k_spark(x8, y8, k_cos(a) * s >> 12, k_sin(a) * s >> 12, 16, C_BONE, 0); }   // dust
    if (G.wet > 90 && b->v > 110000 && ((K.tick + k) & 1)) { int a = back + k_vrr(-70, 70); int s = k_vrr(200, 700); k_spark(x8, y8, k_cos(a) * s >> 12, k_sin(a) * s >> 12, 14, C_BLUE, 0); }   // spray
}
static void world(int live) {
    rain_step();
    if (G.rain > 60 && (K.tick % 3) == 0 && tln) { int i = (int)tl[k_vrnd() % (u32)tln], r = G.rip_n++ % NRIP; G.rip[r].x = (s16)((i % TW) * 2 - MARGIN); G.rip[r].y = (s16)((i / TW) * 2 - MARGIN); G.rip[r].t = 22; }
    for (int r = 0; r < NRIP; r++) if (G.rip[r].t > 0) G.rip[r].t--;
    for (int n = 0; n < 2; n++) { int k = n ^ (int)(K.tick & 1); Bike *b = &G.b[k]; int steer = 0, thr = 0, brk = 0; if (!b->on) continue;
        if (b->ai || b->fin) { if (live) ai_ride(b, k, &steer, &thr, &brk); }
        else { steer = (K.pad[k] & P_RIGHT ? 1 : 0) - (K.pad[k] & P_LEFT ? 1 : 0); thr = (K.pad[k] & P_COL1) != 0; brk = (K.pad[k] & P_COL2) != 0; }
        if (live) { bike_step(b, steer, thr, brk); if (bike_where(b)) { if (b->lap < 0) b->lap = 0; else lap_done(k); } b->lap_t++; fx(b, k); }
        else { b->thr = thr; b->brk = 0; }
        // the engine: five gears, and on the grid it revs with the throttle
        static const s32 GEAR[5] = { 110000, 175000, 245000, 320000, 420000 };
        if (b->gear < 4 && b->v > GEAR[b->gear] - GEAR[b->gear] / 24) b->gear++; else if (b->gear > 0 && b->v < GEAR[b->gear - 1] * 4 / 5) b->gear--;
        b->rev += b->thr ? (256 - b->rev) / 6 : -b->rev / 10;
        if (b->tn < TRAIL) b->tn++;
        for (int i = TRAIL - 1; i > 0; i--) { b->tx[i] = b->tx[i - 1]; b->ty[i] = b->ty[i - 1]; }
        b->tx[0] = (s16)(b->x >> 16); b->ty[0] = (s16)(b->y >> 16);
        if (b->bd_t > 0) b->bd_t--; }
    if (live) nudge();
    if (G.msg_t > 0) G.msg_t--;
}
static void grid_start(void) {
    k_fx_clear(); G.phase = PH_GRID; G.t = 0; G.go_at = 150 + k_rr(0, 40); G.run_t = 0; G.winner = -1; G.new_run = 0; G.msg_t = 0;
}
static void title_enter(void) {
    if (G.dirty && !K.demo) { k_save(); G.dirty = 0; }
    G.state = ST_TITLE; G.mode = M_RACE; G.laps = 0; K.msg_t = 0; G.msg_t = 0; k_fx_clear(); circuit_load(G.circ);
    memset(G.b, 0, sizeof G.b); for (int k = 0; k < 2; k++) { G.b[k].ai = 1; G.b[k].lazy = 2 + k * 2; bike_put(k, 5 + k * 5, k ? 9 : -9); }
    G.phase = PH_LIVE; G.t = 0; G.winner = -1; k_music(&T_TITLE);
}
static void start_solo(int who) {
    G.state = ST_PLAY; G.mode = M_SOLO; G.laps = SOLO_LAPS; G.solo = who; circuit_load(G.circ);
    memset(G.b, 0, sizeof G.b); G.b[who].human = !K.demo; G.b[who].ai = K.demo; G.b[who].lazy = 2; bike_put(who, 5, who ? 8 : -8);
    grid_start(); k_say("TEN LAPS", CIRC[G.circ].name, 110, C_BONE); k_music(&T_SOLO);
}
static void start_race(int who, int two) {                        // two: a person on each bike from the start
    G.state = ST_PLAY; G.mode = M_RACE; G.laps = RACE_LAPS; circuit_load(G.circ);
    memset(G.b, 0, sizeof G.b); for (int k = 0; k < 2; k++) { G.b[k].human = !K.demo && (two || k == who); G.b[k].ai = !G.b[k].human; G.b[k].lazy = K.demo ? 2 + k * 2 : DIAL; bike_put(k, 5 + k * 5, k ? 9 : -9); }
    grid_start(); G.rain_lap = k_rr(3, 4); k_say("EIGHT LAPS", CIRC[G.circ].name, 110, C_BONE); k_music(&T_RACE);
}
static void play_frame(void) {
    G.t++;
    for (int k = 0; k < 2; k++) { Bike *b = &G.b[k];
        if (G.mode == M_RACE && b->on && !K.demo && !b->human && !b->fin && (K.hit[k] & P_ANY)) { b->human = 1; b->ai = 0; }      // a second rider takes the computer's bike
        // the computer's dial against a person: duller when it is well ahead, sharper when it trails
        if (G.mode == M_RACE && b->ai && !K.demo) { Bike *o = &G.b[1 - k]; int lead = (b->lap - o->lap) * TR.n + b->idx - o->idx; b->lazy = !o->human ? 3 : lead > 150 ? DIAL + 5 : lead > 60 ? DIAL + 3 : lead > 25 ? DIAL + 1 : lead < -90 ? DIAL - 3 : lead < -35 ? DIAL - 1 : DIAL; } }
    if (G.phase == PH_GRID) {
        world(0);
        for (int j = 0; j < NLAMP; j++) if (G.t == 24 * (j + 1)) k_snd(4, 440, 440, 110, 90, 128);
        if (G.t >= G.go_at) { G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; k_snd(4, 880, 880, 450, 120, 128); }
        return;
    }
    if (G.phase == PH_LIVE) G.run_t++;
    world(1);
    if (G.phase == PH_LIVE && G.mode == M_SOLO) { Bike *b = &G.b[G.solo]; int i = b->lap_t / 2; if (!(b->lap_t & 1) && i < NGH) { cur_gx[i] = (s16)((b->x >> 13) * 2 + (b->brk != 0)); cur_gy[i] = (s16)(b->y >> 12); } }      // a place every other frame, and in its lowest figure whether the brake was on
    for (int k = 0; k < 2; k++) if (G.b[k].on && G.b[k].human && G.b[k].wrong > 70 && G.msg_t < 2) board("WRONG WAY", 0, 30, C_AMBER);
    if (G.phase == PH_END) {
        if (G.mode == M_RACE) { G.run_t++; Bike *o = &G.b[1 - G.winner]; if (!o->fin && G.t > 900) o->fin = 1; }
        int hit = K.hit[0] | K.hit[1], all = G.b[0].fin || !G.b[0].on; all = all && (G.b[1].fin || !G.b[1].on);
        if (G.t > 840 || (G.t > 90 && (hit & P_START)) || (G.t > 240 && all && (hit & P_ANY))) title_enter();
    }
}
static void g_init(void) {
    K.grid = 0; K.smear = 0;
    for (int r = 0; r < 256; r++) { int s = k_sqrt(r * 255), q = k_sqrt(s * r), f = 255 - (255 - r) * (255 - r) / 255;      // the rubber's look, dark amber to gold, and its grip: the first passes count most
        RL[r][0] = (u8)(q * 104 / 255); RL[r][1] = (u8)(76 * r * (r + 380) / (255 * 635)); RL[r][2] = (u8)(40 * r * r / 65025 * r / 255);
        GL[r] = G_DUST + (G_FULL - G_DUST) * f / 255; }
    G.circ = SV.circ >= 0 && SV.circ < NCIRC ? SV.circ : 0; title_enter();
    k_note("menu lines %d %d %d %d wide", k_text_w(0, MENU.line1), k_text_w(0, MENU.line2), k_text_w(0, MENU.hint[0]), k_text_w(0, MENU.hint[1]));
}
static void g_frame(void) {
    if (G.state == ST_TITLE) {
        G.t++; world(1);
        if (G.t % 4500 == 2400) G.rain_in = 1;
        int c = k_menu_frame(&MENU, &G.sel), who = (K.hit[1] & (P_ANY | P_START)) && !(K.hit[0] & (P_ANY | P_START)) ? 1 : 0;
        if (c == 0) start_solo(who); else if (c == 1 || c == 2) start_race(who, c == 2); else if (c == 3) { G.circ = (G.circ + 1) % NCIRC; title_enter(); }
    } else { if (k_held_start()) { title_enter(); return; } play_frame(); }
    // the floor: dust when dry, cooler and bluer and shining when wet
    K.base[0] = (u16)(110 - 76 * G.wet / 256); K.base[1] = (u16)(92 + 8 * G.wet / 256); K.base[2] = (u16)(80 + 120 * G.wet / 256); K.smear = G.wet > 150 ? 2 : G.wet > 40 ? 1 : 0;
    // sound: an engine each, the tyres when they slide, the rain
    int sl = 0, q = quiet() ? 3 : 1;
    for (int k = 0; k < 2; k++) { Bike *b = &G.b[k]; static const s32 GEAR[5] = { 110000, 175000, 245000, 320000, 420000 };
        int f = b->v / (GEAR[b->gear] / 256), r = b->rev * 5 / 8; if (r > f) f = r; if (b->slide > sl && b->on) sl = b->slide;
        k_hum(k, (80 + f * 190 / 256) * (16 + k) / 16, b->on && G.phase != PH_END ? (26 + (b->thr ? 20 : 0)) / q : b->on ? 8 / q : 0, G.mode == M_SOLO && !quiet() ? 128 : k ? 184 : 72); }
    k_hum(3, 520 + sl / 8, sl > 200 ? k_clamp((sl - 200) / 24, 0, 46) / q : 0, 128);
    k_hum(2, 3600, G.rain * 40 / 256 / q, 128);
}
// K_MODE 0 ten laps alone, 1 a race. K_ARG, to measure the dial: its last figure is the circuit (1 to 3), the two before it
// how dull violet is, the two before those how dull green is.
static void g_demo(int mode, int arg) {
    if (arg % 10 >= 1 && arg % 10 <= NCIRC) G.circ = arg % 10 - 1;
    hands = arg / 100000; arg %= 100000;
    if (mode == 1) start_race(0, 0); else start_solo(0);
    if (arg / 10) { G.b[0].lazy = arg / 10 % 100; G.b[1].lazy = arg / 1000 ? arg / 1000 : G.b[0].lazy; }
}
static u32 g_sum(void) {
    u32 h = K.rng ^ G.rsum ^ (u32)(G.phase * 7919 + G.run_t) ^ (u32)(G.rain * 31 + G.wet);
    for (int k = 0; k < 2; k++) { const Bike *b = &G.b[k]; h = h * 31 + (u32)b->x; h = h * 31 + (u32)b->y; h = h * 31 + (u32)b->v; h = h * 31 + (u32)b->h; h = h * 31 + (u32)(b->lean + 2048); h = h * 31 + (u32)(b->lap * 16 + b->sec); }
    return h;
}

// ---- the picture
static int ghost_at(int t, int *x, int *y) {                      // where the ghost is so many frames into its lap: 0 nowhere, 1 there, 2 there and braking
    int c = G.circ, i = t / 2; if (t < 0 || i + 1 >= SV.gn[c] || i + 1 >= NGH) return 0;
    *x = ((SV.gx[c][i] >> 1) * (2 - (t & 1)) + (SV.gx[c][i + 1] >> 1) * (t & 1)) / 16; *y = (SV.gy[c][i] * (2 - (t & 1)) + SV.gy[c][i + 1] * (t & 1)) / 32; return 1 + (SV.gx[c][i] & 1);
}
static void big_time(int cx, int y, int fr, int col, int a) {     // a lap time in the big letters, which have no full stop: the stop is a light
    char s1[8], s2[4]; int h = fr * 5 / 3, w1, w2; k_num(s1, h / 100); s2[0] = (char)('0' + h / 10 % 10); s2[1] = (char)('0' + h % 10); s2[2] = 0;
    w1 = k_text_w(2, s1); w2 = k_text_w(2, s2); int x = cx - (w1 + w2 + 28) / 2;
    k_glow_text_at(x, y, s1, col, a); k_blob(x + w1 + 14, y + 86, col, a * 2, 3); k_glow_text_at(x + w1 + 28, y, s2, col, a);
}
static void g_lights(void) {
    const Circuit *C = &CIRC[G.circ]; int gx, gy;
    for (int r = 0; r < NRIP; r++) if (G.rip[r].t > 0) k_ring(G.rip[r].x, G.rip[r].y, 3 + (22 - G.rip[r].t) / 2, C_BLUE, G.rip[r].t * 7);
    if (G.state == ST_PLAY && G.phase == PH_GRID) for (int j = 0; j < NLAMP; j++) k_blob(TR.lampx[j], TR.lampy[j], C_RED, G.t >= 24 * (j + 1) ? 420 : 40, 3);
    if (G.state == ST_PLAY && G.phase == PH_LIVE && G.t < 50) for (int j = 0; j < NLAMP; j++) k_blob(TR.lampx[j], TR.lampy[j], C_GREEN, (50 - G.t) * 9, 3);
    if (G.state == ST_PLAY && G.mode == M_SOLO && G.phase == PH_LIVE) { int g = ghost_at(G.b[G.solo].lap_t, &gx, &gy); if (g) k_blob(gx, gy, g == 2 ? C_RED : C_BONE, g == 2 ? 220 : 120, 3); }
    for (int k = 0; k < 2; k++) { const Bike *b = &G.b[k]; if (!b->on) continue;
        for (int i = b->tn - 1; i >= 1; i--) k_cell(b->tx[i], b->ty[i], RCOL[k], 20 + 130 * (b->tn - i) / b->tn);
        k_blob(b->x >> 16, b->y >> 16, RCOL[k], 560, 4); }
    if (G.state == ST_TITLE) { k_menu_lights("GROOVE"); return; }
    // the lap just ridden, large on the circuit's board
    if (G.mode == M_SOLO) { const Bike *b = &G.b[G.solo]; if (b->bd_t > 0 && G.phase == PH_LIVE) big_time(C->bx, C->by - 90, b->bd_lap, b->bd_new ? C_GREEN : C_BONE, b->bd_t > 20 ? 230 : b->bd_t * 11); }
}
static void bar(int x, int y, int d, const Bike *b, int col) {    // the grip under a bike, as a row of pips
    int n = b->lvl < 0 ? 0 : 1 + (b->grip - wet_of(G_DUST)) * 7 / (G_FULL - G_DUST); if (n > 8) n = 8;
    for (int i = 0; i < 8; i++) k_pip(x + d * i * 16, y, b->lvl < 0 ? C_AMBER : col, i < n);
}
static void g_sharp(void) {
    const Circuit *C = &CIRC[G.circ]; char s[64], *e; int gx, gy;
    if (G.rain > 8) for (int i = 0; i < 70; i++) { u32 h1 = (u32)(i + 1) * 2654435761u; int sp = 11 + (i & 3) * 2, y = (int)(((h1 >> 20) + K.tick * (u32)sp) % 800u) - 40, x = (int)((h1 >> 8) % 1100u) - 120 + y / 5, a = G.rain * (70 + (i & 15) * 5) >> 8;
        for (int j = 0; j < 9; j++) k_px(x + j / 4, y + j, a / 3, a / 2, a); }
    if (G.state == ST_PLAY && G.mode == M_SOLO && G.phase == PH_LIVE) { int t = G.b[G.solo].lap_t;                // the ghost, and a little of where it has been
        int g = ghost_at(t, &gx, &gy); if (g) { k_dot(gx, gy, C_BONE, 230); k_circle(gx, gy, 6, g == 2 ? C_RED : C_BONE, g == 2 ? 255 : 120); for (int j = 2; j <= 10 && t - j >= 0; j += 2) if (ghost_at(t - j, &gx, &gy)) k_dot(gx, gy, C_BONE, 110 - j * 9); } }
    for (int k = 0; k < 2; k++) { const Bike *b = &G.b[k]; if (!b->on) continue;
        int x = b->x >> 16, y = b->y >> 16, c = fcos(b->h), sn = fsin(b->h);
        for (int i = b->tn - 1; i >= 1; i--) k_core(b->tx[i], b->ty[i], b->tx[i - 1], b->ty[i - 1], RCOL[k], 30 + 190 * (b->tn - i) / b->tn);
        k_flare(x, y, RCOL[k], 256);
        if (b->brk && b->v > 20000) { k_dot(x - (c * 7 >> 12), y - (sn * 7 >> 12), C_RED, 255); k_dot(x - (c * 10 >> 12), y - (sn * 10 >> 12), C_RED, 255); }   // the brake light
        k_core(x, y, x + (c * 9 >> 12), y + (sn * 9 >> 12), RCOL[k], 255);                                       // its nose
        k_dot(x + (c * 2 - sn * b->lean / 170) / 4096, y + (sn * 2 + c * b->lean / 170) / 4096, C_BONE, 255); }   // the rider, hung off to the inside
    if (G.state == ST_TITLE) { k_menu_sharp(&MENU, G.sel);
        if (SV.lap[G.circ]) { e = put_time(k_put(s, "BEST LAP "), SV.lap[G.circ]); k_text(0, 30, 12, s, C_BONE, 130); }
        if (SV.run[G.circ]) { e = put_time(k_put(s, "BEST RUN "), SV.run[G.circ]); k_text_right(0, SW - 30, 12, s, C_BONE, 130); }
        return; }
    int top = 10, bot = SH - 36;
    if (G.mode == M_SOLO) { const Bike *b = &G.b[G.solo]; int col = RCOL[G.solo], lap = k_clamp(b->lap + 1, 1, G.laps);
        e = k_num(k_put(s, "LAP "), lap); e = k_num(k_put(e, " OF "), G.laps); k_text(0, 30, top, s, col, 230);
        put_time(s, G.phase == PH_GRID ? 0 : b->fin ? b->last : b->lap_t); k_text_mid(1, top - 6, s, C_BONE, 230);
        if (SV.lap[G.circ]) { put_time(k_put(s, "BEST "), SV.lap[G.circ]); k_text_right(0, SW - 30, top, s, C_BONE, 170); }
        k_text(0, 30, bot, b->lvl < 0 ? "DUST" : "GRIP", b->lvl < 0 ? C_AMBER : C_BONE, 170); bar(108, bot + 14, 1, b, col);
        put_time(k_put(s, "RUN "), G.run_t); k_text_right(0, SW - 30, bot, s, C_BONE, 170);
        if (b->bd_t > 0 && G.phase == PH_LIVE) { int a = b->bd_t > 20 ? 255 : b->bd_t * 12;                        // under the big time: what it was worth
            e = k_put(s, !b->bd_new ? "" : b->bd_has ? "A BEST LAP  " : "A LAP TO BEAT"); if (b->bd_has) put_delta(e, b->bd_d);
            k_text(1, C->bx - k_text_w(1, s) / 2, C->by + 22, s, b->bd_new ? C_GREEN : C_AMBER, a); }
    } else {
        for (int k = 0; k < 2; k++) { const Bike *b = &G.b[k]; int x = k ? SW - 30 : 30, lap = k_clamp(b->lap + 1, 1, G.laps);
            e = k_num(k_put(k_put(s, RNAME[k]), "  LAP "), lap); e = k_num(k_put(e, " OF "), G.laps);
            if (k) k_text_right(0, x, top, s, RCOL[k], 230); else k_text(0, x, top, s, RCOL[k], 230);
            if (!b->human && !K.demo && !b->fin) { if (k) k_text_right(0, x, bot, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[k], 120); else k_text(0, x, bot, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[k], 120); }
            else bar(k ? SW - 36 : 36, bot + 14, k ? -1 : 1, b, RCOL[k]);
            if (b->bd_t > 0) { int a = b->bd_t > 20 ? 255 : b->bd_t * 12; e = put_time(s, b->bd_lap); if (b->bd_has) { e = k_put(e, "  "); put_delta(e, b->bd_d); }
                k_text(1, C->bx - k_text_w(1, s) / 2, C->by - 30 + k * 46, s, RCOL[k], a); } }
        put_time(s, G.run_t); k_text_mid(0, top, s, C_BONE, 170);
    }
    if (G.msg_t > 0 && G.msg) { int a = G.msg_t > 20 ? 255 : G.msg_t * 12; k_text(1, C->bx - k_text_w(1, G.msg) / 2, C->by + 76, G.msg, G.msg_col, a); if (G.sub) k_text(0, C->bx - k_text_w(0, G.sub) / 2, C->by + 122, G.sub, C_BONE, a * 180 >> 8); }
    (void)e;
}
const KitGame kit_game = { "Groove", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, &SV, sizeof SV };
