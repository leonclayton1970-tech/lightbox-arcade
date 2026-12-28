// Skein (working title): a first-person flight in lines of light.
// The sight stays where it is put (a spring that pulled it back to the middle was tried and taken out). You look out of a craft that flies itself along the back of
// a great creature of the upper air, held down by wire snares. The stick moves a sight, button 1 cuts where the
// sight is, button 2 steadies the craft. Cut every knot on a wire and the wire comes away; when the last wire goes
// the creature tears free. Reelers throw burrs that can be shot down or leaned away from, hooks come out to meet
// the craft, and a cut that strikes the creature costs some of the gentle hand bonus. Five skins, not lives.
// Original work: the kind of play is that of the first-person vector shooters of 1983 and nothing of any one game
// is used, no craft, enemy, setting, stage, word or sound.
//
// The picture is sized as Wirefell's was (docs/CHIP.md): a back of 20 by 28 cells with black
// faces that hide what is behind it, the trail kept in the glow.
// Test switches: SK_PLAY=1|2 the computer moves that many sights (with E_DEMO)   SK_SKILL=0..2 how well
//   SK_LEVEL=n start at rescue n   SK_GOD=1 nothing takes a skin   SK_GLOW=n rows of the back that glow
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "eng.h"
#include "sounds.h"

#define FOCAL 512.0f
#define HOR 283.0f
#define CX 512.0f
#define CY 380.0f
#define CELL 2.4f
#define COLS 20
#define ROWS 28
#define SPINE 7.0f
#define WX0 -14.0f             // a wire runs from here
#define WSPAN 26.0f            // this far across the back
#define MAXW 24
#define MAXBURR 6
#define MAXHOOK 3
#define MAXB 240
#define MAXT 48
#define NOTCH 20
#define C_VIOLET 0xb890ff
#define C_GREEN 0x5dffc4
#define C_AMBER 0xffb45e
#define C_RED 0xff5d6c
#define C_BONE 0xe9e4d6
#define PI2 6.2831853f

enum { ST_TITLE, ST_PLAY, ST_OVER };
enum { PH_FIND, PH_PASS, PH_TURN, PH_FREE, PH_LOST };
enum { T_KNOT, T_REEL, T_WINCH, T_BURR, T_HOOK };
enum { BY_BURR, BY_HOOK, BY_TIRED, BY_COUNT };
static const char *const CAUSE[BY_COUNT] = { "burr", "hook", "tired creature" };
static const u32 HANDC[2] = { C_VIOLET, C_GREEN };

// The creatures: each a different back. ridge: how high the spine stands, rw: how wide it is, fall: how fast the
// flank drops away, swell and swl: its breathing, rip: the ripple of its skin, weave: how much its line bends.
typedef struct { const char *name; u32 col; float ridge, rw, fall, swell, swl, rip, weave; } Kind;
static const Kind KIND[4] = {
    { "A RAY", 0x6fc3ff, 1.6f, 12, 0.010f, 0.35f, 0.020f, 0.12f, 1.0f },
    { "AN EEL", 0x62d8e8, 2.2f, 6, 0.022f, 0.30f, 0.034f, 0.10f, 2.2f },
    { "A WHALE", 0x9aa6ff, 2.6f, 10, 0.013f, 0.70f, 0.018f, 0.16f, 1.2f },
    { "A BELL", 0xa8d8ff, 1.2f, 16, 0.008f, 0.50f, 0.050f, 0.26f, 0.8f },
};

typedef struct { int in, score, cool, fire, loosed, held, think; float x, y; u16 stick; } Hand;
typedef struct { int gone, nk, hp[3], hit[3], reel, reelhit, reelcool, winch, winchhit, cuts; float kx[3], z; } Wire;
typedef struct { int on, hp, hit; float x, y, rz, vx, vy, a; } Burr;
typedef struct { int on, hp, hit, st, t, thrown; float x, y, rz, ph, ox, oy, vx, vy; } Hook;
typedef struct { int on, life, life0; float x, y, z, hx, hy, hz, vx, vy, vz, w; u32 col; } Bit;
typedef struct { int type, i, j; float x, y, z, px, py, dz, r; } Tgt;

static struct {
    int state, t, ph, pt, level, kind0, kind, mir, nw, left, skins, notches, flash, wordT, hintT, hints, over_t, human, freed, lost, games, hooks_due, nextHook, rel, passes;
    int strikes, lostby[BY_COUNT], ripT;
    float camz, speed, sink, lead, str, leanx, leany, pass_end, wheel, ripx, ripz;
    char word[48], hint[64]; u32 wordc;
    Hand h[2]; Wire w[MAXW]; Burr bu[MAXBURR]; Hook hk[MAXHOOK]; Bit b[MAXB]; Tgt tg[MAXT]; int nt;
} G;
static struct { u32 magic; int freed, best; } K;                  // what the cabinet keeps: creatures freed by everyone, the best score
static int skill = 1, autoplay, god, start_level, glowrows = 18;

// ---- the creature's back: a spine to one side, the flank falling away to the other, and it breathes
static float pathx(float z) { return KIND[G.kind].weave * sinf(z * 0.013f); }
static float pathy(float z) { return 0.25f * sinf(z * 0.021f); }
static float camx(void) { return pathx(G.camz) + G.leanx; }
static float camy(void) { return pathy(G.camz) + G.leany; }
static float base_x(float xm) { const Kind *k = &KIND[G.kind]; float d = xm - SPINE; return -2.3f + k->ridge * expf(-d * d / k->rw) - k->fall * (xm + 3) * (xm + 3) - G.sink - G.sink * 0.05f * xm; }
static float back(float x, float z) {
    const Kind *k = &KIND[G.kind]; float xm = x * (float)G.mir, zz = z - G.lead;
    return base_x(xm) + k->swell * sinf(zz * k->swl + (float)G.t * 0.012f) + k->rip * sinf(xm * 0.55f) * sinf(zz * 0.33f + 1.0f);
}
static float wire_y(const Wire *w, float xm) { return back(xm * (float)G.mir, w->z) + 0.3f + 0.8f * sinf((xm - WX0) / WSPAN * 3.14159f); }

// ---- shapes of this game's own
typedef struct { int nv, ne; float v[8][3]; u8 e[14][2]; } Model;
static const Model HOOK = { 7, 13, { { 0, 0, -1.2f }, { -0.9f, 0.3f, 0.2f }, { 0.9f, 0.3f, 0.2f }, { 0, -0.5f, 0.4f }, { -1.6f, -0.6f, -0.6f }, { 1.6f, -0.6f, -0.6f }, { 0, 0.5f, 0.9f } },
    { { 0, 1 }, { 0, 2 }, { 0, 3 }, { 1, 6 }, { 2, 6 }, { 3, 6 }, { 1, 3 }, { 2, 3 }, { 1, 4 }, { 4, 0 }, { 2, 5 }, { 5, 0 }, { 1, 2 } } };
