// Emberdeep (working title): a dungeon the size of a town, two heroes made of light, and a horde that moves like
// water. The kind of play of the 1985 dungeon arcade games (nests that pour out creatures, health that runs down,
// two players side by side), drawn in light and scaled to what the cabinet's graphics chip can carry. Original work:
// no names, heroes, creatures, levels, words or look from any other game.
//
// One game is one generated dungeon of 256 x 256 squares (192 screens), cut into nine districts walked in order.
// Put out every nest in a district and the way on opens. Your light is your life: it burns down in the dark, a bite
// takes a piece, fuel feeds it, and ground you have won back stays lit and safe to rest on.
// Stick runs. Button 1 fires the way you face, and while it is held your aim stays put so you can back away.
// Button 2 is the flare. All tuning here is a first guess.
#include "eng.h"
#include "sounds.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define GW 256
#define GH 256
#define NC (GW * GH)
#define CELL 48
#define ND 9                    // districts, three by three, walked like a snake
#define BLK 85                  // squares along a district's side
#define MAXROOM 140
#define MAXNEST 220
#define MAXM 2200               // creatures alive at once (the cap in play is lower: G.cap)
#define MAXSHOT 120
#define MAXP 3600
#define MAXITEM 500
#define MAXSEG 16000
#define REACH 60                // how many steps from a hero the horde can smell
#define AWAKE 30                // a nest this many steps from a hero pours
#define NONE 0xFFFF

#define C_BONE 0xE9E4D6
#define C_P1 0xB890FF
#define C_P2 0x5DFFC4
#define C_AMBER 0xFFB45E
#define C_RED 0xFF5D6C
#define C_COLD 0x4A9AD8
#define C_BLUE 0x6FC3FF
#define C_GOLD 0xFFE27A
#define C_WICK 0xC8FF5A

enum { ST_TITLE, ST_PLAY, ST_OVER };
enum { M_MOTH, M_HUSK, M_WICK };
enum { I_FUEL = 1, I_GOLD, I_FLARE };
enum { K_LANCE, K_FAN, K_MAUL, K_ARC, NKIND };
static const struct { const char *name; float speed, life; int cd, snd; } KIND[NKIND] = {
    { "LANCE", 5.4f, 0.90f, 5, S_LANCE }, { "FAN", 4.8f, 1.00f, 7, S_FAN }, { "MAUL", 4.1f, 1.35f, 11, S_MAUL }, { "ARC", 4.7f, 0.95f, 9, S_ARC } };

typedef struct { int x, y, w, h, cx, cy, d; } Room;
typedef struct { float x, y; int hp, hp0, t, dead, d, kind; } Nest;
typedef struct { float x, y, ox, oy, sp; u8 kind, col, carry, dead; s16 hp; u16 lost; } Mon;
typedef struct { float x, y, vx, vy; int life, who, pierce, chain; } Shot;
typedef struct { float x, y, vx, vy; int life; u32 rgb; } Part;
typedef struct { float x, y; int kind; } Item;
typedef struct { float x, y, fx, fy, life; int kind, in, alive, cd, inv, lives, flares, score, t_out; } Hero;
typedef struct { u16 a0, a1, at, cell; } Seg;        // a wall face: from a0 to a1 along, at row or column `at`; cell is the floor square it faces
typedef struct { int cell[3], open; float x0, y0, x1, y1; } Gate;
typedef struct { float x, y, r; int who; } Flare;

static struct {
    int state, t, over_t, seed, depth, cur, best, cap, horde, near, kill_t, snuff_t, snuff_on, win_t, banner_t, pick[2], demo_game;
    float cam_x, cam_y, zoom, snuff_x, snuff_y;
    char banner[40], banner2[48];
    Hero h[2];
    Room room[MAXROOM]; int nroom;
    Nest nest[MAXNEST]; int nnest, left[ND];
    Mon m[MAXM]; int nm, most;
    Shot shot[MAXSHOT]; Part p[MAXP]; int np;
    Item item[MAXITEM]; int nitem;
    Gate gate[ND];
    Flare flare[6];
    struct { float x0, y0, x1, y1; int t; } bolt[24];
} G;
static int clumsy;
static u8 cell[NC], lit[NC], mark[NC];              // 0 wall, 1 floor, 2 a shut gate; ground won back; scratch for one flood
static u16 hf[NC], nf[NC], hq[NC], fq[NC];          // steps to the nearest hero; steps to the nearest nest of the district in hand; their queues
static int hq_n;
static Seg hseg[MAXSEG], vseg[MAXSEG]; static int hstart[GH + 2], vstart[GW + 2];
static s16 bucket[4096], bnext[MAXM]; static u8 crowd[4096], crowd_next[4096];      // and how many stood in each last frame, so a crowd spreads                // creatures by the square they stand in, for shots to find them

// ---- the dungeon's own shuffle, so a number brings the same dungeon back
static u32 rs;
static u32 rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static int ri(int a, int b) { return a + (int)(rnd() % (u32)(b - a + 1)); }
static float rf(void) { return (float)(rnd() & 0xffffff) / 16777216.0f; }
static inline int solid(float x, float y) { int cx = (int)x / CELL, cy = (int)y / CELL; return x < 0 || y < 0 || cx >= GW || cy >= GH || cell[cy * GW + cx] != 1; }
static inline int cell_of(float x, float y) { return ((int)y / CELL) * GW + (int)x / CELL; }
static int district_of(int cx, int cy) { static const u8 order[9] = { 0, 1, 2, 5, 4, 3, 6, 7, 8 }; int bx = cx / BLK, by = cy / BLK; return order[(by > 2 ? 2 : by) * 3 + (bx > 2 ? 2 : bx)]; }

static void sfx(int ev) { e_dac(SOUND[ev].seq, SOUND[ev].n, SOUND[ev].rank, 256, SOUND[ev].loud); }
static void banner(const char *a, const char *b, int t) { snprintf(G.banner, sizeof G.banner, "%s", a); snprintf(G.banner2, sizeof G.banner2, "%s", b); G.banner_t = t; }
static void spray(float x, float y, int n, float v, u32 rgb, int life) {
    for (int i = 0; i < n && G.np < MAXP; i++) { float a = e_frand() * 6.2832f, s = (0.25f + e_frand()) * v; Part *p = &G.p[G.np++]; p->x = x; p->y = y; p->vx = cosf(a) * s; p->vy = sinf(a) * s; p->life = life / 2 + (int)(e_rnd() % (u32)(life / 2 + 1)); p->rgb = rgb; }
}

