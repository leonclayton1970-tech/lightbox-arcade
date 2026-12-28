// Pendula: one button. Hold it and a rope of light goes to the nearest lamp ahead; let go and you fly.
// SWING is three minutes alone against your own best run, which swings beside you as a ghost.
// RACE is two riders on one screen: fall into the sea, hit a tower or drop off the back of the screen and the
// other takes the point. First to five.
// The rules are whole numbers: places and speeds are pixels times 256. The course is made from its own dice,
// so SWING is the same course every time and a ghost means something.
#include "kit.h"

#define SEA 656                 // the sea's surface, pixels down the screen
#define REACH 270               // how far a rope can be thrown
#define GRAV 62                 // pixels/256 a frame, a frame
#define LMIN (112 << 8)         // a held rope winds in to this length
#define REEL 300                // by this much a frame
#define PUMP 20                 // a held rope adds this to the swing each frame
#define VPUMP (11 << 8)         // until the rider is this fast
#define VMAX (17 << 8)
#define CATCH 300                // a rope that snaps taut faster than this keeps the speed
#define BURN 80                 // frames an amber lamp holds a rope
#define NANCH 64
#define NSLAB 8
#define TRAIL 26
#define RUN_FRAMES 10800
#define GHOST_EVERY 6
#define NGHOST (RUN_FRAMES / GHOST_EVERY)
#define START_X 300

enum { ST_TITLE, ST_PLAY };
enum { M_SWING, M_RACE };
enum { PH_INTRO, PH_LIVE, PH_POINT, PH_END };
typedef struct { s32 x, y, y0; s16 kind, burn, dark, ph; } Lamp;      // kind 0 a lamp, 1 amber (it burns out under a rope), 2 one that drifts
typedef struct { s32 x, w, top; } Tower;
typedef struct {
    s32 x, y, vx, vy, len;
    int alive, hooked, a, last, ai, human, wait, hook_t, fly_t;
    int ai_hold, ai_wait, ai_delay;
    int whip_t, whip_a; s32 whip_x, whip_y;                           // the rope let go, snapping back to its lamp
    s32 tx[TRAIL], ty[TRAIL]; int tn;
} Rider;
static struct {
    int state, mode, phase, t, sel;
    s32 cam; int cam_e;
    Lamp an[NANCH]; int gen_n, tower_in; s32 gen_x, gen_y; u32 crng;
    Tower tw[NSLAB]; int tw_n;
    Rider r[2];
    int time, dist, new_best, wins[2], round, lazy;
} G;
static struct { s32 best, n; s32 gx[NGHOST]; s16 gy[NGHOST]; } SV;      // kept beside the game file
static s32 cur_gx[NGHOST]; static s16 cur_gy[NGHOST];
static const int RCOL[2] = { C_VIOLET, C_GREEN };
static const char *RNAME[2] = { "VIOLET", "GREEN" };
static const int SCALE[8] = { 294, 349, 392, 440, 523, 587, 698, 784 };   // D minor, five notes to the octave: every lamp rings one
static const KTune T_TITLE = { 76, { 50, 46, 43, 45 }, { 1, 0, 1, 1 }, 0x0101, 0x1111, 0x0000, 0x0000, { 0, 2, 3, 2, 1, 2, 3, 4 }, 256, 170 };
static const KTune T_SWING = { 116, { 50, 53, 48, 45 }, { 1, 0, 0, 1 }, 0x1111, 0x5a5a, 0x0101, 0x4444, { 0, 2, 1, 3, 2, 4, 3, 1 }, 200, 170 };
static const KTune T_RACE = { 132, { 45, 41, 48, 43 }, { 1, 0, 0, 0 }, 0x5555, 0xb6b6, 0x1111, 0x4444, { 3, 2, 1, 0, 1, 2, 4, 2 }, 150, 190 };
static const KMenu MENU = { 3, { "1 PLAYER  SWING", "1 PLAYER  RACE VS COMPUTER", "2 PLAYERS  RACE" },
    { "THREE MINUTES ALONE. HOW FAR? BEAT YOUR OWN GHOST.", "LEAVE THE COMPUTER BEHIND. FIRST TO FIVE.", "PLAYER 1 IS VIOLET. PLAYER 2 IS GREEN. FIRST TO FIVE." },
    "HOLD ANY BUTTON TO THROW A ROPE. LET GO TO FLY.", "THE RING SHOWS THE LAMP YOUR ROPE WILL TAKE.", 84 };