static float tv[8][3];
static void turn(const Model *m, float x, float y, float z, float roll, float s) {
    float cr = cosf(roll), sr = sinf(roll);
    for (int i = 0; i < m->nv; i++) { float px = m->v[i][0] * s, py = m->v[i][1] * s; tv[i][0] = x + px * cr - py * sr; tv[i][1] = y + px * sr + py * cr; tv[i][2] = z + m->v[i][2] * s; }
}

// ---- small things
static int piloted(void) { return E.demo || G.state == ST_TITLE || autoplay; }
static void sfx_at(int ev, int tune) { if (G.state != ST_TITLE) e_dac(SOUND[ev].seq, SOUND[ev].n, SOUND[ev].rank, tune, SOUND[ev].loud); }      // the title plays in silence
static void sfx(int ev) { sfx_at(ev, 256); }
static void say(const char *w, u32 c, int t) { snprintf(G.word, sizeof G.word, "%s", w); G.wordc = c; G.wordT = t; }
static void hint(int bit, const char *w) {                       // a line of help, each once a flight and only in its first rescue
    if (G.state != ST_PLAY || G.level > 0 || (G.hints & (1 << bit))) return;
    G.hints |= 1 << bit; snprintf(G.hint, sizeof G.hint, "%s", w); G.hintT = 280;
}
static void bit(float ax, float ay, float az, float bx, float by, float bz, u32 col, float up, int life) {
    for (int i = 0; i < MAXB; i++) if (!G.b[i].on) { Bit *b = &G.b[i]; b->on = 1; b->life = b->life0 = life; b->col = col;
        b->x = (ax + bx) / 2; b->y = (ay + by) / 2; b->z = (az + bz) / 2; b->hx = (bx - ax) / 2; b->hy = (by - ay) / 2; b->hz = (bz - az) / 2;
        b->vx = (e_frand() - 0.5f) * 0.12f; b->vy = up + e_frand() * 0.07f; b->vz = G.speed - 0.05f + (e_frand() - 0.5f) * 0.1f; b->w = (e_frand() - 0.5f) * 0.3f; return; }
}
static void scatter(float x, float y, float z, u32 col, int n, float r) { for (int i = 0; i < n; i++) { float a = e_frand() * PI2; bit(x, y, z, x + cosf(a) * r, y + sinf(a) * r, z + (e_frand() - 0.5f) * r, col, 0.03f, 60); } }
static void end_game(void) {
    G.state = ST_OVER; G.over_t = 420; e_dac_back(0, 0); e_dac(SOUND[S_OVER].seq, SOUND[S_OVER].n, SOUND[S_OVER].rank, 256, SOUND[S_OVER].loud);
    int sc = G.h[0].score > G.h[1].score ? G.h[0].score : G.h[1].score;
    if (G.human && sc > K.best) { K.best = sc; e_keep_save(&K, sizeof K); }
    if (G.human) e_table_take(sc, G.h[1].score > G.h[0].score);
    e_note("game over: score %d %d, freed %d, lost %d, rescue %d, strikes on the creature %d, skins lost to burr %d hook %d tired %d, frames %d",
        G.h[0].score, G.h[1].score, G.freed, G.lost, G.level + 1, G.strikes, G.lostby[0], G.lostby[1], G.lostby[2], G.t);
}
static void lose_skin(int by) {
    if (G.state != ST_PLAY || god) return;
    G.skins--; G.flash = 30; G.lostby[by]++; sfx(S_SKIN);
    if (G.skins <= 0) { e_note("last skin lost to a %s in rescue %d", CAUSE[by], G.level + 1); end_game(); }
}
static void lay(void) {                                          // the wires still on it, set out along the back for this pass
    float gap = 22.0f - 2.0f * (float)e_clamp(G.level, 0, 4), z = G.camz + 46;
    for (int i = 0; i < G.nw; i++) { Wire *w = &G.w[i]; if (w->gone) { w->z = -1; continue; } w->z = z; z += gap; w->reelcool = 60 + (int)(e_rnd() % 120); }
    G.pass_end = z - gap + 8; G.passes++;
}
static void rescue(void) {                                       // the next creature
    int L = G.level; G.kind = (G.kind0 + G.freed) % 4; G.ph = G.state == ST_PLAY ? PH_FIND : PH_PASS; G.pt = 0; G.rel = 0; G.mir = 1; G.lead = 0; G.sink = 10; G.str = 1; G.notches = NOTCH; G.passes = 0;
    G.nw = 8 + 2 * e_clamp(L, 0, 6); G.left = G.nw;
    int every = L == 0 ? 4 : L < 3 ? 3 : 2;
    for (int i = 0; i < G.nw; i++) { Wire *w = &G.w[i]; memset(w, 0, sizeof *w); w->z = -1;
        if (L >= 1 && i % 3 == 2) { w->nk = 3; w->kx[0] = -6; w->kx[1] = -1; w->kx[2] = 4; } else { w->nk = 2; w->kx[0] = -4 + e_frand() * 2; w->kx[1] = 2 + e_frand() * 2; }
        for (int j = 0; j < w->nk; j++) w->hp[j] = 2;
        if (i % every == every - 1) w->reel = 3;
        if (L >= 2 && i % 5 == 3) w->winch = 4; }
    for (int i = 0; i < MAXBURR; i++) G.bu[i].on = 0;
    for (int i = 0; i < MAXHOOK; i++) G.hk[i].on = 0;
    G.hooks_due = G.state == ST_PLAY ? (L == 0 ? 2 : e_clamp(2 + L / 2, 2, 4)) : 0; G.nextHook = 150;
    if (G.state == ST_PLAY) { char b[48]; snprintf(b, sizeof b, "%s IN THE WIRES", KIND[G.kind].name); say(b, KIND[G.kind].col, 170); }
    else lay();
}
static void new_game(int state, int who) {
    int games = G.games; memset(&G, 0, sizeof G); G.games = games + 1; G.state = state; G.level = state == ST_PLAY ? start_level : 0; G.kind0 = K.freed % 4; G.skins = 5; G.speed = 0.22f;
    for (int n = 0; n < 2; n++) { Hand *h = &G.h[n]; h->x = CX + (n ? 70.0f : -70.0f); h->y = CY; h->in = state == ST_TITLE || (piloted() ? n < (autoplay ? autoplay : 1) : n == who); }
    if (state == ST_PLAY) G.human = !piloted();
    rescue();
}