// ---- building a dungeon
static void hall(const Room *a, const Room *b) {    // a passage three squares wide with one corner
    int x = a->cx, y = a->cy;
    while (x != b->cx) { for (int j = -1; j <= 1; j++) cell[(y + j) * GW + x] = 1; x += b->cx > x ? 1 : -1; }
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) cell[(y + j) * GW + x + i] = 1;
    while (y != b->cy) { for (int i = -1; i <= 1; i++) cell[y * GW + x + i] = 1; y += b->cy > y ? 1 : -1; }
}
static void build_faces(void) {                      // every edge between wall and floor, in runs of four squares at most, sorted by row and by column
    int n = 0;
    for (int y = 0; y <= GH; y++) { hstart[y] = n; int run = -1;
        for (int x = 0; x <= GW; x++) { int a = x < GW && y < GH && cell[y * GW + x], b = x < GW && y > 0 && cell[(y - 1) * GW + x], e = (a != 0) != (b != 0);
            if (e && run < 0) run = x;
            if (run >= 0 && (!e || x - run == 4)) { if (n < MAXSEG) { int mx = (run + x - 1) / 2; hseg[n++] = (Seg){ (u16)run, (u16)x, (u16)y, (u16)((cell[(y < GH ? y : GH - 1) * GW + mx] ? y : y - 1) * GW + mx) }; } run = e ? x : -1; } } }
    hstart[GH + 1] = n; n = 0;
    for (int x = 0; x <= GW; x++) { vstart[x] = n; int run = -1;
        for (int y = 0; y <= GH; y++) { int a = y < GH && x < GW && cell[y * GW + x], b = y < GH && x > 0 && cell[y * GW + x - 1], e = (a != 0) != (b != 0);
            if (e && run < 0) run = y;
            if (run >= 0 && (!e || y - run == 4)) { if (n < MAXSEG) { int my = (run + y - 1) / 2; vseg[n++] = (Seg){ (u16)run, (u16)y, (u16)x, (u16)(my * GW + (cell[my * GW + (x < GW ? x : GW - 1)] ? x : x - 1)) }; } run = e ? y : -1; } } }
    vstart[GW + 1] = n;
}
static void nest_field(void) {                       // steps from every square to the nearest nest still alight in the district in hand
    memset(nf, 0xFF, sizeof nf); int qh = 0, qt = 0;
    for (int i = 0; i < G.nnest; i++) if (!G.nest[i].dead && G.nest[i].d == G.cur) { int c = cell_of(G.nest[i].x, G.nest[i].y); if (nf[c] == NONE) { nf[c] = 0; fq[qt++] = (u16)c; } }
    while (qh < qt) { int c = fq[qh++], d = nf[c] + 1, x = c % GW;
        if (x > 0 && cell[c - 1] == 1 && nf[c - 1] == NONE) { nf[c - 1] = (u16)d; fq[qt++] = (u16)(c - 1); }
        if (x < GW - 1 && cell[c + 1] == 1 && nf[c + 1] == NONE) { nf[c + 1] = (u16)d; fq[qt++] = (u16)(c + 1); }
        if (c >= GW && cell[c - GW] == 1 && nf[c - GW] == NONE) { nf[c - GW] = (u16)d; fq[qt++] = (u16)(c - GW); }
        if (c < NC - GW && cell[c + GW] == 1 && nf[c + GW] == NONE) { nf[c + GW] = (u16)d; fq[qt++] = (u16)(c + GW); } }
}
static void hero_field(void) {                       // steps from the squares near the heroes to the nearest hero; only what the last flood touched is wiped
    for (int i = 0; i < hq_n; i++) hf[hq[i]] = NONE;
    int qh = 0, qt = 0;
    for (int k = 0; k < 2; k++) if (G.h[k].alive) { int c = cell_of(G.h[k].x, G.h[k].y); if (hf[c] == NONE) { hf[c] = 0; hq[qt++] = (u16)c; } }
    while (qh < qt) { int c = hq[qh++], d = hf[c] + 1, x = c % GW; if (d > REACH) break;
        if (x > 0 && cell[c - 1] == 1 && hf[c - 1] == NONE) { hf[c - 1] = (u16)d; hq[qt++] = (u16)(c - 1); }
        if (x < GW - 1 && cell[c + 1] == 1 && hf[c + 1] == NONE) { hf[c + 1] = (u16)d; hq[qt++] = (u16)(c + 1); }
        if (c >= GW && cell[c - GW] == 1 && hf[c - GW] == NONE) { hf[c - GW] = (u16)d; hq[qt++] = (u16)(c - GW); }
        if (c < NC - GW && cell[c + GW] == 1 && hf[c + GW] == NONE) { hf[c + GW] = (u16)d; hq[qt++] = (u16)(c + GW); } }
    hq_n = qt;
}
static void build(int seed) {
    rs = (u32)seed * 2654435761u + 12345u; if (!rs) rs = 1; for (int i = 0; i < 8; i++) rnd();
    memset(cell, 0, sizeof cell); memset(lit, 0, sizeof lit); memset(hf, 0xFF, sizeof hf); hq_n = 0;
    G.nroom = G.nnest = G.nm = G.np = G.nitem = 0; memset(G.shot, 0, sizeof G.shot); memset(G.flare, 0, sizeof G.flare); memset(G.left, 0, sizeof G.left); memset(G.gate, 0, sizeof G.gate);
    int first[ND + 1];
    for (int d = 0; d < ND; d++) {                   // rooms that do not touch, a district at a time
        static const u8 bx[9] = { 0, 1, 2, 2, 1, 0, 0, 1, 2 }, by[9] = { 0, 0, 0, 1, 1, 1, 2, 2, 2 }; first[d] = G.nroom;
        int x0 = bx[d] * BLK + 3, y0 = by[d] * BLK + 3, want = 10 + (d > 4);
        for (int tries = 0; tries < 400 && G.nroom - first[d] < want; tries++) { int w = ri(8, 15), h = ri(7, 12), x = x0 + ri(0, BLK - 7 - w), y = y0 + ri(0, BLK - 7 - h), ok = 1;
            for (int i = first[d]; i < G.nroom && ok; i++) { const Room *r = &G.room[i]; if (x < r->x + r->w + 3 && x + w + 3 > r->x && y < r->y + r->h + 3 && y + h + 3 > r->y) ok = 0; }
            if (ok) G.room[G.nroom++] = (Room){ x, y, w, h, x + w / 2, y + h / 2, d }; }
    }
    first[ND] = G.nroom;
    for (int i = 0; i < G.nroom; i++) { const Room *r = &G.room[i]; for (int y = r->y; y < r->y + r->h; y++) memset(cell + y * GW + r->x, 1, (size_t)r->w); }
    for (int d = 0; d < ND; d++) {                   // join each room to the nearest one already joined, then add two ways round
        int n = first[d + 1] - first[d]; u8 in[MAXROOM] = { 0 }; in[0] = 1;
        for (int k = 1; k < n; k++) { int best = 1 << 30, bi = 0, bj = 0;
            for (int i = 0; i < n; i++) if (!in[i]) for (int j = 0; j < n; j++) if (in[j]) { int dd = abs(G.room[first[d] + i].cx - G.room[first[d] + j].cx) + abs(G.room[first[d] + i].cy - G.room[first[d] + j].cy); if (dd < best) { best = dd; bi = i; bj = j; } }
            hall(&G.room[first[d] + bi], &G.room[first[d] + bj]); in[bi] = 1; }
        for (int k = 0; k < 2; k++) { int a = ri(0, n - 1), b = ri(0, n - 1); if (a != b) hall(&G.room[first[d] + a], &G.room[first[d] + b]); }
    }
    for (int d = 0; d + 1 < ND; d++) {               // one way from each district to the next, shut by a gate where it crosses
        int best = 1 << 30, ba = 0, bb = 0;
        for (int i = first[d]; i < first[d + 1]; i++) for (int j = first[d + 1]; j < first[d + 2]; j++) { int dd = abs(G.room[i].cx - G.room[j].cx) + abs(G.room[i].cy - G.room[j].cy); if (dd < best) { best = dd; ba = i; bb = j; } }
        const Room *a = &G.room[ba], *b = &G.room[bb]; hall(a, b); Gate *g = &G.gate[d];
        if (a->cx / BLK != b->cx / BLK) { int gx = (a->cx < b->cx ? b->cx / BLK : a->cx / BLK) * BLK; for (int j = 0; j < 3; j++) g->cell[j] = (a->cy - 1 + j) * GW + gx; g->x0 = g->x1 = (gx + 0.5f) * CELL; g->y0 = (a->cy - 1) * CELL; g->y1 = (a->cy + 2) * CELL; }
        else { int gy = (a->cy < b->cy ? b->cy / BLK : a->cy / BLK) * BLK; for (int j = 0; j < 3; j++) g->cell[j] = gy * GW + b->cx - 1 + j; g->y0 = g->y1 = (gy + 0.5f) * CELL; g->x0 = (b->cx - 1) * CELL; g->x1 = (b->cx + 2) * CELL; }
    }
    build_faces();                                   // faces are found with the gates open, so nothing is redrawn when one opens
    for (int d = 0; d + 1 < ND; d++) for (int j = 0; j < 3; j++) cell[G.gate[d].cell[j]] = 2;
    for (int i = 1; i < G.nroom; i++) { const Room *r = &G.room[i];                 // nests, fuel and treasure; the first room is the way in and is left empty
        int n = r->w * r->h > 120 ? 2 : 1;
        for (int k = 0; k < n && G.nnest < MAXNEST; k++) { Nest *q = &G.nest[G.nnest++]; q->x = (r->x + 1.5f + rf() * (r->w - 3)) * CELL; q->y = (r->y + 1.5f + rf() * (r->h - 3)) * CELL; q->hp = q->hp0 = 30 + 8 * r->d + 20 * G.depth; q->t = ri(0, 30); q->dead = 0; q->d = r->d; q->kind = (int)(rnd() % 3); G.left[r->d]++; }
        if (rnd() % 2 && G.nitem < MAXITEM) G.item[G.nitem++] = (Item){ (r->x + 1 + rf() * (r->w - 2)) * CELL, (r->y + 1 + rf() * (r->h - 2)) * CELL, I_FUEL };
        if (rnd() % 3 == 0) { int c = ri(3, 6); for (int k = 0; k < c && G.nitem < MAXITEM; k++) G.item[G.nitem++] = (Item){ (r->x + 1 + rf() * (r->w - 2)) * CELL, (r->y + 1 + rf() * (r->h - 2)) * CELL, I_GOLD }; }
        if (i == first[r->d] + 3 && G.nitem < MAXITEM) G.item[G.nitem++] = (Item){ r->cx * CELL + 24.0f, r->cy * CELL + 24.0f, I_FLARE };
    }
    G.cur = 0; G.snuff_on = 0; G.snuff_t = 1800; nest_field();
}
static void light_from(float x, float y, int reach) {      // ground within reach of a nest that has been put out is won back
    memset(mark, 0, sizeof mark); int qh = 0, qt = 0, c0 = cell_of(x, y); mark[c0] = 1; fq[qt++] = (u16)c0;
    while (qh < qt) { int c = fq[qh++], x2 = c % GW; lit[c] = 1; if (mark[c] > reach) continue;
        if (x2 > 0 && cell[c - 1] == 1 && !mark[c - 1]) { mark[c - 1] = mark[c] + 1; fq[qt++] = (u16)(c - 1); }
        if (x2 < GW - 1 && cell[c + 1] == 1 && !mark[c + 1]) { mark[c + 1] = mark[c] + 1; fq[qt++] = (u16)(c + 1); }
        if (c >= GW && cell[c - GW] == 1 && !mark[c - GW]) { mark[c - GW] = mark[c] + 1; fq[qt++] = (u16)(c - GW); }
        if (c < NC - GW && cell[c + GW] == 1 && !mark[c + GW]) { mark[c + GW] = mark[c] + 1; fq[qt++] = (u16)(c + GW); } }
}