// ---- the course: lamps hung over the sea, further apart and less level the further you go, and towers to clear
static u32 crnd(void) { G.crng = G.crng * 1664525u + 1013904223u; return G.crng >> 8; }
static int crr(int a, int b) { return a + (int)(crnd() % (u32)(b - a + 1)); }
static Lamp *L(int seq) { return &G.an[((seq % NANCH) + NANCH) % NANCH]; }
static int first_seq(void) { return G.gen_n > NANCH ? G.gen_n - NANCH : 0; }
static void gen_one(void) {
    int i = G.gen_n, d = i > 200 ? 100 : i * 100 / 200; Lamp *a = L(i); memset(a, 0, sizeof *a);
    if (i == 0) { G.gen_x = START_X; G.gen_y = 230; }
    else { int gap = crr(150 + d * 40 / 100, 205 + d * 105 / 100); int dy = crr(-(30 + d * 8 / 10), 30 + d * 8 / 10); G.gen_x += gap; G.gen_y = k_clamp(G.gen_y + dy, 110, 350); }
    a->x = G.gen_x; a->y = a->y0 = G.gen_y; a->ph = (s16)crr(0, 1023);
    if (i > 22) { int k = crr(0, 99); if (k < d / 4 + 4) a->kind = 1; else if (k < d / 4 + d / 5 + 8) { a->kind = 2; if (a->y0 > 300) a->y0 = 300; } }
    if (i > 30 && --G.tower_in <= 0) {
        Lamp *p = L(i - 1); Tower *t = &G.tw[G.tw_n++ % NSLAB]; int hi = p->y0 > a->y0 ? p->y0 : a->y0;
        t->w = 28; t->x = (p->x + a->x) / 2 - 14; int top = hi + 215 - d * 75 / 100; top += crr(0, 40); t->top = k_clamp(top, 300, 610);
        G.tower_in = crr(4, 9) - d / 34;
    }
    G.gen_n++;
}
static void course_start(u32 seed) {
    G.crng = seed; G.gen_n = 0; G.tw_n = 0; G.tower_in = 3; memset(G.tw, 0, sizeof G.tw); for (int i = 0; i < NSLAB; i++) G.tw[i].x = -100000;
    G.cam = 0; G.cam_e = 0; while (G.gen_x < 2200 || G.gen_n < 8) gen_one();
}
static int in_tower(int px, int py) { for (int i = 0; i < NSLAB; i++) { Tower *t = &G.tw[i]; if (px >= t->x && px <= t->x + t->w && py >= t->top) return 1; } return 0; }
static int tower_between(int x0, int x1) { if (x0 > x1) { int s = x0; x0 = x1; x1 = s; } for (int i = 0; i < NSLAB; i++) { Tower *t = &G.tw[i]; if (t->x + t->w >= x0 && t->x <= x1) return 1; } return 0; }
// a rope cannot be thrown through a tower
static int rope_clear(int x0, int y0, int x1, int y1) {
    for (int i = 0; i < NSLAB; i++) { Tower *t = &G.tw[i]; int cx = t->x + t->w / 2;
        if ((cx < x0 && cx < x1) || (cx > x0 && cx > x1) || x0 == x1) continue;
        if (y0 + (y1 - y0) * (cx - x0) / (x1 - x0) >= t->top) return 0; }
    return 1;
}
// the lamp a rope thrown now would take: the nearest one ahead and not below, within reach, or failing that the nearest behind
static int target(const Rider *r) {
    int px = r->x >> 8, py = r->y >> 8, best = -1, back = -1, bd = REACH * REACH + 1, kd = bd;
    for (int s = first_seq(); s < G.gen_n; s++) { Lamp *a = L(s); int dx = a->x - px, dy = a->y - py;
        if (a->dark || dx < -REACH || dx > REACH || dy > 24) continue;           // a rope is thrown upwards: never to a lamp below
        int d2 = dx * dx + dy * dy; if (d2 > REACH * REACH || !rope_clear(px, py, a->x, a->y)) continue;
        if (dx > 0) { if (d2 < bd) { bd = d2; best = s; } } else if (d2 < kd) { kd = d2; back = s; } }
    return best >= 0 ? best : back;
}