// ---- what a sight can be put on, worked out once a frame
static void add_target(int type, int i, int j, float x, float y, float z, float r) {
    float dz = z - G.camz; if (dz < 1.5f || dz > 48 || G.nt >= MAXT) return;
    Tgt *t = &G.tg[G.nt++]; t->type = type; t->i = i; t->j = j; t->x = x; t->y = y; t->z = z; t->dz = dz;
    t->px = CX + (x - camx()) * FOCAL / dz; t->py = HOR - (y - camy()) * FOCAL / dz; t->r = r * FOCAL / dz; if (t->r < 20) t->r = 20;
}
static void targets(void) {
    G.nt = 0;
    for (int i = 0; i < MAXBURR; i++) if (G.bu[i].on) add_target(T_BURR, i, 0, G.bu[i].x, G.bu[i].y, G.camz + G.bu[i].rz, 0.75f);
    for (int i = 0; i < MAXHOOK; i++) if (G.hk[i].on) add_target(T_HOOK, i, 0, G.hk[i].x, G.hk[i].y, G.camz + G.hk[i].rz, 1.4f);
    if (G.ph != PH_PASS && G.ph != PH_TURN) return;
    for (int i = 0; i < G.nw; i++) { const Wire *w = &G.w[i]; if (w->gone || w->z < 0) continue;
        for (int j = 0; j < w->nk; j++) if (w->hp[j] > 0) add_target(T_KNOT, i, j, w->kx[j] * (float)G.mir, wire_y(w, w->kx[j]), w->z, 0.85f);
        if (w->reel > 0) add_target(T_REEL, i, 0, -8.5f * (float)G.mir, wire_y(w, -8.5f) + 0.9f, w->z, 1.2f);
        if (w->winch > 0) add_target(T_WINCH, i, 0, 9.5f * (float)G.mir, wire_y(w, 9.5f) + 0.9f, w->z, 1.2f); }
}
static void wire_away(Wire *w, int n) {                          // a wire with no knots left comes away in its own pieces, and what sat on it falls with it
    for (int i = 0; i < 12; i++) { float x0 = WX0 + (float)i * WSPAN / 12, x1 = x0 + WSPAN / 12; bit(x0 * (float)G.mir, wire_y(w, x0), w->z, x1 * (float)G.mir, wire_y(w, x1), w->z, C_RED, 0.06f, 90); }
    if (w->reel > 0) scatter(-8.5f * (float)G.mir, wire_y(w, -8.5f) + 0.9f, w->z, C_RED, 8, 1.0f);
    if (w->winch > 0) scatter(9.5f * (float)G.mir, wire_y(w, 9.5f) + 0.9f, w->z, C_RED, 8, 1.0f);
    w->gone = 1; G.left--; if (n >= 0) G.h[n].score += 300; sfx(S_WIRE);
}
static void cut(int n) {                                         // the cutter strikes where the sight is
    Hand *h = &G.h[n]; h->cool = 8; h->fire = 5; sfx(S_CUT);
    const Tgt *best = 0; for (int i = 0; i < G.nt; i++) { const Tgt *t = &G.tg[i]; if (hypotf(t->px - h->x, t->py - h->y) <= t->r && (!best || t->dz < best->dz)) best = t; }
    if (best) switch (best->type) {
        case T_KNOT: { Wire *w = &G.w[best->i]; w->hit[best->j] = 6;
            if (--w->hp[best->j] <= 0) { h->score += 200; scatter(best->x, best->y, best->z, C_AMBER, 7, 0.6f); sfx_at(S_KNOT, 256 - 22 * e_clamp(w->cuts++, 0, 4));
                int left = 0; for (int j = 0; j < w->nk; j++) left += w->hp[j] > 0; if (!left) wire_away(w, n); } else sfx(S_TICK);
            break; }
        case T_REEL: { Wire *w = &G.w[best->i]; w->reelhit = 6; if (--w->reel <= 0) { h->score += 400; scatter(best->x, best->y, best->z, C_RED, 12, 1.1f); sfx(S_BREAK); } else sfx(S_TICK); break; }
        case T_WINCH: { Wire *w = &G.w[best->i]; w->winchhit = 6; if (--w->winch <= 0) { h->score += 600; scatter(best->x, best->y, best->z, C_RED, 12, 1.1f); sfx(S_BREAK); } else sfx(S_TICK); break; }
        case T_BURR: { Burr *b = &G.bu[best->i]; b->hit = 6; if (--b->hp <= 0) { b->on = 0; h->score += 150; scatter(best->x, best->y, best->z, C_RED, 6, 0.6f); sfx(S_BURR); } else sfx(S_TICK); break; }
        case T_HOOK: { Hook *k = &G.hk[best->i]; k->hit = 6;
            if (--k->hp <= 0) { turn(&HOOK, k->x, k->y, G.camz + k->rz, 0, 1.5f); for (int e = 0; e < HOOK.ne; e++) { const float *p = tv[HOOK.e[e][0]], *q = tv[HOOK.e[e][1]]; bit(p[0], p[1], p[2], q[0], q[1], q[2], C_RED, 0.03f, 80); }
                k->on = 0; h->score += 500; sfx(S_BREAK); } else sfx(S_TICK);
            break; }
    } else if (G.ph == PH_PASS && G.sink < 1.0f) {                // nothing there: does the cut go on into the creature?
        float dx = (h->x - CX) / FOCAL, dy = -(h->y - HOR) / FOCAL, x0 = camx(), y0 = camy();
        for (float d = 2.5f; d < 60; d += 1.5f) if (y0 + dy * d < back(x0 + dx * d, G.camz + d)) {
            G.strikes++; if (G.notches > 0) G.notches--; G.str -= 0.004f; G.ripT = 24; G.ripx = x0 + dx * d; G.ripz = G.camz + d;
            if (e_dac_busy() < 2) sfx(S_STRIKE); hint(3, "MIND THE CREATURE, A CUT THAT MISSES HURTS IT"); break; }
    }
}
static void throw_burr(float x, float y, float rz) {
    for (int i = 0; i < MAXBURR; i++) if (!G.bu[i].on) { Burr *b = &G.bu[i]; float T = rz / 0.34f, ax = pathx(G.camz + G.speed * T) + G.leanx, ay = pathy(G.camz + G.speed * T) + G.leany - 0.15f;
        *b = (Burr){ 1, G.level >= 2 ? 2 : 1, 0, x, y, rz, (ax - x) / T, (ay - y) / T, e_frand() * 6 }; hint(1, "SHOOT A BURR DOWN OR LEAN AWAY FROM IT"); return; }
}