// ---- starting
static void place_hero(int k, int kind, int fresh) {
    Hero *h = &G.h[k]; const Room *r = &G.room[0]; Hero *o = &G.h[1 - k];
    if (fresh) { h->lives = 3; h->flares = 3; h->score = 0; }
    h->kind = kind; h->in = h->alive = 1; h->life = KIND[kind].life; h->cd = 0; h->inv = 120; h->fx = 1; h->fy = 0;
    if (o->alive && fresh && G.state == ST_PLAY && G.t > 10) { h->x = o->x; h->y = o->y; } else { h->x = (r->cx - 1.0f + 2.0f * k) * CELL + 24; h->y = r->cy * CELL + 24.0f; }
}
static struct { u32 magic; int best; } K;                         // what the cabinet keeps between visits: the best score (a small file beside the game file, eng.h e_keep_save)
static void new_game(int state, int seed) {
    G.state = state; G.t = 0; G.depth = 0; G.seed = seed; G.win_t = 0; G.banner_t = 0; G.near = 0; memset(G.h, 0, sizeof G.h);
    build(seed);
    if (state == ST_TITLE) { place_hero(0, K_LANCE, 1); place_hero(1, K_FAN, 1); }
    G.cam_x = G.room[0].cx * CELL; G.cam_y = G.room[0].cy * CELL; G.zoom = 1.0f;
}
static void g_init(void) {
    E.back = 0x02060A; E.glow_near = 0.8f; E.glow_wide = 1.5f; E.music = 0; e_snd_game = e_dac_mix;
    if (!e_keep_load(&K, sizeof K) || K.magic != 0x45443031u || K.best < 0) { memset(&K, 0, sizeof K); K.magic = 0x45443031u; }
    G.best = K.best; e_table_seed(K.best);
    const char *e = getenv("ED_CAP"); G.cap = e ? e_clamp(atoi(e), 50, MAXM - 50) : 1400;
    G.pick[0] = K_FAN; G.pick[1] = K_LANCE;      // the fan forgives a poor aim, so it is the light a newcomer is handed
    clumsy = getenv("ED_CLUMSY") != 0;
    if ((e = getenv("ED_HORDE"))) { G.horde = e_clamp(atoi(e), 0, MAXM - 50); if (G.cap < G.horde) G.cap = G.horde; }
    e = getenv("ED_SEED"); new_game(ST_TITLE, e ? atoi(e) : 427);
    if ((e = getenv("ED_PLAY"))) { int seed = G.seed; const char *k = getenv("ED_KINDS"); new_game(ST_PLAY, seed); place_hero(0, k ? (k[0] - '0') % NKIND : K_LANCE, 1); if (atoi(e) != 2) place_hero(1, k && k[1] ? (k[1] - '0') % NKIND : K_FAN, 1); }      // for tests: a game in play with the computer at the sticks (E_DEMO=1), 2 for one hero
}

