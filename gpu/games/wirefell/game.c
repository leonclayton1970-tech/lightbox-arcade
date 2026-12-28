// Wirefell (working title): a flight down a dark valley drawn in nothing but lines of light.
// Two craft, seen from just behind, thread the
// gates along the valley floor, break up what comes against them, take the keeper apart and light the beacon at
// the valley's end. Every beacon lit is kept on the cabinet, and the next flight starts in the land beyond it.
// Original work: nothing of any old game is used, no craft, shape, level, word or sound.
//
// What is drawn was sized by the face test on the cabinet the same day (docs/CHIP.md): a
// land of 22 by 26 cells with black faces that hide what is behind it, the trail kept in the glow, and about 1,400
// lines a frame in all.
//
// The panel: the stick steers, climbs and dives; button 1 fires; button 2 burns (faster, and gates are worth double).
// On the title, button 3 changes whether stick up climbs or dives; the choice is kept.
// Test switches: WF_PLAY=1|2 the computer flies that many craft (with E_DEMO)   WF_SKILL=0..2 how well
//   WF_VALLEY=n start in valley n   WF_AT=z start that far into the valley   WF_GOD=1 nothing hurts
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "eng.h"
#include "sounds.h"

#define FOCAL 512.0f
#define HOR 283.0f
#define CELL 1.6f
#define COLS 22
#define ROWS 26
#define RING 64
#define HC 64
#define VLEN 1700.0f           // a valley, lip to beacon
#define KEEP_AT 500.0f         // the keeper comes out to meet the craft this far before its beacon
#define STAND 26.0f            // where the flight halts in front of a beacon whose keeper still stands
#define KZ 7.0f                // how far ahead of the craft the keeper holds
#define C_VIOLET 0xb890ff
#define C_GREEN 0x5dffc4
#define C_AMBER 0xffb45e
#define C_RED 0xff5d6c
#define C_BONE 0xe9e4d6
#define MAXG 8
#define MAXK 4
#define MAXSH 12
#define MAXB 240
#define MAXBOLT 6
#define MAXP 12
#define PI2 6.2831853f

enum { ST_TITLE, ST_PLAY, ST_OVER };
enum { PH_FLY, PH_KEEP, PH_LIT };
enum { H_KITE, H_HARROW, H_STOOP, H_BOLT, H_SPAR, H_GROUND, H_COUNT };
static const char *const CAUSE[H_COUNT] = { "kite", "harrow", "stoop", "bolt", "spar", "fell side" };
static const u32 LAND[3] = { 0x6fc3ff, 0x62d8e8, 0x7fa8ff }, SHIPC[2] = { C_VIOLET, C_GREEN };

typedef struct { int in, alive, hull, inv, cool, score, high, think, burning; float x, y, vx, vy, burn, off; u16 stick; } Ship;
typedef struct { int on, done, raised; float z, x, y0; } Gate;
typedef struct { int on; float z, x; } Stone;
typedef struct { int on, hp, hit, cool; float x, y, z, ph, roll; int hold; } Kite;
typedef struct { int on, who, life; float x, y, z; } Shot;
typedef struct { int on, life, life0; float x, y, z, hx, hy, hz, vx, vy, vz, w; u32 col; } Bit;
typedef struct { int on, low, hp[2], hit[2], passed; float z; } Harrow;
typedef struct { int st, t; float x, y, rz; } Stoop;
typedef struct { int on, spar; float x, y, rz, vx, vy, vrz; } Bolt;
typedef struct { int on, n, n1, hp[MAXP], hit[MAXP], aim, aim_t, next_t, who; float ang, x, y, z; } Keeper;

static struct {
    int state, t, ph, valley, litT, chain, best_chain, gateNo, nextKite, wordT, hintT, hints, over_t, human, lit, thru, missed, hurt[H_COUNT], kills, games;
    float dist, speed, beacon, v0, pulse, nextGate, nextHarrow, camx, camy, narrow;
    char word[48], hint[48]; u32 wordc;
    Ship s[2]; Gate g[MAXG]; Stone st[MAXG]; Kite k[MAXK]; Shot sh[MAXSH]; Bit b[MAXB]; Harrow h; Stoop sp[2]; Bolt bo[MAXBOLT]; Keeper kp;
} G;
static struct { u32 magic; int lit, best, dive; } K;              // what the cabinet keeps: beacons lit by everyone, the best score, the stick's way
static int skill = 1, autoplay, god, start_valley, glowrows = 17; static float start_at;      // glowrows: the nearer rows of land glow, the far ones are drawn sharp only (WF_GLOW=n to try another)
static float ZO;                                                  // where in the endless land this flight begins: it moves on with every beacon the cabinet holds

// ---- the land: a valley that winds, with fells either side
static float mid(float z) { z += ZO; return 5.0f * sinf(z * 0.021f) + 2.5f * sinf(z * 0.047f + 1.3f); }
static float half(float z) { return 4.4f - G.narrow + 1.1f * sinf((z + ZO) * 0.013f); }
static float rise(float x, float z, float m, float w) {
    float d = fabsf(x - m), wall = d > w ? powf(d - w, 1.25f) * 0.75f : 0; if (wall > 9) wall = 9;
    return wall + 0.4f * sinf(x * 0.9f + (z + ZO) * 0.31f) * sinf((z + ZO) * 0.23f - x * 0.4f) * (0.25f + (wall < 1 ? wall : 1));
}
static float height(float x, float z) { return rise(x, z, mid(z), half(z)); }
static float fm(float z) { float m = mid(z); return rise(m, z, m, half(z)); }       // the valley floor at its middle
static float HT[RING][HC]; static int HR[RING];
static const float *row(int r) {
    int s = r & (RING - 1);
    if (HR[s] != r) { HR[s] = r; float z = (float)r * CELL, m = mid(z), w = half(z); for (int c = 0; c < HC; c++) HT[s][c] = rise((float)(c - HC / 2) * CELL, z, m, w); }
    return HT[s];
}

// ---- shapes: corners and the lines between them, all this game's own
typedef struct { int nv, ne; float v[10][3]; u8 e[20][2]; } Model;
static const Model CRAFT = { 6, 10, { { 0, 0, 1.3f }, { -1, 0, -0.7f }, { 1, 0, -0.7f }, { 0, 0.05f, -0.45f }, { 0, 0.5f, -0.75f }, { 0, -0.18f, -0.1f } },
    { { 0, 1 }, { 0, 2 }, { 1, 3 }, { 2, 3 }, { 0, 3 }, { 3, 4 }, { 0, 4 }, { 1, 5 }, { 2, 5 }, { 0, 5 } } };
static const Model KITE = { 8, 18, { { 0, 0, -1 }, { 0, 0, 0.8f }, { 0, 0.45f, 0 }, { 0, -0.45f, 0 }, { -0.5f, 0, 0 }, { 0.5f, 0, 0 }, { -1.7f, 0.25f, 0.3f }, { 1.7f, 0.25f, 0.3f } },
    { { 0, 2 }, { 0, 3 }, { 0, 4 }, { 0, 5 }, { 1, 2 }, { 1, 3 }, { 1, 4 }, { 1, 5 }, { 2, 4 }, { 2, 5 }, { 3, 4 }, { 3, 5 }, { 4, 6 }, { 6, 1 }, { 6, 2 }, { 5, 7 }, { 7, 1 }, { 7, 2 } } };
static const Model STOOP = { 6, 9, { { 0, -1.0f, 0 }, { 0, 0.8f, 0 }, { -0.75f, 0.55f, 0 }, { 0.75f, 0.55f, 0 }, { 0, 0.35f, -0.4f }, { 0, 0.35f, 0.4f } },
    { { 0, 2 }, { 0, 3 }, { 2, 1 }, { 3, 1 }, { 0, 4 }, { 0, 5 }, { 4, 1 }, { 5, 1 }, { 2, 3 } } };
static const Model CARRIER = { 6, 12, { { -0.5f, 0, 0 }, { 0.5f, 0, 0 }, { 0, -0.5f, 0 }, { 0, 0.5f, 0 }, { 0, 0, -0.5f }, { 0, 0, 0.5f } },
    { { 0, 2 }, { 0, 3 }, { 0, 4 }, { 0, 5 }, { 1, 2 }, { 1, 3 }, { 1, 4 }, { 1, 5 }, { 2, 4 }, { 2, 5 }, { 3, 4 }, { 3, 5 } } };