// ---- the computer at the stick: it moves the sight eight ways and thinks a few times a second
static u16 pilot(int n) {
    Hand *h = &G.h[n]; int sk = G.state == ST_TITLE ? 1 : skill;
    if (--h->think > 0) return h->stick;
    h->think = sk == 0 ? 9 + (int)(e_rnd() % 6) : sk == 1 ? 5 + (int)(e_rnd() % 3) : 3;
    if (sk == 0 && e_rnd() % 100 < 12) return h->stick;
    int two = G.h[0].in && G.h[1].in, near = 0; const Tgt *best = 0; float bs = 1e9f;
    for (int i = 0; i < G.nt; i++) { const Tgt *t = &G.tg[i]; if (t->px < 34 || t->px > SW - 34 || t->py < 64 || t->py > 696) continue;
        float s = t->dz;                                                                  // nearest first, with what threatens the craft ahead of the knots
        if (t->type == T_BURR) s -= (sk == 0 && t->dz > 14) ? 0 : 60; else if (t->type == T_HOOK) s -= G.hk[t->i].st >= 2 ? 50 : (two && n == 1 ? 30 : 0);
        else if (t->type == T_KNOT) { if (t->dz < 3) continue; if (t->dz < 18) near++; if (two && ((t->j + t->i) & 1) != n) s += 9; }
        else { if (sk == 0) continue; s += two && n == 1 ? -12 : 14; }
        if (s < bs) { bs = s; best = t; } }
    u16 bits = 0;
    if (best) { float dx = best->px - h->x, dy = best->py - h->y;
        if (dx > 6) bits |= P_RIGHT; else if (dx < -6) bits |= P_LEFT;
        if (dy > 6) bits |= P_DOWN; else if (dy < -6) bits |= P_UP;
        if (hypotf(dx, dy) <= best->r * (sk == 0 ? 1.25f : 0.75f)) bits |= P_B1; }
    if (sk && near >= 2 && G.ph == PH_PASS) bits |= P_B2;
    return h->stick = bits;
}