// ---- creatures
static void kill_mon(Mon *m, int who) {
    if (m->dead) return; m->dead = 1;
    static const u32 col[3] = { C_RED, C_AMBER, C_BLUE };
    spray(m->x, m->y, m->kind == M_HUSK ? 14 : 4, m->kind == M_HUSK ? 4.0f : 2.6f, m->kind == M_WICK ? C_WICK : col[m->col], 22);
    if (m->kind == M_WICK && m->carry && G.nitem < MAXITEM) G.item[G.nitem++] = (Item){ m->x, m->y, I_FUEL };
    if (who >= 0) G.h[who].score += m->kind == M_HUSK ? 50 : m->kind == M_WICK ? 100 : 10;
    if (m->kind == M_HUSK) sfx(S_HUSK); else if (G.t - G.kill_t > 3) { G.kill_t = G.t; sfx(S_KILL); }
}
static void spawn_mon(const Nest *n) {
    if (G.nm >= G.cap) return; Mon *m = &G.m[G.nm++]; unsigned r = e_rnd();      // (the count in play is held lower still: play_cap)
    m->x = n->x + (float)(r & 15) - 8; m->y = n->y + (float)((r >> 4) & 15) - 8; m->ox = (float)((r >> 8) & 63) - 32; m->oy = (float)((r >> 14) & 63) - 32;
    m->kind = M_MOTH; m->hp = 1; m->col = (u8)n->kind; m->carry = 0; m->dead = 0; m->lost = 0; m->sp = 1.7f + 0.1f * n->d + 0.25f * G.depth + (float)((r >> 20) & 15) * 0.05f;
    if (n->d >= 2 && (r >> 24) % 14 == 0) { m->kind = M_HUSK; m->hp = 6; m->sp *= 0.5f; }
    else if (n->d >= 1 && (r >> 24) % 30 == 1) { m->kind = M_WICK; m->hp = 2; m->sp *= 1.25f; }
}
static void move_mon(Mon *m) {
    int cx = (int)m->x / CELL, cy = (int)m->y / CELL, c = cy * GW + cx; unsigned f = hf[c];
    if (f == NONE) { if (++m->lost > 90) m->dead = 1; return; }      // left far behind, a creature loses the scent and fades
    m->lost = 0; float tx, ty;
    if (m->kind == M_WICK && m->carry) {             // a wick with stolen light runs for the dark
        int best = f, dx = 0, dy = 0;
        if (cell[c - 1] == 1 && hf[c - 1] != NONE && hf[c - 1] > best) { best = hf[c - 1]; dx = -1; dy = 0; }
        if (cell[c + 1] == 1 && hf[c + 1] != NONE && hf[c + 1] > best) { best = hf[c + 1]; dx = 1; dy = 0; }
        if (cell[c - GW] == 1 && hf[c - GW] != NONE && hf[c - GW] > best) { best = hf[c - GW]; dx = 0; dy = -1; }
        if (cell[c + GW] == 1 && hf[c + GW] != NONE && hf[c + GW] > best) { best = hf[c + GW]; dx = 0; dy = 1; }
        if (!dx && !dy) { m->dead = 1; return; }     // got away with it
        tx = (cx + dx + 0.5f) * CELL; ty = (cy + dy + 0.5f) * CELL;
    } else if (f <= 1) {                             // close: straight at the nearest hero
        const Hero *h = &G.h[0]; if (!G.h[0].alive || (G.h[1].alive && fabsf(G.h[1].x - m->x) + fabsf(G.h[1].y - m->y) < fabsf(G.h[0].x - m->x) + fabsf(G.h[0].y - m->y))) h = &G.h[1];
        tx = h->x; ty = h->y;
    } else {                                         // downhill towards the heroes by the slope of the ground, so each keeps its own lane and the horde fills the passage
        float l = hf[c - 1] == NONE ? f + 0.3f : hf[c - 1], r = hf[c + 1] == NONE ? f + 0.3f : hf[c + 1], u = hf[c - GW] == NONE ? f + 0.3f : hf[c - GW], d = hf[c + GW] == NONE ? f + 0.3f : hf[c + GW];
        float gx = l - r, gy = u - d;
        if (gx == 0 && gy == 0) { gx = m->ox; gy = m->oy; }
        float push = 0.35f + 0.22f * (float)crowd[(cy & 63) * 64 + (cx & 63)];      // the thicker the crowd in its square, the harder each pushes its own way
        tx = m->x + gx * 40 + m->ox * push; ty = m->y + gy * 40 + m->oy * push;
    }
    float ax = tx - m->x, ay = ty - m->y, l = sqrtf(ax * ax + ay * ay); if (l < 1) return;
    float vx = ax / l * m->sp, vy = ay / l * m->sp;
    if (!solid(m->x + vx, m->y)) m->x += vx; if (!solid(m->x, m->y + vy)) m->y += vy;
}
static void hurt(Hero *h, float by) { if (h->inv) return; h->life -= by; }
static void light_out(Hero *h) {
    spray(h->x, h->y, 160, 7.0f, h == &G.h[0] ? C_P1 : C_P2, 50); sfx(S_OUT);
    for (int i = 0; i < 6; i++) if (G.flare[i].r <= 0) { G.flare[i] = (Flare){ h->x, h->y, 12, (int)(h - G.h) }; break; }
    if (--h->lives < 0) { h->alive = 0; h->in = G.state == ST_TITLE; e_note("player %d is out, score %d", (int)(h - G.h) + 1, h->score);
        if (!G.h[0].alive && !G.h[1].alive) { if (G.state == ST_PLAY) { G.state = ST_OVER; G.over_t = 420; int s = G.h[0].score > G.h[1].score ? G.h[0].score : G.h[1].score; if (s > G.best) G.best = s; if (!E.demo && G.best > K.best) { K.best = G.best; e_keep_save(&K, sizeof K); } banner("THE LIGHT IS OUT", "", 420); e_note("game over, district %d, depth %d", G.cur + 1, G.depth + 1); } else new_game(ST_TITLE, G.seed + 1); }
        return; }
    h->life = KIND[h->kind].life; h->inv = 150;
}
static void nest_out(Nest *n, int who) {
    n->dead = 1; G.left[n->d]--; spray(n->x, n->y, 120, 8.0f, C_AMBER, 46); sfx(S_NEST_OUT); light_from(n->x, n->y, 22);
    for (int i = 0; i < 6; i++) if (G.flare[i].r <= 0) { G.flare[i] = (Flare){ n->x, n->y, 12, -1 }; break; }
    if (who >= 0) G.h[who].score += 500;
    for (int k = 0; k < 2; k++) if (G.h[k].alive) G.h[k].life = fminf(KIND[G.h[k].kind].life, G.h[k].life + 0.3f);
    if (G.nitem < MAXITEM && e_rnd() % 2 == 0) G.item[G.nitem++] = (Item){ n->x, n->y, I_FUEL };
    if (G.left[n->d] == 0) {                         // the whole district is won
        for (int c = 0; c < NC; c++) if (cell[c] == 1 && district_of(c % GW, c / GW) == n->d) lit[c] = 1;
        for (int k = 0; k < 2; k++) if (G.h[k].alive) { G.h[k].score += 2000 * (n->d + 1); if (G.h[k].flares < 5) G.h[k].flares++; }
        char a[40]; snprintf(a, sizeof a, "DISTRICT %d IS LIT", n->d + 1); e_note("district %d lit, scores %d %d, most creatures %d", n->d + 1, G.h[0].score, G.h[1].score, G.most);
        if (n->d + 1 < ND) { Gate *g = &G.gate[n->d]; g->open = 1; for (int j = 0; j < 3; j++) cell[g->cell[j]] = 1; G.cur = n->d + 1; banner(a, "THE WAY ON IS OPEN", 240); sfx(S_GATE); }
        else { banner("THE DEEP IS LIT", "DEEPER NOW", 360); G.win_t = 360; sfx(S_GATE); }
    }
    nest_field();
}