static float tv[10][3];
static void turn(const Model *m, float x, float y, float z, float roll, float pitch, float s, float flap) {
    float cr = cosf(roll), sr = sinf(roll), cp = cosf(pitch), sp = sinf(pitch);
    for (int i = 0; i < m->nv; i++) { float px = m->v[i][0] * s, py = m->v[i][1] * s, pz = m->v[i][2] * s; if (flap != 0 && i > 5) py += flap * s;
        float y2 = py * cp - pz * sp, z2 = py * sp + pz * cp; tv[i][0] = x + px * cr - y2 * sr; tv[i][1] = y + px * sr + y2 * cr; tv[i][2] = z + z2; }
}
static void shape(const Model *m, u32 col, float a, float w) {
    if (a <= 0.01f) return;
    for (int i = 0; i < m->ne; i++) { const float *p = tv[m->e[i][0]], *q = tv[m->e[i][1]]; e_line3(p[0], p[1], p[2], q[0], q[1], q[2], w, col, a, 1); }
}

// ---- small things
static int piloted(void) { return E.demo || G.state == ST_TITLE || autoplay; }
static void sfx_at(int ev, int tune) { if (G.state != ST_TITLE) e_dac(SOUND[ev].seq, SOUND[ev].n, SOUND[ev].rank, tune, SOUND[ev].loud); }      // the title flies in silence
static void sfx(int ev) { sfx_at(ev, 256); }
static void say(const char *w, u32 c, int t) { snprintf(G.word, sizeof G.word, "%s", w); G.wordc = c; G.wordT = t; }
static void hint(int bit, const char *w) {                       // a line of help, each once a flight and only in its first valley
    if (G.state != ST_PLAY || G.valley > 0 || (G.hints & (1 << bit))) return;
    G.hints |= 1 << bit; snprintf(G.hint, sizeof G.hint, "%s", w); G.hintT = 260;
}
static float base_speed(void) { return 0.40f + 0.02f * (float)e_clamp(G.valley, 0, 8); }
static void bit(float ax, float ay, float az, float bx, float by, float bz, float cx, float cy, float cz, u32 col, int life) {
    for (int i = 0; i < MAXB; i++) if (!G.b[i].on) { Bit *b = &G.b[i]; b->on = 1; b->life = b->life0 = life; b->col = col;
        b->x = (ax + bx) / 2; b->y = (ay + by) / 2; b->z = (az + bz) / 2; b->hx = (bx - ax) / 2; b->hy = (by - ay) / 2; b->hz = (bz - az) / 2;
        b->vx = (b->x - cx) * 0.09f + (e_frand() - 0.5f) * 0.05f; b->vy = (b->y - cy) * 0.09f + 0.03f + e_frand() * 0.04f; b->vz = G.speed - 0.1f + (b->z - cz) * 0.05f + (e_frand() - 0.5f) * 0.08f;
        b->w = (e_frand() - 0.5f) * 0.3f; return; }
}
static void burst(const Model *m, float cx, float cy, float cz, u32 col, int life) {      // a thing comes apart into the lines it was drawn with (turn() first)
    for (int i = 0; i < m->ne; i++) { const float *p = tv[m->e[i][0]], *q = tv[m->e[i][1]]; bit(p[0], p[1], p[2], q[0], q[1], q[2], cx, cy, cz, col, life); }
}
static void hurt(int n, int cause) {
    Ship *s = &G.s[n]; if (!s->alive || s->inv || G.state != ST_PLAY || god) return;
    G.hurt[cause]++; s->hull--; s->inv = 110;
    if (s->hull <= 0) { s->alive = 0; turn(&CRAFT, s->x, s->y, G.dist, 0, 0, 0.8f, 0); burst(&CRAFT, s->x, s->y, G.dist, SHIPC[n], 110); sfx(S_DOWN);
        e_note("craft %d lost to a %s at %.0f in valley %d, score %d", n + 1, CAUSE[cause], G.dist - G.v0, G.valley + 1, s->score); }
    else { sfx(S_HURT); for (int i = 0; i < 6; i++) { float a = e_frand() * PI2; bit(s->x, s->y, G.dist, s->x + cosf(a) * 0.7f, s->y + sinf(a) * 0.7f, G.dist + 0.3f, s->x, s->y, G.dist, C_BONE, 40); } }
}
static void new_game(int state, int who) {
    int games = G.games; memset(&G, 0, sizeof G); G.games = games + 1; G.state = state;
    G.valley = state == ST_PLAY ? start_valley : 0; G.narrow = 0.12f * (float)e_clamp(G.valley, 0, 6);
    ZO = (float)(K.lit % 89) * 137.0f; for (int i = 0; i < RING; i++) HR[i] = INT_MIN;
    G.dist = state == ST_PLAY ? start_at : 0; G.beacon = VLEN; G.v0 = 0; G.speed = base_speed(); G.pulse = -999; G.nextGate = G.dist + 40; G.nextKite = 240; G.nextHarrow = G.dist + 300; G.camy = 2.7f;
    for (int n = 0; n < 2; n++) { Ship *s = &G.s[n]; s->x = n ? 1.0f : -1.0f; s->y = fm(G.dist) + 1.6f; s->off = n ? 0.9f : -0.9f; s->hull = 3; s->burn = 1;
        s->in = state == ST_TITLE || (piloted() ? n < (autoplay ? autoplay : 1) : n == who); s->alive = s->in; }
    if (state == ST_PLAY) { G.human = !piloted(); say("WIREFELL", C_AMBER, 150); hint(0, "THREAD THE AMBER GATES"); }
}
static void light(void) {
    G.ph = PH_LIT; G.litT = 200; G.lit++; G.pulse = G.dist; sfx(S_BEACON);
    if (G.state == ST_PLAY) { if (G.human) { K.lit++; e_keep_save(&K, sizeof K); }
        char b[48]; snprintf(b, sizeof b, "BEACON %d LIT", K.lit + (G.human ? 0 : G.lit)); say(b, C_AMBER, 200);
        for (int n = 0; n < 2; n++) { Ship *s = &G.s[n]; if (!s->in) continue;
            if (s->alive) { s->score += 2000; if (s->hull < 3) s->hull++; } else if (G.s[1 - n].alive) { s->alive = 1; s->hull = 2; s->inv = 150; s->x = G.s[1 - n].x + (n ? 1.5f : -1.5f); s->y = G.s[1 - n].y; s->vx = s->vy = 0; } }
        e_note("beacon lit: valley %d at frame %d, scores %d %d, chain best %d, gates %d of %d", G.valley + 1, G.t, G.s[0].score, G.s[1].score, G.best_chain, G.thru, G.thru + G.missed); }
}