// ---- one sixtieth of a second
static void hand(int n, u16 pad) {
    Hand *h = &G.h[n]; if (!h->in) return;
    int dx = ((pad & P_RIGHT) != 0) - ((pad & P_LEFT) != 0), dy = ((pad & P_DOWN) != 0) - ((pad & P_UP) != 0);
    if (dx || dy) { float v = 3.0f + (float)h->held++ * 0.8f; if (v > 8.5f) v = 8.5f; if (dx && dy) v *= 0.7071f; h->x += (float)dx * v; h->y += (float)dy * v; }
    else h->held = 0;                                                                     // loosed, the sight stays where it was put (a spring was tried and taken out)
    h->x = e_clampf(h->x, 30, SW - 30); h->y = e_clampf(h->y, 60, 700);
    if (h->cool > 0) h->cool--; if (h->fire > 0) h->fire--;
    if ((pad & P_B1) && !h->cool && G.state != ST_OVER && G.ph != PH_FREE && G.ph != PH_LOST) cut(n);
}
static void hooks_step(void) {
    int L = G.level, n = 0; for (int i = 0; i < MAXHOOK; i++) n += G.hk[i].on;
    if (G.state == ST_PLAY && ((G.ph == PH_FIND && G.hooks_due > 0) || (G.ph == PH_PASS && L >= 2)) && --G.nextHook <= 0 && n < (L >= 3 ? 2 : 1)) {
        for (int i = 0; i < MAXHOOK; i++) if (!G.hk[i].on) { Hook *k = &G.hk[i]; memset(k, 0, sizeof *k); k->on = 1; k->hp = 2; k->rz = 70; k->ox = (e_frand() - 0.5f) * 7; k->oy = 0.4f + e_frand() * 2.0f; k->ph = e_frand() * 6;
            k->t = e_clamp(230 - 20 * L, 120, 230); break; }
        if (G.ph == PH_FIND) G.hooks_due--; G.nextHook = G.ph == PH_FIND ? 150 : 900 - 60 * e_clamp(L, 0, 6); hint(0, "PUT THE SIGHT ON A HOOK AND CUT IT TWICE");
    }
    for (int i = 0; i < MAXHOOK; i++) { Hook *k = &G.hk[i]; if (!k->on) continue;
        if (k->hit > 0) k->hit--;
        if (k->st == 0) { k->rz -= 0.4f; if (k->rz <= 24) k->st = 1; }
        else if (k->st == 1) { if (L >= 1 && !k->thrown && k->t < 110) { k->thrown = 1; throw_burr(k->x, k->y, k->rz); } if (--k->t <= 0) { k->st = 2; k->t = 45; sfx(S_LOCK); hint(2, "A HOOK THAT FLASHES IS ABOUT TO DIVE AT YOU"); } }
        else if (k->st == 2) { if (--k->t <= 0) { k->st = 3; k->t = 40; k->vx = (camx() - k->x) / 40; k->vy = (camy() - 0.1f - k->y) / 40; } }
        else { k->x += k->vx; k->y += k->vy; k->rz -= 24.0f / 40.0f;
            if (k->rz < 0.8f) { if (fabsf(k->x - camx()) < 1.1f && fabsf(k->y - camy()) < 0.9f) lose_skin(BY_HOOK); k->on = 0; } continue; }
        k->ph += 0.03f; k->x = pathx(G.camz + k->rz) + k->ox + 2.6f * sinf(k->ph); k->y = pathy(G.camz + k->rz) + k->oy + 1.0f * sinf(k->ph * 1.7f); }
}
static void g_frame(void) {
    G.t++;
    u16 pad[2]; for (int n = 0; n < 2; n++) pad[n] = piloted() ? pilot(n) : E.pad[n];
    if (G.state == ST_TITLE) {
        for (int n = 0; n < 2; n++) if (!E.demo && (E.hit[n] & (P_ANY | P_START))) { new_game(ST_PLAY, n); sfx(S_START); return; }
        if (E.demo) { new_game(ST_PLAY, 0); return; }
    } else if (G.state == ST_OVER) {
        if (!e_table_busy() && --G.over_t <= 0) { new_game(E.demo ? ST_PLAY : ST_TITLE, 0); return; }      // the clock waits while letters are chosen for the table
    } else for (int n = 0; n < 2; n++) if (!G.h[n].in && !piloted() && (E.hit[n] & (P_ANY | P_START))) { G.h[n].in = 1; G.h[n].x = CX + (n ? 70.0f : -70.0f); G.h[n].y = CY; sfx(S_JOIN); }

    int steady = G.ph == PH_PASS && G.state != ST_OVER && (((pad[0] & P_B2) && G.h[0].in) || ((pad[1] & P_B2) && G.h[1].in));
    float want = (0.22f + 0.012f * (float)e_clamp(G.level, 0, 8)) * (steady ? 0.45f : 1.0f); if (G.ph == PH_FIND) want = 0.3f;
    G.speed += (want - G.speed) * 0.08f; G.camz += G.speed;
    float lx = 0, ly = 0; int nh = 0; for (int n = 0; n < 2; n++) if (G.h[n].in) { lx += (G.h[n].x - CX) / 512.0f * 1.5f; ly += -(G.h[n].y - CY) / 384.0f * 0.5f; nh++; }
    if (nh) { lx /= (float)nh; ly /= (float)nh; } G.leanx += (lx - G.leanx) * 0.1f; G.leany += (ly - G.leany) * 0.1f;      // the craft leans after the sight

    targets();
    for (int n = 0; n < 2; n++) hand(n, pad[n]);
    hooks_step();

    // the wires and what sits on them
    int winched = 0;
    for (int i = 0; i < G.nw; i++) { Wire *w = &G.w[i]; if (w->gone || w->z < 0) continue;
        for (int j = 0; j < w->nk; j++) if (w->hit[j] > 0) w->hit[j]--;
        if (w->reelhit > 0) w->reelhit--; if (w->winchhit > 0) w->winchhit--;
        float dz = w->z - G.camz;
        if (w->winch > 0 && dz > 0 && dz < 60) winched = 1;
        if (w->reel > 0 && G.ph == PH_PASS && dz > 14 && dz < 52 && --w->reelcool < 0) { throw_burr(-8.5f * (float)G.mir, wire_y(w, -8.5f) + 0.9f, dz); w->reelcool = e_clamp(200 - 15 * G.level, 110, 200) + (int)(e_rnd() % 80); } }
    for (int i = 0; i < MAXBURR; i++) { Burr *b = &G.bu[i]; if (!b->on) continue;
        b->x += b->vx; b->y += b->vy; b->rz -= 0.34f; b->a += 0.12f; if (b->hit > 0) b->hit--;
        if (b->rz < 0.8f) { if (fabsf(b->x - camx()) < 0.9f && fabsf(b->y - camy()) < 0.75f) lose_skin(BY_BURR); b->on = 0; } }
    for (int i = 0; i < MAXB; i++) { Bit *b = &G.b[i]; if (!b->on) continue;
        b->x += b->vx; b->y += b->vy; b->z += b->vz; b->vy -= 0.0016f; float c = cosf(b->w), s = sinf(b->w), hx = b->hx * c - b->hy * s; b->hy = b->hx * s + b->hy * c; b->hx = hx;
        if (--b->life <= 0 || b->z < G.camz) b->on = 0; }

    // where the rescue stands
    G.pt++;
    if (G.ph == PH_FIND) {
        int n = 0; for (int i = 0; i < MAXHOOK; i++) n += G.hk[i].on;
        if (!G.hooks_due && !n && G.pt > 300) { G.ph = PH_PASS; G.pt = 0; lay(); hint(4, "CUT EVERY AMBER KNOT ON A WIRE"); }
    } else if (G.ph == PH_PASS) {
        if (G.sink > 0) { G.sink -= 0.04f + G.sink * 0.02f; if (G.sink < 0) G.sink = 0; }       // it rises under the craft
        if (G.sink < 1 && G.state == ST_PLAY) { float secs = 70.0f + 5.0f * (float)G.nw - 4.0f * (float)e_clamp(G.level, 0, 6) - 6.0f * (float)e_clamp(G.level - 6, 0, 10); G.str -= (steady ? 1.5f : 1.0f) * (winched ? 2.0f : 1.0f) / (60.0f * secs); }
        if (G.pt == 500) hint(5, "HOLD BUTTON 2 TO STEADY THE CRAFT FOR A CAREFUL CUT");
        if (G.left <= 0) { G.ph = PH_FREE; G.rel = 0; for (int i = 0; i < MAXBURR; i++) G.bu[i].on = 0; }
        else if (G.str <= 0 && G.state == ST_PLAY) { G.ph = PH_LOST; G.pt = 0; say("IT TIRES", C_RED, 200); sfx(S_TIRES); for (int i = 0; i < MAXBURR; i++) G.bu[i].on = 0; }
        else if (G.camz > G.pass_end) { G.ph = PH_TURN; G.pt = 0; say("ROUND AGAIN", C_BONE, 110); sfx(S_ROUND); }
    } else if (G.ph == PH_TURN) {                                  // it rolls and the craft comes round for the other flank
        G.sink += 0.12f; G.wheel += 1.0f / 80.0f;
        if (G.pt >= 80) { G.mir = -G.mir; for (int i = 0; i < MAXBURR; i++) G.bu[i].on = 0; lay(); G.ph = PH_PASS; G.pt = 0; }
    } else if (G.ph == PH_FREE) {                                  // it tears loose, sinks away under the craft and pulls ahead
        G.rel++; G.sink += 0.004f + G.sink * 0.012f; G.lead += 0.25f + (float)G.rel * 0.004f;
        if (G.rel == 1) { sfx(S_SONG); say("IT GOES FREE", C_AMBER, 200); if (G.state == ST_PLAY) for (int n = 0; n < 2; n++) if (G.h[n].in) G.h[n].score += 2000 + (int)(G.str * 30) * 100; }
        if (G.rel == 210 && G.state == ST_PLAY) { char b[48]; snprintf(b, sizeof b, "GENTLE HAND %d", G.notches * 250); say(b, C_BONE, 150); for (int n = 0; n < 2; n++) if (G.h[n].in) G.h[n].score += G.notches * 250; }
        if (G.rel == 300 && G.state == ST_PLAY && G.skins < 5) G.skins++;
        if (G.rel > 430) { if (G.state == ST_PLAY) { G.freed++; if (G.human) { K.freed++; e_keep_save(&K, sizeof K); }
                e_note("freed: rescue %d (%s) at frame %d, %d passes, strength left %.2f, gentle hand %d of %d, skins %d, scores %d %d", G.level + 1, KIND[G.kind].name, G.t, G.passes, G.str, G.notches, NOTCH, G.skins, G.h[0].score, G.h[1].score);
                G.level++; }
            rescue(); }
    } else {                                                       // PH_LOST: it tires and sinks out of reach; a skin goes with it
        G.sink += 0.03f + G.sink * 0.01f;
        if (G.pt == 120) { G.lost++; e_note("lost: rescue %d (%s) tired at frame %d with %d of %d wires left", G.level + 1, KIND[G.kind].name, G.t, G.left, G.nw); lose_skin(BY_TIRED); }
        if (G.pt > 300 && G.state == ST_PLAY) rescue();
    }
    if (G.flash > 0) G.flash--; if (G.wordT > 0) G.wordT--; if (G.hintT > 0) G.hintT--; if (G.ripT > 0) G.ripT--;
    if (G.state == ST_PLAY) e_dac_back(steady ? 4 : 6, steady ? 30 : 40); else if (G.state == ST_TITLE) e_dac_back(0, 0);
    if (E.demo && G.state == ST_PLAY && G.t % 1800 == 0) e_note("at frame %d: rescue %d, %d of %d wires left, strength %.2f, skins %d, score %d %d", G.t, G.level + 1, G.left, G.nw, G.str, G.skins, G.h[0].score, G.h[1].score);
}