// ---- heroes
static int clear_line(float x0, float y0, float x1, float y1) { int n = (int)(hypotf(x1 - x0, y1 - y0) / 8) + 1; for (int i = 1; i < n; i++) if (solid(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n)) return 0; return 1; }
static void fire(Hero *h, int who) {
    static const int life[NKIND] = { 26, 20, 9, 22 }; static const float speed[NKIND] = { 22, 16, 16, 15 };
    int n = h->kind == K_FAN ? 3 : h->kind == K_MAUL ? 6 : 1; h->cd = KIND[h->kind].cd; sfx(KIND[h->kind].snd);
    for (int k = 0; k < n; k++) for (int i = 0; i < MAXSHOT; i++) if (G.shot[i].life <= 0) { Shot *s = &G.shot[i];
        float a = h->kind == K_FAN ? (k - 1) * 0.17f : h->kind == K_MAUL ? (e_frand() - 0.5f) * 0.6f : 0, v = speed[h->kind] * (h->kind == K_MAUL ? 0.8f + 0.4f * e_frand() : 1), c = cosf(a), sn = sinf(a);
        s->x = h->x + h->fx * 14; s->y = h->y + h->fy * 14; s->vx = (h->fx * c - h->fy * sn) * v; s->vy = (h->fy * c + h->fx * sn) * v; s->life = life[h->kind]; s->who = who; s->pierce = h->kind == K_LANCE ? 4 : h->kind == K_MAUL ? 2 : 1; s->chain = h->kind == K_ARC ? 4 : 0; break; }
}
static void try_move(Hero *h, float vx, float vy) {
    const float r = 11; float nx = h->x + vx, ny = h->y + vy;
    if (!solid(nx - r, h->y - r) && !solid(nx + r, h->y - r) && !solid(nx - r, h->y + r) && !solid(nx + r, h->y + r)) h->x = nx;
    if (!solid(h->x - r, ny - r) && !solid(h->x + r, ny - r) && !solid(h->x - r, ny + r) && !solid(h->x + r, ny + r)) h->y = ny;
}
// The computer at a stick: it follows the scent of the nearest nest, shoots what is nearest, and lights a flare when
// its light is low. It aims freely where a person has eight ways, so it is a better shot than a person.
static void pilot(Hero *h, float *mx, float *my, int *shoot, int *flare) {
    const Mon *near = 0; float nd = 260.0f * 260.0f;
    for (int i = 0; i < G.nm; i++) { const Mon *m = &G.m[i]; float d = (m->x - h->x) * (m->x - h->x) + (m->y - h->y) * (m->y - h->y); if (d < nd && clear_line(h->x, h->y, m->x, m->y)) { nd = d; near = m; } }
    const Nest *g = 0; float gd = 300;
    for (int i = 0; i < G.nnest; i++) { const Nest *n = &G.nest[i]; if (n->dead) continue; float d = hypotf(n->x - h->x, n->y - h->y); if (d < gd && clear_line(h->x, h->y, n->x, n->y)) { gd = d; g = n; } }
    int c = cell_of(h->x, h->y), cx = c % GW, cy = c / GW, dx = 0, dy = 0; unsigned best = nf[c];
    if (nf[c - 1] < best) { best = nf[c - 1]; dx = -1; dy = 0; } if (nf[c + 1] < best) { best = nf[c + 1]; dx = 1; dy = 0; }
    if (nf[c - GW] < best) { best = nf[c - GW]; dx = 0; dy = -1; } if (nf[c + GW] < best) { best = nf[c + GW]; dx = 0; dy = 1; }
    float tx = (cx + dx + 0.5f) * CELL - h->x, ty = (cy + dy + 0.5f) * CELL - h->y, l = hypotf(tx, ty);
    *mx = *my = 0; if (l > 1 && !(g && gd < 150)) { *mx = tx / l; *my = ty / l; }
    if (near && nd < 70.0f * 70.0f && h->life < 0.5f * KIND[h->kind].life) { *mx = -*mx; *my = -*my; }      // hurt and crowded: back away, still firing
    const float *ax = 0, *ay = 0; if (g && (!near || G.t % 3)) { ax = &g->x; ay = &g->y; } else if (near) { ax = &near->x; ay = &near->y; }
    *shoot = 0; if (ax) { float fx = *ax - h->x, fy = *ay - h->y, fl = hypotf(fx, fy); if (fl > 1) { h->fx = fx / fl; h->fy = fy / fl; *shoot = 1; } }
    else if (*mx || *my) { h->fx = *mx; h->fy = *my; }
    *flare = h->life < 0.3f * KIND[h->kind].life && G.near > 12;
    if (clumsy) {                                    // ED_CLUMSY: as a person at the stick, eight ways to aim, lining up on a nest before firing
        static float lx[2], ly[2]; static int stall[2]; int k = (int)(h - G.h);
        if (fabsf(h->x - lx[k]) + fabsf(h->y - ly[k]) < 1.0f) stall[k]++; else if (stall[k] > 0) stall[k]--; lx[k] = h->x; ly[k] = h->y;
        if (g && !(near && nd < 110.0f * 110.0f)) { float dx = g->x - h->x, dy = g->y - h->y, l = hypotf(dx, dy);
            if (stall[k] > 40 && l > 50) { *mx = dx / l; *my = dy / l; }      // blocked while lining up: walk at it
            else if (fabsf(dx) < fabsf(dy)) { *mx = fabsf(dx) > 14 ? (dx > 0 ? 1.0f : -1.0f) : 0; *my = 0; }
            else { *my = fabsf(dy) > 14 ? (dy > 0 ? 1.0f : -1.0f) : 0; *mx = 0; }
            float a = roundf(atan2f(dy, dx) / 0.7854f) * 0.7854f; h->fx = cosf(a); h->fy = sinf(a); *shoot = fabsf(h->fx * dy - h->fy * dx) < 26; }
        else { float a = roundf(atan2f(h->fy, h->fx) / 0.7854f) * 0.7854f; h->fx = cosf(a); h->fy = sinf(a); }
        if (G.t % 90 < 20) *shoot = 0; }             // and a slow thumb
}
static void hero_frame(int k) {
    Hero *h = &G.h[k]; if (!h->alive) return;
    float mx = 0, my = 0; int shoot = 0, flare = 0, human = G.state == ST_PLAY && !E.demo;
    if (human) { u16 pad = E.pad[k];
        mx = (float)(!!(pad & P_RIGHT) - !!(pad & P_LEFT)); my = (float)(!!(pad & P_DOWN) - !!(pad & P_UP)); if (mx && my) { mx *= 0.7071f; my *= 0.7071f; }
        shoot = !!(pad & P_B1); flare = !!(E.hit[k] & P_B2);
        if ((mx || my) && (!shoot || (E.hit[k] & P_B1))) { float l = hypotf(mx, my); h->fx = mx / l; h->fy = my / l; }      // the aim follows the stick, and stays put while the button is held
    } else pilot(h, &mx, &my, &shoot, &flare);
    float sp = KIND[h->kind].speed; try_move(h, mx * sp, my * sp);
    const Hero *o = &G.h[1 - k]; if (o->alive && (fabsf(h->x - o->x) > 2500 || fabsf(h->y - o->y) > 1800)) try_move(h, -mx * sp, -my * sp);      // the two may not part further than the widest view
    if (h->cd > 0) h->cd--; if (shoot && !h->cd) fire(h, k);
    if (flare && h->flares > 0) { for (int i = 0; i < 6; i++) if (G.flare[i].r <= 0) { G.flare[i] = (Flare){ h->x, h->y, 12, k }; h->flares--; sfx(S_FLARE); break; } }
    if (h->inv > 0) h->inv--;
    if (!lit[cell_of(h->x, h->y)]) h->life -= 1.0f / (60 * 180);      // a light burns down in the dark, and holds on ground won back
    for (int i = G.nitem - 1; i >= 0; i--) { Item *it = &G.item[i]; if (fabsf(it->x - h->x) < 26 && fabsf(it->y - h->y) < 26) {
        if (it->kind == I_FUEL) { if (h->life > KIND[h->kind].life - 0.05f) continue; h->life = fminf(KIND[h->kind].life, h->life + 0.4f); sfx(S_FUEL); spray(it->x, it->y, 24, 4, C_AMBER, 30); }
        else if (it->kind == I_GOLD) { h->score += 250; sfx(S_TREASURE); spray(it->x, it->y, 10, 3, C_GOLD, 24); }
        else { if (h->flares >= 5) continue; h->flares++; sfx(S_FUEL); spray(it->x, it->y, 30, 5, C_BONE, 30); }
        *it = G.item[--G.nitem]; } }
    if (h->life <= 0) light_out(h);
}