// ---- a rider
static int sx_of(int wx) { return wx - G.cam_e; }
static int pan_of(int wx) { return k_clamp((wx - G.cam_e) * 256 / SW, 0, 256); }
static void trail_reset(Rider *r) { r->tn = 0; }
static void hang(Rider *r, int seq, int len, int ang) {          // put a rider on a lamp, hanging still
    Lamp *a = L(seq); a->dark = 0; a->burn = 0;
    r->x = (a->x << 8) + (k_cos(ang) * len >> 4); r->y = (a->y << 8) + (k_sin(ang) * len >> 4); r->vx = r->vy = 0; r->len = len << 8;
    r->alive = 1; r->hooked = 1; r->a = r->last = seq; r->wait = 0; r->hook_t = r->fly_t = 0; r->whip_t = 0; r->ai_hold = 1; r->ai_wait = 0; trail_reset(r);
}
static void hook(Rider *r, int k, int seq) {
    Lamp *a = L(seq); s64 dx = r->x - ((s64)a->x << 8), dy = r->y - ((s64)a->y << 8); int d = k_sqrt(dx * dx + dy * dy);
    r->hooked = 1; r->a = r->last = seq; r->len = d < (40 << 8) ? (40 << 8) : d; r->hook_t = 0; r->whip_t = 0;
    k_boom(sx_of(a->x), a->y, RCOL[k], 110);
    int n = k_clamp((350 - a->y0) / 31, 0, 7); k_snd(3, SCALE[n], SCALE[n] * 2, 700, G.state == ST_TITLE ? 40 : 110, pan_of(a->x));
}
static void let_go(Rider *r, int k) {
    if (!r->hooked) return;
    r->hooked = 0; r->fly_t = 0; r->whip_t = 12; r->whip_a = r->a; r->whip_x = r->x; r->whip_y = r->y;
    int sp = k_sqrt((s64)r->vx * r->vx + (s64)r->vy * r->vy) >> 8;
    if (G.state != ST_TITLE) k_snd(6, 300, 1200, 140 + sp * 12, 30 + sp * 6, pan_of(r->x >> 8));
    (void)k;
}
static void lose(int k, int why) {                                // why: 0 the sea, 1 a tower, 2 left behind
    Rider *r = &G.r[k]; int x = sx_of(r->x >> 8), y = r->y >> 8, quiet = G.state == ST_TITLE;
    r->alive = 0; r->hooked = 0; r->wait = 55; k_note("rider %d lost (%d) at %d m, lamp %d", k, why, ((r->x >> 8) - START_X) / 20, r->last);
    if (why == 0) { for (int i = 0; i < 46; i++) { int a = k_vrr(560, 976); int s = k_vrr(500, 1700); k_spark(x * 256, (SEA - 2) * 256, (k_cos(a) * s >> 12) + (r->vx >> 2), k_sin(a) * s >> 12, k_vrr(30, 70), i & 3 ? C_BLUE : C_BONE, 40); }
        k_boom(x, SEA, C_BLUE, 200); if (!quiet) { k_snd(5, 240, 40, 700, 260, pan_of(r->x >> 8)); k_snd(6, 200, 2400, 500, 120, pan_of(r->x >> 8)); } }
    else { k_burst(x, y, why == 1 ? C_RED : RCOL[k], 50, 1500); k_boom(x, y, why == 1 ? C_RED : RCOL[k], 180); if (!quiet) k_snd(5, 170, 38, 750, 280, pan_of(r->x >> 8)); }
    if (!quiet) K.shake = 14;
}
static void rider_step(Rider *r, int k, int hold) {
    if (!r->alive) return;
    if (r->hooked && !hold) let_go(r, k);
    else if (!r->hooked && hold) { int t = target(r); if (t >= 0) hook(r, k, t); }
    r->vy += GRAV;
    if (r->hooked) {
        if (r->len > LMIN) { r->len -= REEL; if (r->len < LMIN) r->len = LMIN; }
        int sp = k_sqrt((s64)r->vx * r->vx + (s64)r->vy * r->vy);
        if (sp >= 48 && sp < VPUMP) { r->vx += r->vx * PUMP / sp; r->vy += r->vy * PUMP / sp; }
        else if (sp < 48 && k_abs(r->x - (L(r->a)->x << 8)) < (10 << 8)) r->vx += 60;      // hanging dead still under the lamp: a nudge
        r->hook_t++;
    } else r->fly_t++;
    r->x += r->vx; r->y += r->vy;
    if (r->hooked) {
        Lamp *a = L(r->a); s64 dx = r->x - ((s64)a->x << 8), dy = r->y - ((s64)a->y << 8), d = k_sqrt(dx * dx + dy * dy);
        if (d > r->len && d > 0) {
            r->x = (a->x << 8) + (s32)(dx * r->len / d); r->y = (a->y << 8) + (s32)(dy * r->len / d);
            s64 vr = (r->vx * dx + r->vy * dy) / d;
            if (vr > 0) {
                r->vx -= (s32)(vr * dx / d); r->vy -= (s32)(vr * dy / d);
                if (vr > CATCH) {                                 // the rope snaps taut: most of the speed along it is thrown into the swing
                    s64 tx = -dy, ty = dx, vt = (r->vx * tx + r->vy * ty) / d;
                    if (vt < 0 || (vt == 0 && tx < 0)) { tx = -tx; ty = -ty; vt = -vt; }
                    s64 nv = k_sqrt(vt * vt + vr * vr * 3 / 4); r->vx = (s32)(nv * tx / d); r->vy = (s32)(nv * ty / d);
                }
            }
        }
        if (a->kind == 1 && ++a->burn >= BURN) { a->dark = 300; a->burn = 0; for (int j = 0; j < 2; j++) if (G.r[j].hooked && G.r[j].a == r->a) let_go(&G.r[j], j);
            k_burst(sx_of(a->x), a->y, C_AMBER, 14, 700); if (G.state != ST_TITLE) k_snd(2, 0, 0, 90, 90, pan_of(a->x)); }
    }
    int sp = k_sqrt((s64)r->vx * r->vx + (s64)r->vy * r->vy);
    if (sp > VMAX) { r->vx = (s32)((s64)r->vx * VMAX / sp); r->vy = (s32)((s64)r->vy * VMAX / sp); }
    if (r->y < -(600 << 8)) { r->y = -(600 << 8); if (r->vy < 0) r->vy = 0; }
    if (r->tn < TRAIL) r->tn++;
    for (int i = TRAIL - 1; i > 0; i--) { r->tx[i] = r->tx[i - 1]; r->ty[i] = r->ty[i - 1]; }
    r->tx[0] = r->x >> 8; r->ty[0] = r->y >> 8;
    if ((r->y >> 8) > SEA) lose(k, 0);
    else if (in_tower(r->x >> 8, r->y >> 8)) lose(k, 1);
    else if (sp > (9 << 8) && (K.tick & 1)) k_spark(r->x - G.cam_e * 256, r->y, -r->vx >> 2, -r->vy >> 2, 18, RCOL[k], 0);   // fast enough to shed light
}
// ---- the computer on a rope
// would letting go now carry it to where a lamp further on can be reached?
static int flight_ok(const Rider *r) {
    s32 x = r->x, y = r->y, vx = r->vx, vy = r->vy;
    for (int f = 0; f < 120; f++) {
        vy += GRAV; x += vx; y += vy; int px = x >> 8, py = y >> 8;
        if (py > SEA - 60 || in_tower(px, py)) return 0;
        if (f < 5 || (f & 1)) continue;
        for (int s = r->a + 1; s <= r->a + 3 && s < G.gen_n; s++) { Lamp *a = L(s); int dx = a->x - px, dy = a->y - py;
            if (!a->dark && dx > 10 && dy < 0 && dx * dx + dy * dy < (REACH - 50) * (REACH - 50) && vy > -(2 << 8) && !tower_between(px, a->x)) return 1; }
    }
    return 0;
}
static int ai_want(Rider *r) {
    int px = r->x >> 8, py = r->y >> 8;
    if (r->hooked) {
        if (r->vx > 0 && r->vy < 0 && -r->vy * 2 >= r->vx && -r->vy <= r->vx * 3 && (flight_ok(r) || r->hook_t > 480)) return 0;
        if (L(r->a)->kind == 1 && L(r->a)->burn > BURN - 4) return 0;
        return 1;
    }
    int t = target(r); if (t < 0) return 0;
    Lamp *a = L(t); int falling = r->vy > 0, low = py > SEA - 230 || py + (r->vy * 22 >> 8) > SEA - 110;
    if (a->x <= px || tower_between(px, a->x)) return falling && low;   // nothing safe ahead yet: keep flying unless the sea is near
    return r->vy > -(1 << 8);
}
static int ai_hold(Rider *r) {                                // slow hands: what it decides happens a few frames late
    if (r->ai_wait > 0) { if (--r->ai_wait == 0) r->ai_hold = !r->ai_hold; return r->ai_hold; }
    if (ai_want(r) != r->ai_hold) { int d = G.lazy ? k_rr(G.lazy / 2, G.lazy) : 0; if (d == 0) r->ai_hold = !r->ai_hold; else r->ai_wait = d; }
    return r->ai_hold;
}