// ---- the picture
static void draw_back(void) {
    static EP P[ROWS + 1][COLS + 1]; float cb[COLS + 1], cr[COLS + 1]; const Kind *k = &KIND[G.kind];
    float cz = G.camz, cx = camx(); int jb = (int)floorf(cz / CELL), ib = (int)lroundf(cx / CELL), j0 = 1; float fade = e_clampf(1.25f - G.sink / 9.0f, 0, 1);
    if (fade <= 0.01f) return;
    while ((float)(jb + j0) * CELL - cz < 1.0f) j0++;
    for (int i = 0; i <= COLS; i++) { float xm = (float)(ib + i - COLS / 2) * CELL * (float)G.mir; cb[i] = base_x(xm); cr[i] = k->rip * sinf(xm * 0.55f); }
    for (int j = j0; j <= ROWS; j++) { float z = (float)(jb + j) * CELL, zz = z - G.lead, sw = k->swell * sinf(zz * k->swl + (float)G.t * 0.012f), rz = sinf(zz * 0.33f + 1.0f);
        for (int i = 0; i <= COLS; i++) e_proj((float)(ib + i - COLS / 2) * CELL, cb[i] + sw + cr[i] * rz, z, &P[j][i]); }
    for (int j = j0 + 1; j <= ROWS; j++) {
        float a = 1.18f - (float)j / (float)ROWS; if (a > 1) a = 1; a = a * sqrtf(a) * 0.8f * fade; int gl = j <= glowrows;
        for (int i = 0; i < COLS; i++) { e_line_p(&P[j][i], &P[j][i + 1], 2.5f, k->col, a, gl); e_line_p(&P[j][i], &P[j - 1][i], 2.5f, k->col, a, gl);
            e_tri_p(&P[j][i], &P[j][i + 1], &P[j - 1][i], 0); e_tri_p(&P[j][i + 1], &P[j - 1][i + 1], &P[j - 1][i], 0); }
        e_line_p(&P[j][COLS], &P[j - 1][COLS], 2.5f, k->col, a, gl);
    }
    float sx = SPINE * (float)G.mir, f0 = floorf((cz - G.lead) / 4) * 4 + G.lead, px = 0, py = 0, pz = 0; int first = 1;      // the sail along its spine, which ripples as it breathes
    for (float f = f0 + 4; f < cz + 60; f += 4) { float ph = (f - G.lead) * 0.21f + (float)G.t * 0.05f, by = back(sx, f), ty = by + 2.1f + 0.7f * sinf(ph), tx = sx + 0.5f * sinf(ph + 1), a = e_clampf((62 - (f - cz)) / 20, 0, 1) * 0.9f * fade;
        e_line3(sx, by, f, tx, ty, f + 1.2f, 2.6f, k->col, a, 1); if (!first) e_line3(px, py, pz, tx, ty, f + 1.2f, 2.6f, k->col, a, 1); px = tx; py = ty; pz = f + 1.2f; first = 0; }
    if (G.ripT > 0) { float r = 0.5f + (float)(24 - G.ripT) * 0.12f;                             // where a cut struck it
        for (int i = 0; i < 10; i++) { float a0 = (float)i / 10 * PI2, a1 = (float)(i + 1) / 10 * PI2, x0 = G.ripx + cosf(a0) * r, z0 = G.ripz + sinf(a0) * r, x1 = G.ripx + cosf(a1) * r, z1 = G.ripz + sinf(a1) * r;
            e_line3(x0, back(x0, z0) + 0.1f, z0, x1, back(x1, z1) + 0.1f, z1, 2.6f, C_BONE, (float)G.ripT / 24, 1); } }
}
static void draw_wire(const Wire *w) {
    float dz = w->z - G.camz; if (w->gone || w->z < 0 || dz < 0.5f || dz > 64) return;
    float a = e_clampf((60 - dz) / 14, 0, 1), m = (float)G.mir;
    for (int i = 0; i < 12; i++) { float x0 = WX0 + (float)i * WSPAN / 12, x1 = x0 + WSPAN / 12; e_line3(x0 * m, wire_y(w, x0), w->z, x1 * m, wire_y(w, x1), w->z, 2.8f, C_RED, a * 0.9f, 1); }
    for (int j = 0; j < w->nk; j++) { if (w->hp[j] <= 0) continue;                               // a knot: two diamonds turning about each other
        float kx = w->kx[j] * m, ky = wire_y(w, w->kx[j]), q = 0.7f, t = (float)G.t * 0.05f + (float)j, c = cosf(t) * q, s = sinf(t) * q, lw = w->hit[j] > 0 ? 4.2f : 3.2f; u32 col = w->hit[j] > 0 ? C_BONE : C_AMBER; float al = w->hp[j] > 1 ? a : a * 0.75f;
        e_line3(kx - c, ky, w->z - s, kx, ky + q, w->z, lw, col, al, 1); e_line3(kx, ky + q, w->z, kx + c, ky, w->z + s, lw, col, al, 1); e_line3(kx + c, ky, w->z + s, kx, ky - q, w->z, lw, col, al, 1); e_line3(kx, ky - q, w->z, kx - c, ky, w->z - s, lw, col, al, 1);
        e_line3(kx + s, ky, w->z - c, kx, ky + q, w->z, lw, col, al, 1); e_line3(kx, ky + q, w->z, kx - s, ky, w->z + c, lw, col, al, 1); e_line3(kx - s, ky, w->z + c, kx, ky - q, w->z, lw, col, al, 1); e_line3(kx, ky - q, w->z, kx + s, ky, w->z - c, lw, col, al, 1); }
    if (w->reel > 0) { float rx = -8.5f * m, ry = wire_y(w, -8.5f) + 0.9f, r = 1.1f, sp = (float)G.t * 0.08f; u32 col = w->reelhit > 0 ? C_BONE : C_RED;      // a reeler: a turning five-sided spindle
        for (int i = 0; i < 5; i++) { float a0 = sp + (float)i * PI2 / 5, a1 = a0 + PI2 / 5, x0 = rx + cosf(a0) * r, y0 = ry + sinf(a0) * r;
            e_line3(x0, y0, w->z, rx + cosf(a1) * r, ry + sinf(a1) * r, w->z, 3.0f, col, a, 1); e_line3(x0, y0, w->z, rx, ry, w->z - 1.1f, 3.0f, col, a, 1); e_line3(x0, y0, w->z, rx, ry, w->z + 1.1f, 3.0f, col, a, 1); } }
    if (w->winch > 0) { float rx = 9.5f * m, ry = wire_y(w, 9.5f) + 0.9f, r = 0.9f, sp = -(float)G.t * 0.11f; u32 col = w->winchhit > 0 ? C_BONE : C_RED;       // a winch: a drum that turns the other way
        for (int i = 0; i < 6; i++) { float a0 = sp + (float)i * PI2 / 6, a1 = a0 + PI2 / 6, c0 = cosf(a0) * r, s0 = sinf(a0) * r, c1 = cosf(a1) * r, s1 = sinf(a1) * r;
            e_line3(rx - 0.7f, ry + s0, w->z + c0, rx - 0.7f, ry + s1, w->z + c1, 3.0f, col, a, 1); e_line3(rx + 0.7f, ry + s0, w->z + c0, rx + 0.7f, ry + s1, w->z + c1, 3.0f, col, a, 1); e_line3(rx - 0.7f, ry + s0, w->z + c0, rx + 0.7f, ry + s0, w->z + c0, 3.0f, col, a, 1); } }
}
static void draw_fluke(void) {                                    // its tail, lifting ahead as it pulls away
    static const float o[10][2] = { { -7, 0 }, { -5.2f, 1.3f }, { -2.6f, 0.7f }, { 0, -0.7f }, { 2.6f, 0.7f }, { 5.2f, 1.3f }, { 7, 0 }, { 4, -0.3f }, { 0, -2.4f }, { -4, -0.3f } };
    float t = (float)G.rel / 430.0f, z = G.camz + 22 + (float)G.rel * 0.16f, x = camx() + 3 - t * 6, y = -9 + 15 * sinf(t * 2.6f), tilt = 0.5f - t * 1.4f, s = 1.9f, c = cosf(tilt), sn = sinf(tilt), a = e_clampf(1.3f - t, 0, 1); u32 col = KIND[G.kind].col;
    for (int i = 0; i < 10; i++) { const float *p = o[i], *q = o[(i + 1) % 10]; e_line3(x + p[0] * s, y + p[1] * s * c, z + p[1] * s * sn, x + q[0] * s, y + q[1] * s * c, z + q[1] * s * sn, 3.4f, col, a, 1); }
    for (int i = 0; i < 7; i++) { const float *p = o[i]; e_line3(x + p[0] * s, y + p[1] * s * c, z + p[1] * s * sn, x, y - 2.4f * s * c, z - 2.4f * s * sn, 3.0f, col, a, 1); }
    e_line3(x, y - 2.4f * s * c, z - 2.4f * s * sn, x, y - 9 * c - 6, z - 9 * sn - 8, 3.4f, col, a, 1);
}
static void g_draw(void) {
    float cz = G.camz, cx = camx(), cy = camy(); e_cam(cx, cy, cz, FOCAL, HOR);
    for (int i = 0; i < 60; i++) { float sx = fmodf((float)i * 197.3f + G.wheel * 520.0f * (float)G.mir, 900.0f) - 450.0f, sy = -40.0f + fmodf((float)i * 61.7f, 300.0f);      // the stars; they wheel as the creature rolls
        e_line3(cx + sx, cy + sy, cz + 400, cx + sx + 1.6f, cy + sy, cz + 400, 2.2f, C_BONE, 0.3f + 0.25f * (float)(i % 3), 0); }
    if (G.ph == PH_FREE) draw_fluke();
    draw_back();
    for (int i = 0; i < G.nw; i++) draw_wire(&G.w[i]);
    for (int i = 0; i < MAXBURR; i++) if (G.bu[i].on) { const Burr *b = &G.bu[i]; float z = cz + b->rz; u32 col = b->hit > 0 ? C_BONE : C_RED;
        for (int q = 0; q < 4; q++) { float a = b->a + (float)q * 0.7854f, c = cosf(a) * 0.6f, s = sinf(a) * 0.6f; e_line3(b->x - c, b->y - s, z, b->x + c, b->y + s, z, 3.4f, col, 1, 1); } }
    for (int i = 0; i < MAXHOOK; i++) if (G.hk[i].on) { const Hook *k = &G.hk[i]; int fl = k->hit > 0 || (k->st == 2 && (k->t >> 2) & 1);
        turn(&HOOK, k->x, k->y, cz + k->rz, 0.4f * sinf(k->ph * 1.3f), 1.5f);
        for (int e = 0; e < HOOK.ne; e++) { const float *p = tv[HOOK.e[e][0]], *q = tv[HOOK.e[e][1]]; e_line3(p[0], p[1], p[2], q[0], q[1], q[2], fl ? 4.2f : 3.2f, fl ? C_BONE : C_RED, e_clampf((74 - k->rz) / 20, 0, 1), 1); } }
    for (int i = 0; i < MAXB; i++) if (G.b[i].on) { const Bit *b = &G.b[i]; float a = (float)b->life / (float)b->life0; a = a > 0.5f ? 0.9f : a * 1.8f;
        e_line3(b->x - b->hx, b->y - b->hy, b->z - b->hz, b->x + b->hx, b->y + b->hy, b->z + b->hz, 2.8f, b->col, a, 1); }

    // the craft's own glass: the prow, the sights and the cutters
    e_line(CX - 150, SH, CX, SH - 52, 2.5f, C_BONE, 0.45f, 0); e_line(CX + 150, SH, CX, SH - 52, 2.5f, C_BONE, 0.45f, 0); e_line(CX, SH - 52, CX, SH, 2.5f, C_BONE, 0.45f, 0);
    for (int n = 0; n < 2; n++) { const Hand *h = &G.h[n]; if (!h->in) continue; u32 c = HANDC[n];
        if (h->fire > 0) e_line(CX + (n ? 40.0f : -40.0f), SH - 16, h->x, h->y, 4.0f, c, 1, 1);
        e_line(h->x - 22, h->y, h->x - 8, h->y, 2.5f, c, 1, 1); e_line(h->x + 8, h->y, h->x + 22, h->y, 2.5f, c, 1, 1); e_line(h->x, h->y - 22, h->x, h->y - 8, 2.5f, c, 1, 1); e_line(h->x, h->y + 8, h->x, h->y + 22, 2.5f, c, 1, 1);
        e_line(h->x - 15, h->y - 15, h->x + 15, h->y - 15, 2.0f, c, 0.9f, 0); e_line(h->x + 15, h->y - 15, h->x + 15, h->y + 15, 2.0f, c, 0.9f, 0); e_line(h->x + 15, h->y + 15, h->x - 15, h->y + 15, 2.0f, c, 0.9f, 0); e_line(h->x - 15, h->y + 15, h->x - 15, h->y - 15, 2.0f, c, 0.9f, 0); }
    if (G.flash > 0) { float a = (float)G.flash / 30; e_line(6, 6, SW - 6, 6, 8, C_RED, a, 1); e_line(SW - 6, 6, SW - 6, SH - 6, 8, C_RED, a, 1); e_line(SW - 6, SH - 6, 6, SH - 6, 8, C_RED, a, 1); e_line(6, SH - 6, 6, 6, 8, C_RED, a, 1); }

    // the words on the glass
    char b[80];
    if (G.state == ST_TITLE) {
        e_text_mid(2, 512, 60, C_BONE, 1, 1, "SKEIN");
        if (K.freed) snprintf(b, sizeof b, "%d FREED FROM THE WIRES", K.freed); else snprintf(b, sizeof b, "NONE FREED YET");
        e_text_mid(1, 512, 172, C_AMBER, 0.9f, 0, b);
        e_table_draw(0, 512, 232, C_BONE, 1.0f);
        if ((G.t / 40) % 2) e_text_mid(1, 512, 580, C_BONE, 0.9f, 0, "PRESS A BUTTON TO FLY");
        e_text_mid(0, 512, 630, C_BONE, 0.6f, 0, "THE STICK MOVES YOUR SIGHT   BUTTON 1 CUTS   BUTTON 2 STEADIES");
    } else {
        for (int n = 0; n < 2; n++) { const Hand *h = &G.h[n];
            if (!h->in) { if (G.state == ST_PLAY && !piloted() && (G.t / 40) % 2) { const char *w = "PRESS A BUTTON TO JOIN"; e_text(0, n ? SW - 22.0f - (float)e_text_w(0, w) : 22.0f, 20, HANDC[n], 0.7f, 0, w); } continue; }
            snprintf(b, sizeof b, "%d", h->score); e_text(1, n ? SW - 22.0f - (float)e_text_w(1, b) : 22.0f, 12, HANDC[n], 1, 0, b); }
        if (G.state == ST_PLAY) {
            if (G.ph == PH_PASS || G.ph == PH_TURN) { snprintf(b, sizeof b, G.left == 1 ? "1 WIRE TO GO" : "%d WIRES TO GO", G.left); e_text_mid(1, 512, 12, C_AMBER, 1, 0, b);
                e_line(392, 62, 632, 62, 2, KIND[G.kind].col, 0.25f, 0); if (G.str > 0) e_line(392, 62, 392 + 240 * e_clampf(G.str, 0, 1), 62, 4, G.str < 0.25f && (G.t >> 3) & 1 ? C_RED : KIND[G.kind].col, 0.95f, 1);      // its strength, which is the clock
                e_text(0, 392 - 12 - (float)e_text_w(0, "ITS STRENGTH"), 52, C_BONE, 0.6f, 0, "ITS STRENGTH"); }
            else if (G.ph == PH_FREE) { snprintf(b, sizeof b, "FREED %d", G.freed + 1); e_text_mid(1, 512, 12, C_AMBER, 1, 0, b); }
            for (int i = 0; i < G.skins; i++) { float px = 30 + (float)i * 24, py = SH - 30; e_line(px - 8, py, px, py - 9, 2, C_BONE, 0.9f, 0); e_line(px, py - 9, px + 8, py, 2, C_BONE, 0.9f, 0); e_line(px + 8, py, px, py + 9, 2, C_BONE, 0.9f, 0); e_line(px, py + 9, px - 8, py, 2, C_BONE, 0.9f, 0); }
            e_text(0, SW - 22.0f - (float)e_text_w(0, "GENTLE HAND"), SH - 58, C_BONE, 0.6f, 0, "GENTLE HAND"); e_line(SW - 22.0f - 120, SH - 26, SW - 22.0f, SH - 26, 2, C_BONE, 0.25f, 0);
            if (G.notches > 0) e_line(SW - 22.0f - 120.0f * (float)G.notches / NOTCH, SH - 26, SW - 22.0f, SH - 26, 4, C_BONE, 0.9f, 0);
        }
        if (G.hintT > 0) e_text_mid(0, 512, SH - 96, C_BONE, e_clampf((float)G.hintT / 30, 0, 1), 0, G.hint);
        if (G.state == ST_OVER && !e_table_busy()) { e_text_mid(2, 512, 230, C_BONE, 1, 1, "FLIGHT OVER");
            if (G.freed) snprintf(b, sizeof b, "YOU FREED %d", G.freed); else snprintf(b, sizeof b, "NONE WENT FREE"); e_text_mid(1, 512, 340, C_AMBER, 0.9f, 0, b);
            if (K.freed) { snprintf(b, sizeof b, "%d NOW FREED FROM THE WIRES", K.freed); e_text_mid(0, 512, 392, C_BONE, 0.7f, 0, b); } }
    }
    if (G.wordT > 0 && G.state != ST_OVER) e_text_mid(2, 512, 96, G.wordc, e_clampf((float)G.wordT / 40, 0, 1), 1, G.word);
}
static void g_setup(void) {
    const char *e;
    E.glow_near = 0.6f; E.glow_wide = 1.3f; E.back = 0x01030a; E.trail = 0.86f; E.solid = 0; E.music = 0; e_snd_game = e_dac_mix; e_dac_back(0, 0);
    skill = (e = getenv("SK_SKILL")) ? e_clamp(atoi(e), 0, 2) : 1; autoplay = (e = getenv("SK_PLAY")) ? e_clamp(atoi(e), 0, 2) : 0;
    god = (e = getenv("SK_GOD")) ? atoi(e) : 0; start_level = (e = getenv("SK_LEVEL")) ? e_clamp(atoi(e) - 1, 0, 40) : 0; if ((e = getenv("SK_GLOW"))) glowrows = atoi(e);
    if (!e_keep_load(&K, sizeof K) || K.magic != 0x534b3031u || K.freed < 0 || K.best < 0) { memset(&K, 0, sizeof K); K.magic = 0x534b3031u; }
    e_table_seed(K.best);
    new_game(ST_TITLE, 0);
}
const EngGame eng_game = { .name = "Skein", .ext = "skein", .init = g_setup, .frame = g_frame, .draw = g_draw, .depth = 1 };