static void g_frame(void) {
    G.t++;
    if (G.banner_t > 0) G.banner_t--;
    if (G.state == ST_TITLE) {
        for (int k = 0; k < 2; k++) { if (E.hit[k] & P_LEFT) G.pick[k] = (G.pick[k] + NKIND - 1) % NKIND; if (E.hit[k] & P_RIGHT) G.pick[k] = (G.pick[k] + 1) % NKIND; }
        for (int k = 0; k < 2; k++) if (E.hit[k] & (P_ANY | P_START)) { new_game(ST_PLAY, (int)(E.tick % 9000) + 1); place_hero(k, G.pick[k], 1); G.h[1 - k].in = 0; sfx(S_START); banner("DISTRICT 1", "PUT OUT EVERY NEST", 200); e_note("new game, deep number %d, player %d as %s", G.seed, k + 1, KIND[G.pick[k]].name); return; }
    } else if (G.state == ST_OVER) { if (e_table_busy()) return;                          // letters for the table are asked for as the game-over screen ends
        if (G.over_t > -1 && (--G.over_t <= 0 || (G.over_t < 300 && ((E.hit[0] | E.hit[1]) & (P_ANY | P_START))))) { G.over_t = -1; G.banner_t = 0;
            if (!E.demo && e_table_take(G.h[0].score > G.h[1].score ? G.h[0].score : G.h[1].score, G.h[1].score > G.h[0].score)) return; }
        if (G.over_t == -1) { new_game(ST_TITLE, G.seed + 1); return; } }
    else for (int k = 0; k < 2; k++) if (!G.h[k].alive && !G.h[k].in && !E.demo && (E.hit[k] & (P_B1 | P_START))) { place_hero(k, G.pick[k], 1); sfx(S_START); }      // the second player may join at any time
    if (G.win_t > 0 && --G.win_t == 0) { G.depth++; int s0 = G.h[0].score, s1 = G.h[1].score; Hero keep[2] = { G.h[0], G.h[1] }; build(++G.seed); for (int k = 0; k < 2; k++) if (keep[k].alive) { G.h[k] = keep[k]; place_hero(k, keep[k].kind, 0); G.h[k].lives = keep[k].lives; G.h[k].flares = keep[k].flares; } G.h[0].score = s0; G.h[1].score = s1; banner("A DEEPER DARK", "DISTRICT 1", 240); }

    if (G.t % 6 == 1) hero_field();
    hero_frame(0); hero_frame(1);

    int two = G.h[0].alive + G.h[1].alive > 1, play_cap = G.horde ? G.cap : (60 + 25 * G.cur + 40 * G.depth) * (two ? 3 : 2) / 2;      // how many may be alive: 60 in the first district alone, 260 in the last
    for (int i = 0; i < G.nnest; i++) { Nest *n = &G.nest[i]; if (n->dead) continue;       // nests within reach pour
        unsigned f = hf[cell_of(n->x, n->y)]; if (f < AWAKE && G.t > 240 && --n->t <= 0) { n->t = e_clamp(26 - 2 * n->d - 6 * G.depth, 8, 26) * (two ? 2 : 3) / 3; if (G.nm < play_cap) spawn_mon(n); }      // few and slow in the first district, a tide by the last; one hero alone faces fewer
        if (G.horde && f < REACH) for (int k = 0; k < 4 && G.nm < G.horde; k++) spawn_mon(n); }      // ED_HORDE: keep that many alive, for the timing test
    memset(bucket, 0xFF, sizeof bucket); int near = 0;
    for (int i = 0; i < G.nm; i++) { Mon *m = &G.m[i]; move_mon(m); if (m->dead) continue;
        int cx = (int)m->x / CELL, cy = (int)m->y / CELL, b = (cy & 63) * 64 + (cx & 63); bnext[i] = bucket[b]; bucket[b] = (s16)i; if (crowd_next[b] < 20) crowd_next[b]++; if (hf[cy * GW + cx] < 14) near++;
        for (int k = 0; k < 2; k++) { Hero *h = &G.h[k]; if (!h->alive || fabsf(h->x - m->x) > 24 || fabsf(h->y - m->y) > 24) continue;
            if (m->kind == M_MOTH) { if (!h->inv) { hurt(h, 0.04f); if (G.t % 4 == 0) sfx(S_BITE); } kill_mon(m, -1); }
            else if (m->kind == M_HUSK) { hurt(h, 0.004f); if (G.t % 20 == 0 && !h->inv) sfx(S_BITE); }
            else if (!m->carry && !h->inv) { hurt(h, 0.12f); m->carry = 1; sfx(S_WICK); }
            break; } }
    G.near = near; if (G.nm > G.most) G.most = G.nm; memcpy(crowd, crowd_next, sizeof crowd); memset(crowd_next, 0, sizeof crowd_next);

    for (int i = 0; i < MAXSHOT; i++) { Shot *s = &G.shot[i]; if (s->life <= 0) continue;
        s->x += s->vx; s->y += s->vy; if (--s->life <= 0) continue;
        if (solid(s->x, s->y)) { s->life = 0; spray(s->x - s->vx, s->y - s->vy, 2, 2, s->who ? C_P2 : C_P1, 12); continue; }
        int cx = (int)s->x / CELL, cy = (int)s->y / CELL;
        for (int by = cy - 1; by <= cy + 1 && s->life > 0; by++) for (int bx = cx - 1; bx <= cx + 1 && s->life > 0; bx++) for (int j = bucket[(by & 63) * 64 + (bx & 63)]; j >= 0 && s->life > 0; j = bnext[j]) { Mon *m = &G.m[j];
            float r = m->kind == M_HUSK ? 26 : 19; if (m->dead || fabsf(m->x - s->x) > r || fabsf(m->y - s->y) > r) continue;
            if (--m->hp <= 0) kill_mon(m, s->who); else spray(s->x, s->y, 3, 2, C_BONE, 10);
            if (s->chain) {                          // the arc jumps on to what stands near
                float fx = m->x, fy = m->y; int left = s->chain; s->chain = 0;
                for (int cy2 = cy - 2; cy2 <= cy + 2 && left; cy2++) for (int cx2 = cx - 2; cx2 <= cx + 2 && left; cx2++) for (int q = bucket[(cy2 & 63) * 64 + (cx2 & 63)]; q >= 0 && left; q = bnext[q]) { Mon *o = &G.m[q];
                    if (o->dead || fabsf(o->x - fx) > 110 || fabsf(o->y - fy) > 110) continue;
                    for (int b = 0; b < 24; b++) if (G.bolt[b].t <= 0) { G.bolt[b].x0 = fx; G.bolt[b].y0 = fy; G.bolt[b].x1 = o->x; G.bolt[b].y1 = o->y; G.bolt[b].t = 5; break; }
                    fx = o->x; fy = o->y; left--; if (--o->hp <= 0) kill_mon(o, s->who); }
            }
            if (--s->pierce <= 0) s->life = 0; }
        if (s->life <= 0) continue;
        for (int j = 0; j < G.nnest; j++) { Nest *n = &G.nest[j]; if (n->dead || fabsf(n->x - s->x) > 30 || fabsf(n->y - s->y) > 30) continue;
            s->life = 0; spray(s->x, s->y, 3, 3, C_RED, 14); if (--n->hp <= 0) nest_out(n, s->who); else if (G.t % 3 == 0) sfx(S_NESTHIT); break; } }

    for (int i = 0; i < 6; i++) { Flare *f = &G.flare[i]; if (f->r <= 0) continue; f->r += 22;       // a flare, or a nest going out, clears what its ring passes
        for (int j = 0; j < G.nm; j++) { Mon *m = &G.m[j]; if (!m->dead && (m->x - f->x) * (m->x - f->x) + (m->y - f->y) * (m->y - f->y) < f->r * f->r) { if (m->kind == M_HUSK && f->who < 0) continue; kill_mon(m, f->who); } }
        if (G.snuff_on && f->who >= 0 && hypotf(G.snuff_x - f->x, G.snuff_y - f->y) < f->r) { G.snuff_on = 0; G.snuff_t = 2400; spray(G.snuff_x, G.snuff_y, 80, 6, C_BLUE, 40); }
        if (f->r > (f->who < 0 ? 300 : 470)) f->r = 0; }
    int w = 0; for (int i = 0; i < G.nm; i++) if (!G.m[i].dead) { if (w != i) G.m[w] = G.m[i]; w++; } G.nm = w;
    w = 0; for (int i = 0; i < G.np; i++) { Part *p = &G.p[i]; p->x += p->vx; p->y += p->vy; p->vx *= 0.92f; p->vy *= 0.92f; if (--p->life > 0) G.p[w++] = *p; } G.np = w;
    for (int b = 0; b < 24; b++) if (G.bolt[b].t > 0) G.bolt[b].t--;

    // The Snuff: from the fourth district on, a patch of dark that drifts through walls to the brightest light. Only a flare stops it.
    const Hero *bright = G.h[0].alive && (!G.h[1].alive || G.h[0].life >= G.h[1].life) ? &G.h[0] : G.h[1].alive ? &G.h[1] : 0;
    if (!G.snuff_on && bright && (G.cur >= 3 || G.depth) && --G.snuff_t <= 0) { float a = e_frand() * 6.2832f; G.snuff_on = 1; G.snuff_x = bright->x + cosf(a) * 1100; G.snuff_y = bright->y + sinf(a) * 1100; }
    if (G.snuff_on && bright) { float dx = bright->x - G.snuff_x, dy = bright->y - G.snuff_y, l = hypotf(dx, dy); if (l > 1) { G.snuff_x += dx / l * 1.5f; G.snuff_y += dy / l * 1.5f; }
        for (int k = 0; k < 2; k++) if (G.h[k].alive && hypotf(G.h[k].x - G.snuff_x, G.h[k].y - G.snuff_y) < 85) hurt(&G.h[k], 0.004f);
        if (l < 520 && G.t % 120 == 0) sfx(S_SNUFF); }

    e_dac_back(5 + G.near / 24, G.state == ST_OVER ? 0 : e_clamp(G.near * 2, 0, 210));      // the horde is heard before it is seen: a rumble that grows with what is near

    // The camera: between the heroes, pulling back until both are in the picture, and a little when the horde is thick.
    float tx = G.cam_x, ty = G.cam_y, tz = 1; int n = G.h[0].alive + G.h[1].alive;
    if (n == 2) { tx = (G.h[0].x + G.h[1].x) / 2; ty = (G.h[0].y + G.h[1].y) / 2; tz = fminf(SW / (fabsf(G.h[0].x - G.h[1].x) + 620), SH / (fabsf(G.h[0].y - G.h[1].y) + 470)); }
    else if (n == 1) { const Hero *h = G.h[0].alive ? &G.h[0] : &G.h[1]; tx = h->x + h->fx * 50; ty = h->y + h->fy * 50; }
    tz = e_clampf(fminf(tz, 1.0f - 0.25f * e_clampf(G.near / 120.0f, 0, 1)), 0.4f, 1.0f);
    G.cam_x += (tx - G.cam_x) * 0.08f; G.cam_y += (ty - G.cam_y) * 0.08f; G.zoom += (tz - G.zoom) * 0.03f;
    if (G.t % 600 == 0) e_note("%d creatures alive (most %d), %d near, district %d, lights %.2f %.2f, lives %d %d, zoom %.2f", G.nm, G.most, G.near, G.cur + 1, G.h[0].life, G.h[1].life, G.h[0].lives, G.h[1].lives, G.zoom);
}