// ---- the world, one frame of it
static void world_frame(int live) {
    for (int s = first_seq(); s < G.gen_n; s++) { Lamp *a = L(s);
        if (a->kind == 2) { int y = a->y0 + (k_sin((int)K.tick * 4 + a->ph) * 56 >> 12); a->y = y > 380 ? 380 : y; }
        if (a->dark > 0) a->dark--;
        if (a->burn > 0) { int held = 0; for (int k = 0; k < 2; k++) if (G.r[k].alive && G.r[k].hooked && G.r[k].a == s) held = 1; if (!held) a->burn--; } }
    if (live) for (int k = 0; k < 2; k++) { Rider *r = &G.r[k]; if (!r->alive) continue;
        int hold = r->ai ? ai_hold(r) : (K.pad[k] & P_ANY) != 0; rider_step(r, k, hold); }
    for (int k = 0; k < 2; k++) if (G.r[k].whip_t > 0) G.r[k].whip_t--;
    int lead = -1; for (int k = 0; k < 2; k++) if (G.r[k].alive && (lead < 0 || G.r[k].x > G.r[lead].x)) lead = k;
    if (lead >= 0) { s32 want = G.r[lead].x - ((G.mode == M_RACE && G.state == ST_PLAY ? 470 : 330) << 8), back = G.r[lead].x - (150 << 8);
        if (want > G.cam) G.cam += (want - G.cam) / 9 + 1; else if (back < G.cam) G.cam += (back - G.cam) / 9 - 1;      // it follows a rider who swings back, but late
        if (G.cam < 0) G.cam = 0; }
    int e = (G.cam >> 8) & ~1; if (e != G.cam_e) { k_fx_scroll(e - G.cam_e, 0); G.cam_e = e; }
    K.view_x = (G.cam >> 8) & 1;
    while (G.gen_x < (G.cam >> 8) + 2200) gen_one();
}
static int restart_seq(int from_x) { for (int s = first_seq(); s < G.gen_n; s++) if (L(s)->x >= from_x) return s; return G.gen_n - 1; }

