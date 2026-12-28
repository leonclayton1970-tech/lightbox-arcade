// Hourglass: the diggers and the creatures in the dune, and the stage's clock.
// A digger or a creature is a box of 7 x 7 cells. It stands where there is packed sand, rock or a prop under it or
// beside it, and falls where there is not, so sand that slides away carries it down. Sand that comes down on it
// while it stands is what buries it; water over it drowns it. A digger eats the sand it walks into. A creature
// swims through sand without leaving a tunnel, slowly, and runs where the way is open.
#include "world.h"
#include <time.h>

World W;
static s64 now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (s64)t.tv_sec * 1000000000 + t.tv_nsec; }   // for the tuning notes only: nothing in the rules reads it
#define M(k) (1 << (k))
#define SOLID (M(SAND) | M(ROCK) | M(PROP))
#define DIG 128                 // a digger's speed through sand, cells/256 a frame
#define WALK 176                // and where the way is open
#define SWIM 90
#define BURY_D 130              // loose sand on a standing digger adds up to this: buried
#define BURY_C 100
#define DROWN 80
static const int DCOL[2] = { C_VIOLET, C_GREEN };
static const int SCALE[8] = { 294, 349, 392, 440, 523, 587, 698, 784 };
static int q(int gain) { return W.quiet ? gain / 5 : gain; }
static int pan_of(int x) { return k_clamp(x * 256 / GW, 0, 256); }
static int sgn(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

static int row_mask(int x0, int x1, int y) { int m = 0; for (int x = x0; x <= x1; x++) m |= 1 << kind_at(x, y); return m; }
static int col_mask(int x, int y0, int y1) { int m = 0; for (int y = y0; y <= y1; y++) m |= 1 << kind_at(x, y); return m; }
static void box_count(int cx, int cy, int n[6]) { for (int k = 0; k < 6; k++) n[k] = 0; for (int y = cy - BH; y <= cy + BH; y++) for (int x = cx - BH; x <= cx + BH; x++) n[kind_at(x, y)]++; }
// something to stand on or hold to: packed sand, rock or a prop under the box or beside it. The glass at the two sides gives no hold.
static int grip(int cx, int cy) {
    int m = row_mask(cx - BH, cx + BH, cy + BH + 1);
    if (cx - BH - 1 > 0) m |= col_mask(cx - BH - 1, cy - BH, cy + BH);
    if (cx + BH + 1 < GW - 1) m |= col_mask(cx + BH + 1, cy - BH, cy + BH);
    return (m & SOLID) != 0;
}
static int edge(int cx, int cy, int dx, int dy) { return dx ? col_mask(cx + dx * (BH + 1), cy - BH, cy + BH) : row_mask(cx - BH, cx + BH, cy + dy * (BH + 1)); }   // what a step that way would walk into
static void pop(int x, int y, const char *s, int v, int col) {
    Pop *p = &W.pop[0]; for (int i = 1; i < NPOP; i++) if (W.pop[i].t < p->t) p = &W.pop[i];
    p->x = x * 4; p->y = y * 4; p->t = 90; p->col = col; char *e = k_put(p->s, s); if (v) k_num(e, v);
}

// ---- props: a beam set in the roof over a digger. The cells of the beam hold whatever is on them.
static void prop_press(Digger *d, int k) {
    int y = d->y - BH - 1; if (y < 1) return;
    for (int i = 0; i < NPROP; i++) { Prop *p = &W.prop[i]; if (!p->on || p->y != y || p->x1 < d->x - BH || p->x0 > d->x + BH) continue;
        for (int x = p->x0; x <= p->x1; x++) if (kind_at(x, y) == PROP) { sim_set(x, y, EMPTY); sim_strain(x, y - 1, HOLD - WARN); }      // knocked out: what it held gives its warning and comes down
        p->on = 0; d->props++; k_snd(2, 0, 0, 60, q(120), pan_of(d->x)); k_snd(1, 220, 90, 160, q(140), pan_of(d->x)); return; }
    if (d->props <= 0) { k_snd(2, 0, 0, 25, q(50), pan_of(d->x)); return; }
    Prop *p = 0; for (int i = 0; i < NPROP; i++) if (!W.prop[i].on) { p = &W.prop[i]; break; }
    if (!p) return;
    int n = 0, x0 = d->x - PROP_HALF, x1 = d->x + PROP_HALF;
    for (int x = x0; x <= x1; x++) { int c = kind_at(x, y); if (c == EMPTY || c == SAND || c == LOOSE) { sim_set(x, y, PROP); n++; } }
    if (!n) return;
    p->x0 = (s16)x0; p->x1 = (s16)x1; p->y = (s16)y; p->on = 1; d->props--;
    k_snd(1, 520, 260, 90, q(150), pan_of(d->x)); k_snd(3, 880, 1320, 220, q(40), pan_of(d->x)); (void)k;
}
static void props_keep(void) {                                     // a beam dug right through is gone
    Prop *p = &W.prop[(W.t >> 2) % NPROP]; if (!p->on) return;
    if (!(row_mask(p->x0, p->x1, p->y) & M(PROP))) p->on = 0;
}

// ---- a digger
void digger_drop(int k) {
    Digger *d = &W.d[k]; int props = d->props, human = d->human, ai = d->ai, lives = d->lives;
    memset(d, 0, sizeof *d); d->props = props; d->human = human; d->ai = ai; d->lives = lives;
    d->x = W.two ? (k ? 172 : 68) : 92; d->y = 18; d->alive = 1; d->breath = BREATH; d->safe = 170; d->dx = k ? -1 : 1; d->a_tgt = -1; d->a_dir = k ? -1 : 1;
}
static void lost(int k, int why) {                                 // why: 0 buried, 1 drowned, 2 caught
    Digger *d = &W.d[k]; static const char *WHY[3] = { "BURIED", "DROWNED", "CAUGHT" };
    d->alive = 0; d->wait = 120; pop(d->x - 8, d->y - 8, WHY[why], 0, DCOL[k]);
    k_note("digger %d %s at %d,%d stage %d t %d (lives %d)", k, WHY[why], d->x, d->y, W.stage + 1, W.t, d->lives);
    k_burst(d->x * 4, d->y * 4, DCOL[k], 44, 1300); k_boom(d->x * 4, d->y * 4, why == 1 ? C_BLUE : DCOL[k], 170);
    k_snd(5, 190, 40, 700, q(240), pan_of(d->x));
}
static int dig_step(Digger *d, int dx, int dy) {
    int nx = d->x + dx, ny = d->y + dy; if (ny < BH + 1) return 0;
    if (edge(d->x, d->y, dx, dy) & M(ROCK)) return 0;
    if (dy < 0 && !d->wet && !grip(nx, ny)) return 0;              // nothing to climb
    d->x = nx; d->y = ny; d->mx = dx; d->my = dy;
    for (int y = ny - BH; y <= ny + BH; y++) for (int x = nx - BH; x <= nx + BH; x++) { int c = kind_at(x, y); if (c == SAND || c == LOOSE || c == PROP) sim_set(x, y, EMPTY); }
    return 1;
}
// a step, and where rock catches only a corner of the box, a step round the corner in its place
static int dig_try(Digger *d, int dx, int dy) {
    if (dig_step(d, dx, dy)) return 1;
    if (dx) { int ex = d->x + dx * (BH + 1);
        if (!(col_mask(ex, d->y - BH + 3, d->y + BH + 3) & M(ROCK))) return dig_step(d, 0, 1);
        if (!(col_mask(ex, d->y - BH - 3, d->y + BH - 3) & M(ROCK))) return dig_step(d, 0, -1); }
    else { int ey = d->y + dy * (BH + 1);
        if (!(row_mask(d->x - BH + 3, d->x + BH + 3, ey) & M(ROCK))) return dig_step(d, 1, 0);
        if (!(row_mask(d->x - BH - 3, d->x + BH - 3, ey) & M(ROCK))) return dig_step(d, -1, 0); }
    return 0;
}
static void digger_frame(int k, int pad, int hit, int live) {
    Digger *d = &W.d[k];
    if (!d->alive) { if (d->wait > 1) d->wait--; else if (d->wait == 1 && d->lives > 0) { d->lives--; digger_drop(k); k_snd(4, 660, 990, 200, q(90), pan_of(d->x)); } return; }
    if (d->safe > 0) d->safe--;
    int was_wet = d->wet; d->wet = kind_at(d->x, d->y) == WATER;
    if (d->wet && !was_wet) { k_snd(6, 300, 1500, 260, q(110), pan_of(d->x)); k_snd(1, 160, 70, 200, q(90), pan_of(d->x)); for (int i = 0; i < 14; i++) { int vx = k_vrr(-500, 500); int vy = k_vrr(-900, -300); k_spark(d->x * 1024, (d->y - 3) * 1024, vx, vy, 30, C_BLUE, 44); } }
    d->falling = 0;
    if (!d->wet && !grip(d->x, d->y)) { d->y++; d->falling = 1; d->fell++; }
    else { if (d->fell > 12) { k_snd(1, 130, 55, 180, q(110), pan_of(d->x)); } d->fell = 0; }
    int dx = 0, dy = 0;
    if (pad & P_LEFT) dx = -1; else if (pad & P_RIGHT) dx = 1;
    if (pad & P_UP) dy = -1; else if (pad & P_DOWN) dy = 1;
    int ax = 0, ay = 0;                                            // two ways held: the newest push leads (else the way it was going) and the other is tried where that is blocked
    if (dx && dy) { if ((hit & (P_UP | P_DOWN)) || (!(hit & (P_LEFT | P_RIGHT)) && d->my)) { ax = dx; dx = 0; } else { ay = dy; dy = 0; } }
    if (dx || dy) {
        d->dx = dx; d->dy = dy; int e = edge(d->x, d->y, dx, dy), digging = (e & (M(SAND) | M(LOOSE) | M(PROP))) != 0;
        d->acc += d->wet ? SWIM : digging ? DIG : WALK;
        while (d->acc >= 256) { d->acc -= 256; if (dig_try(d, dx, dy)) continue; if ((ax || ay) && dig_step(d, ax, ay)) continue; d->acc = 0; break; }
        if (digging && !W.quiet && (K.tick & 7) == 0) k_snd(2, 0, 0, 18, 26, pan_of(d->x));
    } else d->acc = 0;
    if (hit & P_ANY) prop_press(d, k);
    if (!live) return;                                             // between stages nothing can hurt it
    if (kind_at(d->x, d->y - 2) == WATER) { if (--d->breath <= 0) { lost(k, 1); return; } if (!W.quiet && d->breath < 90 && d->breath % 30 == 0) k_snd(4, 700, 500, 90, 70, pan_of(d->x)); }
    else if (d->breath < BREATH) d->breath += 3;
    int n[6]; box_count(d->x, d->y, n);
    if (!d->falling) { d->bury += n[LOOSE] - 6; if (d->bury < 0) d->bury = 0; if (d->bury > BURY_D) lost(k, 0); } else if (d->bury > 0) d->bury--;
}

// ---- the computer's hands on a digger. It kills as a person would: it digs along under a creature, a few cells
// below it, and keeps going; the roof it leaves comes down with the creature in it. One too deep to get under is
// led along a tunnel until the roof behind catches it. It runs from a creature that is near, climbs out of water,
// and never stands under a roof that is going. W.lazy is how long it takes to change its mind.
static int can_go(const Digger *d, int dx, int dy) {
    int nx = d->x + dx, ny = d->y + dy; if (ny < BH + 1 || ny > GH - BH - 2 || nx < BH + 1 || nx > GW - BH - 2) return 0;
    int e = edge(d->x, d->y, dx, dy); if (e & M(ROCK)) return 0;
    if (!d->wet && (e & M(WATER))) return 0;
    return !(dy < 0 && !d->wet && !grip(nx, ny));
}
static int roof_over(int cx, int cy) {                            // how far gone the roof over a box is
    int m = 0; for (int x = cx - BH; x <= cx + BH; x++) { int i = (cy - BH - 1) * GW + x; if (KIND(cell[i]) == SAND && cell[i + GW] == EMPTY && tmr[i] > m) m = tmr[i]; }
    return m;
}
static int dirpad(int dx, int dy) { return dx < 0 ? P_LEFT : dx > 0 ? P_RIGHT : dy < 0 ? P_UP : dy > 0 ? P_DOWN : 0; }
static int detour(Digger *d, int dx, int dy, int frames) { d->a_det = dirpad(dx, dy); d->a_det_t = frames; return d->a_det; }
// towards a place: depth first, then along. Round rock by whichever way is open.
static int ai_goto(Digger *d, int gx, int gy, int keep_from, int side) {
    int ddx = gx - d->x, ddy = gy - d->y;
    if (k_abs(ddy) > 1) { int vy = sgn(ddy);
        if (keep_from && can_go(d, side, 0)) return dirpad(side, 0);          // not straight down past a creature that is awake
        if (can_go(d, 0, vy)) return dirpad(0, vy);
        int hx = ddx ? sgn(ddx) : d->a_dir; if (can_go(d, hx, 0)) return detour(d, hx, 0, 14);
        if (can_go(d, -hx, 0)) return detour(d, -hx, 0, 24);
        return 0; }
    if (k_abs(ddx) > 1) { int hx = sgn(ddx); if (can_go(d, hx, 0)) return dirpad(hx, 0);
        if (can_go(d, 0, 1)) return detour(d, 0, 1, 20);
        if (can_go(d, 0, -1)) return detour(d, 0, -1, 20);
        return 0; }
    return -1;                                                     // there
}
static int ai_think(int k) {
    Digger *d = &W.d[k]; int x = d->x, y = d->y;
    if (x == d->a_lx && y == d->a_ly) d->a_still++; else { d->a_still = 0; d->a_lx = x; d->a_ly = y; }
    if (d->wet || kind_at(x, y - 2) == WATER) {                    // out of the water, upwards
        d->a_det_t = 0; if (can_go(d, 0, -1)) return P_UP; if (!can_go(d, d->a_dir, 0)) d->a_dir = -d->a_dir; return dirpad(d->a_dir, 0); }
    Crea *nc = 0; int nd = 999;
    for (int i = 0; i < NCRE; i++) { Crea *c = &W.c[i]; if (!c->alive || !c->awake) continue; int dd = k_abs(c->x - x) > k_abs(c->y - y) ? k_abs(c->x - x) : k_abs(c->y - y); if (dd < nd) { nd = dd; nc = c; } }
    if (nc) { int cdx = nc->x - x, cdy = nc->y - y, near = k_abs(cdx) < 16 && k_abs(cdy) < 13;
        if (d->a_mode == 1 && cdy <= -8) near = 0;                 // overhead while it digs under: just as wanted
        if (near) {
            int hx = cdx > 0 ? -1 : cdx < 0 ? 1 : d->a_dir, vy = cdy > 0 ? -1 : 1; d->a_det_t = 0;
            if (k_abs(cdx) < 6 && k_abs(cdy) >= 8) hx = d->a_dir;
            d->a_mode = 2; d->a_t = 50;
            if (can_go(d, hx, 0)) { d->a_dir = hx; return dirpad(hx, 0); }
            if (can_go(d, 0, vy)) return dirpad(0, vy);
            if (can_go(d, 0, -vy) && k_abs(cdx) > 7) return dirpad(0, -vy);
            if (can_go(d, -hx, 0) && k_abs(cdy) > 7) { d->a_dir = -hx; return dirpad(-hx, 0); }
            return dirpad(0, vy); } }
    if (d->a_det_t > 0) { int p = d->a_det, ddx = p == P_LEFT ? -1 : p == P_RIGHT ? 1 : 0, ddy = p == P_UP ? -1 : p == P_DOWN ? 1 : 0; if (can_go(d, ddx, ddy)) return p; d->a_det_t = 0; }
    if (d->a_still > 50) { int r = k_rr(0, 3); d->a_still = 0; d->a_mode = 0; d->a_tgt = -1; return detour(d, r == 0 ? -1 : r == 1 ? 1 : 0, r == 2 ? -1 : r == 3 ? 1 : 0, 30); }
    if (d->a_mode == 0) {                                          // find a creature and get to where the run under it starts
        if (d->a_rest > 0) return 0;                               // (after a breather: longer the slower its dial)
        if (d->a_tgt < 0 || !W.c[d->a_tgt].alive || d->a_t <= 0) {
            int best = -1, bd = 99999, other = W.d[!k].alive && W.d[!k].ai ? W.d[!k].a_tgt : -1;
            for (int i = 0; i < NCRE; i++) { Crea *c = &W.c[i]; if (!c->alive) continue; int dd = k_abs(c->x - x) + k_abs(c->y - y) + (i == other ? 400 : 0) + (c->y + 11 > GH - 6 ? 150 : 0); if (dd < bd) { bd = dd; best = i; } }
            d->a_tgt = best; d->a_t = 900; d->a_mode = 0;
        }
        if (d->a_tgt < 0) return 0;
        Crea *c = &W.c[d->a_tgt]; int deep = c->y + 11 > GH - 6, side = x < c->x ? -1 : 1, reach = deep ? 30 : 22;
        if (c->x + side * reach < 10 || c->x + side * reach > GW - 11) side = -side;
        int gx = c->x + side * reach, gy = deep ? c->y - 12 : c->y + 11;
        int r = ai_goto(d, gx, gy, c->awake && k_abs(x - c->x) < 14 && k_abs(gy - y) > 1, x < c->x ? -1 : 1);
        if (r >= 0) return r;
        if (deep) { d->a_mode = 2; d->a_dir = side; d->a_t = c->awake ? 170 : 60; }                 // lead it away along a tunnel
        else { d->a_mode = 1; d->a_dir = -side; d->a_gx = k_clamp(c->x - side * 24, 8, GW - 9); }
        return dirpad(d->a_dir, 0);
    }
    if (d->a_mode == 1) {                                          // the run under
        if (d->a_dir > 0 ? x >= d->a_gx : x <= d->a_gx) { d->a_mode = 2; d->a_t = 40; }
        if (can_go(d, d->a_dir, 0)) return dirpad(d->a_dir, 0);
        if (can_go(d, 0, 1) && y < GH - 16) return detour(d, 0, 1, 16);
        d->a_mode = 2; d->a_t = 30; d->a_dir = -d->a_dir; return can_go(d, 0, -1) ? detour(d, 0, -1, 24) : 0;
    }
    if (d->a_t <= 0) { d->a_mode = 0; d->a_tgt = -1; d->a_rest = W.lazy * 14; return 0; }             // keeping on, so the roof falls behind and not on it
    if (can_go(d, d->a_dir, 0)) return dirpad(d->a_dir, 0);
    d->a_dir = -d->a_dir;                                          // the wall: up and back, since going up it eats the sand over its head
    if (can_go(d, 0, -1)) return detour(d, 0, -1, 28);
    if (can_go(d, 0, 1)) return detour(d, 0, 1, 20);
    return 0;
}
static int ai_pad(int k) {
    Digger *d = &W.d[k]; int hit = 0;
    if (d->a_t > 0) d->a_t--;
    if (d->a_det_t > 0) d->a_det_t--;
    if (d->a_rest > 0) d->a_rest--;
    if (d->a_think > 0) d->a_think--;
    else { d->a_think = W.lazy ? k_rr(W.lazy / 2, W.lazy) : 0; d->a_pad = ai_think(k);
        if (d->a_pad == 0 && !d->falling) { int r = roof_over(d->x, d->y);       // nowhere to go, and a roof overhead: prop it, or move on
            if (r > 0 && d->props > 1 && W.left > 0) hit = P_B1;
            else if (r > 0) { if (can_go(d, 0, -1)) d->a_pad = P_UP; else { if (!can_go(d, d->a_dir, 0)) d->a_dir = -d->a_dir; d->a_pad = dirpad(d->a_dir, 0); } } } }
    return d->a_pad | hit << 16;
}

// ---- a creature
static void beaten(int i, int how) {                               // how: 0 buried, 1 drowned
    Crea *c = &W.c[i]; c->alive = 0; W.left--;
    W.chain = W.chain_t > 0 ? W.chain + 1 : 1; W.chain_t = 200; if (W.chain > 6) W.chain = 6;
    int pts = (how ? 150 : 100) * W.chain; W.score += pts; pop(c->x - 6, c->y - 6, "", pts, how ? C_BLUE : C_AMBER);
    k_note("creature %d %s at %d,%d stage %d t %d chain %d score %d left %d", i, how ? "drowned" : "buried", c->x, c->y, W.stage + 1, W.t, W.chain, W.score, W.left);
    for (int k = 0; k < 2; k++) if (W.d[k].props < 4) W.d[k].props++;
    k_boom(c->x * 4, c->y * 4, how ? C_BLUE : C_AMBER, 200); k_burst(c->x * 4, c->y * 4, C_RED, 36, 1100);
    int n = SCALE[k_clamp(W.chain + 2, 0, 7)]; k_snd(3, n, n * 2, 900, q(130), pan_of(c->x)); k_snd_after(7, 3, n * 3 / 2, n * 3, 900, q(100), pan_of(c->x));
}
static int crea_step(Crea *c, int dx, int dy) {
    int nx = c->x + dx, ny = c->y + dy; if (ny < BH + 1 || (!dx && !dy)) return 0;
    if (edge(c->x, c->y, dx, dy) & (M(ROCK) | M(PROP))) return 0;
    if (dy < 0) { int n[6]; box_count(nx, ny, n); if (n[SAND] < 12 && n[WATER] < 14 && !grip(nx, ny)) return 0; }
    c->x = nx; c->y = ny; return 1;
}
static void crea_frame(int i, int live) {
    Crea *c = &W.c[i]; if (!c->alive) return;
    int n[6], t = -1, td = 9999; box_count(c->x, c->y, n);
    for (int k = 0; k < 2; k++) { Digger *d = &W.d[k]; if (!d->alive) continue; int dd = k_abs(d->x - c->x) + k_abs(d->y - c->y); if (dd < td) { td = dd; t = k; } }
    c->inside = n[SAND] >= 12; c->falling = 0;
    if (!c->inside && n[WATER] < 14 && !grip(c->x, c->y) && !(row_mask(c->x - BH, c->x + BH, c->y + BH + 1) & (M(ROCK) | M(PROP)))) { c->y++; c->falling = 1; }
    if (!live) return;                                             // between stages nothing is scored
    if (!c->falling) { c->bury += n[LOOSE] - 6; if (c->bury < 0) c->bury = 0; if (c->bury > BURY_C) { beaten(i, 0); return; } } else if (c->bury > 0) c->bury--;
    if (n[WATER] >= 14) { if (++c->drown > DROWN) { beaten(i, 1); return; } } else if (c->drown > 0) c->drown--;
    if (!c->awake) { if (--c->wake_t > 0 && !(t >= 0 && td < 34)) return;
        c->awake = 1; k_snd(7, 180, 420, 260, q(90), pan_of(c->x)); k_boom(c->x * 4, c->y * 4, C_RED, 90); }
    if (t < 0) return;
    Digger *d = &W.d[t]; int tx = d->x - c->x, ty = d->y - c->y;
    int cs = W.si->cs + c->kind * 6 + W.lap * 20, co = W.si->co + W.lap * 24;
    c->acc += c->inside ? cs : n[WATER] >= 14 ? co / 2 : co;
    while (c->acc >= 256) { c->acc -= 256;
        if (c->commit > 0) { c->commit--;                          // going along a wall: the way it wanted to go is tried first at every step
            if ((c->cx || c->cy) && crea_step(c, c->cx, c->cy)) { c->dx = c->cx; c->dy = c->cy; c->cx = c->cy = 0; c->commit = 3; continue; } }
        else { int r = k_rr(0, 5); int horiz = k_abs(tx) >= k_abs(ty); if (r == 0 && tx && ty) horiz = !horiz; c->dx = horiz ? sgn(tx) : 0; c->dy = horiz ? 0 : sgn(ty); c->cx = c->cy = 0; }
        if (crea_step(c, c->dx, c->dy)) continue;
        if (c->cx || c->cy) { c->dx = -c->dx; c->dy = -c->dy; c->commit = 90; if (!crea_step(c, c->dx, c->dy)) { c->commit = 0; c->cx = c->cy = 0; } continue; }   // the end of the wall that way: back along it
        c->cx = c->dx; c->cy = c->dy;                              // blocked by rock or a prop: remember the way, and feel along the wall, upwards for choice
        int ox = c->dx ? 0 : (tx ? sgn(tx) : (c->kind ? 1 : -1)), oy = c->dx ? (ty > 6 ? 1 : -1) : 0;
        if (crea_step(c, ox, oy)) { c->dx = ox; c->dy = oy; c->commit = 90; }
        else if (crea_step(c, -ox, -oy)) { c->dx = -ox; c->dy = -oy; c->commit = 90; }
        else { c->commit = 0; c->cx = c->cy = 0; }
    }
    for (int k = 0; k < 2; k++) { Digger *g = &W.d[k]; if (g->alive && !g->safe && k_abs(g->x - c->x) <= 4 && k_abs(g->y - c->y) <= 4) lost(k, 2); }
}

// ---- the stage
int headroom(void) {
    int room = GH;
    for (int j = 0; j < W.si->nneck; j++) { int y = FULL_ROW, x = W.si->neck[j]; while (y < GH - 1 && !(M(kind_at(x, y)) & SOLID)) y++; if (y - FULL_ROW < room) room = y - FULL_ROW; }
    return room;
}
void world_start(int stage, int two) {
    W.stage = stage; W.lap = stage / NSTAGE; W.si = &STAGES[stage % NSTAGE]; W.two = two; W.t = 0; W.left = W.si->ncre; W.full = W.out = 0; W.chain = W.chain_t = 0; W.hiss = W.rumble = W.wsound = W.lost_t = 0;
    memset(W.prop, 0, sizeof W.prop); memset(W.pop, 0, sizeof W.pop); k_fx_clear();
    stage_build(stage % NSTAGE);
    for (int k = 0; k < 2; k++) { W.d[k].props = 3; if (k == 0 || two) digger_drop(k); else { W.d[k].alive = 0; W.d[k].wait = 0; } }   // (with two, a digger who was out comes back for the new stage, with nothing in hand)
    W.room0 = W.room = headroom();
}
void world_frame(int live) {
    const StageInfo *s = W.si;
    if (live) { W.t++;
        int step = W.t / 2100 + W.lap, every = s->pour - step, more = 0; if (every < 1) { more = k_clamp(1 - every, 0, 3); every = 1; }      // the sand comes faster the longer a stage lasts
        for (int j = 0; j < s->nneck; j++) if ((W.t + j * 2) % every == 0) for (int g = -more; g <= more; g += 2) { int x = s->neck[j] + g + k_rr(-1, 1); if (cell[x] == EMPTY) sim_set(x, 0, MK(LOOSE, 3)); }
    }
    { static s64 sum, worst; static int n, mv; s64 t0 = now_ns(); sim_frame(); s64 e = now_ns() - t0; sum += e; if (e > worst) worst = e; mv += S.moved + S.wmoved;
      if (++n == 600) { k_note("the dune's rules: %d ns a frame, longest %d; %d grains and drops moved a frame", (int)(sum / n), (int)worst, mv / n); sum = worst = 0; n = mv = 0; } }
    // what the dune did this frame, in light and sound
    for (int j = 0; j < S.ndust; j++) { int i = S.dust[j], vx = k_vrr(-60, 60); k_spark((i % GW) * 1024 + 512, (i / GW) * 1024 + 1024, vx, 0, 22, C_AMBER, 30); }
    if (S.let) { int cx = S.let_x / S.let, cy = S.let_y / S.let, n = S.let > 12 ? 12 : S.let;
        for (int j = 0; j < n; j++) { int ox = k_vrr(-10, 10); int vx = k_vrr(-420, 420); int vy = k_vrr(-760, -120); k_spark((cx + ox) * 1024, cy * 1024, vx, vy, 34, j & 3 ? C_AMBER : C_BONE, 46); }
        if (W.rumble < 20 && S.let >= 5) { k_snd(1, 95, 34, 520, q(170 + S.let * 4), pan_of(cx)); k_snd(5, 150, 30, 420, q(60 + S.let * 3), pan_of(cx)); }
        W.rumble += S.let; if (W.rumble > 400) W.rumble = 400;
        }       // no shake of the picture, it was far too much on the cabinet; the fall is told by sparks and sound
    W.rumble -= (W.rumble + 15) >> 4;
    W.hiss += (S.moved * 4 - W.hiss) / 6; W.wsound += (S.wmoved * 4 - W.wsound) / 6;
    if (S.wmoved > 40 && W.wsound < 60) k_snd(6, 260, 1300, 420, q(120), 128);        // water let go: a splash
    { int g = W.hiss / 5 + W.wsound / 4; if (g > 120) g = 120; k_hum(2, W.wsound > W.hiss ? 1500 : 4200, q(g), 128); }
    for (int k = 0; k < 2; k++) { Digger *d = &W.d[k]; int pad = 0, hit = 0;
        if (live && d->ai) { int p = ai_pad(k); pad = p & 0xffff; hit = p >> 16; }
        else if (live) { pad = W.two ? K.pad[k] : K.pad[0] | K.pad[1]; hit = W.two ? K.hit[k] : K.hit[0] | K.hit[1]; }
        if (d->alive || live) digger_frame(k, pad, hit, live); }
    for (int i = 0; i < NCRE; i++) crea_frame(i, live);
    if (W.chain_t > 0) W.chain_t--;
    for (int i = 0; i < NPOP; i++) if (W.pop[i].t > 0) { W.pop[i].t--; if (W.pop[i].t & 1) W.pop[i].y--; }
    props_keep();
    W.room = headroom(); if (live && W.room <= 0) W.full = 1;
    if (live) { int any = 0; for (int k = 0; k < 2; k++) if (W.d[k].alive || (W.d[k].lives > 0 && (k == 0 || W.two))) any = 1; if (!any && ++W.lost_t > 60) W.out = 1; if (any) W.lost_t = 0; }
}