// ---- drawing
static void g_draw(void) {
    const float z = G.zoom, ox = SW / 2 - G.cam_x * z, oy = SH / 2 - G.cam_y * z;
#define X(wx) ((wx) * z + ox)
#define Y(wy) ((wy) * z + oy)
    int x0 = e_clamp((int)(-ox / z) / CELL - 1, 0, GW), x1 = e_clamp((int)((SW - ox) / z) / CELL + 2, 0, GW), y0 = e_clamp((int)(-oy / z) / CELL - 1, 0, GH), y1 = e_clamp((int)((SH - oy) / z) / CELL + 2, 0, GH);
    float lw = 1.0f + 1.6f * z;
    for (int y = y0; y <= y1; y++) for (int i = hstart[y]; i < hstart[y + 1]; i++) { const Seg *s = &hseg[i]; if (s->a1 < x0 || s->a0 > x1) continue;      // walls: cold where the dark holds, warm where the ground is won
        int w = lit[s->cell]; e_line(X(s->a0 * CELL), Y(y * CELL), X(s->a1 * CELL), Y(y * CELL), lw, w ? C_AMBER : C_COLD, w ? 0.6f : 0.75f, 1); }
    for (int x = x0; x <= x1; x++) for (int i = vstart[x]; i < vstart[x + 1]; i++) { const Seg *s = &vseg[i]; if (s->a1 < y0 || s->a0 > y1) continue;
        int w = lit[s->cell]; e_line(X(x * CELL), Y(s->a0 * CELL), X(x * CELL), Y(s->a1 * CELL), lw, w ? C_AMBER : C_COLD, w ? 0.6f : 0.75f, 1); }
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) if (lit[y * GW + x]) e_spark(X((x + 0.5f) * CELL), Y((y + 0.5f) * CELL), 1.5f + 2 * z, C_AMBER, 0.2f);      // won ground: a warm mote a square
    for (int d = 0; d + 1 < ND; d++) { const Gate *g = &G.gate[d]; if (g->open) continue; float p = 0.6f + 0.3f * sinf(G.t * 0.1f); e_line(X(g->x0), Y(g->y0), X(g->x1), Y(g->y1), 3 + 4 * z, C_RED, p, 1); }
    for (int i = 0; i < G.nitem; i++) { const Item *it = &G.item[i]; float sx = X(it->x), sy = Y(it->y); if (sx < -20 || sx > SW + 20 || sy < -20 || sy > SH + 20) continue;
        if (it->kind == I_FUEL) { e_glow(sx, sy, 50 * z, C_AMBER, 0.7f); e_spark(sx, sy, 5 + 6 * z, C_AMBER, 1); e_spark(sx, sy, 2 + 3 * z, C_BONE, 1); }
        else if (it->kind == I_GOLD) e_spark(sx, sy, 3 + 3 * z, C_GOLD, 0.6f + 0.4f * sinf(G.t * 0.2f + it->x));
        else { e_glow(sx, sy, 60 * z, C_BONE, 0.7f); for (int k = 0; k < 4; k++) { float a = G.t * 0.05f + k * 1.5708f; e_line(sx, sy, sx + cosf(a) * 12 * z, sy + sinf(a) * 12 * z, 2, C_BONE, 0.9f, 0); } } }
    for (int i = 0; i < G.nnest; i++) { const Nest *n = &G.nest[i]; float sx = X(n->x), sy = Y(n->y); if (sx < -100 || sx > SW + 100 || sy < -100 || sy > SH + 100) continue;
        if (n->dead) { e_glow(sx, sy, 150 * z, C_AMBER, 0.55f); e_spark(sx, sy, 4 + 7 * z, C_BONE, 0.9f); continue; }
        float p = 0.75f + 0.25f * sinf(G.t * 0.17f + n->x); e_glow(sx, sy, 130 * z * p, C_RED, 0.9f); e_spark(sx, sy, 6 + 12 * z, C_RED, 0.9f); e_spark(sx, sy, 3 + 5 * z, C_BONE, 1);
        int seg = 1 + 15 * n->hp / n->hp0; for (int k = 0; k < seg; k++) { float a0 = k * 0.3927f - 1.5708f, a1 = a0 + 0.3f, r = 26 * z + 4; e_line(sx + cosf(a0) * r, sy + sinf(a0) * r, sx + cosf(a1) * r, sy + sinf(a1) * r, 1.5f + z, C_RED, 0.9f, 0); } }
    static const u32 mcol[3] = { C_RED, C_AMBER, C_BLUE };
    for (int i = 0; i < G.nm; i++) { const Mon *m = &G.m[i]; float sx = X(m->x), sy = Y(m->y); if (sx < -12 || sx > SW + 12 || sy < -12 || sy > SH + 12) continue;
        if (m->kind == M_MOTH) { float flap = (9 + 5 * sinf(G.t * 0.45f + i)) * z;      // a body, a pale heart and two wings that beat
            e_glow(sx, sy, 56 * z + 6, mcol[m->col], 0.45f); e_spark(sx, sy, 15 * z + 4, mcol[m->col], 0.9f); e_spark(sx, sy, 6 * z + 2, C_BONE, 0.9f); e_spark(sx - flap, sy - 3 * z, 9 * z + 2, mcol[m->col], 0.7f); e_spark(sx + flap, sy - 3 * z, 9 * z + 2, mcol[m->col], 0.7f); }
        else if (m->kind == M_HUSK) { e_glow(sx, sy, 90 * z, C_BONE, 0.5f); e_spark(sx, sy, 8 + 32 * z, 0x9AA8B0, 0.9f); e_spark(sx, sy, 4 + 12 * z, mcol[m->col], 1); }
        else { e_glow(sx, sy, 56 * z, C_WICK, 0.6f); e_spark(sx, sy, 4 + 14 * z, C_WICK, 1); if (m->carry) e_spark(sx, sy - 12 * z, 4 + 7 * z, C_BONE, 1); } }
    for (int i = 0; i < MAXSHOT; i++) { const Shot *s = &G.shot[i]; if (s->life > 0) e_line(X(s->x), Y(s->y), X(s->x - s->vx * 1.3f), Y(s->y - s->vy * 1.3f), 1.5f + 2 * z, s->who ? C_P2 : C_P1, 1, 1); }
    for (int b = 0; b < 24; b++) if (G.bolt[b].t > 0) e_line(X(G.bolt[b].x0), Y(G.bolt[b].y0), X(G.bolt[b].x1), Y(G.bolt[b].y1), 1 + 2 * z, C_BONE, G.bolt[b].t / 5.0f, 1);
    for (int i = 0; i < G.np; i++) { const Part *p = &G.p[i]; float sx = X(p->x), sy = Y(p->y); if (sx < 0 || sx > SW || sy < 0 || sy > SH) continue; e_spark(sx, sy, 1.5f + 2 * z, p->rgb, p->life > 12 ? 1 : p->life / 12.0f); }
    for (int i = 0; i < 6; i++) { const Flare *f = &G.flare[i]; if (f->r <= 0) continue; float a = 1 - f->r / 480; int n = 48; for (int k = 0; k < n; k++) { float a0 = k * 6.2832f / n, a1 = (k + 1) * 6.2832f / n; e_line(X(f->x + cosf(a0) * f->r), Y(f->y + sinf(a0) * f->r), X(f->x + cosf(a1) * f->r), Y(f->y + sinf(a1) * f->r), 3, f->who < 0 ? C_AMBER : C_BONE, a, 1); } }
    if (G.snuff_on) { float sx = X(G.snuff_x), sy = Y(G.snuff_y); if (sx > -150 && sx < SW + 150 && sy > -150 && sy < SH + 150) for (int k = 0; k < 28; k++) { float a = k * 0.2244f + G.t * 0.02f, r = (85 - (float)((G.t * 2 + k * 23) % 60)) * z; e_spark(sx + cosf(a) * r, sy + sinf(a) * r, 2 + 2 * z, 0xA8C8FF, 0.7f); } }
    for (int k = 0; k < 2; k++) { const Hero *h = &G.h[k]; if (!h->alive) continue; u32 col = k ? C_P2 : C_P1; float sx = X(h->x), sy = Y(h->y), part = h->life / KIND[h->kind].life;
        if (h->inv && (G.t & 4)) continue;
        e_glow(sx, sy, e_clampf((70 + 150 * h->life) * z, 30, 200), col, 0.4f); e_glow(sx, sy, 40 * z + 8, C_BONE, 0.3f);      // the size of your light is the life you have left
        e_spark(sx, sy, 12 + 16 * z, col, 1); e_spark(sx, sy, 6 + 9 * z, C_BONE, 1); e_line(sx + h->fx * 9 * z, sy + h->fy * 9 * z, sx + h->fx * (22 * z + 4), sy + h->fy * (22 * z + 4), 2 + 2 * z, col, 1, 0);
        int seg = (int)(part * 16 + 0.99f); for (int j = 0; j < seg; j++) { float a0 = j * 0.3927f - 1.5708f, a1 = a0 + 0.3f, r = 22 * z + 6; e_line(sx + cosf(a0) * r, sy + sinf(a0) * r, sx + cosf(a1) * r, sy + sinf(a1) * r, 1.5f + z, part < 0.3f && (G.t & 8) ? C_RED : col, 0.95f, 0); }
        unsigned f = nf[cell_of(h->x, h->y)]; if (f != NONE && f > 12 && G.state != ST_OVER) {      // far from any nest: a mark at the hero's side shows the way to the nearest
            int c = cell_of(h->x, h->y); for (int s = 0; s < 6; s++) { int b = c; if (nf[c - 1] < nf[b]) b = c - 1; if (nf[c + 1] < nf[b]) b = c + 1; if (nf[c - GW] < nf[b]) b = c - GW; if (nf[c + GW] < nf[b]) b = c + GW; c = b; }
            float dx = (c % GW + 0.5f) * CELL - h->x, dy = (c / GW + 0.5f) * CELL - h->y, l = hypotf(dx, dy); if (l > 1) { dx /= l; dy /= l; float r = 44 * z + 12, px = sx + dx * r, py = sy + dy * r;
                e_line(px, py, px - (dx + dy * 0.7f) * 9, py - (dy - dx * 0.7f) * 9, 2, C_AMBER, 0.9f, 0); e_line(px, py, px - (dx - dy * 0.7f) * 9, py - (dy + dx * 0.7f) * 9, 2, C_AMBER, 0.9f, 0); } } }