// ---- the title, with the computer swinging behind it
static void title_enter(void) {
    memset(&G.r, 0, sizeof G.r); G.state = ST_TITLE; G.phase = PH_LIVE; G.t = 0; G.lazy = 0; K.msg_t = 0; k_fx_clear();
    course_start(k_rnd() | 1); hang(&G.r[0], 0, 130, 420); G.r[0].ai = 1; k_music(&T_TITLE);
}
static void start_swing(int who) {
    memset(&G.r, 0, sizeof G.r); G.state = ST_PLAY; G.mode = M_SWING; G.phase = PH_INTRO; G.t = 0; G.lazy = 0; k_fx_clear();
    course_start(20261221u); hang(&G.r[0], 0, 130, 420); G.r[0].ai = K.demo; G.r[0].human = !K.demo; (void)who;
    G.time = RUN_FRAMES; G.dist = 0; G.new_best = 0; k_say("THREE MINUTES", "HOLD TO THROW A ROPE. LET GO TO FLY.", 150, C_BONE); k_music(&T_SWING);
}
static void race_round(int from_x) {
    int s = restart_seq(from_x); L(s)->kind = 0; L(s)->y = L(s)->y0; k_fx_clear();
    hang(&G.r[0], s, 120, 420); hang(&G.r[1], s, 156, 420);
    for (int k = 0; k < 2; k++) { G.r[k].ai = K.demo || !G.r[k].human; G.r[k].ai_delay = 0; }
    G.phase = PH_INTRO; G.t = 0;
    char b[24]; k_num(k_put(b, "ROUND "), G.round); k_say(b, "FIRST TO FIVE", 110, C_BONE);
}
static void start_race(int who, int two) {                        // two: a person on each rope from the start
    memset(&G.r, 0, sizeof G.r); G.state = ST_PLAY; G.mode = M_RACE; G.lazy = 9;
    course_start(k_rnd() | 1); G.r[who].human = !K.demo; if (two) G.r[!who].human = !K.demo; G.wins[0] = G.wins[1] = 0; G.round = 1; race_round(START_X); k_music(&T_RACE);
}
static void count_in(void) { if (G.t == 60 || G.t == 90 || G.t == 120) k_snd(4, 440, 440, 140, 100, 128); }
static void swing_frame(void) {
    Rider *r = &G.r[0]; G.t++;
    if (G.phase == PH_INTRO) { world_frame(0); count_in(); if (G.t >= 150) { G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; k_snd(4, 880, 880, 400, 110, 128); } return; }
    if (G.phase == PH_END) { world_frame(0); if (G.t > 600 || (G.t > 120 && ((K.hit[0] | K.hit[1]) & (P_ANY | P_START)))) title_enter(); return; }
    world_frame(1);
    if (!r->alive && --r->wait <= 0) { int s = r->last; if (s < first_seq() || L(s)->x < (G.cam >> 8) + 120) s = restart_seq((G.cam >> 8) + 200); hang(r, s, 130, 420); }
    int e = RUN_FRAMES - G.time; if (e % GHOST_EVERY == 0 && e / GHOST_EVERY < NGHOST) { cur_gx[e / GHOST_EVERY] = r->x >> 8; cur_gy[e / GHOST_EVERY] = r->alive ? (s16)k_clamp(r->y >> 8, -30000, 30000) : 32767; }
    int d = ((r->x >> 8) - START_X) / 20; if (r->alive && d > G.dist) G.dist = d;
    if (G.time % 1800 == 0) k_note("distance %d m", G.dist);
    if (G.time % 12 == 0 && G.time < 0) k_note("x %d y %d v %d %d hooked %d lamp %d (%d,%d kind %d dark %d) len %d ht %d ok %d next (%d,%d)", r->x >> 8, r->y >> 8, r->vx, r->vy, r->hooked, r->a, L(r->a)->x, L(r->a)->y, L(r->a)->kind, L(r->a)->dark, r->len >> 8, r->hook_t, flight_ok(r), L(r->a + 1)->x, L(r->a + 1)->y);
    if (--G.time <= 0) {
        G.phase = PH_END; G.t = 0; char b[40];
        if (!K.demo && G.dist > SV.best) { G.new_best = 1; SV.best = G.dist; SV.n = NGHOST; memcpy(SV.gx, cur_gx, sizeof SV.gx); memcpy(SV.gy, cur_gy, sizeof SV.gy); k_save(); }
        k_num(k_put(b, G.new_best ? "A NEW BEST " : "DISTANCE "), G.dist); k_say("TIME", b, 600, C_BONE);
        static const int up[7] = { 294, 440, 587, 440, 587, 698, 880 }, down[5] = { 440, 349, 294, 220, 147 };
        if (G.new_best) k_snd_run(up, 7, 8, 1000, 110); else k_snd_run(down, 5, 12, 1400, 110);
    } else if (G.time == 1800 || G.time == 600) { k_snd(4, 1046, 1046, 100, 90, 128); k_snd_after(8, 4, 1046, 1046, 100, 90, 128); }
}
static void race_frame(void) {
    G.t++;
    if (G.phase == PH_INTRO) { world_frame(0); if (G.t == 30 || G.t == 60 || G.t == 90) k_snd(4, 440, 440, 140, 100, 128); if (G.t >= 120) { G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; k_snd(4, 880, 880, 400, 110, 128); } return; }
    if (G.phase == PH_END) { world_frame(0); if (G.t > 600 || (G.t > 120 && ((K.hit[0] | K.hit[1]) & (P_ANY | P_START)))) title_enter(); return; }
    if (G.phase == PH_POINT) { world_frame(1); if (G.t >= 110) { int x = 0; for (int k = 0; k < 2; k++) if (G.r[k].alive && (G.r[k].x >> 8) > x) x = G.r[k].x >> 8; if (x < (G.cam >> 8) + 300) x = (G.cam >> 8) + 300; G.round++; race_round(x + 60); } return; }
    for (int k = 0; k < 2; k++) if (!K.demo && !G.r[k].human && (K.hit[k] & P_ANY)) { G.r[k].human = 1; G.r[k].ai = 0; }   // a second player takes the computer's rope
    if (K.demo) G.lazy = 3;
    else { int h = G.r[0].ai ? 1 : 0, c = !h; s32 lead = G.r[c].x - G.r[h].x;                                               // the computer's hands: slower when it is well ahead, quicker when it trails
        G.lazy = !G.r[c].ai ? 0 : lead > (160 << 8) ? 15 : lead < -(200 << 8) ? 5 : 9; }
    world_frame(1);
    for (int k = 0; k < 2; k++) if (G.r[k].alive && (G.r[k].x >> 8) < (G.cam >> 8) - 24) lose(k, 2);
    int out = !G.r[0].alive + !G.r[1].alive;
    if (out == 2) { G.phase = PH_POINT; G.t = 40; G.round--; k_say("BOTH LOST", "NO POINT", 70, C_BONE); }
    else if (out == 1) {
        int w = G.r[0].alive ? 0 : 1; G.wins[w]++; char b[40], *e;
        e = k_num(k_put(b, "VIOLET "), G.wins[0]); k_num(k_put(e, "   GREEN "), G.wins[1]);
        if (G.wins[w] >= 5) { G.phase = PH_END; G.t = 0; k_say(w ? "GREEN WINS" : "VIOLET WINS", b, 600, RCOL[w]);
            static const int fan[7] = { 294, 440, 587, 440, 587, 698, 880 }; k_snd_run(fan, 7, 8, 1000, 110); }
        else { G.phase = PH_POINT; G.t = 0; k_say(w ? "GREEN TAKES IT" : "VIOLET TAKES IT", b, 100, RCOL[w]); k_snd(3, 587, 1174, 900, 120, 128); }
    }
}
static void g_init(void) { K.grid = 0; K.smear = 1; K.base[0] = 40; K.base[1] = 96; K.base[2] = 210; title_enter(); }
static void g_frame(void) {
    if (G.state == ST_TITLE) {
        G.t++; world_frame(1);
        Rider *r = &G.r[0]; if (!r->alive && --r->wait <= 0) hang(r, restart_seq((G.cam >> 8) + 200), 130, 420);
        if (G.t > 4200) title_enter();
        int c = k_menu_frame(&MENU, &G.sel); int who = (K.hit[1] & (P_ANY | P_START)) && !(K.hit[0] & (P_ANY | P_START)) ? 1 : 0;
        if (c == 0) start_swing(who); else if (c == 1 || c == 2) start_race(who, c == 2);
    } else {
        if (k_held_start()) { title_enter(); return; }
        if (G.mode == M_SWING) swing_frame(); else race_frame();
    }
    // the wind: louder and higher the faster the leading rider goes
    int sp = 0; for (int k = 0; k < 2; k++) if (G.r[k].alive) { int s = k_sqrt((s64)G.r[k].vx * G.r[k].vx + (s64)G.r[k].vy * G.r[k].vy) >> 8; if (s > sp) sp = s; }
    k_hum(2, 300 + sp * 170, G.state == ST_TITLE ? sp : sp * 4, 128);
}
static void g_demo(int mode, int arg) { if (mode == 1) start_race(0, 0); else { start_swing(0); G.lazy = arg; } }   // K_ARG: how slow the computer's hands are, to measure it
static u32 g_sum(void) {
    u32 h = K.rng ^ (u32)G.cam ^ (u32)(G.gen_n * 7919);
    for (int k = 0; k < 2; k++) { const Rider *r = &G.r[k]; h = h * 31 + (u32)r->x; h = h * 31 + (u32)r->y; h = h * 31 + (u32)r->vx; h = h * 31 + (u32)r->vy; h = h * 31 + (u32)(r->alive * 2 + r->hooked); }
    return h + (u32)G.time * 13u + (u32)(G.wins[0] * 5 + G.wins[1]);
}