// ---- the keeper: a turning frame of bars, each bar a piece that two shots take away
static void keeper_make(void) {
    Keeper *k = &G.kp; memset(k, 0, sizeof *k); k->on = 1; int v = G.valley;
    k->n1 = 3 + v % 4; k->n = k->n1 + (v >= 4 ? 4 : 3); if (k->n > MAXP) k->n = MAXP;
    for (int i = 0; i < k->n; i++) k->hp[i] = v >= 4 ? 4 : 3;
    k->next_t = 200; k->aim = -1;
}
static void piece(const Keeper *k, int i, float *ax, float *ay, float *bx, float *by) {
    int inner = i >= k->n1, nn = inner ? k->n - k->n1 : k->n1, j = inner ? i - k->n1 : i; float R = inner ? 1.8f : 3.4f, a = (inner ? -k->ang * 1.6f : k->ang) + (float)j * PI2 / (float)nn, b = a + PI2 / (float)nn;
    *ax = k->x + R * cosf(a); *ay = k->y + R * sinf(a); *bx = k->x + R * cosf(b); *by = k->y + R * sinf(b);
}
static float seg_dist(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, t = ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy + 1e-6f); t = e_clampf(t, 0, 1);
    return hypotf(px - ax - dx * t, py - ay - dy * t);
}
static int keeper_left(void) { int n = 0; for (int i = 0; i < G.kp.n; i++) n += G.kp.hp[i] > 0; return n; }
static int outer_left(void) { int n = 0; for (int i = 0; i < G.kp.n1; i++) n += G.kp.hp[i] > 0; return n; }      // the inner ring cannot be touched while any outer bar stands
static void piece_break(int i) {
    Keeper *k = &G.kp; float ax, ay, bx, by; piece(k, i, &ax, &ay, &bx, &by);
    bit(ax, ay, k->z, bx, by, k->z, k->x, k->y, k->z, C_RED, 90); bit(ax, ay, k->z, k->x, k->y, k->z, k->x, k->y, k->z, C_RED, 90);
    bit(k->x + (ax - k->x) * 0.8f, k->y + (ay - k->y) * 0.8f, k->z, k->x + (bx - k->x) * 0.8f, k->y + (by - k->y) * 0.8f, k->z, k->x, k->y, k->z, C_RED, 90);
}
static void keeper_step(void) {
    Keeper *k = &G.kp; if (!k->on) return;
    k->z = G.dist + KZ; if (k->z > G.beacon - STAND + KZ) k->z = G.beacon - STAND + KZ;
    k->x = mid(k->z) + (G.valley % 3 == 1 ? 1.1f * sinf((float)G.t * 0.021f) : 0); k->y = fm(k->z) + 3.9f + (G.valley % 3 == 2 ? 0.5f * sinf((float)G.t * 0.03f) : 0);
    k->ang += 0.012f + 0.003f * (float)e_clamp(G.valley, 0, 6);
    for (int i = 0; i < k->n; i++) if (k->hit[i] > 0) k->hit[i]--;
    if (k->aim_t > 0) {
        if (k->aim < 0 || k->hp[k->aim] <= 0 || !G.s[k->who].alive) { k->aim_t = 0; k->aim = -1; }      // the piece that was aiming is gone: the spar never flies
        else if (--k->aim_t == 0) { float ax, ay, bx, by; piece(k, k->aim, &ax, &ay, &bx, &by); const Ship *s = &G.s[k->who]; float T = (float)(44 - 3 * e_clamp(G.valley, 0, 6));
            for (int i = 0; i < MAXBOLT; i++) if (!G.bo[i].on) { Bolt *b = &G.bo[i]; b->on = 1; b->spar = 1; b->x = (ax + bx) / 2; b->y = (ay + by) / 2; b->rz = k->z - G.dist;
                b->vx = (s->x - b->x) / T; b->vy = (s->y - b->y) / T; b->vrz = -b->rz / T; break; }
            k->aim = -1; }
    } else if (--k->next_t <= 0) {
        int alive[2], na = 0, left[MAXP], nl = 0; for (int n = 0; n < 2; n++) if (G.s[n].alive) alive[na++] = n;
        int shut = outer_left() > 0; for (int i = 0; i < k->n; i++) if (k->hp[i] > 0 && !(shut && i >= k->n1)) left[nl++] = i;
        if (na && nl) { k->who = alive[e_rnd() % (unsigned)na]; k->aim = left[e_rnd() % (unsigned)nl]; k->aim_t = 50; sfx(S_LOCK); hint(5, "IT GLOWS BEFORE IT STRIKES, MOVE ASIDE"); }
        k->next_t = 190 - 18 * e_clamp(G.valley, 0, 6) + (int)(e_rnd() % 60);
    }
}

// ---- the computer at the stick. It moves the stick eight ways and thinks a few times a second, as a person does
// (the lesson from Emberdeep: a pilot that steers at any angle hides what a stick cannot do).
static u16 pilot(int n) {
    Ship *s = &G.s[n]; int sk = G.state == ST_TITLE ? 1 : skill;
    if (s->alive && s->y < height(s->x, G.dist) + 1.2f && (s->stick & P_DOWN)) s->stick = (u16)((s->stick & ~P_DOWN) | P_UP);      // anyone pulls up when the ground fills the glass
    if (--s->think > 0) return s->stick;
    s->think = sk == 0 ? 11 + (int)(e_rnd() % 8) : sk == 1 ? 6 + (int)(e_rnd() % 5) : 3;
    if (sk == 0 && e_rnd() % 100 < 15) return s->stick;                                   // a beginner's eye is elsewhere now and then
    float f = fm(G.dist), tx = mid(G.dist + 8) + s->off, ty = f + 1.5f; int fire = 0, burn = 0, two = G.s[0].alive && G.s[1].alive;
    const Gate *g = 0; for (int i = 0; i < MAXG; i++) if (G.g[i].on && !G.g[i].done && G.g[i].z > G.dist && (!g || G.g[i].z < g->z)) g = &G.g[i];
    if (g && g->z - G.dist < 34) { tx = g->x + (two ? s->off * 0.8f : 0); ty = g->y0 + 1.3f; if (sk && g->z - G.dist < 14 && fabsf(s->x - g->x) < 1.5f && s->burn > 0.5f) burn = 1; }
    if (G.ph == PH_LIT || (!G.kp.on && G.beacon - G.dist < 30)) tx = mid(G.beacon) + (n ? 2.8f : -2.8f);
    const Kite *prey = 0; for (int i = 0; i < MAXK; i++) { const Kite *k = &G.k[i]; if (k->on && k->z - G.dist > 4 && k->z - G.dist < 46 && (!prey || k->z < prey->z)) prey = k; }
    if (prey && G.ph != PH_LIT) {
        int hunt = (two && n == 1) || !g || g->z - G.dist > 20 || (sk && fabsf(prey->x - tx) < 1.6f);
        if (hunt) { tx = prey->x; ty = prey->y; }
        if (fabsf(prey->x - s->x) < 0.8f && fabsf(prey->y - s->y) < 0.7f) fire = 1;
        else if (!hunt && prey->z - G.dist < 9 && fabsf(prey->x - s->x) < 1.5f && fabsf(prey->y - s->y) < 1.0f) ty = prey->y - 1.4f;      // not hunting it and it is nearly here: duck under
    }
    if (G.kp.on) { const Keeper *k = &G.kp; float best = 1e9f; tx = k->x; ty = f + 1.5f;
        int shut = outer_left() > 0;
        for (int i = 0; i < k->n; i++) { if (k->hp[i] <= 0 || (shut && i >= k->n1)) continue; float ax, ay, bx, by; piece(k, i, &ax, &ay, &bx, &by); float mx = (ax + bx) / 2, my = (ay + by) / 2;
            if (seg_dist(s->x, s->y, ax, ay, bx, by) < 0.45f) fire = 1;
            if (my > f + 3.4f) continue;                                                  // wait for a bar to come round low, the stoops watch the heights
            float d = hypotf(mx - s->x, my - s->y); if (d < best) { best = d; tx = mx; ty = my; } } }
    for (int i = 0; i < MAXBOLT && sk; i++) { const Bolt *b = &G.bo[i]; if (!b->on || b->rz <= 0 || b->rz > (sk > 1 ? 9.0f : 5.0f)) continue;
        float T = b->rz / -b->vrz, ax = b->x + b->vx * T, ay = b->y + b->vy * T;
        if (fabsf(ax - s->x) < 1.3f && fabsf(ay - s->y) < 1.1f) { tx = s->x + (s->x >= ax ? 2.2f : -2.2f); if (fabsf(tx - mid(G.dist)) > half(G.dist) - 0.5f) tx = s->x + (s->x >= ax ? -2.6f : 2.6f); } }
    if (G.h.on && !G.h.passed && G.h.z - G.dist < (sk == 0 ? 13.0f : 26.0f)) { float wy = fm(G.h.z) + (G.h.low ? 2.3f : 2.6f); ty = G.h.low ? wy + 1.1f : wy - 1.3f; }
    if (G.sp[n].st == 1 && (sk || G.sp[n].t < 34)) ty = f + 1.2f;
    if (s->high > 60 && sk) ty = f + 1.5f;
    { float g = height(s->x + s->vx * 6, G.dist) + 1.35f, g2 = height(tx, G.dist) + 1.35f; if (g2 > g) g = g2; if (ty < g) ty = g; }      // never so low that the ground or a fell side is struck
    float px = s->x + s->vx * 4, py = s->y + s->vy * 3; u16 bits = 0;
    if (tx - px > 0.3f) bits |= P_RIGHT; else if (tx - px < -0.3f) bits |= P_LEFT;
    if (ty - py > 0.25f) bits |= P_UP; else if (ty - py < -0.25f) bits |= P_DOWN;
    if (fire) bits |= P_B1; if (burn) bits |= P_B2;
    return s->stick = bits;
}

