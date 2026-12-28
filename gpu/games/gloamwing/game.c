// Gloamwing (working title): a murmuration. You are the bird at the head of a flock of hundreds, at dusk, in winter.
// The flock is not drawn as a thing: every bird flies by three small rules of its own and the cloud is what comes out.
// Claude's own choice of game. Original work: no names, creatures, levels, words, look or sounds from any other game.
//
// An evening is one stage. Fly through the stray flocks and they join yours. Falcons take aim along a line, wait a
// moment, and dive along it: lead the flock out of the line, or burst it apart so the falcon dives through the hole.
// A falcon climbing back after a dive is winded and turns pale: hold the flock tight and drive it through the falcon
// to see it off. Only then, and only a flock held tight, can do it.
// At sunset the reeds open. Bring home at least the number asked or the flock is too few to last the night; the
// number asked is always a little more than went out that evening, and the hunters grow each evening. Many small lights are you; the few big ones are not.
// Stick leads. Button 1, held, gathers the flock tight. Button 2 scatters it (it takes a moment to come round again).
// A second player joins at any time and the flock divides between the two.
// All tuning is a first guess. It was set with the computer playing as a newcomer would
// (GW_SKILL=0), after Emberdeep taught the lesson: tune for the person, start gentle, few and large enemies.
// As tuned on 25 Dec 2026 (nine games a skill): the newcomer's game ends on evening 6,
// the fair player's on 7 to 9, the sharp player's on 9 to 14 or later. A person who never touches a button but flies about
// and comes down at sunset clears the first evening with room to spare.
// Test switches: GW_PLAY=1 a game in play with the computer leading (2: two leaders)   GW_SKILL=0 newcomer, 1 fair, 2 sharp
//   GW_EVE=n start at evening n   GW_FLOCK=n start with n birds   GW_HAWKS=n keep n falcons in the sky
//   GW_HOLD=1 button 1 always held, 2 never (to measure how wide the flock spreads)
#include "eng.h"
#include "sounds.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#define MAXB 2000               // birds in the sky at once, the flock and the strays together
#define OWNCAP 1500             // the most the players' flock may hold
#define MAXH 4                  // hunters at once
#define MAXGRP 6                // stray flocks at once
#define MAXP 1600
#define MAXW 10
#define MAXTL 280
#define CS 32                   // the sky is cut into squares this size to find how thick the flock is and which way it flows
#define GXN (SW / CS)
#define GYN (SH / CS)
#define NCELL (GXN * GYN)
#define GROUND 700.0f
#define FLOOR 676.0f            // the lowest a leader flies
#define ROOST_X 515.0f
#define REED_X0 340.0f
#define REED_X1 690.0f
#define NREED 66
#define SCATTER_CD 100          // frames before the flock can be scattered again

#define C_BONE 0xF2EADA
#define C_P1 0xFFD9A0
#define C_P2 0x9FE4FF
#define C_STRAY 0x8E98C4
#define C_RED 0xFF4A3A
#define C_AMBER 0xFFB45E
#define C_GOLD 0xFFE27A
#define C_OWL 0xC9B4FF
#define C_PALE 0xAEB8D0
#define C_HILL 0x35506E

enum { ST_TITLE, ST_PLAY, ST_TALLY };
enum { H_OFF, H_COME, H_HOVER, H_AIM, H_LOCK, H_STOOP, H_RISE, H_FLEE, H_LEAVE, H_OWL };
typedef struct { float x, y, vx, vy, eager; u8 own, ph, flash, pad; } Bird;         // own: 0 or 1, a player's; 2 and up, a stray of flock own - 2
typedef struct { float x, y, vx, vy, fx, fy, cx, cy, bx, by, wx, wy; int in, n, gather, atroost, burst_t, burst_cd, goal_t; } Lead;       // cx, cy: the middle of its flock
typedef struct { int st, t, t0, kind, took, stoops, harried, bite; float x, y, hx, hy, tx, ty, dx, dy, run, nerve, nerve0, face; } Hunter;   // kind 0 falcon, 1 owl
typedef struct { int on, n; float x, y, vx, vy, ph; } Group;
typedef struct { float x, y, vx, vy, size; int life, streak; u32 rgb; } Part;
typedef struct { float x, y; int t; u32 rgb; char s[24]; } Word;
typedef struct { float x0, y0, x1, y1, w; } TLine;

static struct {
    int state, t, et, eve, score, best, best_flock, largest, home, taken, lost, need, kcap, daylen, roostlen, roost, end_t;
    int hawk_gap, aim_gate, stray_t, gale_t, gale_on, gale_dir, tally_t, over, pass, bonus, told, hint_t, banner_t, tick_t, peck_t;
    int skill, autoplay, start_flock, start_eve, force_hawks, games, hold, asked;
    int by_owl, at_roost, dives, hits, drove, joined, scatters, met;      // for tuning, and to read how a person fared from the play log: birds the owl took, birds taken after sunset, dives, dives that took more than two, hunters driven off, strays gathered, scatters, dives met with the flock open
    float spread;                                       // how far, on the whole, a bird is from the middle of its flock
    const char *hint, *why; char banner[32], banner2[40];
    float dx, dy, dmax;                                 // where the flock is thickest: what a falcon aims at
    int nb, np, nw, Lhome[2];
    Lead L[2]; Hunter h[MAXH]; Group g[MAXGRP]; Bird b[MAXB]; Part p[MAXP]; Word w[MAXW];
} G;
static float fc[NCELL], fo[NCELL], fsx[NCELL], fsy[NCELL], dens[NCELL], own_d[NCELL], bsx[NCELL], bsy[NCELL], grx[NCELL], gry[NCELL];
static u16 oc[2][NCELL];
static TLine TL[MAXTL]; static int ntl;
static float wing[256], reed_h[NREED], thin[NCELL];      // thin: where the flock is packed each bird is drawn fainter, or the middle burns out to white