// ---- the picture
// the rope from a lamp to a point: straight when taut, hanging in a curve when slack
static void rope_pts(int ax, int ay, int px, int py, int len, int pt[9][2]) {
    int dx = px - ax, dy = py - ay, d = k_sqrt((s64)dx * dx + (s64)dy * dy), sag = len > d ? (len - d) * 3 / 4 : 0, mx = (ax + px) / 2, my = (ay + py) / 2 + sag;
    for (int i = 0; i <= 8; i++) { int u = i, v = 8 - i; pt[i][0] = (v * v * ax + 2 * u * v * mx + u * u * px) / 64; pt[i][1] = (v * v * ay + 2 * u * v * my + u * u * py) / 64; }
}
static int rope_of(const Rider *r, int pt[9][2]) {              // returns how bright, 0 for none
    if (r->alive && r->hooked) { Lamp *a = L(r->a); rope_pts(sx_of(a->x), a->y, sx_of(r->x >> 8), r->y >> 8, r->len >> 8, pt); return 256; }
    if (r->whip_t > 0) { Lamp *a = L(r->whip_a); int f = r->whip_t, ax = sx_of(a->x), ex = ax + (sx_of(r->whip_x >> 8) - ax) * f / 12, ey = a->y + ((r->whip_y >> 8) - a->y) * f / 12;
        rope_pts(ax, a->y, ex + (k_sin(f * 170) * (12 - f) >> 11), ey, 0, pt); return f * 20; }
    return 0;
}
static void g_lights(void) {
    int ce = G.cam_e, pt[9][2];
    // the sea: a line of light that rolls, and the dark water under it
    for (int x = -(ce & 3) - 4; x < SW + 8; x += 4) { int wx = x + ce, y = SEA + (k_sin(wx * 3 + (int)K.tick * 5) * 5 >> 12) + (k_sin(wx * 7 - (int)K.tick * 3) * 3 >> 12); k_cell(x, y, C_BLUE, 150); }
    for (int j = 1; j <= 4; j++) k_hrow(0, SW - 1, SEA + 6 + j * 13, C_BLUE, 46 - j * 9, 256);
    for (int i = 0; i < NSLAB; i++) { Tower *t = &G.tw[i]; int x = sx_of(t->x); if (x < -60 || x > SW + 30) continue;
        for (int y = t->top; y < SH + 4; y += 4) { int edge = y == t->top; k_hrow(x, x + t->w, y, C_RED, edge ? 150 : 20, 80); if (!edge) { k_cell(x, y, C_RED, 96); k_cell(x + t->w, y, C_RED, 96); } } }
    for (int s = first_seq(); s < G.gen_n; s++) { Lamp *a = L(s); int x = sx_of(a->x), col = a->kind == 1 ? C_AMBER : C_BONE; if (x < -40 || x > SW + 40) continue;
        if (a->dark) { k_ring(x, a->y, 8, col, 46); continue; }
        int p = 210 + (k_sin((int)K.tick * 8 + a->ph) * 40 >> 12); if (a->burn) p = p * (BURN - a->burn) / BURN + ((K.tick & 2) ? 70 : 0);
        k_blob(x, a->y, col, p, 4); if (a->kind == 2) k_ring(x, a->y, 18, C_BONE, 70);
        for (int j = 0; j < 4; j++) k_cell(x + (k_sin((int)K.tick * 9 + j * 230 + a->ph) * 5 >> 12), SEA + 12 + j * 12, col, (52 - j * 11) * p >> 8); }   // its light on the water
    for (int k = 0; k < 2; k++) { Rider *r = &G.r[k]; int b = rope_of(r, pt);
        if (b) for (int i = 0; i < 8; i++) k_rope(pt[i][0], pt[i][1], pt[i + 1][0], pt[i + 1][1], RCOL[k], b * 90 >> 8);
        if (!r->alive) continue;
        for (int i = r->tn - 1; i >= 1; i -= 1) k_cell(sx_of(r->tx[i]), r->ty[i], RCOL[k], 26 + 150 * (r->tn - i) / r->tn);
        k_blob(sx_of(r->x >> 8), r->y >> 8, RCOL[k], 640, 4);
        if (!r->hooked && (r->human || G.state == ST_TITLE)) { int t = target(r); if (t >= 0) k_ring(sx_of(L(t)->x), L(t)->y, 26 + k * 6, RCOL[k], 170); } }
    if (G.state == ST_PLAY && G.mode == M_SWING && G.phase == PH_LIVE) { int gi = (RUN_FRAMES - G.time) / GHOST_EVERY; if (gi < SV.n && SV.gy[gi] != 32767) k_blob(sx_of(SV.gx[gi]), SV.gy[gi], C_BONE, 110, 3); }
    if (G.state == ST_TITLE) k_menu_lights("PENDULA");
    else if (G.phase == PH_INTRO) { int t0 = G.mode == M_SWING ? 60 : 30; if (G.t >= t0 && G.t < t0 + 90) { char d[2] = { (char)('3' - (G.t - t0) / 30), 0 }; int f = 30 - (G.t - t0) % 30; k_glow_text(400, d, C_BONE, 80 + f * 6); } }
}
static void g_sharp(void) {
    int ce = G.cam_e, pt[9][2]; char b[64], *e;
    for (int i = 0; i < 64; i++) { int far = i & 1, hx = (int)((u32)i * 7919u % 1500u), hy = (int)((u32)i * 104729u % 590u), x = ((hx - (ce >> (far ? 4 : 3))) % 1500 + 1500) % 1500 - 200, v = 34 + (int)((u32)i * 37u % 50u); k_px(x, 24 + hy, v, v, v + 24); }   // stars, two depths of them
    for (int i = 0; i < 34; i++) { u32 h1 = (u32)(i + 1) * 2654435761u; int hx = (int)((h1 >> 8) % 2100u), h = 5 + (int)((h1 >> 20) % 38u), x = ((hx - ce / 5) % 2100 + 2100) % 2100 - 500;   // spires on a far shore, to judge speed by
        for (int y = SEA - 12 - h; y < SEA - 10; y++) k_px(x, y, 9, 15, 30); if ((h1 >> 4 & 3) == 0) k_px(x, SEA - 13 - h, 70, 64, 50); }
    for (int s = first_seq(); s < G.gen_n; s++) { Lamp *a = L(s); int x = sx_of(a->x), col = a->kind == 1 ? C_AMBER : C_BONE; if (x < -40 || x > SW + 40) continue;
        k_seg(x, 0, x, a->y - 7, C_BONE, 26); if (!a->dark) k_dot(x, a->y, col, 256); }                   // each lamp hangs on a thread from the dark
    for (int k = 0; k < 2; k++) { Rider *r = &G.r[k]; int br = rope_of(r, pt);
        if (br) for (int i = 0; i < 8; i++) k_core(pt[i][0], pt[i][1], pt[i + 1][0], pt[i + 1][1], RCOL[k], br * 200 >> 8);
        if (!r->alive) continue;
        for (int i = r->tn - 1; i >= 1; i--) k_core(sx_of(r->tx[i]), r->ty[i], sx_of(r->tx[i - 1]), r->ty[i - 1], RCOL[k], 30 + 200 * (r->tn - i) / r->tn);
        int x = sx_of(r->x >> 8), y = r->y >> 8; k_flare(x, y, RCOL[k], 256);
        if (y < 0) k_pip(x, 12, RCOL[k], 1);                      // gone off the top: a mark at the edge to say where
        if (!r->hooked && (r->human || G.state == ST_TITLE)) { int t = target(r); if (t >= 0) k_circle(sx_of(L(t)->x), L(t)->y, 13 + k * 3, RCOL[k], 150); } }
    if (G.state == ST_TITLE) { k_menu_sharp(&MENU, G.sel);
        e = k_num(k_put(b, "SWING BEST "), SV.best); k_text(0, 30, 22, b, C_BONE, 130); return; }
    int top = 22, bot = SH - 50, Lx = 30, Rx = SW - 30;
    if (G.mode == M_SWING) {
        Rider *r = &G.r[0]; int sec = (G.time + 59) / 60;
        e = k_num(k_put(b, "DISTANCE "), G.dist); k_text(0, Lx, top, b, C_BONE, 230);
        k_time(b, G.time); k_text_mid(1, top - 8, b, sec <= 10 ? C_AMBER : C_BONE, 230);
        e = k_num(k_put(b, "BEST "), SV.best); k_text_right(0, Rx, top, b, C_BONE, 150);
        int gi = (RUN_FRAMES - G.time) / GHOST_EVERY;
        if (G.phase == PH_LIVE && gi < SV.n) {
            int d = ((r->x >> 8) - SV.gx[gi]) / 20; e = k_num(k_put(b, d >= 0 ? "AHEAD OF YOUR GHOST " : "BEHIND YOUR GHOST "), d >= 0 ? d : -d); k_text_right(0, Rx, bot, b, d >= 0 ? C_GREEN : C_AMBER, 200);
            for (int j = 1; j < 10 && gi - j >= 0; j++) if (SV.gy[gi - j] != 32767) k_dot(sx_of(SV.gx[gi - j]), SV.gy[gi - j], C_BONE, 120 - j * 11);
        }
    } else {
        for (int k = 0; k < 2; k++) { int x = k ? Rx : Lx, d = k ? -1 : 1;
            if (k) k_text_right(0, x, top, RNAME[k], RCOL[k], 230); else k_text(0, x, top, RNAME[k], RCOL[k], 230);
            for (int i = 0; i < 5; i++) k_pip(x + d * (8 + i * 20), top + 46, RCOL[k], i < G.wins[k]);
            if (!G.r[k].human && !K.demo) { if (k) k_text_right(0, x, bot, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[k], 110); else k_text(0, x, bot, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[k], 110); } }
        e = k_num(k_put(b, "ROUND "), G.round); k_text_mid(0, top, b, C_BONE, 150);
    }
    (void)e;
}
const KitGame kit_game = { "Pendula", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, &SV, sizeof SV };