// ---- one sixtieth of a second
static void fly(int n, u16 pad) {
    Ship *s = &G.s[n]; if (!s->alive) return;
    float sx = (float)((pad & P_RIGHT) != 0) - (float)((pad & P_LEFT) != 0), sy = (float)((pad & P_UP) != 0) - (float)((pad & P_DOWN) != 0);
    s->vx += (sx * 0.17f - s->vx) * 0.16f; s->vy += (sy * 0.115f - s->vy) * 0.18f; s->x += s->vx; s->y += s->vy;
    float m = mid(G.dist), lim = half(G.dist) + 3.0f, f = fm(G.dist);
    if (s->x > m + lim) { s->x = m + lim; s->vx = 0; } if (s->x < m - lim) { s->x = m - lim; s->vx = 0; }
    float fl = height(s->x, G.dist) + 0.55f, top = f + 5.8f;
    if (s->y > top) { s->y = top; if (s->vy > 0) s->vy = 0; }
    if (s->y < fl - 0.25f && !s->inv && G.state == ST_PLAY && !god) {                     // into the ground or a fell side: the craft is struck and thrown clear
        hurt(n, H_GROUND); if (s->alive) { s->y = fl + 0.3f; s->vy = 0.1f; s->vx = s->x > m ? -0.12f : 0.12f; } return; }
    if (s->y < fl + 0.7f && s->vy < 0) { s->vy *= 0.8f;                                   // close to the ground the air thickens under the craft: a third of a second's warning before it strikes
        if (G.state == ST_PLAY && !piloted()) { hint(7, "TOO LOW, PULL UP   THE GROUND BREAKS A CRAFT"); if (G.hintT < 20) { snprintf(G.hint, sizeof G.hint, "PULL UP"); G.hintT = 40; } } }
    if (s->y < fl - 0.25f) { s->y = fl - 0.25f; if (s->vy < 0) s->vy = 0; }                // only while it is still shaken from a blow: held clear, as it used to be
    if (s->inv > 0) s->inv--;
    if (s->cool > 0) s->cool--;
    if ((pad & P_B2) && G.ph == PH_FLY && s->burn > (s->burning ? 0.01f : 0.25f)) { s->burning = 1; s->burn -= 1.0f / 210.0f; } else { s->burning = 0; s->burn += 1.0f / 540.0f; if (s->burn > 1) s->burn = 1; }
    if ((pad & P_B1) && !s->cool && G.ph != PH_LIT) for (int i = 0; i < MAXSH; i++) if (!G.sh[i].on) { G.sh[i] = (Shot){ 1, n, 30, s->x, s->y, G.dist + 1.2f }; s->cool = 11; sfx(S_SHOT); break; }
    if (s->y - f > 3.6f) s->high++; else if (s->high > 0) s->high = s->high > 2 ? s->high - 2 : 0;
}
static void gates_step(void) {
    float gap = 34.0f - 2.0f * (float)e_clamp(G.valley, 0, 3), last = G.beacon - (G.state == ST_PLAY ? KEEP_AT + 20 : 60);
    while (G.ph == PH_FLY && G.nextGate < G.dist + 70 && G.nextGate < last) {
        G.gateNo++; float z = G.nextGate, spread = 2.4f + 0.4f * (float)e_clamp(G.valley, 0, 4);
        for (int i = 0; i < MAXG; i++) if (!G.g[i].on) { Gate *g = &G.g[i]; g->on = 1; g->done = 0; g->z = z; g->x = mid(z) + (e_frand() - 0.5f) * spread; g->raised = G.valley >= 1 && G.gateNo % 3 == 0;
            g->y0 = height(g->x, z) + (g->raised ? 1.5f : 0); break; }
        for (int i = 0; i < MAXG; i++) if (!G.st[i].on) { G.st[i].on = 1; G.st[i].z = z + gap / 2; G.st[i].x = mid(z + gap / 2) + (half(z + gap / 2) + 1.4f) * ((G.gateNo & 1) ? 1.0f : -1.0f); break; }
        G.nextGate += gap;
    }
    for (int i = 0; i < MAXG; i++) { Gate *g = &G.g[i]; if (!g->on) continue;
        if (!g->done && g->z <= G.dist) { int through = 0, dbl = G.s[0].burning || G.s[1].burning;
            for (int n = 0; n < 2; n++) { const Ship *s = &G.s[n]; if (s->alive && fabsf(s->x - g->x) < 2.3f && s->y > g->y0 - 0.2f && s->y < g->y0 + 3.3f) through |= 1 << n; }
            if (through) { g->done = 1; G.chain++; G.thru++; if (G.chain > G.best_chain) G.best_chain = G.chain; G.pulse = G.dist;
                for (int n = 0; n < 2; n++) if (through & (1 << n)) { G.s[n].score += 50 * e_clamp(G.chain, 1, 20) * (dbl ? 2 : 1); G.s[n].burn += 0.08f; if (G.s[n].burn > 1) G.s[n].burn = 1; }
                sfx_at(S_GATE, 256 - 9 * e_clamp(G.chain - 1, 0, 12)); if (G.chain == 3) hint(1, "THE CHAIN MULTIPLIES EVERY GATE"); }
            else { g->done = 2; G.missed++; if (G.chain > 1) { sfx(S_MISS); say("CHAIN BROKEN", C_RED, 70); } G.chain = 0; } }
        if (g->z < G.dist - 7) g->on = 0; }
    for (int i = 0; i < MAXG; i++) if (G.st[i].on && G.st[i].z < G.dist - 7) G.st[i].on = 0;
}
static void kites_step(void) {
    int v = G.valley, most = e_clamp(1 + (v + 1) / 2, 1, v >= 6 ? 4 : 3), n = 0, play = G.state == ST_PLAY; float rel = G.dist - G.v0;
    for (int i = 0; i < MAXK; i++) n += G.k[i].on;
    if (--G.nextKite < 0 && n < (play ? most : 2) && G.ph == PH_FLY && G.beacon - G.dist > (play ? KEEP_AT + 70 : 90) && (!play || v > 0 || rel > 560)) {
        for (int i = 0; i < MAXK; i++) if (!G.k[i].on) { Kite *k = &G.k[i]; float z = G.dist + 62; *k = (Kite){ 1, v >= 5 ? 3 : 2, 0, 90 + (int)(e_rnd() % 90), mid(z) + (e_frand() - 0.5f) * 5, fm(z) + 1.6f + e_frand() * 1.6f, z, e_frand() * 6, 0, play ? 240 - 25 * e_clamp(v, 0, 6) : 0 }; break; }
        G.nextKite = (play ? 260 - 25 * e_clamp(v, 0, 7) : 150) + (int)(e_rnd() % 120); hint(2, "TWO SHOTS BREAK A KITE");
    }
    for (int i = 0; i < MAXK; i++) { Kite *k = &G.k[i]; if (!k->on) continue;
        if (k->hold > 0 && k->z - G.dist < 26) { k->hold--; k->z += G.speed - 0.012f; }                                  // it holds off ahead, weaving, then comes on at whoever is nearest
        else { k->z -= 0.12f + 0.01f * (float)e_clamp(v, 0, 10);
            if (play && k->z - G.dist < 26 && k->z > G.dist) { int who = G.s[0].alive && (!G.s[1].alive || fabsf(G.s[0].x - k->x) < fabsf(G.s[1].x - k->x)) ? 0 : 1; float lim = 0.035f + 0.006f * (float)e_clamp(v, 0, 8);
                if (G.s[who].alive) { k->x += e_clampf((G.s[who].x - k->x) * 0.05f, -lim, lim); k->y += e_clampf((G.s[who].y - k->y) * 0.05f, -lim * 0.7f, lim * 0.7f); } } }
        k->ph += 0.035f; k->x += cosf(k->ph) * (0.05f + 0.008f * (float)e_clamp(v, 0, 6)); k->roll = cosf(k->ph) * 0.5f; if (k->hit > 0) k->hit--;
        float fl = height(k->x, k->z) + 1.2f; if (k->y < fl) k->y = fl;
        float rz = k->z - G.dist;
        if (v >= 1 && play && --k->cool <= 0 && rz > 16 && rz < 40) { int who = G.s[0].alive && (!G.s[1].alive || fabsf(G.s[0].x - k->x) < fabsf(G.s[1].x - k->x)) ? 0 : 1;
            if (G.s[who].alive) for (int j = 0; j < MAXBOLT; j++) if (!G.bo[j].on) { Bolt *b = &G.bo[j]; float T = rz / 0.72f; *b = (Bolt){ 1, 0, k->x, k->y, rz, (G.s[who].x - k->x) / T, (G.s[who].y - k->y) / T, -0.72f }; break; }
            k->cool = 170 - 12 * e_clamp(v, 0, 9); }
        if (fabsf(rz) < 0.9f) for (int s = 0; s < 2; s++) if (k->on && G.s[s].alive && !G.s[s].inv && play && fabsf(G.s[s].x - k->x) < 1.1f && fabsf(G.s[s].y - k->y) < 0.7f) {
            hurt(s, H_KITE); turn(&KITE, k->x, k->y, k->z, k->roll, 0, 1.6f, 0); burst(&KITE, k->x, k->y, k->z, C_RED, 80); k->on = 0; }
        if (rz < -7) k->on = 0; }
}
static void harrow_break(float cx) {
    Harrow *h = &G.h; float m = mid(h->z), w = half(h->z) + 0.5f, wy = fm(h->z) + (h->low ? 2.3f : 2.6f);
    for (int i = 0; i < 8; i++) { float x0 = m - w + 2 * w * (float)i / 8, x1 = m - w + 2 * w * (float)(i + 1) / 8; bit(x0, wy, h->z, x1, wy, h->z, cx, wy, h->z, C_RED, 80); }
    for (int c = 0; c < 2; c++) { float x = m + (c ? w : -w); turn(&CARRIER, x, wy, h->z, 0, 0, 1.3f, 0); burst(&CARRIER, x, wy, h->z, C_RED, 80); }
    h->on = 0; sfx(S_SNAP);
}
static void harrow_step(void) {
    Harrow *h = &G.h; int play = G.state == ST_PLAY;
    if (!h->on && play && G.ph == PH_FLY && G.dist + 64 >= G.nextHarrow && G.beacon - G.dist > KEEP_AT + 90) {
        float rel = G.dist - G.v0;
        if (G.valley > 0 || rel > 800) { memset(h, 0, sizeof *h); h->on = 1; h->z = G.dist + 64; h->low = G.valley == 0 ? 1 : (int)(e_rnd() & 1); h->hp[0] = h->hp[1] = 2; sfx(S_HARROW); e_note("harrow (%s) at frame %d", h->low ? "over" : "under", G.t);
            hint(3, h->low ? "A HARROW, FLY OVER ITS TEETH" : "A HARROW, FLY UNDER ITS TEETH"); if (G.valley > 0 && G.valley < 3) say(h->low ? "OVER" : "UNDER", C_RED, 90); }
        G.nextHarrow = G.dist + 64 + (G.valley == 0 ? 2000.0f : 520.0f - 45.0f * (float)e_clamp(G.valley, 0, 7));
    }
    if (!h->on) return;
    h->z -= 0.05f; if (h->hit[0] > 0) h->hit[0]--; if (h->hit[1] > 0) h->hit[1]--;
    if (!h->passed && h->z <= G.dist) { h->passed = 1; float m = mid(h->z), w = half(h->z) + 0.5f, wy = fm(h->z) + (h->low ? 2.3f : 2.6f);
        for (int n = 0; n < 2 && h->on; n++) { const Ship *s = &G.s[n]; if (!s->alive || s->inv || fabsf(s->x - m) > w) continue;
            if (h->low ? s->y < wy + 0.45f : s->y > wy - 0.45f) { float x = s->x; hurt(n, H_HARROW); harrow_break(x); } } }
    if (h->on && h->z < G.dist - 7) h->on = 0;
}
static void stoops_step(void) {
    float f = fm(G.dist); int delay = 150 - 15 * e_clamp(G.valley, 0, 4);
    for (int n = 0; n < 2; n++) { Stoop *p = &G.sp[n]; Ship *s = &G.s[n];
        if (!p->st) { if (s->alive && s->high > delay && G.state == ST_PLAY && G.ph != PH_LIT) { p->st = 1; p->t = 62; p->x = s->x; p->y = s->y + 8.5f; p->rz = 5; s->high = 0; sfx(S_CRY); hint(4, "A STOOP ABOVE YOU, DIVE TO THE VALLEY FLOOR"); } }
        else if (p->st == 1) {
            if (!s->alive) { p->st = 2; p->t = 45; continue; }
            float ty = s->y > f + 3.0f ? s->y : f + 3.0f;                              // it will not follow a craft down to the valley floor
            p->x += (s->x - p->x) / (float)p->t; p->y += (ty - p->y) / (float)p->t; p->rz += (0 - p->rz) / (float)p->t;
            if (--p->t <= 0) { if (s->y > f + 2.4f) hurt(n, H_STOOP); p->st = 2; p->t = 45; s->high = 0; } }
        else { p->y += 0.14f; p->rz += 0.5f; if (--p->t <= 0) p->st = 0; } }
}
static void bolts_step(void) {
    for (int i = 0; i < MAXBOLT; i++) { Bolt *b = &G.bo[i]; if (!b->on) continue;
        float was = b->rz; b->x += b->vx; b->y += b->vy; b->rz += b->vrz;
        if (was > 0 && b->rz <= 0) for (int n = 0; n < 2; n++) { const Ship *s = &G.s[n]; if (s->alive && fabsf(s->x - b->x) < (b->spar ? 0.8f : 0.65f) && fabsf(s->y - b->y) < (b->spar ? 0.6f : 0.5f)) { hurt(n, b->spar ? H_SPAR : H_BOLT); b->on = 0; break; } }
        if (b->rz < -4) b->on = 0; }
}
static void shots_step(void) {
    for (int i = 0; i < MAXSH; i++) { Shot *s = &G.sh[i]; if (!s->on) continue;
        float was = s->z; s->z += 1.7f + G.speed; if (--s->life <= 0) { s->on = 0; continue; }
        for (int j = 0; j < MAXK && s->on; j++) { Kite *k = &G.k[j];
            if (k->on && fabsf(k->x - s->x) < 1.3f && fabsf(k->y - s->y) < 0.85f && fabsf(k->z - s->z) < 1.6f) { s->on = 0; k->hit = 8;
                if (--k->hp <= 0) { turn(&KITE, k->x, k->y, k->z, k->roll, 0, 1.6f, 0); burst(&KITE, k->x, k->y, k->z, C_RED, 80); k->on = 0; G.s[s->who].score += 500; G.kills++; sfx(S_BREAK); } else sfx(S_TICK); } }
        if (s->on && G.h.on) { Harrow *h = &G.h; float m = mid(h->z), w = half(h->z) + 0.5f, wy = fm(h->z) + (h->low ? 2.3f : 2.6f);
            for (int c = 0; c < 2; c++) if (fabsf(m + (c ? w : -w) - s->x) < 0.9f && fabsf(wy - s->y) < 0.8f && fabsf(h->z - s->z) < 1.6f) { s->on = 0; h->hit[c] = 8;
                if (--h->hp[c] <= 0) { harrow_break(m + (c ? w : -w)); G.s[s->who].score += 400; } else sfx(S_TICK); break; } }
        for (int n = 0; n < 2 && s->on; n++) { Stoop *p = &G.sp[n]; if (p->st == 1 && fabsf(p->x - s->x) < 0.9f && fabsf(p->y - s->y) < 0.9f && fabsf(G.dist + p->rz - s->z) < 1.6f) {
            s->on = 0; turn(&STOOP, p->x, p->y, G.dist + p->rz, 0, 0, 1.2f, 0); burst(&STOOP, p->x, p->y, G.dist + p->rz, C_RED, 70); p->st = 0; G.s[s->who].score += 300; sfx(S_BREAK); } }
        if (s->on && G.kp.on && was < G.kp.z && s->z >= G.kp.z) { Keeper *k = &G.kp;
            int shut = outer_left() > 0;
            for (int p = 0; p < k->n; p++) { if (k->hp[p] <= 0 || (shut && p >= k->n1)) continue; float ax, ay, bx, by; piece(k, p, &ax, &ay, &bx, &by);
                if (seg_dist(s->x, s->y, ax, ay, bx, by) < 0.55f) { s->on = 0; k->hit[p] = 8;
                    if (--k->hp[p] <= 0) { piece_break(p); G.s[s->who].score += 250;
                        if (!keeper_left()) { k->on = 0; for (int q = 0; q < 6; q++) { float a = (float)q * PI2 / 6, c = a + PI2 / 6; bit(k->x + cosf(a), k->y + sinf(a), k->z, k->x + cosf(c), k->y + sinf(c), k->z, k->x, k->y, k->z, C_AMBER, 110); }
                            for (int n = 0; n < 2; n++) if (G.s[n].alive) G.s[n].score += 3000; sfx(S_KEEPER); say("THE KEEPER FALLS", C_AMBER, 130); e_note("keeper down: valley %d, frame %d, %.0f from the beacon", G.valley + 1, G.t, G.beacon - G.dist); }
                        else sfx(S_PIECE); }
                    else sfx(S_TICK);
                    break; } } } }
    for (int i = 0; i < MAXB; i++) { Bit *b = &G.b[i]; if (!b->on) continue;
        b->x += b->vx; b->y += b->vy; b->z += b->vz; b->vy -= 0.0022f; float c = cosf(b->w), s = sinf(b->w), hx = b->hx * c - b->hy * s; b->hy = b->hx * s + b->hy * c; b->hx = hx;
        if (--b->life <= 0 || b->z < G.dist - 6) b->on = 0; }
}
static void end_game(void) {
    G.state = ST_OVER; G.over_t = 420; e_dac_back(0, 0); e_dac(SOUND[S_OVER].seq, SOUND[S_OVER].n, SOUND[S_OVER].rank, 256, SOUND[S_OVER].loud);
    int sc = G.s[0].score > G.s[1].score ? G.s[0].score : G.s[1].score;
    if (G.human && sc > K.best) { K.best = sc; e_keep_save(&K, sizeof K); }
    if (G.human) e_table_take(sc, G.s[1].score > G.s[0].score);
    e_note("game over: score %d %d, valley %d, %.0f in, beacons %d, gates %d of %d, best chain %d, kites %d, hurt by kite %d harrow %d stoop %d bolt %d spar %d ground %d, frames %d",
        G.s[0].score, G.s[1].score, G.valley + 1, G.dist - G.v0, G.lit, G.thru, G.thru + G.missed, G.best_chain, G.kills, G.hurt[0], G.hurt[1], G.hurt[2], G.hurt[3], G.hurt[4], G.hurt[5], G.t);
}
static void g_frame(void) {
    G.t++;
    u16 pad[2];
    for (int n = 0; n < 2; n++) { u16 p = E.pad[n]; if (K.dive) p = (u16)((p & ~(P_UP | P_DOWN)) | ((p & P_UP) ? P_DOWN : 0) | ((p & P_DOWN) ? P_UP : 0)); pad[n] = piloted() ? pilot(n) : p; }
    if (G.state == ST_TITLE) {
        for (int n = 0; n < 2; n++) if (!E.demo && (E.hit[n] & P_B3)) { K.dive ^= 1; e_keep_save(&K, sizeof K); }
        for (int n = 0; n < 2; n++) if (!E.demo && (E.hit[n] & ((P_ANY & ~P_B3) | P_START))) { new_game(ST_PLAY, n); sfx(S_START); return; }
        if (E.demo) { new_game(ST_PLAY, 0); return; }
    } else if (G.state == ST_OVER) {
        if (!e_table_busy() && --G.over_t <= 0) { new_game(E.demo ? ST_PLAY : ST_TITLE, 0); return; }      // the clock waits while letters are chosen for the table
    } else for (int n = 0; n < 2; n++) if (!G.s[n].in && !piloted() && (E.hit[n] & (P_ANY | P_START))) { Ship *s = &G.s[n]; s->in = s->alive = 1; s->hull = 3; s->inv = 150; s->burn = 1; s->y = fm(G.dist) + 1.6f; s->x = mid(G.dist) + s->off; sfx(S_JOIN); }

    // how fast the valley comes
    float want = base_speed();
    if (G.state == ST_OVER) want *= 0.5f;
    else if (G.ph == PH_LIT) want *= 0.3f;
    else if (G.ph == PH_KEEP && G.kp.on) { want *= 0.8f; float room = (G.beacon - STAND - G.dist) * 0.04f; if (room < want) want = room > 0 ? room : 0; }
    else if (G.ph == PH_KEEP) want *= 2.2f;
    else if (G.s[0].burning || G.s[1].burning) want *= 1.6f;
    G.speed += (want - G.speed) * 0.06f; G.dist += G.speed;
    float aim = 0.12f * (float)e_clamp(G.valley, 0, 6); G.narrow += e_clampf(aim - G.narrow, -0.0004f, 0.0004f);

    for (int n = 0; n < 2; n++) fly(n, pad[n]);
    gates_step(); kites_step(); harrow_step(); stoops_step(); keeper_step(); bolts_step(); shots_step();

    if (G.ph == PH_FLY && G.dist >= G.beacon - (G.state == ST_PLAY ? KEEP_AT : 16.0f)) {
        if (G.state == ST_PLAY) { G.ph = PH_KEEP; keeper_make(); keeper_step(); say("THE KEEPER", C_RED, 130); hint(6, "SHOOT ITS BARS AWAY ONE BY ONE"); } else light(); }
    if (G.ph == PH_KEEP && !G.kp.on && G.dist >= G.beacon - 16) light();
    if (G.ph == PH_LIT && --G.litT <= 0) { G.ph = PH_FLY; G.beacon += VLEN; G.v0 += VLEN; if (G.state == ST_PLAY) G.valley++; G.nextGate = G.dist + 46; G.nextKite = 200; G.nextHarrow = G.dist + 260; }
    if (G.wordT > 0) G.wordT--; if (G.hintT > 0) G.hintT--;
    G.pulse += 1.5f;
    if (G.state == ST_PLAY && !G.s[0].alive && !G.s[1].alive) end_game();

    // the eye: behind the craft, leaning towards them
    float ax = 0, ay = 0; int na = 0; for (int n = 0; n < 2; n++) if (G.s[n].alive) { ax += G.s[n].x; ay += G.s[n].y; na++; }
    float m = mid(G.dist), f = fm(G.dist); if (na) { ax /= (float)na; ay /= (float)na; } else { ax = m; ay = f + 1.6f; }
    G.camx += (ax * 0.7f + m * 0.3f - G.camx) * 0.08f; G.camy += (f + 1.9f + (ay - f) * 0.45f - G.camy) * 0.08f;
    float gr = height(G.camx, G.dist - 3.5f) + 1.0f; if (G.camy < gr) G.camy = gr;
    for (int n = 0; n < 2; n++) if (G.s[n].alive && G.s[n].y > G.camy + 2.45f) { G.s[n].y = G.camy + 2.45f; if (G.s[n].vy > 0) G.s[n].vy = 0; }      // nobody leaves the top of the glass

    int burn = G.s[0].burning || G.s[1].burning;
    if (G.state == ST_PLAY) e_dac_back(burn ? 11 : 7, burn ? 150 : 46); else if (G.state == ST_TITLE) e_dac_back(0, 0);
    if (E.demo && G.state == ST_PLAY && G.t % 1800 == 0) e_note("at frame %d: valley %d, %.0f in, score %d %d, hull %d %d, chain %d", G.t, G.valley + 1, G.dist - G.v0, G.s[0].score, G.s[1].score, G.s[0].hull, G.s[1].hull, G.chain);
}