#undef X
#undef Y
    // The whole deep in a corner: every room to its shape, warm when won, with the nests still alight and the two heroes.
    const float mx = SW - 176, my = SH - 176, ms = 160.0f / GW;
        for (int i = 0; i < G.nroom; i++) { const Room *r = &G.room[i]; int w = lit[r->cy * GW + r->cx]; e_line(mx + r->x * ms, my + (r->y + r->h * 0.5f) * ms, mx + (r->x + r->w) * ms, my + (r->y + r->h * 0.5f) * ms, r->h * ms, w ? C_AMBER : C_COLD, w ? 0.6f : r->d == G.cur ? 0.5f : 0.22f, 0); }
    for (int i = 0; i < G.nnest; i++) if (!G.nest[i].dead && G.nest[i].d == G.cur) e_spark(mx + G.nest[i].x / CELL * ms, my + G.nest[i].y / CELL * ms, 3, C_RED, 0.9f);
    for (int k = 0; k < 2; k++) if (G.h[k].alive) e_spark(mx + G.h[k].x / CELL * ms, my + G.h[k].y / CELL * ms, 5, k ? C_P2 : C_P1, (G.t & 16) ? 1 : 0.6f);

    char b[64];
    if (G.state != ST_TITLE) {
        for (int k = 0; k < 2; k++) { const Hero *h = &G.h[k]; u32 col = k ? C_P2 : C_P1; float x = k ? SW - 250 : 24;
            if (!h->in) { if (!E.demo && G.state == ST_PLAY) e_text(0, x, 20, col, 0.5f + 0.3f * sinf(G.t * 0.1f), 0, k ? "PLAYER TWO  FIRE TO JOIN" : "PLAYER ONE  FIRE TO JOIN"); continue; }
            snprintf(b, sizeof b, "%s  %d", KIND[h->kind].name, h->score); e_text(0, x, 20, col, 0.95f, 0, b);
            for (int j = 0; j < h->lives; j++) e_spark(x + 8 + j * 16, 60, 8, col, 0.9f);
            for (int j = 0; j < h->flares; j++) e_line(x + 80 + j * 14, 54, x + 80 + j * 14, 66, 3, C_BONE, 0.9f, 0); }
        snprintf(b, sizeof b, "DISTRICT %d OF %d   NESTS %d", G.cur + 1, ND, G.left[G.cur]); e_text(0, 24, SH - 44, C_BONE, 0.7f, 0, b);
    } else {
        e_text_mid(2, 512, 90, C_AMBER, 0.95f, 1, "EMBERDEEP");
        e_text_mid(0, 512, 222, C_BONE, 0.8f, 0, "PUT OUT EVERY NEST.  YOUR LIGHT IS YOUR LIFE.");
        for (int k = 0; k < 2; k++) { snprintf(b, sizeof b, "%s   %s", k ? "PLAYER TWO" : "PLAYER ONE", KIND[G.pick[k]].name); e_text_mid(1, k ? 768 : 256, 470, k ? C_P2 : C_P1, 0.95f, 0, b); }
        e_text_mid(0, 512, 540, C_BONE, 0.6f + 0.3f * sinf(G.t * 0.08f), 0, "STICK LEFT OR RIGHT CHOOSES.  ANY BUTTON STARTS.");
        e_text_mid(0, 512, 590, C_BONE, 0.7f, 0, "STICK RUNS   BUTTON 1 FIRES, HOLD TO KEEP YOUR AIM   BUTTON 2 FLARE");
        if (G.best) { snprintf(b, sizeof b, "BEST %d", G.best); e_text_mid(0, 512, 640, C_GOLD, 0.8f, 0, b); }
        e_table_draw(0, 512, 290, C_GOLD, 0.8f);
    }
    if (G.banner_t > 0) { float a = G.banner_t > 30 ? 1 : G.banner_t / 30.0f; e_text_mid(2, 512, 250, C_AMBER, a, 1, G.banner); if (G.banner2[0]) e_text_mid(1, 512, 340, C_BONE, a * 0.9f, 0, G.banner2); }
    if (G.state == ST_OVER) { snprintf(b, sizeof b, "DEEP NUMBER %d   DISTRICT %d", G.seed, G.cur + 1); e_text_mid(0, 512, 420, C_BONE, 0.8f, 0, b); }
}

const EngGame eng_game = { "Emberdeep", "deep", g_init, g_frame, g_draw };