static inline u32 hash(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static inline u32 mix(u32 a, u32 b, float t) { t = e_clampf(t, 0, 1);
    int ar = (int)(a >> 16 & 255), ag = (int)(a >> 8 & 255), ab = (int)(a & 255), br = (int)(b >> 16 & 255), bg = (int)(b >> 8 & 255), bb = (int)(b & 255);
    return (u32)((int)(ar + (br - ar) * t) << 16 | (int)(ag + (bg - ag) * t) << 8 | (int)(ab + (bb - ab) * t)); }
static float hill(float x) { return GROUND + 2 - 7 * sinf(x * 0.0061f + 1.3f) - 4 * sinf(x * 0.019f + 0.4f); }
static int piloted(void) { return E.demo || G.state == ST_TITLE || G.autoplay; }

// What each evening asks and sends. The first is a lesson: one slow falcon, a small number to bring home.
static int need_for(int e, int went_out) { int n = e <= 1 ? 30 : went_out + 10 * (e - 1); return n > 1300 ? 1300 : n; }      // the first evening is a lesson (half of the sixty that set out); after it the flock must come home larger than it went out, by ten more each evening
static int most_falcons(int e) { return 1 + (e >= 3) + (e >= 7); }
static int catch_cap(int e) { return e_clamp(6 + 3 * (e - 1), 6, 36); }             // the most one dive may take
static int aim_time(int e) { return e_clamp(100 - 7 * (e - 1), 42, 100); }          // frames the line follows the flock
static int dive_gap(int e) { static const short gap[13] = { 420, 380, 340, 300, 262, 228, 198, 172, 150, 130, 113, 98, 86 }; return e <= 13 ? gap[e < 1 ? 0 : e - 1] : 76; }
// (frames from one falcon's line setting to the next one's. Only one falcon takes aim at a time, so every dive can be
// answered: this pace, not the number of falcons, is what makes a late evening hard. Below SCATTER_CD, from the
// twelfth evening, some dives cannot be met with a scatter and the flock has to be carried clear.)
static int lock_time(int e) { return e_clamp(30 - 3 * (e - 1), 14, 30); }               // frames the line stands still before the dive

static void sfx(int ev) { if (G.state != ST_TITLE) e_dac(SOUND[ev].seq, SOUND[ev].n, SOUND[ev].rank, 256, SOUND[ev].loud); }      // the title's flock flies in silence
static void tell(int bit, const char *s) { if (G.state == ST_PLAY && !(G.told & bit)) { G.told |= bit; G.hint = s; G.hint_t = 440; } }      // each thing explained once, the first time it is met
static void word(float x, float y, u32 rgb, const char *fmt, ...) {
    if (G.state == ST_TITLE) return;
    Word *w = &G.w[G.nw++ % MAXW]; va_list a; va_start(a, fmt); vsnprintf(w->s, sizeof w->s, fmt, a); va_end(a);
    w->x = e_clampf(x, 70, SW - 70); w->y = e_clampf(y, 110, GROUND - 60); w->t = 80; w->rgb = rgb;
}
static void spray(float x, float y, int n, float v, u32 rgb, int life, float size) {
    for (int i = 0; i < n && G.np < MAXP; i++) { float a = e_frand() * 6.2832f, s = (0.25f + e_frand()) * v; Part *p = &G.p[G.np++];
        p->x = x; p->y = y; p->vx = cosf(a) * s; p->vy = sinf(a) * s; p->life = life / 2 + (int)(e_rnd() % (u32)(life / 2 + 1)); p->rgb = rgb; p->size = size; p->streak = 0; }
}
static Bird *add_bird(float x, float y, float vx, float vy, int own) {
    if (G.nb >= MAXB) return 0;
    Bird *b = &G.b[G.nb++]; u32 r = e_rnd();
    b->x = x; b->y = y; b->vx = vx; b->vy = vy; b->own = (u8)own; b->ph = (u8)r; b->flash = 0; b->pad = 0; b->eager = 0.7f + (float)(r >> 8 & 255) / 425.0f;      // some keen, some slow: that is what draws the flock out into a ribbon
    return b;
}

// ---- an evening, a game
static void new_evening(int flock) {
    G.et = 0; G.home = G.taken = G.lost = 0; G.by_owl = G.at_roost = G.dives = G.hits = G.drove = G.joined = G.scatters = G.met = 0; G.Lhome[0] = G.Lhome[1] = 0; G.need = need_for(G.eve, flock); G.kcap = catch_cap(G.eve);
    G.nb = G.np = 0; G.roost = 0; G.end_t = 0; G.gale_on = 0; G.gale_t = 700 + (int)(e_rnd() % 500); G.daylen = 3300; G.roostlen = G.eve == 1 ? 1500 : 1200;
    G.hawk_gap = G.eve == 1 ? 660 : 420; G.aim_gate = 0; G.stray_t = 40; G.dmax = 0;
    memset(G.h, 0, sizeof G.h); memset(G.g, 0, sizeof G.g); memset(G.w, 0, sizeof G.w); memset(own_d, 0, sizeof own_d);
    int both = G.L[0].in && G.L[1].in;
    for (int k = 0; k < 2; k++) { Lead *L = &G.L[k]; int in = L->in; memset(L, 0, sizeof *L); L->in = in; L->x = both ? (k ? 612.0f : 412.0f) : 512.0f; L->y = 400; L->fx = 1; L->cx = L->wx = L->x; L->cy = L->wy = L->y; }
    if (flock > OWNCAP) flock = OWNCAP;
    for (int i = 0; i < flock; i++)                      // the flock lifts out of the reeds it slept in
        add_bird(REED_X0 + e_frand() * (REED_X1 - REED_X0), GROUND - 6 - e_frand() * 26, (e_frand() - 0.5f) * 3, -2.5f - e_frand() * 3.5f, both ? (i & 1) : (G.L[1].in && !G.L[0].in));
    if (G.state == ST_PLAY) { snprintf(G.banner, sizeof G.banner, "EVENING %d", G.eve); snprintf(G.banner2, sizeof G.banner2, "BRING HOME %d", G.need); G.banner_t = 210; }
}
static struct { u32 magic; int best, best_flock; } K;             // what the cabinet keeps between visits: the best score and the largest flock brought home (a small file beside the game file, eng.h e_keep_save)
static void keep_best(void) {                                    // never from a run with the computer leading
    if (E.demo || G.autoplay || (G.best <= K.best && G.best_flock <= K.best_flock)) return;
    if (G.best > K.best) K.best = G.best; if (G.best_flock > K.best_flock) K.best_flock = G.best_flock; e_keep_save(&K, sizeof K);
}
static void new_game(int state, int who) {
    G.state = state; G.eve = 1; G.score = 0; G.largest = 0; G.told = 0; G.hint_t = 0; G.banner_t = 0; G.over = 0; G.L[0].in = G.L[1].in = 0;
    if (state == ST_TITLE) { G.L[0].in = 1; new_evening(260); G.et = 240; return; }      // behind the title the computer leads a flock
    G.L[who].in = 1; if (G.autoplay == 2) G.L[1 - who].in = 1;
    G.eve = G.start_eve; new_evening(G.start_flock); G.games++;
    e_note("new game %d, evening %d, flock %d, skill %d", G.games, G.eve, G.start_flock, G.skill);
}
static void join(int k) {                                // the second player takes every other bird
    Lead *L = &G.L[k], *o = &G.L[1 - k]; memset(L, 0, sizeof *L); L->in = 1; L->x = e_clampf(o->x + (k ? 60 : -60), 40, SW - 40); L->y = o->y; L->fx = 1; L->cx = L->wx = L->x; L->cy = L->wy = L->y;
    int flip = 0; for (int i = 0; i < G.nb; i++) if (G.b[i].own == 1 - k && (flip ^= 1)) { G.b[i].own = (u8)k; G.b[i].flash = 30; }
    sfx(S_START); e_note("player %d joins", k + 1);
}
static void end_evening(int over, const char *why) {
    if (G.state == ST_TITLE) { new_game(ST_TITLE, 0); return; }
    G.lost = G.L[0].n + G.L[1].n; G.nb = 0; G.np = 0; memset(G.h, 0, sizeof G.h); memset(G.g, 0, sizeof G.g); memset(own_d, 0, sizeof own_d); G.gale_on = 0; G.hint_t = 0; G.banner_t = 0;
    G.pass = !over && G.home >= G.need; G.over = !G.pass; G.why = why ? why : G.home ? "TOO FEW TO LAST THE NIGHT" : "NO ONE CAME HOME";
    G.bonus = G.pass && G.taken == 0 && G.lost == 0 ? 1000 * G.eve : 0; G.score += G.home * 10 * G.eve + G.bonus;
    if (G.home > G.best_flock) G.best_flock = G.home;
    G.state = ST_TALLY; G.tally_t = 0; sfx(G.pass ? S_NIGHT : S_OVER);
    e_note("evening %d ends: home %d of %d needed, taken %d, lost to the night %d, largest flock %d, score %d%s; of the taken %d by the owl and %d after sunset; %d dives, %d took birds; %d hunters driven off; %d strays gathered, %d scatters, %d dives met with the flock open", G.eve, G.home, G.need, G.taken, G.lost, G.largest, G.score, G.over ? ", GAME OVER" : "", G.by_owl, G.at_roost, G.dives, G.hits, G.drove, G.joined, G.scatters, G.met);
}

// ---- how thick the flock is and which way it flows, square by square
static void blur(const float *in, float *out) {
    for (int y = 0; y < GYN; y++) for (int x = 0; x < GXN; x++) { float s = 0;
        for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { int xx = e_clamp(x + i, 0, GXN - 1), yy = e_clamp(y + j, 0, GYN - 1); s += in[yy * GXN + xx] * (float)((2 - (i != 0)) * (2 - (j != 0))); }
        out[y * GXN + x] = s / 16.0f; }
}
static void fields(void) {
    memset(fc, 0, sizeof fc); memset(fo, 0, sizeof fo); memset(fsx, 0, sizeof fsx); memset(fsy, 0, sizeof fsy); memset(oc, 0, sizeof oc);
    for (int i = 0; i < G.nb; i++) { const Bird *b = &G.b[i]; int c = e_clamp((int)b->y / CS, 0, GYN - 1) * GXN + e_clamp((int)b->x / CS, 0, GXN - 1);
        fc[c] += 1; fsx[c] += b->vx; fsy[c] += b->vy; if (b->own < 2) { fo[c] += 1; oc[b->own][c]++; } }
    blur(fc, dens); blur(fo, own_d); blur(fsx, bsx); blur(fsy, bsy);
    int best = -1; float bm = 0.2f;
    for (int y = 0; y < GYN; y++) for (int x = 0; x < GXN; x++) { int c = y * GXN + x;
        grx[c] = (dens[y * GXN + (x < GXN - 1 ? x + 1 : x)] - dens[y * GXN + (x > 0 ? x - 1 : x)]) * 0.5f;
        gry[c] = (dens[(y < GYN - 1 ? y + 1 : y) * GXN + x] - dens[(y > 0 ? y - 1 : y) * GXN + x]) * 0.5f;
        if (own_d[c] > bm) { bm = own_d[c]; best = c; } }
    G.dmax = 0;
    if (best >= 0) { int bx = best % GXN, by = best / GXN; float sw = 0, sx = 0, sy = 0;
        for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { int xx = bx + i, yy = by + j; if (xx < 0 || yy < 0 || xx >= GXN || yy >= GYN) continue; float w = own_d[yy * GXN + xx]; sw += w; sx += w * (xx + 0.5f) * CS; sy += w * (yy + 0.5f) * CS; }
        G.dx = sx / sw; G.dy = sy / sw; G.dmax = bm; }
}

// ---- the birds. Each one: head for its leader, turn the way its neighbours fly, move out of the crush. Nothing else.
static void drop_bird(int i) { G.b[i] = G.b[--G.nb]; }
static void birds_frame(void) {
    float sx[2] = { 0, 0 }, sy[2] = { 0, 0 }, sq = 0; int n[2] = { 0, 0 }, budget[2];
    for (int k = 0; k < 2; k++) budget[k] = G.L[k].atroost ? 3 + G.L[k].n / 100 : 0;      // how many may drop into the reeds this frame: a pour, not a blink
    float gale = G.gale_on > 0 ? G.gale_dir * 0.16f * sinf(3.14159f * G.gale_on / 200.0f) : 0;
    for (int i = 0; i < G.nb; i++) {
        Bird *b = &G.b[i]; float tx, ty, ks, amax, kp, kal, vmin, vmax; int burst = 0, mine = b->own < 2, down = 0;
        if (mine) { const Lead *L = &G.L[b->own]; burst = L->burst_t > 0;
            if (L->atroost) { tx = REED_X0 + 20 + (b->ph / 255.0f) * (REED_X1 - REED_X0 - 40); ty = GROUND + 10; ks = 0.004f; amax = 0.5f; kp = 0.02f; kal = 0.02f; vmin = 2.2f; vmax = 6.5f; down = 1; }
            else if (L->gather) { tx = L->x; ty = L->y; ks = 0.007f; amax = 0.62f; kp = 0.045f; kal = 0.03f; vmin = 2.0f; vmax = 8.4f; }
            else { tx = L->x; ty = L->y; ks = 0.0022f; amax = 0.34f; kp = 0.06f; kal = 0.05f; vmin = 2.4f; vmax = 7.4f; } }
        else { const Group *g = &G.g[b->own - 2]; tx = g->x; ty = g->y; ks = 0.004f; amax = 0.22f; kp = 0.06f; kal = 0.05f; vmin = 1.5f; vmax = 3.6f; }
        int c = e_clamp((int)b->y / CS, 0, GYN - 1) * GXN + e_clamp((int)b->x / CS, 0, GXN - 1);
        float dx = tx - b->x, dy = ty - b->y, d = sqrtf(dx * dx + dy * dy) + 0.01f, ax = 0, ay = 0;
        if (!burst) { float a = fminf(amax, ks * d) * b->eager; ax = dx / d * a; ay = dy / d * a;
            if (dens[c] > 0.05f) { ax += kal * (bsx[c] / dens[c] - b->vx); ay += kal * (bsy[c] / dens[c] - b->vy); } }
        if (!burst) { ax -= kp * grx[c]; ay -= kp * gry[c]; }      // (scattered birds are not pushed by the crush, or they would drift straight back into the lane they opened)
        ax += gale;
        if (b->x < 24) ax += 0.5f; else if (b->x > SW - 24) ax -= 0.5f;
        if (b->y < 20) ay += 0.5f; else if (b->y > GROUND - 16 && !down) ay -= 0.5f;
        u32 r = e_rnd(); ax += ((int)(r & 255) - 128) * 0.0006f; ay += ((int)(r >> 8 & 255) - 128) * 0.0006f;      // and a little of its own mind
        b->vx += ax; b->vy += ay; if (burst) { b->vx *= 0.965f; b->vy *= 0.965f; }
        float v = sqrtf(b->vx * b->vx + b->vy * b->vy) + 0.001f;
        if (v > vmax) { b->vx *= vmax / v; b->vy *= vmax / v; } else if (v < vmin && !burst) { b->vx *= vmin / v; b->vy *= vmin / v; }      // a bird cannot stand still, so a flock with nowhere to go wheels
        b->x += b->vx; b->y += b->vy; if (b->flash) b->flash--;
        if (!mine) continue;
        if (b->x < 6) { b->x = 6; if (b->vx < 0) b->vx *= -0.5f; } else if (b->x > SW - 6) { b->x = SW - 6; if (b->vx > 0) b->vx *= -0.5f; }      // the edges of the sky and the ground hold the flock
        if (b->y < 6) { b->y = 6; if (b->vy < 0) b->vy *= -0.5f; } else if (b->y > (down ? GROUND + 6 : GROUND - 8)) { b->y = down ? GROUND + 6 : GROUND - 8; if (b->vy > 0) b->vy *= -0.5f; }
        int gone = 0;
        for (int j = 0; j < MAXH && !gone; j++) { Hunter *h = &G.h[j]; if (h->st == H_OFF || h->st == H_FLEE || h->st == H_LEAVE) continue;
            float hx = b->x - h->x, hy = b->y - h->y, d2 = hx * hx + hy * hy;
            if (h->st == H_STOOP) { if (d2 < 30 * 30 && h->took < G.kcap) { if (h->took++ == 0) sfx(S_TAKEN); gone = 1; } }
            else if (h->kind == 1 && d2 < 26 * 26 && !h->bite) { h->bite = G.eve <= 2 ? 8 : 4; h->took++; G.by_owl++; gone = 1; if (G.t - G.peck_t >= 16) { G.peck_t = G.t; sfx(S_PECK); } }      // the owl takes what brushes it, one at a time
            else if (d2 < 60 * 60 && G.L[b->own].gather && (h->st == H_RISE || h->kind == 1)) h->harried++; }      // only a flock held tight harries, and a falcon only while it climbs back winded
        if (gone) { G.taken++; if (G.roost) G.at_roost++; spray(b->x, b->y, 2, 2.2f, C_BONE, 46, 2.5f); drop_bird(i--); continue; }
        if (budget[b->own] > 0 && b->y > GROUND - 46 && b->x > REED_X0 && b->x < REED_X1) {       // down among the reeds: home
            budget[b->own]--; G.home++; G.Lhome[b->own]++; if (G.t - G.tick_t >= 6) { G.tick_t = G.t; sfx(S_SETTLE); } drop_bird(i--); continue; }
        sx[b->own] += b->x; sy[b->own] += b->y; n[b->own]++; sq += (b->x - G.L[b->own].cx) * (b->x - G.L[b->own].cx) + (b->y - G.L[b->own].cy) * (b->y - G.L[b->own].cy);
    }
    for (int k = 0; k < 2; k++) { Lead *L = &G.L[k]; L->n = n[k]; if (n[k]) { L->cx = sx[k] / n[k]; L->cy = sy[k] / n[k]; } else { L->cx = L->x; L->cy = L->y; } }
    if (n[0] + n[1] > G.largest) G.largest = n[0] + n[1];
    G.spread = n[0] + n[1] ? sqrtf(sq / (n[0] + n[1])) : 0;
}

// ---- the computer at the stick, for the title and for tuning. It moves the stick eight ways, as a person must.
// Skill 0 plays as a newcomer: sees a falcon only once its line has set, scatters less than half the time, never drives
// a hunter off, goes for strays only when they pass near. Skill 1 sees the line a half second in. Skill 2 is sharp.
static void pilot(int k, float *mx, float *my, int *gather, int *burst) {
    Lead *L = &G.L[k]; int skill = G.state == ST_TITLE ? 1 : G.skill; *mx = *my = 0; *gather = *burst = 0;
    float cx = L->n ? L->cx : L->x, cy = L->n ? L->cy : L->y, gx, gy;
    for (int j = 0; j < MAXH; j++) { const Hunter *h = &G.h[j]; if (h->kind || (h->st != H_AIM && h->st != H_LOCK && h->st != H_STOOP)) continue;
        int seen = h->st == H_STOOP || (h->st == H_LOCK && (skill > 0 || h->t0 - h->t >= 8)) || (h->st == H_AIM && skill > 0 && h->t0 - h->t >= (skill > 1 ? 10 : 30));
        if (!seen) continue;
        float dx = h->tx - h->x, dy = h->ty - h->y, d = hypotf(dx, dy) + 0.01f; dx /= d; dy /= d;
        if (L->n && G.dmax > 0) { int c = e_clamp((int)h->ty / CS, 0, GYN - 1) * GXN + e_clamp((int)h->tx / CS, 0, GXN - 1); if (!oc[k][c] && oc[1 - k][c]) continue; }      // aimed at the other player's flock
        float rx = cx - h->x, ry = cy - h->y, side = dx * ry - dy * rx;                                    // which side of the line the flock's middle is on
        float px = -dy, py = dx; if (side < 0) { px = -px; py = -py; }                                   // straight away from the line
        if (fabsf(side) < 20 && px * (SW / 2 - L->x) + py * (380 - L->y) < 0) { px = -px; py = -py; }     // on the line itself: towards the middle of the sky
        if (L->x + px * 130 < 40 || L->x + px * 130 > SW - 40 || L->y + py * 130 < 40 || L->y + py * 130 > FLOOR - 10) { px = -px; py = -py; }      // not into a wall
        *mx = fabsf(px) > 0.38f ? (px > 0 ? 1.0f : -1.0f) : 0; *my = fabsf(py) > 0.38f ? (py > 0 ? 1.0f : -1.0f) : 0;
        if (h->st != H_AIM && !L->burst_cd && L->n > 6 && (int)(hash((u32)(h->stoops * 31 + j * 7 + G.eve * 131 + k + G.games * 977)) % 100) < (skill == 0 ? 45 : skill == 1 ? 80 : 100)) *burst = 1;
        if (skill > 1 && L->burst_cd && !*burst) *gather = 1;                                             // a sharp player with no scatter to hand pulls the flock tight and carries it clear
        return; }
    const Hunter *prey = 0; float pd = 520;               // a hunter that can be driven off
    if (skill > 0 && L->n >= 25) for (int j = 0; j < MAXH; j++) { const Hunter *h = &G.h[j]; if (h->st != H_RISE && h->st != H_OWL) continue;
        float d = hypotf(h->x - L->x, h->y - L->y); if (d < pd) { pd = d; prey = h; } }
    if (G.roost && prey && (prey->kind == 0 || G.et > G.daylen + G.roostlen - 480)) prey = 0;         // at sunset only the owl is worth the time, and not for long
    if (prey) { gx = prey->x; gy = prey->y; *gather = 1; }
    else if (G.roost && L->n > 0) { gx = ROOST_X; gy = GROUND - 60; }
    else { const Group *bg = 0; float bd = skill ? 3000 : 430;
        for (int i = 0; i < MAXGRP; i++) { const Group *g = &G.g[i]; if (!g->on) continue; float d = hypotf(g->x - L->x, g->y - L->y); if (d < bd) { bd = d; bg = g; } }
        if (bg) { gx = e_clampf(bg->x + bg->vx * 25, 40, SW - 40); gy = e_clampf(bg->y, 40, FLOOR); }
        else { if (--L->goal_t <= 0 || hypotf(L->wx - L->x, L->wy - L->y) < 30) { L->goal_t = 120 + (int)(e_rnd() % 160); L->wx = 140 + e_frand() * 744; L->wy = 110 + e_frand() * 400; }
            gx = L->wx; gy = L->wy; } }
    float dx = gx - L->x, dy = gy - L->y, d = hypotf(dx, dy);
    if (d > 12) { *mx = fabsf(dx) > 0.38f * d ? (dx > 0 ? 1.0f : -1.0f) : 0; *my = fabsf(dy) > 0.38f * d ? (dy > 0 ? 1.0f : -1.0f) : 0; }
}

// ---- the leaders
static void scatter(int k) {
    Lead *L = &G.L[k]; float cx = L->cx, cy = L->cy;
    if (G.dmax > 0) { int c = e_clamp((int)G.dy / CS, 0, GYN - 1) * GXN + e_clamp((int)G.dx / CS, 0, GXN - 1); if (oc[k][c] >= oc[1 - k][c]) { cx = G.dx; cy = G.dy; } }      // open the hole where the flock is thickest: that is where a falcon aims
    for (int i = 0; i < G.nb; i++) { Bird *b = &G.b[i]; if (b->own != k) continue;
        float dx = b->x - cx, dy = b->y - cy, d = sqrtf(dx * dx + dy * dy); if (d < 1) { float a = e_frand() * 6.2832f; dx = cosf(a); dy = sinf(a); d = 1; }
        float s = 6.5f + e_frand() * 3; b->vx = dx / d * s + (e_frand() - 0.5f) * 2; b->vy = dy / d * s + (e_frand() - 0.5f) * 2;
        for (int j = 0; j < MAXH; j++) { const Hunter *h = &G.h[j]; if (h->kind || (h->st != H_AIM && h->st != H_LOCK && h->st != H_STOOP)) continue;      // and away from any line a falcon has drawn: the flock parts and leaves it a lane
            float lx = h->dx, ly = h->dy; if (h->st != H_STOOP) { lx = h->tx - h->x; ly = h->ty - h->y; float l = sqrtf(lx * lx + ly * ly) + 0.01f; lx /= l; ly /= l; }
            float rx = b->x - h->x, ry = b->y - h->y, side = lx * ry - ly * rx; if (lx * rx + ly * ry < -30 || fabsf(side) > 140) continue;
            float t = e_clampf(1 - (fabsf(side) - 50) / 90, 0, 1), sg = side < 0 || (side == 0 && (b->ph & 1)) ? -1.0f : 1.0f, sp = 7 + (b->ph & 31) * 0.08f;      // near the line, straight out sideways and nothing else: a push out from the middle as well could cancel it and leave a bird standing in the lane
            b->vx = b->vx * (1 - t) + (-ly * sg * sp + lx * ((b->ph >> 5) - 3.5f) * 0.3f) * t; b->vy = b->vy * (1 - t) + (lx * sg * sp + ly * ((b->ph >> 5) - 3.5f) * 0.3f) * t; } }
    L->burst_t = 26; L->burst_cd = SCATTER_CD; G.scatters++; L->bx = cx; L->by = cy; sfx(S_SCATTER);
}
static void lead_frame(int k) {
    Lead *L = &G.L[k]; if (!L->in) return; float mx = 0, my = 0; int gather = 0, burst = 0;
    if (piloted()) { pilot(k, &mx, &my, &gather, &burst); if (G.hold) gather = G.hold == 1; }
    else { u16 p = E.pad[k]; mx = (float)((p & P_RIGHT ? 1 : 0) - (p & P_LEFT ? 1 : 0)); my = (float)((p & P_DOWN ? 1 : 0) - (p & P_UP ? 1 : 0)); gather = (p & P_B1) != 0; burst = (E.hit[k] & P_B2) != 0; }
    float l = hypotf(mx, my); if (l > 0) { mx /= l; my /= l; }
    L->vx += (mx * 5.6f - L->vx) * 0.22f; L->vy += (my * 5.6f - L->vy) * 0.22f;
    L->x = e_clampf(L->x + L->vx, 28, SW - 28); L->y = e_clampf(L->y + L->vy, 30, FLOOR);
    float v = hypotf(L->vx, L->vy); if (v > 0.6f) { L->fx += (L->vx / v - L->fx) * 0.3f; L->fy += (L->vy / v - L->fy) * 0.3f; float f = hypotf(L->fx, L->fy); if (f > 0.01f) { L->fx /= f; L->fy /= f; } else L->fx = 1; }
    L->gather = gather; if (L->burst_cd > 0) L->burst_cd--;
    if (L->burst_t > 0) { int held = 0; for (int j = 0; j < MAXH; j++) if (G.h[j].kind == 0 && (G.h[j].st == H_LOCK || G.h[j].st == H_STOOP)) held = 1;
        if (!(held && L->burst_t <= 12)) L->burst_t--; }      // a scattered flock stays open while a falcon's line is set or it is diving, so a quick hand is never punished
    L->atroost = G.roost && hypotf(L->x - ROOST_X, L->y - (GROUND - 40)) < 230;
    if (burst && !L->burst_cd && L->n > 0) scatter(k);
}

// ---- the hunters
static void aim_at(Hunter *h, int snap) {                // the thickest of the flock, or the last bird left
    float tx = h->tx, ty = h->ty;
    if (G.dmax > 0) { tx = G.dx; ty = G.dy; }
    else { float bd = 1e9f; for (int k = 0; k < 2; k++) if (G.L[k].in) { float d = hypotf(G.L[k].x - h->x, G.L[k].y - h->y); if (d < bd) { bd = d; tx = G.L[k].x; ty = G.L[k].y; } } }
    if (snap) { h->tx = tx; h->ty = ty; } else { h->tx += (tx - h->tx) * 0.14f; h->ty += (ty - h->ty) * 0.14f; }
}
static void spawn_falcon(void) {                         // (it hovers clear of the flock count on the left and the score on the right)
    for (int j = 0; j < MAXH; j++) { Hunter *h = &G.h[j]; if (h->st != H_OFF) continue;
        memset(h, 0, sizeof *h); h->st = H_COME; h->x = 100 + e_frand() * 824; h->y = -50; h->hx = 250 + e_frand() * 640; h->hy = 62 + e_frand() * 90; h->nerve = h->nerve0 = 50 + 40 * G.eve; h->face = 1.5708f; return; }
}
static void spawn_owl(void) {
    for (int j = 0; j < MAXH; j++) { Hunter *h = &G.h[j]; if (h->st != H_OFF) continue;
        memset(h, 0, sizeof *h); h->st = H_OWL; h->kind = 1; h->dx = e_rnd() & 1 ? 1.0f : -1.0f; h->x = h->dx > 0 ? -70.0f : SW + 70.0f; h->y = 540; h->nerve = h->nerve0 = 60 + 20 * G.eve;
        sfx(S_OWL); tell(16, "AN OWL HUNTS THE REEDS.  SLIP PAST IT OR DRIVE IT OFF."); return; }
}
static void hunter_frame(int j) {
    Hunter *h = &G.h[j]; if (h->st == H_OFF) return;
    int own = G.L[0].n + G.L[1].n; if (h->bite > 0) h->bite--;
    if (G.roost && !own && G.home > 0 && h->kind == 0 && h->st != H_STOOP && h->st != H_FLEE) h->st = H_LEAVE;      // every bird is down: nothing left to hunt
    switch (h->st) {
    case H_COME: case H_RISE: {
        float sp = h->st == H_COME ? 5.0f : e_clampf(2.3f + 0.17f * G.eve, 2.3f, 4.2f); if (h->harried) sp *= 0.6f;      // harried, it labours
        float dx = h->hx - h->x, dy = h->hy - h->y, d = hypotf(dx, dy);
        if (d < sp + 1) { h->x = h->hx; h->y = h->hy;
            if (h->st == H_RISE && (h->stoops >= 4 + G.eve / 2 || (G.roost && G.eve <= 3))) { h->st = H_LEAVE; break; }     // it has had its fill, or the light has gone
            h->st = H_HOVER; h->t = e_clamp(110 - 8 * G.eve, 40, 110) + (int)(e_rnd() % 50); }
        else { h->x += dx / d * sp; h->y += dy / d * sp; h->face = atan2f(dy, dx); }
        break; }
    case H_HOVER:
        h->x = h->hx + sinf(G.t * 0.04f + j) * 14; h->y = h->hy + cosf(G.t * 0.05f + j) * 6; h->face = 1.5708f + sinf(G.t * 0.02f + j) * 0.5f;
        if (G.roost && G.eve <= 2) { h->st = H_LEAVE; break; }
        if (h->t > 0) h->t--;
        int busy = G.aim_gate > 0; for (int q = 0; q < MAXH; q++) if (G.h[q].st == H_AIM || G.h[q].st == H_LOCK) busy = 1;      // falcons take aim one at a time
        if (h->t <= 0 && !busy) { h->st = H_AIM; h->t = h->t0 = aim_time(G.eve); aim_at(h, 1); sfx(S_CRY); tell(2, "THE FALCON DIVES ALONG ITS LINE.  BUTTON 2 SCATTERS THE FLOCK."); }
        break;
    case H_AIM:
        aim_at(h, 0); h->face = atan2f(h->ty - h->y, h->tx - h->x);
        if (hypotf(h->tx - h->x, h->ty - h->y) < 150) h->t--;      // a flock under its beak hurries it
        if (--h->t <= 0) { h->st = H_LOCK; h->t = h->t0 = lock_time(G.eve); G.aim_gate = dive_gap(G.eve) - aim_time(G.eve); sfx(S_LOCK); }
        break;
    case H_LOCK:
        if (--h->t <= 0) { float dx = h->tx - h->x, dy = h->ty - h->y, d = hypotf(dx, dy) + 0.01f; h->dx = dx / d; h->dy = dy / d; h->run = d + 230; h->took = 0; h->st = H_STOOP; sfx(S_STOOP); if (G.L[0].burst_t > 0 || G.L[1].burst_t > 0) G.met++; }
        break;
    case H_STOOP:
        h->x += h->dx * 19; h->y += h->dy * 19; h->run -= 19;
        if (G.np < MAXP) { Part *p = &G.p[G.np++]; p->x = h->x; p->y = h->y; p->vx = -h->dx * 2; p->vy = -h->dy * 2; p->life = 16; p->rgb = C_RED; p->size = 5; p->streak = 0; }
        if (!own && !G.home && G.state == ST_PLAY) for (int k = 0; k < 2; k++) if (G.L[k].in && hypotf(G.L[k].x - h->x, G.L[k].y - h->y) < 28) { spray(h->x, h->y, 30, 5, C_BONE, 50, 3); end_evening(1, "THE LAST ONE IS TAKEN"); return; }
        if (h->run <= 0 || h->y > GROUND - 24 || h->y < 8 || h->x < 8 || h->x > SW - 8) {
            if (h->took) word(h->x, h->y - 34, C_RED, "%d TAKEN", h->took); else if (own) word(h->x, h->y - 34, C_BONE, "MISSED");
            e_note("dive took %d of a flock of %d", h->took, own + h->took);
            h->stoops++; G.dives++; if (h->took > 2) G.hits++; h->st = H_RISE; h->hx = 250 + e_frand() * 640; h->hy = 62 + e_frand() * 90;
            tell(4, "WHILE IT CLIMBS, HOLD BUTTON 1 AND DRIVE THE FLOCK THROUGH IT."); }
        break;
    case H_FLEE: case H_LEAVE:
        h->y -= h->st == H_FLEE ? 8 : 5; h->x += h->x < SW / 2 ? -3 : 3; h->face = -1.5708f; if (h->y < -80) h->st = H_OFF;
        break;
    case H_OWL: {                                        // back and forth over the reeds, low and slow
        float gx = h->dx > 0 ? REED_X1 + 50 : REED_X0 - 50, gy = 596 + 22 * sinf(G.t * 0.03f), sp = e_clampf(1.6f + 0.1f * G.eve, 1.6f, 2.8f) * (h->harried ? 0.5f : 1.0f);
        float dx = gx - h->x, dy = gy - h->y, d = hypotf(dx, dy) + 0.01f; h->x += dx / d * sp; h->y += dy / d * sp * 0.6f; h->face = atan2f(dy * 0.3f, dx);
        if (fabsf(dx) < 6) h->dx = -h->dx;
        break; }
    }
    if (h->st != H_STOOP && h->st != H_FLEE && h->st != H_LEAVE && h->st != H_OFF) {      // the flock all about it breaks its nerve
        if (h->harried > 0) { h->nerve -= fminf((float)h->harried, 40) * 0.06f; if (G.t % 7 == 0) sfx(S_MOB); if (G.t % 2 == 0) spray(h->x, h->y, 1, 4, C_AMBER, 18, 3);
            if (h->nerve <= 0) { int pts = (h->kind ? 300 : 500) * G.eve; G.score += pts; word(h->x, h->y - 44, C_GOLD, "+%d", pts); sfx(S_DRIVEN); spray(h->x, h->y, 40, 6, C_BONE, 40, 3); h->st = H_FLEE; G.drove++; if (h->kind == 0 && G.aim_gate < 300) G.aim_gate = 300;      // seeing a falcon off buys five seconds of peace
                e_note("%s driven off, evening %d", h->kind ? "owl" : "falcon", G.eve); } }
        else if (h->nerve < h->nerve0) h->nerve += 0.06f;
    }
    h->harried = 0;
}

// ---- the strays: small flocks crossing the sky, yours for the gathering
static void spawn_group(void) {
    if (G.L[0].n + G.L[1].n > OWNCAP - 80) return;
    for (int gi = 0; gi < MAXGRP; gi++) { Group *g = &G.g[gi]; if (g->on) continue;
        int n = e_clamp(6 + (int)(e_rnd() % 7) + G.eve, 6, 40), side = (int)(e_rnd() % 5);
        if (side < 2) { g->x = -40; g->y = 90 + e_frand() * 430; g->vx = 1.3f; g->vy = (e_frand() - 0.5f) * 0.4f; }
        else if (side < 4) { g->x = SW + 40; g->y = 90 + e_frand() * 430; g->vx = -1.3f; g->vy = (e_frand() - 0.5f) * 0.4f; }
        else { g->x = 150 + e_frand() * 724; g->y = -40; g->vx = e_rnd() & 1 ? 1.0f : -1.0f; g->vy = 0.7f; }
        g->on = 1; g->n = n; g->ph = e_frand() * 6;
        for (int i = 0; i < n; i++) add_bird(g->x + (e_frand() - 0.5f) * 50, g->y + (e_frand() - 0.5f) * 50, g->vx * 2, g->vy * 2, 2 + gi);
        tell(1, "FLY THROUGH THE STRAYS.  THEY JOIN YOUR FLOCK."); return; }
}
static void take_group(int gi, int k) {
    Group *g = &G.g[gi]; int n = 0, own = G.L[0].n + G.L[1].n;
    for (int i = 0; i < G.nb; i++) { Bird *b = &G.b[i]; if (b->own != 2 + gi) continue; if (own + n < OWNCAP) { b->own = (u8)k; b->flash = 30; n++; } else drop_bird(i--); }
    g->on = 0; G.L[k].n += n; G.joined += n; G.score += 10 * n; word(g->x, g->y - 26, k ? C_P2 : C_P1, "+%d", n); sfx(S_JOIN); spray(g->x, g->y, 14, 3, C_BONE, 22, 2.5f);
}
static void groups_frame(void) {
    for (int gi = 0; gi < MAXGRP; gi++) { Group *g = &G.g[gi]; if (!g->on) continue;
        g->ph += 0.025f; g->x += g->vx; g->y += g->vy + sinf(g->ph) * 0.5f; if (g->y > 540 && g->vy > 0) g->vy = 0;
        int who = -1; float bd = 76;
        for (int k = 0; k < 2; k++) if (G.L[k].in) { float d = hypotf(G.L[k].x - g->x, G.L[k].y - g->y); if (d < bd) { bd = d; who = k; } }
        if (who < 0) { int c = e_clamp((int)g->y / CS, 0, GYN - 1) * GXN + e_clamp((int)g->x / CS, 0, GXN - 1); if (own_d[c] >= 4) who = oc[1][c] > oc[0][c]; }      // or the body of a flock sweeps them up
        if (who >= 0) { take_group(gi, who); continue; }
        if (g->x < -90 || g->x > SW + 90 || g->y < -90) { for (int i = 0; i < G.nb; i++) if (G.b[i].own == 2 + gi) drop_bird(i--); g->on = 0; } }
}

// ---- one sixtieth of a second of sky
static void sunset(void) {
    G.roost = 1; sfx(S_SUNSET); snprintf(G.banner, sizeof G.banner, "SUNSET"); snprintf(G.banner2, sizeof G.banner2, "FLY DOWN TO THE REEDS"); G.banner_t = 230;
    if (G.eve >= 2) spawn_owl();
}
static void sim(void) {
    G.et++;
    if (!G.roost && G.et >= G.daylen) sunset();
    lead_frame(0); lead_frame(1); if (G.aim_gate > 0) G.aim_gate--;
    if (!G.roost && --G.stray_t <= 0) { spawn_group(); G.stray_t = e_clamp(330 - 12 * G.eve, 210, 330); }
    int falcons = 0; for (int j = 0; j < MAXH; j++) if (G.h[j].st != H_OFF && G.h[j].kind == 0) falcons++;
    if (falcons < (G.force_hawks ? G.force_hawks : most_falcons(G.eve)) && !(G.roost && G.eve <= 3) && --G.hawk_gap <= 0) { spawn_falcon(); G.hawk_gap = G.force_hawks ? 60 : e_clamp(520 - 40 * G.eve, 180, 520); }
    if (G.eve >= 2 && !G.roost && !G.gale_on && --G.gale_t <= 0) { G.gale_on = 200; G.gale_dir = e_rnd() & 1 ? 1 : -1; G.gale_t = 840 + (int)(e_rnd() % 480); sfx(S_GALE); tell(32, "A GALE.  HOLD BUTTON 1 TO KEEP THE FLOCK CLOSE."); }
    if (G.gale_on > 0) { G.gale_on--; for (int i = 0; i < 1 && G.np < MAXP; i++) { Part *p = &G.p[G.np++]; p->x = G.gale_dir > 0 ? -10.0f : SW + 10.0f; p->y = e_frand() * GROUND; p->vx = G.gale_dir * (13 + e_frand() * 6); p->vy = 0; p->life = 84; p->rgb = 0x9FB8D8; p->size = 2; p->streak = 1; } }
    fields(); birds_frame();
    for (int j = 0; j < MAXH; j++) { hunter_frame(j); if (G.state == ST_TALLY) return; }
    groups_frame();
    int own = G.L[0].n + G.L[1].n, strays = 0; for (int i = 0; i < MAXGRP; i++) strays += G.g[i].on;
    if (G.roost) {                                       // the evening ends at full dark, or sooner once every bird is down
        if (own == 0 && (G.home > 0 || !strays)) G.end_t++; else G.end_t = 0;
        if (G.et >= G.daylen + G.roostlen || G.end_t > 100) { end_evening(0, 0); return; } }
    if (G.et % 600 == 0 || (G.hold && G.et % 120 == 0)) e_note("evening %d at %d s: flock %d (largest %d, spread %.0f), home %d of %d, taken %d, hunters %d, strays %d, score %d", G.eve, G.et / 60, own, G.largest, G.spread, G.home, G.need, G.taken, falcons, strays, G.score);
}
static void g_frame(void) {
    G.t++;
    if (G.banner_t > 0) G.banner_t--; if (G.hint_t > 0) G.hint_t--;
    int w = 0; for (int i = 0; i < G.np; i++) { Part *p = &G.p[i]; p->x += p->vx; p->y += p->vy; if (!p->streak) { p->vx *= 0.95f; p->vy = p->vy * 0.95f + 0.03f; } if (--p->life > 0) G.p[w++] = *p; } G.np = w;
    for (int i = 0; i < MAXW; i++) if (G.w[i].t > 0) { G.w[i].t--; G.w[i].y -= 0.5f; }
    int press = (E.hit[0] | E.hit[1]) & (P_ANY | P_START);
    if (G.state == ST_TITLE) {
        for (int k = 0; k < 2; k++) if (!E.demo && (E.hit[k] & (P_ANY | P_START))) { new_game(ST_PLAY, k); sfx(S_START); return; }
    } else if (G.state == ST_TALLY) {
        if (e_table_busy()) return;                                                       // letters for the table are asked for when the last tally has been read
        G.tally_t++;
        if (G.tally_t > (G.over ? 780 : 460) || (G.tally_t > 110 && press) || (piloted() && G.tally_t > 150)) {
            if (G.over && !G.asked) { G.asked = 1; if (!E.demo && !G.autoplay && e_table_take(G.score, 2)) return; }
            if (G.over) { G.asked = 0; if (G.score > G.best) G.best = G.score; keep_best(); if (G.autoplay) new_game(ST_PLAY, 0); else new_game(ST_TITLE, 0); }
            else { int flock = G.home; G.eve++; G.state = ST_PLAY; new_evening(flock); sfx(S_START); } }
        return;
    } else for (int k = 0; k < 2; k++) if (!G.L[k].in && !piloted() && (E.hit[k] & (P_ANY | P_START))) join(k);
    sim();
}

static void g_init(void) {
    E.glow_near = 0.7f; E.glow_wide = 1.3f; E.music = 0; e_snd_game = e_dac_mix; e_dac_back(0, 0);
    for (int i = 0; i < 256; i++) wing[i] = 0.62f + 0.38f * sinf(i * 6.2832f / 256.0f);
    for (int i = 0; i < NREED; i++) reed_h[i] = 30 + (float)(hash((u32)i * 911u) % 30);
    const char *e;
    G.skill = (e = getenv("GW_SKILL")) ? e_clamp(atoi(e), 0, 2) : 1; G.start_flock = (e = getenv("GW_FLOCK")) ? e_clamp(atoi(e), 0, OWNCAP) : 60;
    G.start_eve = (e = getenv("GW_EVE")) ? e_clamp(atoi(e), 1, 99) : 1; G.force_hawks = (e = getenv("GW_HAWKS")) ? e_clamp(atoi(e), 0, MAXH) : 0;
    G.autoplay = (e = getenv("GW_PLAY")) ? e_clamp(atoi(e), 0, 2) : 0; G.hold = (e = getenv("GW_HOLD")) ? atoi(e) : 0;      // GW_HOLD=1 gather always held, 2 never: to measure the flock
    if (!e_keep_load(&K, sizeof K) || K.magic != 0x47573031u || K.best < 0 || K.best_flock < 0) { memset(&K, 0, sizeof K); K.magic = 0x47573031u; }
    G.best = K.best; G.best_flock = K.best_flock; e_table_seed(K.best);
    new_game(G.autoplay ? ST_PLAY : ST_TITLE, 0);
}

// ---- drawing
static void branch(float x, float y, float a, float len, int depth) {      // a bare winter tree, grown once
    if (ntl >= MAXTL) return;
    float x1 = x + cosf(a) * len, y1 = y + sinf(a) * len; TL[ntl++] = (TLine){ x, y, x1, y1, 1.0f + depth * 0.6f };
    if (depth == 0) return;
    int kids = 2 + (hash((u32)(ntl * 77 + depth)) % 3 == 0);
    for (int i = 0; i < kids; i++) { float t = kids == 2 ? (i ? 0.44f : -0.38f) : (i - 1) * 0.5f; t += ((float)(hash((u32)(ntl * 131 + i)) % 100) - 50) * 0.004f;
        branch(x1, y1, a + t, len * (0.66f + (float)(hash((u32)(ntl * 17 + i)) % 100) * 0.0012f), depth - 1); }
}
static void ring(float x, float y, float r, int n, float w, u32 rgb, float a, int glow, float part) {
    int m = (int)(n * part + 0.5f);
    for (int i = 0; i < m; i++) { float a0 = i * 6.2832f / n - 1.5708f, a1 = (i + 1) * 6.2832f / n - 1.5708f; e_line(x + cosf(a0) * r, y + sinf(a0) * r, x + cosf(a1) * r, y + sinf(a1) * r, w, rgb, a, glow); }
}
static void draw_hunter(const Hunter *h, int j) {
    int owl = h->kind, hot = h->st == H_AIM || h->st == H_LOCK || h->st == H_STOOP, hover = h->st == H_HOVER || h->st == H_AIM || h->st == H_LOCK;
    float s = owl ? 2.2f : 1.6f, fx = cosf(h->face), fy = sinf(h->face), px = -fy, py = fx;
    int pale = h->st == H_RISE;
    u32 col = owl ? C_OWL : hot ? C_RED : pale ? C_PALE : C_AMBER;       // red: about to dive or diving. Pale and dim: winded, yours to drive off
    float beat = sinf(G.t * (owl ? 0.11f : hover ? 0.55f : 0.26f) + j * 2.0f), span = (h->st == H_STOOP ? 7 : 31 * (0.5f + 0.5f * fabsf(beat))) * s, back = h->st == H_STOOP ? 22 : 9;
    e_glow(h->x, h->y, owl ? 150 : 110, col, pale ? 0.12f : 0.28f);
    e_line(h->x - fx * 13 * s, h->y - fy * 13 * s, h->x + fx * 14 * s, h->y + fy * 14 * s, 5 * s, col, 1, !pale);
    for (int side = -1; side <= 1; side += 2) { float ex = h->x + fx * 6 * s + px * side * span * 0.5f, ey = h->y + fy * 6 * s + py * side * span * 0.5f, tx = h->x - fx * back * s + px * side * span, ty = h->y - fy * back * s + py * side * span;
        e_line(h->x + fx * 3 * s, h->y + fy * 3 * s, ex, ey, 4 * s, col, 1, 0); e_line(ex, ey, tx, ty, 3 * s, col, 1, 0); }
    e_line(h->x - fx * 13 * s, h->y - fy * 13 * s, h->x - fx * 23 * s, h->y - fy * 23 * s, 7 * s, col, 0.8f, 0);
    e_spark(h->x + fx * 14 * s, h->y + fy * 14 * s, 7 * s, C_BONE, pale ? 0.5f : 1);
    if (owl) for (int side = -1; side <= 1; side += 2) e_spark(h->x + fx * 13 * s + px * side * 7, h->y + fy * 13 * s + py * side * 7, 7, C_GOLD, 1);
    if (h->nerve < h->nerve0 - 0.5f && h->st != H_FLEE) ring(h->x, h->y, owl ? 84 : 66, 24, 3, C_BONE, 0.9f, 0, e_clampf(h->nerve / h->nerve0, 0, 1));      // its nerve, once shaken
    if (h->st == H_AIM || h->st == H_LOCK) {             // the line it will dive along
        float dx = h->tx - h->x, dy = h->ty - h->y, d = hypotf(dx, dy) + 0.01f, len = d + 200; dx /= d; dy /= d;
        if (h->st == H_AIM) { float off = fmodf(G.t * 1.5f, 28); for (float a = 30 + off; a < len; a += 28) e_line(h->x + dx * a, h->y + dy * a, h->x + dx * (a + 15), h->y + dy * (a + 15), 3.2f, C_RED, 0.85f, 1);
            ring(h->tx, h->ty, 34, 16, 2.4f, C_RED, 0.85f, 0, 1); }
        else { e_line(h->x + dx * 30, h->y + dy * 30, h->x + dx * len, h->y + dy * len, 5, C_RED, 1, 1); ring(h->tx, h->ty, 34, 16, 4.5f, C_RED, 1, 1, 1); }
    }
}
static void g_draw(void) {
    const int night = G.state == ST_TALLY; char b[64];
    float day = night ? 1 : e_clampf((float)G.et / G.daylen, 0, 1), dusk = night ? 1 : e_clampf((float)(G.et - G.daylen) / G.roostlen, 0, 1);
    E.back = dusk > 0 ? mix(0x1C1226, 0x03040C, dusk) : mix(0x0D1D36, 0x1C1226, day * day);

    // The sun is the clock: when it is down, the reeds open; when its light is gone, the night has whoever is still out.
    float sun_x = 860, sun_y = 330 + (GROUND - 10 - 330) * day, disc = dusk > 0 ? 0 : e_clampf((GROUND - 4 - sun_y) / 36, 0, 1);
    u32 sunc = mix(0xFFE0A0, 0xFF5A30, day * day), band = dusk > 0 ? mix(0xFF6A4A, 0x5A3A9A, dusk * 1.6f) : mix(0xFFB868, 0xFF6A4A, day);
    float banda = dusk > 0 ? 0.48f * (1 - dusk) + 0.05f : 0.26f + 0.22f * day;
    e_line(-40, GROUND + 22, SW + 40, GROUND + 22, 46, band, banda * 0.55f, 2); e_line(-40, GROUND + 8, SW + 40, GROUND + 8, 10, band, banda * 0.5f, 2);      // the light along the horizon
    e_glow(sun_x, GROUND + 6, 200, band, banda * 0.7f * (1 - dusk));
    if (disc > 0) { e_glow(sun_x, sun_y, 200, sunc, 0.22f * disc); e_glow(sun_x, sun_y, 80, sunc, 0.3f * disc); e_spark(sun_x, sun_y, 36, sunc, 0.9f * disc); e_spark(sun_x, sun_y, 24, 0xFFF4D8, 0.6f * disc);
        for (int i = 0; i < 5; i++) { float y = GROUND + 8 + i * 4.4f, wd = 30 - i * 3 + 7 * sinf(G.t * 0.09f + i * 2.1f); e_line(sun_x - wd, y, sun_x + wd, y, 2, sunc, disc * (0.5f - i * 0.07f), 0); } }
    float dark = dusk * dusk;
    for (int i = 0; i < 90; i++) { u32 hsh = hash((u32)i * 7919u + 3u); float a = dark * (0.35f + 0.65f * wing[(G.t * 2 + (int)(hsh >> 20)) & 255]); if (a > 0.02f) e_spark((float)(hsh % SW), (float)((hsh >> 10) % 640), 2 + (float)(hsh >> 28) * 0.12f, 0xDCE6FF, a); }
    if (dusk > 0.15f) { float a = e_clampf((dusk - 0.15f) * 3, 0, 1); e_glow(214, 150, 60, 0xDCE6FF, 0.5f * a); e_spark(214, 150, 6, 0xFFFFFF, a); }      // the evening star

    // The land: low hills, two bare trees, the reedbed.
    u32 land = mix(C_HILL, 0x1A2638, dusk);
    for (int i = 0; i < 32; i++) e_line(i * 32.0f, hill(i * 32.0f), (i + 1) * 32.0f, hill((i + 1) * 32.0f), 2, land, 0.7f, 0);
    for (int i = 0; i < ntl; i++) e_line(TL[i].x0, TL[i].y0, TL[i].x1, TL[i].y1, TL[i].w, land, 0.75f, 0);
    float call = G.roost && !night ? 0.6f + 0.4f * sinf(G.t * 0.12f) : 0;      // the reeds call the flock in
    for (int i = 0; i < NREED; i++) { float x = REED_X0 + i * (REED_X1 - REED_X0) / (NREED - 1) + (float)(hash((u32)i * 31u) % 5), base = hill(x), tip = x + sinf(G.t * 0.03f + i * 0.7f) * 2.5f;
        e_line(x, base, tip, base - reed_h[i], 1.6f, G.roost && !night ? C_GOLD : mix(0x74824C, 0x3A4634, dusk), G.roost && !night ? 0.45f + 0.3f * call : 0.6f, 0); }
    if (call > 0) { e_line(REED_X0 + 20, GROUND - 10, REED_X1 - 20, GROUND - 10, 22, C_GOLD, 0.2f + 0.14f * call, 2);
        if (G.et - G.daylen < 420 || G.eve == 1) { float y = GROUND - 96 + 7 * sinf(G.t * 0.14f); e_line(ROOST_X - 18, y - 18, ROOST_X, y, 4, C_GOLD, 0.9f, 1); e_line(ROOST_X + 18, y - 18, ROOST_X, y, 4, C_GOLD, 0.9f, 1); } }
    int glints = G.home < 700 ? G.home : 700;            // the birds that are home, a glint each
    for (int i = 0; i < glints; i++) { u32 hsh = hash((u32)i * 2654435761u + 17u); float x = REED_X0 + 8 + (float)(hsh % 334); e_spark(x, hill(x) - 3 - (float)((hsh >> 10) % 30), 2.6f, C_GOLD, 0.45f + 0.4f * wing[(G.t * 3 + (int)(hsh >> 22)) & 255]); }

    // The flock: a dash a bird along the way it flies, and under them the glow of how many there are.
    if (!night) {
        for (int c = 0; c < NCELL; c++) { float d = own_d[c]; thin[c] = 1; if (d < 0.35f) continue; e_glow((c % GXN + 0.5f) * CS, (c / GXN + 0.5f) * CS, 96, oc[1][c] > oc[0][c] ? C_P2 : C_P1, fminf(0.05f, 0.02f + d * 0.004f)); thin[c] = d > 14 ? fmaxf(0.16f, powf(14 / d, 0.8f)) : 1; }
        for (int i = 0; i < MAXGRP; i++) if (G.g[i].on) e_glow(G.g[i].x, G.g[i].y, 110, C_STRAY, 0.22f);
        for (int i = 0; i < G.nb; i++) { const Bird *bd = &G.b[i]; float v = sqrtf(bd->vx * bd->vx + bd->vy * bd->vy) + 0.01f, ux = bd->vx / v * 4.6f, uy = bd->vy / v * 4.6f, fl = wing[(G.t * 22 + bd->ph) & 255];
            u32 c = bd->flash ? C_BONE : bd->own == 0 ? C_P1 : bd->own == 1 ? C_P2 : C_STRAY;
            e_line(bd->x - ux, bd->y - uy, bd->x + ux, bd->y + uy, 3.0f, c, bd->flash ? 1 : bd->own < 2 ? fl * thin[e_clamp((int)bd->y / CS, 0, GYN - 1) * GXN + e_clamp((int)bd->x / CS, 0, GXN - 1)] : fl * 0.8f, 0); }
        for (int k = 0; k < 2; k++) { const Lead *L = &G.L[k]; if (!L->in) continue; 
            float px = -L->fy, py = L->fx, span = 24 * (0.4f + 0.6f * fabsf(sinf(G.t * 0.35f + k))); u32 mark = k ? 0x38C8FF : 0xFF9A2E;
            if (L->burst_t > 0) ring(L->bx, L->by, 24 + (26 - L->burst_t) * 7.5f, 40, 2, C_BONE, L->burst_t / 40.0f, L->burst_t > 14, 1);
            e_glow(L->x, L->y, 70, mark, 0.3f);
            e_line(L->x - L->fx * 13, L->y - L->fy * 13, L->x + L->fx * 14, L->y + L->fy * 14, 6, 0xFFFFFF, 1, 0);
            for (int side = -1; side <= 1; side += 2) e_line(L->x + L->fx * 5, L->y + L->fy * 5, L->x - L->fx * 9 + px * side * span, L->y - L->fy * 9 + py * side * span, 5, 0xFFFFFF, 1, 0);
            e_spark(L->x + L->fx * 14, L->y + L->fy * 14, 8, mark, 1);
            ring(L->x, L->y, 34, 20, 2.6f, mark, L->burst_cd ? 0.45f : 0.95f, 0, 1.0f - (float)L->burst_cd / SCATTER_CD); }      // the ring closes when the scatter is ready again
        for (int j = 0; j < MAXH; j++) if (G.h[j].st != H_OFF) draw_hunter(&G.h[j], j);
    }
    for (int i = 0; i < G.np; i++) { const Part *p = &G.p[i]; float a = p->life > 14 ? 1 : p->life / 14.0f;
        if (p->streak) e_line(p->x, p->y, p->x - p->vx * 2.2f, p->y, 1.6f, p->rgb, 0.35f * a, 0); else e_spark(p->x, p->y, p->size, p->rgb, a); }
    for (int i = 0; i < MAXW; i++) if (G.w[i].t > 0) e_text_mid(0, G.w[i].x, G.w[i].y, G.w[i].rgb, G.w[i].t > 20 ? 1 : G.w[i].t / 20.0f, 0, G.w[i].s);

    if (G.state == ST_PLAY) {
        int own = G.L[0].n + G.L[1].n, have = G.roost ? G.home : own;
        snprintf(b, sizeof b, "FLOCK %d", own); e_text(1, 24, 14, C_BONE, 0.95f, 0, b);
        if (G.roost) snprintf(b, sizeof b, "HOME %d OF %d", G.home, G.need); else snprintf(b, sizeof b, "BRING HOME %d", G.need);
        e_text(0, 24, 72, have >= G.need ? C_GOLD : C_AMBER, 0.9f, 0, b);
        if (G.L[0].in && G.L[1].in) { snprintf(b, sizeof b, "%d", G.L[0].n); e_text(0, 24, 104, C_P1, 0.9f, 0, b); snprintf(b, sizeof b, "%d", G.L[1].n); e_text(0, 110, 104, C_P2, 0.9f, 0, b); }
        snprintf(b, sizeof b, "%d", G.score); e_text(0, SW - 24 - e_text_w(0, b), 20, C_BONE, 0.95f, 0, b);
        snprintf(b, sizeof b, "EVENING %d", G.eve); e_text_mid(0, 512, 20, C_BONE, 0.7f, 0, b);
        if (!piloted() && !(G.L[0].in && G.L[1].in)) { const char *s = G.L[0].in ? "PLAYER TWO  ANY BUTTON JOINS" : "PLAYER ONE  ANY BUTTON JOINS"; e_text(0, SW - 24 - e_text_w(0, s), 52, G.L[0].in ? C_P2 : C_P1, 0.35f + 0.2f * sinf(G.t * 0.08f), 0, s); }
        if (G.banner_t > 0) { float a = G.banner_t > 30 ? 1 : G.banner_t / 30.0f; e_text_mid(2, 512, 190, C_AMBER, a, 1, G.banner); e_text_mid(1, 512, 300, C_BONE, a * 0.9f, 0, G.banner2); }
        if (G.hint_t > 0 && G.hint) e_text_mid(0, 512, 728, C_BONE, G.hint_t > 30 ? 0.9f : G.hint_t / 33.0f, 0, G.hint);
    } else if (night) {
        int t = e_table_busy() ? -1 : G.tally_t;      // nothing of ours under the letters while they are chosen for the table
        if (t >= 0) { snprintf(b, sizeof b, "EVENING %d", G.eve); e_text_mid(1, 512, 110, C_BONE, 0.9f, 0, b); }
        if (t > 30) { snprintf(b, sizeof b, "HOME %d", G.home); e_text_mid(2, 512, 180, G.pass ? C_GOLD : C_AMBER, 1, 1, b); }
        if (t > 60) { snprintf(b, sizeof b, "NEEDED %d     TAKEN %d     LOST TO THE NIGHT %d", G.need, G.taken, G.lost); e_text_mid(0, 512, 310, C_BONE, 0.85f, 0, b); }
        if (t > 90 && G.bonus) { snprintf(b, sizeof b, "NOT ONE LOST  +%d", G.bonus); e_text_mid(0, 512, 356, C_GOLD, 0.95f, 0, b); }
        if (t > 110) { snprintf(b, sizeof b, "SCORE %d", G.score); e_text_mid(1, 512, 410, C_BONE, 0.95f, 0, b); }
        if (t > 140 && G.over) { e_text_mid(1, 512, 496, C_RED, 0.95f, 1, G.why); snprintf(b, sizeof b, "LARGEST FLOCK %d", G.largest); e_text_mid(0, 512, 566, C_BONE, 0.8f, 0, b); }
        if (t > 140 && !G.over) { snprintf(b, sizeof b, "TOMORROW, BRING HOME %d", need_for(G.eve + 1, G.home)); e_text_mid(0, 512, 500, C_AMBER, 0.85f, 0, b); }
    } else {
        e_text_mid(2, 512, 84, C_AMBER, 0.95f, 1, "GLOAMWING");
        e_text_mid(0, 512, 214, C_BONE, 0.85f, 0, "LEAD THE FLOCK.  BRING THEM HOME BY DARK.");
        e_text_mid(0, 512, 548, C_BONE, 0.8f, 0, "STICK LEADS     BUTTON 1 GATHERS THE FLOCK     BUTTON 2 SCATTERS IT");
        e_text_mid(0, 512, 590, C_BONE, 0.55f + 0.35f * sinf(G.t * 0.08f), 0, "ANY BUTTON STARTS");
        if (G.best) { snprintf(b, sizeof b, "BEST %d     LARGEST FLOCK HOME %d", G.best, G.best_flock); e_text_mid(0, 512, 728, C_GOLD, 0.8f, 0, b); }
        e_table_draw(0, 512, 286, C_GOLD, 0.8f);
    }
}

static void g_setup(void) {
    g_init();
    branch(118, hill(118), -1.5708f + 0.06f, 50, 4); branch(928, hill(928), -1.5708f - 0.08f, 40, 4);
}
const EngGame eng_game = { "Gloamwing", "dusk", g_setup, g_frame, g_draw };