// ---- the picture
static void draw_land(void) {
    static EP P[ROWS + 1][COLS + 1];
    float camz = G.dist - 5; int jb = (int)floorf(camz / CELL), ib = (int)lroundf(G.camx / CELL), j0 = 1; u32 land = LAND[(K.lit + (G.human ? 0 : G.lit)) % 3];
    while ((float)(jb + j0) * CELL - camz < 1.0f) j0++;
    for (int j = j0; j <= ROWS; j++) { const float *h = row(jb + j); float z = (float)(jb + j) * CELL;
        for (int i = 0; i <= COLS; i++) { int c = ib + i - COLS / 2; e_proj((float)c * CELL, h[e_clamp(c + HC / 2, 0, HC - 1)], z, &P[j][i]); } }
    int flash = G.ph == PH_LIT && G.litT > 176;
    for (int j = j0 + 1; j <= ROWS; j++) {
        float a = 1.18f - (float)j / (float)ROWS; if (a > 1) a = 1; a = a * sqrtf(a) * 0.8f;
        int hot = flash || fabsf((float)(jb + j) * CELL - G.pulse) < 2.4f, gl = j <= glowrows; u32 col = hot ? C_AMBER : land; if (hot && a < 0.8f) a = 0.8f;
        for (int i = 0; i < COLS; i++) { e_line_p(&P[j][i], &P[j][i + 1], 2.5f, col, a, gl); e_line_p(&P[j][i], &P[j - 1][i], 2.5f, col, a, gl);
            e_tri_p(&P[j][i], &P[j][i + 1], &P[j - 1][i], 0); e_tri_p(&P[j][i + 1], &P[j - 1][i + 1], &P[j - 1][i], 0); }
        e_line_p(&P[j][COLS], &P[j - 1][COLS], 2.5f, col, a, gl);
    }
}
static void draw_gate(const Gate *g) {
    float y0 = g->y0, w = 2.3f, h = 2.7f, a = e_clampf((48 - (g->z - G.dist + 5)) / 14, 0, 1), z = g->z, x = g->x, v = w - 0.4f, u = h - 0.25f, lw = g->done == 1 ? 3.6f : 3.0f;
    u32 c = g->done == 2 ? C_RED : C_AMBER; a *= g->done == 1 ? 1.0f : 0.75f; if (a <= 0.01f) return;
    #define GL(x0, y0_, x1, y1) e_line3(x0, y0_, z, x1, y1, z, lw, c, a, 1)
    GL(x - w, y0, x - w, y0 + h); GL(x - w, y0 + h, x, y0 + h + 0.9f); GL(x, y0 + h + 0.9f, x + w, y0 + h); GL(x + w, y0 + h, x + w, y0);
    GL(x - v, y0, x - v, y0 + u); GL(x - v, y0 + u, x, y0 + u + 0.75f); GL(x, y0 + u + 0.75f, x + v, y0 + u); GL(x + v, y0 + u, x + v, y0);
    GL(x - w, y0 + h, x - v, y0 + u); GL(x + w, y0 + h, x + v, y0 + u); GL(x, y0 + h + 0.9f, x, y0 + u + 0.75f);
    if (g->raised) { GL(x - w, y0, x + w, y0); float gy = height(x, z); GL(x - w, y0, x - w, gy); GL(x + w, y0, x + w, gy); }       // a raised gate has a sill, and stands on two thin legs
    else { GL(x - w - 0.5f, y0, x - v + 0.5f, y0); GL(x + v - 0.5f, y0, x + w + 0.5f, y0); }
    #undef GL
}
static void draw_beacon(void) {
    float z = G.beacon, x = mid(z), y0 = fm(z), h = 9, dz = z - G.dist; int on = G.ph == PH_LIT; u32 c = C_AMBER;
    static const float sx[4] = { -1, 1, 1, -1 }, sz[4] = { -1, -1, 1, 1 }; const float r0 = 1.2f, r1 = 0.45f;
    e_line3(x, y0 + h + 1.3f, z, x, y0 + h + (on ? 90.0f : 46.0f + 6.0f * sinf((float)G.t * 0.3f)), z, on ? 5.0f : 3.0f, c, on ? 1.0f : 0.85f, 1);       // its light, seen from the far end of the valley
    if (dz > 130 || dz < -6) return;
    float a = e_clampf((130 - dz) / 40, 0, 1) * (on ? 1.0f : 0.85f), lw = on ? 3.6f : 2.8f;
    for (int i = 0; i < 4; i++) { int j = (i + 1) & 3;
        e_line3(x + sx[i] * r0, y0, z + sz[i] * r0, x + sx[i] * r1, y0 + h, z + sz[i] * r1, lw, c, a, 1);
        e_line3(x + sx[i] * r1, y0 + h, z + sz[i] * r1, x + sx[j] * r1, y0 + h, z + sz[j] * r1, lw, c, a, 1);
        e_line3(x + sx[i] * r0, y0, z + sz[i] * r0, x + sx[j] * r0, y0, z + sz[j] * r0, lw, c, a, 1);
        e_line3(x + sx[i] * r0, y0, z + sz[i] * r0, x + sx[j] * (r0 + r1) / 2, y0 + h / 2, z + sz[j] * (r0 + r1) / 2, lw, c, a, 1);
        e_line3(x + sx[i] * r1, y0 + h, z + sz[i] * r1, x, y0 + h + 1.3f, z, lw, c, a, 1); }
    if (on) for (int q = 0; q < 3; q++) {                                             // rings of light rise from it when it is lit
        float t = fmodf((float)(200 - G.litT) / 60.0f + (float)q / 3.0f, 1.0f), rr = 1 + t * 9, yy = y0 + 1 + t * 10;
        for (int i = 0; i < 12; i++) { float a0 = (float)i / 12 * PI2, a1 = (float)(i + 1) / 12 * PI2; e_line3(x + cosf(a0) * rr, yy, z + sinf(a0) * rr, x + cosf(a1) * rr, yy, z + sinf(a1) * rr, 2.8f, c, 0.7f * (1 - t), 1); } }
}
static void draw_keeper(void) {
    const Keeper *k = &G.kp; if (!k->on) return;
    for (int i = 0; i < k->n; i++) { if (k->hp[i] <= 0) continue; float ax, ay, bx, by; piece(k, i, &ax, &ay, &bx, &by);
        int aiming = k->aim == i && k->aim_t > 0 && ((k->aim_t >> 2) & 1); int shut = i >= k->n1 && outer_left() > 0; u32 c = k->hit[i] > 0 || aiming ? C_BONE : C_RED; float lw = k->hit[i] > 0 || aiming ? 4.2f : 3.2f, a = shut ? 0.45f : k->hp[i] > 1 ? 1.0f : 0.7f;
        e_line3(ax, ay, k->z, bx, by, k->z, lw, c, a, 1); e_line3(ax, ay, k->z, k->x + (ax - k->x) * 0.36f, k->y + (ay - k->y) * 0.36f, k->z, lw, c, a, 1);
        e_line3(k->x + (ax - k->x) * 0.8f, k->y + (ay - k->y) * 0.8f, k->z, k->x + (bx - k->x) * 0.8f, k->y + (by - k->y) * 0.8f, k->z, lw, c, a, 1); }
    for (int q = 0; q < 6; q++) { float a = (float)q * PI2 / 6 - k->ang * 2, c = a + PI2 / 6; e_line3(k->x + cosf(a), k->y + sinf(a), k->z, k->x + cosf(c), k->y + sinf(c), k->z, 3.0f, C_AMBER, 0.9f, 1); }      // its heart, which falls when the last bar goes
}
static void draw_harrow(void) {
    const Harrow *h = &G.h; if (!h->on) return;
    float m = mid(h->z), w = half(h->z) + 0.5f, wy = fm(h->z) + (h->low ? 2.3f : 2.6f), a = e_clampf((60 - (h->z - G.dist)) / 16, 0, 1);
    e_line3(m - w, wy, h->z, m + w, wy, h->z, 3.4f, C_RED, a, 1);
    for (int i = 0; i < 11; i++) { float x = m + w * ((float)i - 5) / 5.6f; e_line3(x, wy, h->z, x, h->low ? height(x, h->z) : wy + 3.4f, h->z, 2.6f, C_RED, a * 0.8f, 1); }
    for (int c = 0; c < 2; c++) { turn(&CARRIER, m + (c ? w : -w), wy, h->z, (float)G.t * 0.05f, (float)G.t * 0.03f, 1.3f, 0); shape(&CARRIER, h->hit[c] > 0 ? C_BONE : C_RED, a, 3.0f); }
}
static void draw_title_chain(void) {                              // the beacons this cabinet holds, as a row of small lights along the foot of the glass
    int n = K.lit > 48 ? 48 : K.lit;
    for (int i = 0; i < n; i++) { float x = 512 - (float)(n - 1) * 9 + (float)i * 18, y = 706 + 5 * sinf((float)i * 0.9f), fl = 0.75f + 0.25f * sinf((float)G.t * 0.07f + (float)i * 0.8f);
        e_line(x - 4, y, x, y - 13, 2, C_AMBER, 0.8f, 0); e_line(x + 4, y, x, y - 13, 2, C_AMBER, 0.8f, 0); e_line(x, y - 13, x, y - 34, 2.5f, C_AMBER, fl, 1); }
}
static void hud_ship(int n) {
    const Ship *s = &G.s[n]; char b[40]; float x = n ? SW - 22.0f : 22.0f, dir = n ? -1.0f : 1.0f; u32 c = SHIPC[n];
    if (!s->in) { if (G.state == ST_PLAY && !piloted() && (G.t / 40) % 2) { const char *w = "PRESS A BUTTON TO JOIN"; e_text(0, n ? SW - 22.0f - (float)e_text_w(0, w) : 22.0f, 20, c, 0.7f, 0, w); } return; }
    snprintf(b, sizeof b, "%d", s->score); e_text(1, n ? SW - 22.0f - (float)e_text_w(1, b) : 22.0f, 12, c, 1, 0, b);
    for (int i = 0; i < s->hull; i++) { float px = x + dir * (8 + (float)i * 22), py = 62; e_line(px - 7, py + 6, px, py - 7, 2, c, 0.9f, 0); e_line(px + 7, py + 6, px, py - 7, 2, c, 0.9f, 0); e_line(px - 7, py + 6, px + 7, py + 6, 2, c, 0.9f, 0); }
    e_line(x, 80, x + dir * 96, 80, 1.5f, c, 0.25f, 0); if (s->burn > 0.02f) e_line(x, 80, x + dir * 96 * s->burn, 80, 3, s->burning ? C_BONE : C_AMBER, 0.9f, s->burning);
}
static void g_draw(void) {
    float camz = G.dist - 5; e_cam(G.camx, G.camy, camz, FOCAL, HOR);
    for (int i = 0; i < 40; i++) { float sx = fmodf((float)i * 197.3f, 760.0f) - 380.0f, sy = 14.0f + fmodf((float)i * 61.7f, 200.0f);       // the stars, too far away to move
        e_line3(G.camx + sx, G.camy + sy, camz + 400, G.camx + sx + 1.6f, G.camy + sy, camz + 400, 2.2f, C_BONE, 0.3f + 0.25f * (float)(i % 3), 0); }
    draw_land(); draw_beacon();
    for (int i = 0; i < MAXG; i++) if (G.g[i].on) draw_gate(&G.g[i]);
    for (int i = 0; i < MAXG; i++) if (G.st[i].on) { const Stone *o = &G.st[i]; float y0 = height(o->x, o->z), a = e_clampf((44 - (o->z - camz)) / 12, 0, 1) * 0.8f, r = 0.45f;
        static const float bx[4] = { -1, 1, 1, -1 }, bz[4] = { -1, -1, 1, 1 };
        if (a > 0.01f) for (int q = 0; q < 4; q++) { e_line3(o->x + bx[q] * r, y0, o->z + bz[q] * r, o->x, y0 + 3.2f, o->z, 2.6f, LAND[1], a, 1); e_line3(o->x + bx[q] * r, y0, o->z + bz[q] * r, o->x + bx[(q + 1) & 3] * r, y0, o->z + bz[(q + 1) & 3] * r, 2.6f, LAND[1], a, 1); } }
    for (int i = 0; i < MAXK; i++) if (G.k[i].on) { const Kite *k = &G.k[i]; turn(&KITE, k->x, k->y, k->z, k->roll, 0, 1.6f, sinf((float)G.t * 0.2f) * 0.3f);
        shape(&KITE, k->hit > 0 ? C_BONE : C_RED, e_clampf((66 - (k->z - camz)) / 22, 0, 1), k->hit > 0 ? 4.0f : 3.2f); }
    draw_harrow(); draw_keeper();
    for (int n = 0; n < 2; n++) { const Stoop *p = &G.sp[n]; if (!p->st) continue; float z = G.dist + p->rz;
        turn(&STOOP, p->x, p->y, z, 0, 0, 1.2f, 0); shape(&STOOP, C_RED, 1, 3.2f);
        if (p->st == 1 && (G.t >> 2) & 1) { const Ship *s = &G.s[n]; float r = 0.7f + 2.6f * (float)p->t / 62.0f;                  // the mark it has put on a craft, closing as it drops
            e_line3(s->x - r, s->y, G.dist, s->x, s->y + r, G.dist, 2.4f, C_RED, 0.9f, 1); e_line3(s->x, s->y + r, G.dist, s->x + r, s->y, G.dist, 2.4f, C_RED, 0.9f, 1);
            e_line3(s->x + r, s->y, G.dist, s->x, s->y - r, G.dist, 2.4f, C_RED, 0.9f, 1); e_line3(s->x, s->y - r, G.dist, s->x - r, s->y, G.dist, 2.4f, C_RED, 0.9f, 1); } }
    for (int i = 0; i < MAXBOLT; i++) if (G.bo[i].on) { const Bolt *b = &G.bo[i]; float z = G.dist + b->rz, r = b->spar ? 0.55f : 0.4f, a = (float)G.t * 0.3f, c = cosf(a) * r, s = sinf(a) * r;
        e_line3(b->x - c, b->y - s, z, b->x + c, b->y + s, z, 3.4f, b->spar ? C_BONE : C_RED, 1, 1); e_line3(b->x + s, b->y - c, z, b->x - s, b->y + c, z, 3.4f, b->spar ? C_BONE : C_RED, 1, 1);
        e_line3(b->x, b->y, z, b->x - b->vx * 3, b->y - b->vy * 3, z - b->vrz * 3, 2.4f, C_RED, 0.7f, 1); }
    for (int n = 0; n < 2; n++) { const Ship *s = &G.s[n]; if (!s->alive || (s->inv > 0 && (G.t >> 2) & 1)) continue;
        turn(&CRAFT, s->x, s->y, G.dist, e_clampf(-s->vx * 5.5f, -0.9f, 0.9f), e_clampf(s->vy * 3, -0.5f, 0.5f), 0.8f, 0); shape(&CRAFT, SHIPC[n], 1, 3.4f);
        e_line3(s->x, s->y + 0.04f, G.dist - 0.4f, s->x, s->y + 0.04f, G.dist - 0.8f - e_frand() * (s->burning ? 1.6f : 0.5f), 3.6f, s->burning ? C_BONE : C_AMBER, 0.9f, 1); }
    for (int i = 0; i < MAXSH; i++) if (G.sh[i].on) { const Shot *s = &G.sh[i]; e_line3(s->x, s->y, s->z, s->x, s->y, s->z + 1.8f, 3.4f, C_BONE, 1, 1); }
    for (int i = 0; i < MAXB; i++) if (G.b[i].on) { const Bit *b = &G.b[i]; float a = (float)b->life / (float)b->life0; a = a > 0.5f ? 0.9f : a * 1.8f;
        e_line3(b->x - b->hx, b->y - b->hy, b->z - b->hz, b->x + b->hx, b->y + b->hy, b->z + b->hz, 2.8f, b->col, a, 1); }

    // the words on the glass
    char b[80];
    if (G.state == ST_TITLE) {
        e_text_mid(2, 512, 150, C_BONE, 1, 1, "WIREFELL");
        if (K.lit) snprintf(b, sizeof b, "%d BEACON%s LIT ON THESE FELLS", K.lit, K.lit == 1 ? "" : "S"); else snprintf(b, sizeof b, "NO BEACON IS LIT YET");
        e_text_mid(1, 512, 268, C_AMBER, 0.9f, 0, b);
        if ((G.t / 40) % 2) e_text_mid(1, 512, 560, C_BONE, 0.9f, 0, "PRESS A BUTTON TO FLY");
        e_text_mid(0, 512, 610, C_BONE, 0.6f, 0, "BUTTON 1 FIRES   BUTTON 2 BURNS");
        e_text_mid(0, 512, 636, C_BONE, 0.6f, 0, K.dive ? "STICK UP DIVES   BUTTON 3 CHANGES IT" : "STICK UP CLIMBS   BUTTON 3 CHANGES IT");
        e_table_draw(0, 512, 326, C_BONE, 1.0f);
        draw_title_chain();
    } else {
        hud_ship(0); hud_ship(1);
        if (G.chain > 0) { snprintf(b, sizeof b, "CHAIN %d", G.chain); e_text_mid(1, 512, 12, C_AMBER, 1, 0, b); }
        if (G.state == ST_PLAY) { if (G.kp.on) snprintf(b, sizeof b, "KEEPER %d", keeper_left()); else if (G.ph == PH_LIT) snprintf(b, sizeof b, "BEACONS LIT %d", G.lit); else snprintf(b, sizeof b, "TO THE BEACON %d", (int)(G.beacon - G.dist > 0 ? G.beacon - G.dist : 0));
            e_text_mid(0, 512, SH - 34, G.kp.on ? C_RED : C_BONE, 0.8f, 0, b); }
        if (G.hintT > 0) e_text_mid(0, 512, SH - 70, C_BONE, e_clampf((float)G.hintT / 30, 0, 1), 0, G.hint);
        if (G.state == ST_OVER && !e_table_busy()) { e_text_mid(2, 512, 250, C_BONE, 1, 1, "FLIGHT OVER");
            if (G.lit) snprintf(b, sizeof b, "YOU LIT %d BEACON%s", G.lit, G.lit == 1 ? "" : "S"); else snprintf(b, sizeof b, "THE BEACON STAYS DARK"); e_text_mid(1, 512, 340, C_AMBER, 0.9f, 0, b);
            if (K.lit) { snprintf(b, sizeof b, "%d NOW LIT ON THESE FELLS", K.lit); e_text_mid(0, 512, 392, C_BONE, 0.7f, 0, b); } }
    }
    if (G.wordT > 0 && G.state != ST_OVER) e_text_mid(2, 512, 96, G.wordc, e_clampf((float)G.wordT / 40, 0, 1), 1, G.word);
}
static void g_setup(void) {
    const char *e;
    E.glow_near = 0.6f; E.glow_wide = 1.3f; E.back = 0x01030a; E.trail = 0.86f; E.solid = 0; E.music = 0; e_snd_game = e_dac_mix; e_dac_back(0, 0);
    skill = (e = getenv("WF_SKILL")) ? e_clamp(atoi(e), 0, 2) : 1; autoplay = (e = getenv("WF_PLAY")) ? e_clamp(atoi(e), 0, 2) : 0;
    if ((e = getenv("WF_GLOW"))) glowrows = atoi(e); if ((e = getenv("WF_BARE"))) E.bare_glow = atoi(e);
    god = (e = getenv("WF_GOD")) ? atoi(e) : 0; start_valley = (e = getenv("WF_VALLEY")) ? e_clamp(atoi(e) - 1, 0, 40) : 0; start_at = (e = getenv("WF_AT")) ? (float)atof(e) : 0;
    if (!e_keep_load(&K, sizeof K) || K.magic != 0x57463031u || K.lit < 0 || K.best < 0) { memset(&K, 0, sizeof K); K.magic = 0x57463031u; }
    e_table_seed(K.best);
    new_game(ST_TITLE, 0);
}
const EngGame eng_game = { .name = "Wirefell", .ext = "fell", .init = g_setup, .frame = g_frame, .draw = g_draw, .depth = 1 };
