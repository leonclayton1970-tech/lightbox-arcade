// Handhold: climbing on two sticks. The left stick is the left hand and the right stick is the right hand; there are
// no buttons. Push a stick and that hand lets go and reaches; a ring marks the hold it will take; let the stick
// spring back and the hand grips it. A hand will not let go unless the other one is holding, so a slip of the stick
// never drops you. One person plays both sticks, or two people take a hand each: it is the same game.
// CLIMB is as high as you can get before the dark that rises under you takes your light, with the ghost of your best
// climb on the wall beside you. SPRINT is one hundred metres against the clock, with its own best and its own ghost.
//
// How a reach works. The body is a weight on two arms (ropes that pull tight, as Pendula's rope does). With one hand
// off, it swings from the other like a pendulum, and a reach is measured from the point above the body, not from
// the hand that holds: so the dotted circle of what the free hand can touch swings with you, and a hold too far away
// comes inside it at the far end of a swing. Let go with the back hand on a traverse and the body swings through
// under the front hand and carries the reach out ahead, as on monkey bars. Holding a stick over also leans the
// weight that way. The eight ways of the stick point at eight places round that circle and the hand takes the hold
// nearest the place pointed at. Pushing further round (up, then up and left) counts at once; any other change of
// direction counts only once it has been held three frames, so the flick of a stick springing back does not change
// the hold. A quick tap is enough: the ring is chosen on the frame the stick moves, and a tap made while the other
// hand is still in the air is kept for a quarter of a second and carried out when that hand lands.
// While both hands are on, a small bar in a hand's colour under a hold says that hand can take it from here.
// Holds: bone is solid. Amber crumbles after two seconds of being held and grows back later. Blue is a rest: it
// fills the grip of both hands. Red burns a hand off in under a second. Some holds drift or ferry across a gap.
// Grip: a hand that carries the weight alone tires (a ring closes round it); both hands on, it comes back slowly.
// A fall is not the end: after half a second a fresh push of either stick catches a hold in passing. Only the dark
// ends a climb. The dark is never more than a screen under the highest hold you have reached, and it gets faster.
// The wall is made from its own dice in named stretches (the ladder, the traverse, the gap, the overhang, the
// drifters, the coals, the ferry), each kind met first where it cannot hurt. Every step of the way up is checked as
// it is made: some direction of the stick must ring the next hold, or the holds in the way are taken out.
//
// Light that means something, and where each idea came from (research notes, "Coded effects for the cabinet"):
//   The lamp (classic effects 16 and 25: rock lit by a moving light, and the low-resolution light with a falloff that
//     the Red Blob visibility page suggests). The climber is the only lamp. Rock, and how bright a hold is, fall off
//     with distance from the body, so the eye is led to what is in reach and the way ahead is dim until you are near.
//   Small signals stacked on a grab (Celeste, read from its released source in the notes: a .05 s freeze, a short
//     shake, a burst; the notes suggest "freeze and shake on grab" for this game). Every grip rings a note and throws
//     a ring and chalk; a grab made on a swing holds the frame for a twentieth of a second; a catch out of a fall
//     shakes the picture.
//   Dust that tells (classic effect 21, particles: "climbers' chalk or falling rock"). An amber hold sheds sparks
//     faster the nearer it is to going, so what is about to give way is seen and not guessed.
//   Height you can see (classic effect 20, depth by parallax, turned on its side): the horizon stays put and the
//     lights of a far town spread out below it in proportion to the height climbed, with stars above.
// The computer climbs through the same two sticks as a person. It follows the way up the wall was built with, picks
// the stick direction that rings the hold it wants, waits on one hand for a swing or a drifting hold to bring the
// ring to it, and pushes to catch when it falls. Its dial is G.lazy: frames of thought between moves (0 sharpest).
// It takes any hand whose stick nobody has pushed, and gives a hand up the moment its stick is pushed.
// The rules are whole numbers: places and speeds are pixels times 256. Height is up the screen, so y falls as you climb.
#include "kit.h"

#define WALL_L 200              // the wall's two edges; the sky shows either side
#define WALL_R 760
#define PXM 32                  // pixels to a metre
#define Y0 (-214)               // the hold the right hand starts on: nought metres
#define ARM (72 << 8)           // how far under a hand the body hangs
#define REACH 118               // how far a free hand reaches from the point above the body
#define PROBE 84                // the stick points this far out from that point
#define GRAV 128                // pixels/256 a frame, a frame
#define LEAN 26                 // a reaching arm pulls the weight this much its own way
#define REEL (5 << 8)           // an arm longer than ARM pulls in by this a frame
#define AMBER_LIFE 120          // frames an amber hold bears a hand
#define RED_LIFE 55             // frames a red hold can be held
#define REGROW 480              // frames until a crumbled hold is back
#define GONE 32767              // a hold taken out for good
#define GRIP_MAX 360            // frames one hand can carry the weight alone
#define SPAN 190                // hands further apart than this: the older grip is pulled off
#define CATCH 104               // how near a hold must be to be caught in a fall
#define STUN 26                 // frames of a fall before a catch is possible
#define BELOW 600               // the dark is never further than this under the highest hold reached
#define NH 192
#define TRAIL 14
#define GHOST_EVERY 6
#define NGHOST 6000             // ten minutes
#define TOP_M 100               // SPRINT ends this high
#define TOP_Y (Y0 - TOP_M * PXM)
#define BODY_SY 440             // where the camera keeps the body, pixels down the screen

enum { ST_TITLE, ST_PLAY };
enum { M_CLIMB, M_SPRINT };
enum { PH_INTRO, PH_LIVE, PH_END };
enum { HS_HOLD, HS_REACH, HS_FLY, HS_LOOSE };                       // on a hold; off and reaching while the stick is held; on its way to grip; hanging free
enum { KD_BONE, KD_AMBER, KD_BLUE, KD_RED, KD_TOP };
enum { S_LADDER, S_AMBER, S_TRAV, S_GAP, S_OVER, S_DRIFT, S_RED, S_FERRY, S_N };
typedef struct { s32 x, y, x0, y0, prog; s16 kind, wear, dark, heat, amp, ph, sec, skind, note, held, route, axis; } Hold;   // prog: how far up the way it is, for the computer
typedef struct { int st, hold, from, mark, dir, raw, raw_t, latch, grip, t, born, deny, denied, buf, buf_t; s32 x, y, len; } Hand;
typedef signed char s8;
typedef struct { s32 y; s16 x; s8 hx[2], hy[2]; } GS;                // a ghost's body, and its hands from the body in 2-pixel steps
static struct {
    int state, mode, phase, t, sel, rerun, fake;
    Hold hd[NH]; int gen_n, gen_done, gr, last_rt, prev_rt; s32 gx, gy; u32 crng;                 // the wall and the dice that make it
    int sec, sec_n, sec_i, sec_p, sec_left, side, tdir, diff, rise; s32 sec_y0;
    s32 x, y, vx, vy, fx; Hand h[2]; int cx, cy, fall, fall_t, falls, dead, lamp, freeze, finish;  // the climber
    s32 cam, tide; int cam_e, top, wt, done_t, quiet;
    int human[2], lazy, ai_hand, ai_tgt, ai_t, ai_ph, ai_wait, ai_idle, ai_avoid, ai_avoid_t, ai_daze, helped, fk_dir, fk_t;
    int dbg, cur_sec, seen, name_t, name_k, hint_on, new_best, passed, m, bsx, bsy;
    s32 tx[TRAIL], ty[TRAIL]; int tn;
} G;
static struct { s32 best_m, best_t, gn[2]; GS g[2][NGHOST]; } SV;      // kept beside the game file: best height, best sprint time (frames), the two ghosts
static GS cur_g[NGHOST];
static int ai_stick[2];
static void rock_make(void);
static const int HCOL[2] = { C_VIOLET, C_GREEN };
static const int KCOL[5] = { C_BONE, C_AMBER, C_BLUE, C_RED, C_BONE };
static const u16 D8[8] = { P_RIGHT, P_RIGHT | P_DOWN, P_DOWN, P_DOWN | P_LEFT, P_LEFT, P_LEFT | P_UP, P_UP, P_UP | P_RIGHT };
static const int NOTE[15] = { 147, 175, 196, 220, 262, 294, 349, 392, 440, 523, 587, 698, 784, 880, 1047 };   // D minor, five notes to the octave: each stretch of wall climbs it
static const char *SNAME[S_N] = { "THE LADDER", "AMBER", "THE TRAVERSE", "THE GAP", "THE OVERHANG", "THE DRIFTERS", "THE COALS", "THE FERRY" };
static const char *SHINT[S_N] = { "PUSH A STICK TO REACH. LET IT GO TO GRIP.", "AMBER CRUMBLES IN TWO SECONDS. KEEP MOVING.", "SWING THE BACK HAND THROUGH. HOLD ITS STICK UNTIL THE RING SHOWS.",
    "TOO FAR? HOLD THE STICK. THE SWING CARRIES THE RING OUT.", "ALL AMBER. DO NOT STOP.", "THEY MOVE. WAIT FOR THE RING.", "RED BURNS. TOUCH AND GO.", "CATCH IT, LET GO BEHIND, RIDE ACROSS ON ONE HAND." };
static const KTune T_TITLE = { 72, { 50, 45, 46, 43 }, { 1, 1, 0, 1 }, 0x0101, 0x1010, 0x0000, 0x0000, { 0, 2, 3, 2, 4, 2, 3, 1 }, 256, 150 };
static const KTune T_CLIMB = { 104, { 50, 46, 53, 48 }, { 1, 0, 0, 0 }, 0x1111, 0x4924, 0x0101, 0x0000, { 0, 1, 2, 3, 2, 4, 3, 1 }, 190, 150 };
static const KTune T_SPRINT = { 138, { 45, 48, 43, 50 }, { 1, 0, 0, 1 }, 0x5555, 0xa5a5, 0x1111, 0x4444, { 0, 2, 3, 4, 3, 2, 1, 2 }, 140, 180 };
static const KMenu MENU = { 2, { "1 OR 2 PLAYERS  CLIMB", "1 OR 2 PLAYERS  SPRINT" },
    { "HOW HIGH BEFORE THE DARK? BOTH STICKS, OR A STICK EACH.", "100 METRES AGAINST THE CLOCK. BOTH STICKS, OR A STICK EACH." },
    "LEFT STICK IS THE LEFT HAND. RIGHT STICK IS THE RIGHT HAND.", "PUSH TO REACH FOR THE RINGED HOLD. LET GO TO GRIP IT.", 104 };

// ---- small things
static u32 crnd(void) { G.crng = G.crng * 1664525u + 1013904223u; return G.crng >> 8; }
static int crr(int a, int b) { return b <= a ? a : a + (int)(crnd() % (u32)(b - a + 1)); }
static Hold *H(int seq) { return &G.hd[((seq % NH) + NH) % NH]; }
static int first_seq(void) { return G.gen_n > NH ? G.gen_n - NH : 0; }
static int tide_px(void) { return (int)(G.tide >> 8); }
static int hold_live(int s) { if (s < first_seq() || s >= G.gen_n) return 0; const Hold *h = H(s); return !h->dark && h->y < tide_px() - 2; }
static int pan_of(int x) { return k_clamp(x * 256 / SW, 0, 256); }
static int quiet(void) { return G.state == ST_TITLE; }
static int comp(int i) { return K.demo ? !(G.fake && i == 0) : G.state == ST_TITLE || !G.human[i]; }   // the computer has this hand
static int dir_vec(int bits, int *ux, int *uy) {                  // a stick's direction as a step of length 256
    int x = ((bits & P_RIGHT) != 0) - ((bits & P_LEFT) != 0), y = ((bits & P_DOWN) != 0) - ((bits & P_UP) != 0);
    *ux = x * (y ? 181 : 256); *uy = y * (x ? 181 : 256); return x || y;
}
// The hold a free hand would take: of the holds inside the reach circle round (cx, cy) and on the stick's side of
// it, the one nearest the place the stick points at. other: the hold the other hand is on.
static int pick(int cx, int cy, int bits, int other) {
    int ux, uy; if (!dir_vec(bits, &ux, &uy)) return -1;
    int px = cx + ux * PROBE / 256, py = cy + uy * PROBE / 256, best = -1, bd = 1 << 30;
    for (int s = first_seq(); s < G.gen_n; s++) { const Hold *h = H(s); int ex = h->x - cx, ey = h->y - cy;
        if (ey > REACH || ey < -REACH || ex > REACH || ex < -REACH || s == other || !hold_live(s)) continue;
        int d2 = ex * ex + ey * ey, a = ex * ux + ey * uy; if (d2 > REACH * REACH || a <= 0 || (s64)a * a < (s64)9500 * d2) continue;
        int qx = h->x - px, qy = h->y - py, q = qx * qx + qy * qy; if (q < bd) { bd = q; best = s; } }
    return best;
}
static int dir_for(int cx, int cy, int tgt, int other, int prefer) {   // the stick direction that would ring that hold now, or 0
    if (prefer && pick(cx, cy, prefer, other) == tgt) return prefer;
    for (int o = 0; o < 8; o++) if (pick(cx, cy, D8[o], other) == tgt) return D8[o];
    return 0;
}
static int dir_to(int cx, int cy, int tx, int ty) { return D8[((k_atan(ty - cy, tx - cx) + 64) >> 7) & 7]; }
static void dust(int sx, int sy, int col, int n) {                // a puff that falls
    for (int i = 0; i < n; i++) { int a = k_vrr(0, 1023); int s = k_vrr(150, 650); int life = k_vrr(18, 44);
        k_spark(sx * 256, sy * 256, k_cos(a) * s >> 12, (k_sin(a) * s >> 12) - 160, life, col, 34); }
}

// ---- the wall: a way up made a hold at a time, each within a static reach of the last unless the stretch says
// otherwise, with spare holds beside it. G.diff runs 0 to 100 as the wall gets harder.
static int put(int x, int y, int kind, int prog, int route) {
    Hold *h = H(G.gen_n); memset(h, 0, sizeof *h); h->x = h->x0 = x; h->y = h->y0 = y; h->kind = (s16)kind; h->prog = prog; h->route = (s16)route;
    h->sec = (s16)G.sec_n; h->skind = (s16)G.sec; h->note = (s16)k_clamp(2 + (G.sec_y0 - y) / 46, 0, 14); h->ph = (s16)crr(0, 1023);
    return G.gen_n++;
}
static int room(int dir) { return dir > 0 ? WALL_R - 44 - G.gx : G.gx - (WALL_L + 44); }
static void fit(int *dx, int *dy, int max) { while (*dx * *dx + *dy * *dy > max * max) { if (k_abs(*dy) > 44) *dy += *dy > 0 ? -4 : 4; else *dx += *dx > 0 ? -4 : 4; } }
static void zig(int *dx, int *dy, int lo, int hi, int ulo, int uhi) {      // a step up and to the other side
    int w = crr(lo, hi); int u = crr(ulo, uhi); if (room(G.side) < w) G.side = -G.side; *dx = G.side * w; *dy = -u; G.side = -G.side;
}
static void across(int dir, int *dx, int *dy, int lo, int hi, int dlo, int dhi) { int w = crr(lo, hi); int u = crr(dlo, dhi); *dx = dir * w; *dy = u; }
static int can_pick(int a, int b) { return dir_for(H(a)->x, H(a)->y, b, a, 0) != 0; }
static int clear_of(int x, int y, int r) {
    for (int s = G.gen_n - 16 < first_seq() ? first_seq() : G.gen_n - 16; s < G.gen_n; s++) { const Hold *h = H(s); int dx = h->x0 - x, dy = h->y0 - y, rr = r + h->amp; if (dx * dx + dy * dy < rr * rr) return 0; }
    return 1;
}
static void next_section(void) {
    static const u8 SCRIPT[8] = { S_LADDER, S_AMBER, S_TRAV, S_GAP, S_OVER, S_DRIFT, S_RED, S_FERRY };
    static const u8 RUSH[8] = { S_LADDER, S_TRAV, S_OVER, S_GAP, S_DRIFT, S_RED, S_FERRY, S_AMBER };
    static const u8 LEN[S_N] = { 7, 6, 6, 4, 7, 6, 6, 4 };
    int s = G.sec_n < 8 ? (G.mode == M_SPRINT ? RUSH[G.sec_n] : SCRIPT[G.sec_n]) : S_LADDER;
    if (G.sec_n >= 8) do { s = crr(0, S_N - 1); } while (s == G.sec || (s == S_LADDER && G.diff > 50) || s == S_AMBER);
    if (G.mode == M_SPRINT && G.gy - 400 <= TOP_Y) s = S_LADDER;
    G.sec = s; G.sec_n++; G.sec_i = 0; G.sec_p = 0; G.sec_y0 = G.gy; G.tdir = G.gx < (WALL_L + WALL_R) / 2 ? 1 : -1;
    G.sec_left = LEN[s]; if (G.sec_n == 1) G.sec_left = G.mode == M_SPRINT ? 4 : 9; else if (G.mode == M_SPRINT && G.sec_left > 5) G.sec_left = 5;
    k_note("wall: stretch %d is %s from %d m, hardness %d", G.sec_n, SNAME[s], (Y0 - G.gy) / PXM, G.diff);
}
static void gen_step(void) {
    if (G.gen_done) return;
    if (G.mode == M_SPRINT && G.gy - 84 <= TOP_Y) {                // the top of the sprint: a row of holds, any of them the end
        G.sec_n++; G.sec = S_LADDER; G.sec_y0 = G.gy + 400;
        for (int x = G.gx - 150; x <= G.gx + 150; x += 60) if (x > WALL_L + 30 && x < WALL_R - 30) put(x, TOP_Y, KD_TOP, G.gr * 4 + 4, 1);
        G.gen_done = 1; return;
    }
    if (G.sec_left <= 0 && !G.rise) next_section();
    int d = G.diff, i = G.sec_i++, dx = 0, dy = 0, kind = KD_BONE, amp = 0, axis = 0, decoy = 40 - d / 5, dkind = KD_BONE, check = 1, wide = 0, from = G.last_rt, sec = G.sec;
    if (G.rise) { G.rise--; G.sec_left++; sec = -1; decoy = 0; zig(&dx, &dy, 30, 46, 70, 84); }   // straight up after a run sideways, so the way cannot be cut short from below
    switch (sec) {
    case S_LADDER: zig(&dx, &dy, 44, 70 + d / 6, 56, 78 + d / 8); break;
    case S_AMBER: zig(&dx, &dy, 44, 72, 56, 80); dkind = KD_AMBER; decoy = 70; if (i == 4 || (d > 30 && i == 2)) kind = KD_AMBER; break;
    case S_TRAV: decoy = 24;
        across(G.tdir, &dx, &dy, 70, 90 + d / 10, -16, 10);
        if (room(G.tdir) - k_abs(dx) < 96) { G.sec_left = 1; G.rise = 2; }                      // the wall's edge: the run ends here
        break;
    case S_GAP: decoy = 0;                                         // room is made first, then two level holds, then the gap a swing crosses
        if (G.sec_p == 0) across(G.tdir, &dx, &dy, 78, 86, -6, 6);
        else if (G.sec_p == 1) { across(G.tdir, &dx, &dy, 128, 136 + d / 8, -8, 10); if (k_abs(dx) > room(G.tdir)) dx = G.tdir * room(G.tdir); check = 0; wide = 1; }
        else { G.side = G.tdir; zig(&dx, &dy, 30, 46, 66, 80); }
        G.sec_p++; break;
    case S_OVER: { int w = crr(30, 56); int u = crr(46, 68); if (room(G.tdir) < 64) G.tdir = -G.tdir; dx = G.tdir * w; dy = -u;
        kind = i == 0 || (i % 3 == 2 && d < 70) ? KD_BONE : KD_AMBER; decoy = d < 50 ? 30 : 12; } break;
    case S_DRIFT: zig(&dx, &dy, 36, 54, 50, 62); if (i & 1) { amp = 34 + d / 6; axis = crr(0, 3) == 0; decoy = 0; } else decoy = 20; break;
    case S_RED: zig(&dx, &dy, 44, 72, 56, 80); dkind = KD_RED; decoy = 75; if (d > 45 && i == 3) kind = KD_RED; break;
    case S_FERRY: decoy = 0;                                       // a hold that carries a hand across a space too wide to swing
        if (G.sec_p == 0) { if (room(G.tdir) >= 256) G.sec_p = 1; else { across(-G.tdir, &dx, &dy, 50, 64, -78, -66); G.sec_left++; break; } }   // room is made first, going up and away
        if (G.sec_p == 1) { dx = G.tdir * 124; dy = -20; amp = 64; check = 0; }
        else if (G.sec_p == 2) { dx = G.tdir * 124; dy = -20; check = 0; wide = 1; }
        else { G.side = G.tdir; zig(&dx, &dy, 30, 46, 66, 80); }
        G.sec_p++; break;
    }
    if (check) fit(&dx, &dy, 104);
    int x = k_clamp(G.gx + dx, WALL_L + 40, WALL_R - 40), y = G.gy + dy;
    if (i == 0 && sec >= 0 && G.sec_n > 3 && d >= 10 && (G.sec == S_GAP || G.sec == S_OVER || G.sec == S_RED)) kind = KD_BLUE;   // a rest before the hard stretches
    if (amp == 64 && from >= 0 && H(from)->kind == KD_BONE && !H(from)->amp) H(from)->kind = KD_BLUE;                         // and a rest to wait for the ferry on
    int s = put(x, y, kind, G.gr * 4, 1); H(s)->amp = (s16)amp; H(s)->axis = (s16)axis; G.gr++;
    if (from >= 0 && H(from)->amp) check = 0;
    if (check && from >= 0 && !can_pick(from, s)) {                // a spare hold is in the way of the stick: take the spares since the last step out
        for (int q = from + 1; q < s; q++) if (!H(q)->route) H(q)->dark = GONE;
        if (!can_pick(from, s)) k_note("wall: step %d cannot be rung from the hold before it", G.gr);
    }
    if (decoy > 0 && check && crr(0, 99) < decoy) {                // a spare hold to one side, kept only if every step can still be rung
        int side = crr(0, 1) ? 1 : -1; int w = crr(62, 112); int v = crr(-36, 36); int r = crr(0, 99); int qx = x + side * w;
        if (qx < WALL_L + 34 || qx > WALL_R - 34) qx = x - side * w;
        if (dkind == KD_BONE && d > 25) dkind = r < d / 3 ? KD_AMBER : r < d / 3 + d / 5 ? KD_RED : KD_BONE;
        if (qx >= WALL_L + 34 && qx <= WALL_R - 34 && clear_of(qx, y + v, 56)) {
            put(qx, y + v, dkind, G.gr * 4 - 6, 0);
            if ((from >= 0 && !can_pick(from, s)) || (G.prev_rt >= 0 && from >= 0 && !H(G.prev_rt)->amp && !H(from)->amp && H(from)->route != 2 && !can_pick(G.prev_rt, from))) G.gen_n--;
        }
    }
    if (wide) for (int q = first_seq(); q < s; q++) {             // nothing else may stand where a swing could reach the far side from
        Hold *o = H(q); int ex = k_abs(o->x0 - x) - 58, ey = o->y0 - y; if (ex < 0) ex = 0; if (ey > 0) ey -= 14;
        if (q == from || q == G.prev_rt || o->dark == GONE || o->amp || ex * ex + ey * ey > REACH * REACH) continue;
        if (!o->route) o->dark = GONE; else if ((o->x0 - x) * (o->x0 - x) + ey * ey < REACH * REACH) k_note("wall: step %d (%d,%d) can be reached round the gap, from hold %d (%d,%d)", G.gr, x, y, q, o->x0, o->y0); }
    if (!check) H(s)->route = 2;                                   // reached by a swing or a ride: not checked against the stick
    G.prev_rt = from; G.last_rt = s; G.gx = x; G.gy = y; G.sec_left--;
    G.diff = G.mode == M_SPRINT ? k_clamp(30 + G.gr / 2, 0, 60) : k_clamp(G.gr * 100 / 170, 0, 100);
}
static void centre(int j) {                                       // the middle of the reach circle: straight above the body by the length of the arm that holds
    const Hand *o = &G.h[j]; s64 dx = G.x - o->x, dy = G.y - o->y; int d = k_sqrt(dx * dx + dy * dy); G.cx = G.x >> 8; G.cy = (G.y - d) >> 8;
}
static void world_start(u32 seed, int mode) {
    int sel = G.sel, rerun = G.rerun, fake = G.fake; memset(&G, 0, sizeof G); G.sel = sel; G.rerun = rerun; G.fake = fake; G.mode = mode; G.crng = seed; k_fx_clear(); K.msg_t = 0;
    G.tide = 300 * 256; G.side = -1; G.tdir = 1; G.ai_hand = -1; G.ai_avoid = -1; G.lamp = 256; G.sec_y0 = Y0 + 64;
    put(446, Y0 + 64, KD_BONE, 0, 1); put(510, Y0, KD_BONE, 4, 1); G.gr = 2; G.gx = 510; G.gy = Y0; G.prev_rt = 0; G.last_rt = 1;
    for (int i = 0; i < 2; i++) { Hand *h = &G.h[i]; h->st = HS_HOLD; h->hold = i; h->x = H(i)->x * 256; h->y = H(i)->y * 256; h->len = ARM; h->grip = GRIP_MAX; h->mark = h->from = -1; }
    G.x = 510 * 256; G.y = (Y0 + 72) * 256; G.fx = G.x; G.top = Y0; G.cam = -(610 * 256); G.cam_e = -610; G.cx = 510; G.cy = Y0;
    while (!G.gen_done && G.gy > G.cam_e - 420) gen_step();
}

// ---- the hands
static void loose(int i) { Hand *h = &G.h[i]; h->st = HS_LOOSE; h->hold = -1; h->mark = -1; h->latch = 1; }
static void fly(int i, int s) { Hand *h = &G.h[i]; h->st = HS_FLY; h->hold = s; h->t = 0; }
static void grip(int i) {
    Hand *h = &G.h[i], *o = &G.h[1 - i]; Hold *t = H(h->hold); int sx = t->x, sy = t->y - G.cam_e, far = 0, g = quiet() ? 28 : 95;
    h->st = HS_HOLD; h->x = t->x * 256; h->y = t->y * 256; h->latch = 1; h->born = G.wt; h->mark = -1; G.ai_idle = 0;
    if (!comp(i) && comp(1 - i)) G.ai_wait = G.helped >= 2 ? 24 : 70; else if (comp(i) && !comp(1 - i)) G.helped++;   // beside a person the computer's hand follows after a pause, a shorter one once its help has been let stand
    s64 dx = G.x - h->x, dy = G.y - h->y; int d = k_sqrt(dx * dx + dy * dy); h->len = d > ARM ? d : ARM;
    if (o->st == HS_HOLD) { int ex = t->x - H(o->hold)->x, ey = t->y - H(o->hold)->y; far = ex * ex + ey * ey > REACH * REACH; }
    if (t->y < G.top) G.top = t->y;
    k_boom(sx, sy, HCOL[i], far ? 130 : 64); dust(sx, sy, C_BONE, far ? 10 : 4);
    k_snd(3, NOTE[t->note], NOTE[t->note] * 2, 520, g, pan_of(sx));
    if (G.fall) {                                                 // caught out of a fall
        G.fall = 0; G.freeze = 4; if (h->grip < GRIP_MAX / 2) h->grip = GRIP_MAX / 2; if (o->grip < GRIP_MAX / 2) o->grip = GRIP_MAX / 2;
        if (!quiet()) { K.shake = 10; k_snd(1, 190, 60, 220, 230, pan_of(sx)); } k_note("caught at %d m after %d frames", (Y0 - t->y) / PXM, G.fall_t);
    } else if (far) { G.freeze = 3; if (!quiet()) k_snd(6, 300, 900, 160, 70, pan_of(sx)); }
    if (t->kind == KD_BLUE) { h->grip = o->grip = GRIP_MAX; k_boom(sx, sy, C_BLUE, 170); if (!quiet()) k_snd(4, 660, 990, 320, 70, pan_of(sx)); }
    if (t->kind == KD_TOP && G.mode == M_SPRINT) G.finish = 1;
    if (t->sec > G.cur_sec) {                                     // a new stretch of wall: say its name, and what it asks the first time
        G.cur_sec = t->sec; G.name_k = t->skind; G.name_t = 270; G.hint_on = !(G.seen >> t->skind & 1); G.seen |= 1 << t->skind;
        if (!quiet() && G.cur_sec > 1) { k_snd(4, 587, 587, 120, 50, 128); k_snd_after(7, 4, 880, 880, 200, 50, 128); }
    }
}
static void try_catch(int i) {                                    // falling: a fresh push of the stick snatches at the nearest hold
    Hand *h = &G.h[i]; h->latch = 1; if (G.fall_t < STUN) return;
    int bx = G.x >> 8, by = (G.y >> 8) - 30, best = -1, bd = CATCH * CATCH, o = G.h[1 - i].hold;
    for (int s = first_seq(); s < G.gen_n; s++) { const Hold *t = H(s); int dx = t->x - bx, dy = t->y - by; if (k_abs(dy) > CATCH || s == o || !hold_live(s)) continue;
        int d2 = dx * dx + dy * dy; if (d2 < bd) { bd = d2; best = s; } }
    if (best >= 0) fly(i, best); else if (!quiet()) k_snd(2, 0, 0, 30, 50, pan_of(bx));
}
static void hand_step(int i, int bits) {
    Hand *h = &G.h[i], *o = &G.h[1 - i];
    if (!bits) { h->latch = 0; h->denied = 0; }
    if (h->deny > 0) h->deny--;
    switch (h->st) {
    case HS_HOLD:
        if (h->buf_t > 0 && !bits && o->st == HS_HOLD) {           // a tap made while the other hand was in the air: carried out now, if it has somewhere to go
            centre(1 - i); int m = pick(G.cx, G.cy, h->buf, o->hold); h->buf_t = 0;
            if (m >= 0 && m != h->hold) { h->from = h->hold; h->mark = m; fly(i, m); if (!quiet()) k_snd(2, 0, 0, 22, 26, pan_of(h->x >> 8)); }
            break; }
        if (h->buf_t > 0) h->buf_t--;
        if (!bits || h->latch) break;
        if (o->st == HS_HOLD) { h->st = HS_REACH; h->from = h->hold; h->hold = -1; h->t = 0; h->buf_t = 0; centre(1 - i); h->mark = pick(G.cx, G.cy, bits, o->hold); if (!quiet()) k_snd(2, 0, 0, 22, 26, pan_of(h->x >> 8)); }
        else if (o->st == HS_FLY) { h->buf = bits; h->buf_t = 14; }
        else if (!h->denied) { h->denied = 1; h->deny = 16; if (!quiet()) k_snd(1, 130, 90, 70, 70, pan_of(h->x >> 8)); }   // the only hand on the wall stays on it
        break;
    case HS_REACH:
        if (bits) { h->mark = pick(G.cx, G.cy, bits, o->hold); h->t++; }
        else if (h->mark >= 0 && hold_live(h->mark) && h->mark != o->hold) fly(i, h->mark);
        else if (h->from >= 0 && hold_live(h->from) && h->from != o->hold) fly(i, h->from);   // nothing ringed: back where it was
        else loose(i);
        break;
    case HS_LOOSE:
        if (!bits || h->latch) break;
        if (o->st == HS_HOLD) { h->st = HS_REACH; h->from = -1; h->mark = -1; h->t = 0; centre(1 - i); }
        else if (o->st != HS_FLY) try_catch(i);
        break;
    }
}
static void hands_move(void) {
    for (int i = 0; i < 2; i++) { Hand *h = &G.h[i]; s32 tx, ty;
        if (h->st == HS_HOLD) { const Hold *t = H(h->hold); h->x = t->x * 256; h->y = t->y * 256; continue; }
        if (h->st == HS_FLY) { if (!hold_live(h->hold)) { loose(i); continue; } const Hold *t = H(h->hold);
            tx = t->x * 256; ty = t->y * 256; h->x += (tx - h->x) / 2; h->y += (ty - h->y) / 2;
            if (++h->t >= 7 || (k_abs(tx - h->x) < 1536 && k_abs(ty - h->y) < 1536)) grip(i);
            continue; }
        if (h->st == HS_REACH) {
            if (h->mark >= 0) { tx = H(h->mark)->x * 256; ty = H(h->mark)->y * 256; }
            else { int ux, uy; dir_vec(h->dir, &ux, &uy); tx = G.cx * 256 + ux * (REACH - 10); ty = G.cy * 256 + uy * (REACH - 10); }
        } else { tx = G.x + (i ? 20 : -20) * 256; ty = G.y - 12 * 256; }
        h->x += (tx - h->x) / 3; h->y += (ty - h->y) / 3;
    }
}
// The body: a weight under gravity, held inside the length of each arm that grips. One arm: a pendulum. Two: it
// settles under and between them.
static void body_step(void) {
    Hand *a = &G.h[0], *b = &G.h[1]; int nh = (a->st == HS_HOLD) + (b->st == HS_HOLD);
    G.vy += GRAV;
    if (nh == 1) { const Hand *f = a->st == HS_HOLD ? b : a; int ux, uy;
        if (f->st == HS_REACH && dir_vec(f->dir, &ux, &uy)) G.vx += ux * LEAN / 256;
        G.vx -= G.vx / 220; G.vy -= G.vy / 220; }
    else if (nh == 2) { G.vx -= G.vx / 8; G.vy -= G.vy / 8; }
    else { G.vx -= G.vx / 16; G.vy -= G.vy / 15; }                 // a fall is slowed by the air: long enough to act in
    G.x += G.vx; G.y += G.vy;
    s32 want = ARM;
    if (nh == 2) { s64 ex = a->x - b->x, ey = a->y - b->y; int sep = k_sqrt(ex * ex + ey * ey); if (sep / 2 + (10 << 8) > want) want = sep / 2 + (10 << 8); }
    for (int i = 0; i < 2; i++) { Hand *h = &G.h[i]; if (h->st != HS_HOLD) continue; if (h->len > want) { h->len -= REEL; if (h->len < want) h->len = want; } else h->len = want; }
    for (int it = 0; it < 3; it++) for (int i = 0; i < 2; i++) { Hand *h = &G.h[i]; if (h->st != HS_HOLD) continue;
        s64 dx = G.x - h->x, dy = G.y - h->y, d = k_sqrt(dx * dx + dy * dy); if (d <= h->len || d <= 0) continue;
        G.x = h->x + (s32)(dx * h->len / d); G.y = h->y + (s32)(dy * h->len / d);
        s64 vr = (G.vx * dx + G.vy * dy) / d; if (vr > 0) { G.vx -= (s32)(vr * dx / d); G.vy -= (s32)(vr * dy / d); } }
    if (nh == 1) centre(a->st == HS_HOLD ? 0 : 1);
    G.fx += (G.x - G.fx) / 6;
    if (G.tn < TRAIL) G.tn++;
    for (int i = TRAIL - 1; i > 0; i--) { G.tx[i] = G.tx[i - 1]; G.ty[i] = G.ty[i - 1]; }
    G.tx[0] = G.x >> 8; G.ty[0] = G.y >> 8;
}
static void crumble(int s) {
    Hold *t = H(s); int sx = t->x, sy = t->y - G.cam_e; t->dark = REGROW; t->wear = 0;
    for (int i = 0; i < 2; i++) { Hand *h = &G.h[i]; if (h->hold == s && (h->st == HS_HOLD || h->st == HS_FLY)) loose(i); if (h->mark == s) h->mark = -1; if (h->from == s) h->from = -1; }
    dust(sx, sy, C_AMBER, 22); k_boom(sx, sy, C_AMBER, 90); if (!quiet()) { k_snd(5, 320, 70, 380, 150, pan_of(sx)); k_snd(2, 0, 0, 80, 90, pan_of(sx)); }
}
// what the holds do to the hands on them, and what one hand alone costs
static void hands_bear(void) {
    Hand *a = &G.h[0], *b = &G.h[1]; int both = a->st == HS_HOLD && b->st == HS_HOLD, blue = 0;
    for (int i = 0; i < 2; i++) if (G.h[i].st == HS_HOLD && H(G.h[i].hold)->kind == KD_BLUE) blue = 1;
    for (int i = 0; i < 2; i++) { Hand *h = &G.h[i]; if (h->st != HS_HOLD) continue; Hold *t = H(h->hold); int sx = t->x, sy = t->y - G.cam_e;
        if (!hold_live(h->hold)) { loose(i); continue; }           // the dark has it
        t->held = 1;
        if (t->kind == KD_AMBER) { t->wear++;
            if (t->wear % (t->wear > 80 ? 2 : t->wear > 40 ? 4 : 7) == 0) k_spark((sx + k_vrr(-5, 5)) * 256, sy * 256, k_vrr(-90, 90), 60, 46, C_AMBER, 30);
            if (t->wear >= AMBER_LIFE) { crumble(h->hold); continue; } }
        if (t->kind == KD_RED) { t->heat++; if ((G.wt & 3) == 0) k_spark(sx * 256, sy * 256, k_vrr(-260, 260), -k_vrr(100, 420), 22, C_RED, 14);
            if (t->heat >= RED_LIFE) { loose(i); k_burst(sx, sy, C_RED, 18, 900); if (!quiet()) k_snd(7, 900, 160, 200, 110, pan_of(sx)); continue; } }
        if (!both) { if (--h->grip <= 0) { h->grip = 0; loose(i); if (!quiet()) k_snd(1, 240, 70, 160, 120, pan_of(sx)); k_note("grip gone at %d m", G.m); } }
        else { h->grip += blue ? 8 : 1; if (h->grip > GRIP_MAX) h->grip = GRIP_MAX; } }
    if (a->st == HS_HOLD && b->st == HS_HOLD) {                    // pulled apart, as by a ferry: the older grip goes
        int dx = (a->x - b->x) >> 8, dy = (a->y - b->y) >> 8;
        if (dx * dx + dy * dy > SPAN * SPAN) { int i = a->born <= b->born ? 0 : 1; if (!quiet()) k_snd(2, 0, 0, 40, 60, pan_of(G.h[i].x >> 8)); loose(i); G.h[i].latch = 0; } }
    int on = 0; for (int i = 0; i < 2; i++) if (G.h[i].st == HS_HOLD || G.h[i].st == HS_FLY) on = 1;
    if (!on && !G.fall) {                                         // nothing holds: the fall
        G.fall = 1; G.fall_t = 0; G.falls++; for (int i = 0; i < 2; i++) loose(i);
        if (!quiet()) { k_snd(4, 990, 150, 1500, 90, 128); k_snd(6, 200, 1600, 900, 60, 128); } k_note("falling from %d m", (Y0 - (G.y >> 8)) / PXM);
    }
    if (G.fall) G.fall_t++;
}

// ---- the computer on the sticks
// The best hold for hand i to go to while the other holds. how 0: within a static reach, and some stick direction
// rings it. how 1: only at the far end of a swing, judged from how the body hangs now. how 2: any hold at all in
// a static reach, for a hand with nowhere to go. -1 for none.
static int ai_best(int i, int how) {
    const Hand *h = &G.h[i], *o = &G.h[1 - i]; const Hold *hj = H(o->hold); int floor = how == 2 ? -(1 << 30) : h->st == HS_HOLD ? H(h->hold)->prog : hj->prog - 9;
    int best = -1, bs = -(1 << 30), off = hj->x - (G.x >> 8), tp = tide_px();
    for (int s = first_seq(); s < G.gen_n; s++) { const Hold *t = H(s); int dx = t->x - hj->x, dy = t->y - hj->y;
        if (k_abs(dx) > 190 || k_abs(dy) > 190 || s == o->hold || s == h->hold || s == G.ai_avoid || !hold_live(s) || t->prog <= floor) continue;
        if (t->kind == KD_AMBER && t->wear > 96) continue;
        int d2 = dx * dx + dy * dy, in = d2 <= (REACH - 5) * (REACH - 5);
        if (how == 1) { if (in) continue;                          // the swing carries the reach sideways and a little up
            int gain = 16 + ((off > 0) == (dx > 0) && h->st == HS_HOLD ? k_abs(off) * 3 / 4 : 0); if (gain > 58) gain = 58;
            int ex = dx - (dx > 0 ? gain : -gain), ey = dy + gain / 4; if (ex * ex + ey * ey > (REACH - 6) * (REACH - 6)) continue; }
        else if (!in || (!t->amp && !hj->amp && !dir_for(hj->x, hj->y, s, o->hold, 0))) continue;
        int sc = t->prog * 16 - (t->kind == KD_AMBER ? 14 + t->wear : 0) - (t->kind == KD_RED ? 80 + t->heat * 4 : 0) + (t->kind == KD_TOP ? 4000 : 0) - (t->y > tp - 110 ? 600 : 0);
        if (sc > bs) { bs = sc; best = s; } }
    return best;
}
static void ai_think(void) {
    const Hand *a = &G.h[0], *b = &G.h[1]; int i = -1, t = -1;
    if (a->st == HS_HOLD && b->st == HS_HOLD) {
        int tr = H(a->hold)->prog <= H(b->hold)->prog ? 0 : 1, ld = 1 - tr, lp = H(G.h[ld].hold)->prog, t1 = ai_best(tr, 0);   // the hand lower on the way goes first, past the other
        if (t1 >= 0 && H(t1)->prog > lp) { i = tr; t = t1; }
        else if ((t = ai_best(ld, 0)) >= 0) i = ld;
        else if ((t = ai_best(tr, 1)) >= 0 && H(t)->prog > lp) i = tr;
        else if ((t = ai_best(ld, 1)) >= 0) i = ld;
        else if ((t = t1) >= 0) i = tr;
        if (i >= 0 && !comp(i) && G.ai_idle > 110) { int j = 1 - i, tj = ai_best(j, 0); if (tj >= 0) { i = j; t = tj; } }   // a person's hand is due and has not moved: do what this one can
    } else if ((a->st == HS_HOLD && b->st == HS_LOOSE) || (b->st == HS_HOLD && a->st == HS_LOOSE)) {
        i = a->st == HS_LOOSE ? 0 : 1; t = ai_best(i, 0); if (t < 0) t = ai_best(i, 1); if (t < 0 && G.ai_idle > 30) t = ai_best(i, 2); }
    G.ai_idle++;
    if (i < 0 || t < 0 || !comp(i)) return;       // beside a person it waits its turn
    G.ai_hand = i; G.ai_tgt = t; G.ai_t = 0; G.ai_ph = 0;
    if (G.dbg) k_note("ai: hand %d to hold %d (%d,%d) kind %d prog %d; hands on %d (%d,%d) and %d (%d,%d); body %d,%d", i, t, H(t)->x, H(t)->y, H(t)->kind, H(t)->prog, a->hold, a->x >> 8, a->y >> 8, b->hold, b->x >> 8, b->y >> 8, G.x >> 8, G.y >> 8);
}
static void ai_frame(void) {
    const Hand *a = &G.h[0], *b = &G.h[1]; ai_stick[0] = ai_stick[1] = 0;
    if (G.ai_avoid_t > 0 && --G.ai_avoid_t == 0) G.ai_avoid = -1;
    if (G.fall) {                                                 // falling: push a stick, let it go, push again, once a hold is near
        G.ai_hand = -1; int i = comp(0) ? 0 : 1, bx = G.x >> 8, by = (G.y >> 8) - 30, near = 0;
        if (G.fall_t < STUN + 4 + G.lazy || a->st == HS_FLY || b->st == HS_FLY) return;
        for (int s = first_seq(); s < G.gen_n && !near; s++) { const Hold *t = H(s); int dx = t->x - bx, dy = t->y - by; if (hold_live(s) && dx * dx + dy * dy < (CATCH - 12) * (CATCH - 12)) near = 1; }
        if (near && (G.fall_t & 4)) ai_stick[i] = P_UP;
        return;
    }
    if (G.ai_hand < 0) {
        int urgent = tide_px() - (G.y >> 8) < 170;
        for (int i = 0; i < 2; i++) if (G.h[i].st == HS_HOLD) { const Hold *t = H(G.h[i].hold); if (t->kind == KD_RED || (t->kind == KD_AMBER && t->wear > 50) || G.h[i].grip < 100) urgent = 1; }
        if (G.ai_daze > 0) { G.ai_daze--; if (tide_px() - (G.y >> 8) > 170) return; }                // it has frozen: only the dark at its feet moves it
        if (G.ai_wait > 0 && !urgent) { G.ai_wait--; return; }
        ai_think(); if (G.ai_hand < 0) return;
    }
    int i = G.ai_hand; const Hand *h = &G.h[i], *o = &G.h[1 - i]; const Hold *t = H(G.ai_tgt); G.ai_t++;
    if (G.ai_ph == 2) { if (h->st != HS_FLY) { G.ai_hand = -1; G.ai_wait = G.lazy + k_rr(0, G.lazy); if (k_rr(0, 599) < G.lazy) G.ai_daze = k_rr(60, 150); } return; }   // now and then a dull one freezes where it is
    if (!hold_live(G.ai_tgt) || o->st != HS_HOLD || (G.ai_t > 30 && h->st != HS_REACH)) { G.ai_hand = -1; return; }
    if (h->st != HS_REACH) { ai_stick[i] = dir_to(H(o->hold)->x, H(o->hold)->y, t->x, t->y); return; }   // push: the hand comes off
    int d = dir_for(G.cx, G.cy, G.ai_tgt, o->hold, h->dir);
    if (G.dbg && G.ai_t % 10 == 0) k_note("ai: t %d d %d dir %d mark %d c %d,%d body %d,%d v %d,%d", G.ai_t, d, h->dir, h->mark, G.cx, G.cy, G.x >> 8, G.y >> 8, G.vx, G.vy);
    if (d && h->mark == G.ai_tgt && h->dir == d) { G.ai_ph = 2; return; }                                  // the ring is on it: let the stick go
    if (d) { ai_stick[i] = d; return; }
    ai_stick[i] = dir_to(G.cx, G.cy, t->x, t->y);                 // out of reach yet: lean towards it and wait for the swing
    if (G.ai_t > 120) { G.ai_avoid = G.ai_tgt; G.ai_avoid_t = 240; G.ai_hand = -1; ai_stick[i] = 0; k_note("computer gave up on a hold at %d m", (Y0 - t->y) / PXM); }   // let go: it takes what is ringed, or goes back
}

// ---- the world, one frame of it. live: the sticks are read, the holds move, the dark rises.
static void world_frame(int live) {
    if (G.freeze > 0) { G.freeze--; return; }
    if (live) G.wt++;
    for (int s = first_seq(); s < G.gen_n; s++) { Hold *h = H(s);
        if (h->amp && live) { int o = k_sin(G.wt * 6 + h->ph) * h->amp >> 12; if (h->axis) h->y = h->y0 + o; else h->x = h->x0 + o; }
        if (h->dark > 0 && h->dark != GONE && live) h->dark--;
        if (h->held) h->held = 0; else if (h->heat > 0) h->heat--; }
    if (live && !G.dead) {
        if (comp(0) || comp(1)) ai_frame();
        if (G.fake) {                                             // a test: a clumsy person on the left stick, who pushes somewhere upward for a moment now and then
            if (G.fk_t > 0) G.fk_t--; else if (G.fk_dir) { G.fk_dir = 0; G.fk_t = k_rr(20, 70); } else { static const u8 FD[6] = { P_UP, P_UP | P_LEFT, P_UP | P_RIGHT, P_LEFT, P_RIGHT, P_UP }; G.fk_dir = FD[k_rr(0, 5)]; G.fk_t = k_rr(8, 40); }
            if (G.fk_dir) G.quiet = 0; }
        for (int i = 0; i < 2; i++) { Hand *h = &G.h[i]; int raw = comp(i) ? ai_stick[i] : K.demo ? G.fk_dir : K.pad[i] & 15;
            if ((raw & (P_UP | P_DOWN)) == (P_UP | P_DOWN)) raw &= ~(P_UP | P_DOWN);
            if ((raw & (P_LEFT | P_RIGHT)) == (P_LEFT | P_RIGHT)) raw &= ~(P_LEFT | P_RIGHT);
            if (raw != h->raw) h->raw_t = 0; else h->raw_t++;
            h->raw = raw; if (!raw) h->dir = 0; else if ((raw & h->dir) == h->dir || h->raw_t >= 2) h->dir = raw;   // a direction that only adds to the last counts at once; any other change once it has been held three frames
            hand_step(i, h->dir); }
    }
    hands_move(); body_step();
    if (live && !G.dead) hands_bear();
    G.m = (Y0 - G.top) / PXM;
    if (live && !G.dead && !G.finish) {                           // the dark: faster by the minute, and never far behind
        G.tide -= G.mode == M_SPRINT ? 60 + G.wt / 60 : 68 + G.wt / 35;
        if (G.tide > (G.top + BELOW) * 256) G.tide = (G.top + BELOW) * 256;
        if ((G.y >> 8) > tide_px() + 4) { G.dead = 1; for (int i = 0; i < 2; i++) loose(i);
            k_note("the dark took it at %d m, %d s, %d falls", G.m, G.wt / 60, G.falls);
            if (!quiet()) { k_snd(5, 130, 30, 1500, 230, 128); k_snd(4, 330, 55, 1900, 120, 128); K.shake = 8; } }
    }
    if (G.dead && G.lamp > 0) G.lamp -= 3;
    if (G.dead && G.lamp < 130 && tide_px() > G.cam_e - 40) G.tide -= 4 * 256;                      // and then the dark has the whole wall
    if (G.lamp < 0) G.lamp = 0;
    s32 want = G.y - (G.state == ST_TITLE ? 652 : G.fall ? 300 : BODY_SY) * 256; if (G.dead) want = G.cam;   // on the title the climber is kept under the words
    G.cam += (want - G.cam) / (G.fall ? 6 : 10); if (G.cam > -(610 * 256)) G.cam = -(610 * 256);
    int e = (G.cam >> 8) & ~1; if (e != G.cam_e) { k_fx_scroll(0, e - G.cam_e); G.cam_e = e; }
    K.view_y = (G.cam >> 8) & 1;
    while (!G.gen_done && G.gy > G.cam_e - 420) gen_step();
    if (live && (K.tick & 7) == 0 && tide_px() - G.cam_e < SH) { int x = k_vrr(0, SW); k_spark(x * 256, (tide_px() - G.cam_e - 4) * 256, k_vrr(-40, 40), -k_vrr(60, 200), 50, C_BONE, -2); }
}

// ---- the title, with the computer climbing behind it
static void title_enter(void) { world_start(k_rnd() | 1, M_CLIMB); G.state = ST_TITLE; G.phase = PH_LIVE; G.lazy = 30; G.cur_sec = 1 << 20; k_music(&T_TITLE); }
static void start(int mode) {
    world_start(mode == M_SPRINT ? 20261222u : 20261221u, mode); G.state = ST_PLAY; G.phase = PH_INTRO; G.lazy = K.demo ? 30 : 20; G.ai_wait = K.demo ? 10 : 200;
    if (mode == M_SPRINT) k_say("ONE HUNDRED METRES", "LEFT STICK LEFT HAND. RIGHT STICK RIGHT HAND.", 150, C_BONE);
    else k_say("CLIMB", "LEFT STICK LEFT HAND. RIGHT STICK RIGHT HAND.", 150, C_BONE);
    k_music(mode == M_SPRINT ? &T_SPRINT : &T_CLIMB);
}
static char *put_tenths(char *p, int frames) { p = k_num(p, frames / 60); *p++ = '.'; return k_num(p, frames % 60 / 6); }
static void end_run(void) {
    static const int up[7] = { 294, 440, 587, 440, 587, 698, 880 }, down[5] = { 440, 349, 294, 220, 147 };
    int own = (!K.demo && G.human[0] && G.human[1]) || (K.demo && G.rerun), n = G.wt / GHOST_EVERY + 1, mode = G.mode; char a[48], b[64], *e;   // a best counts only with a person on both sticks
    if (n > NGHOST) n = NGHOST;
    G.phase = PH_END; G.t = 0; G.new_best = 0;
    if (mode == M_CLIMB) {
        if (own && G.m > SV.best_m) { G.new_best = 1; SV.best_m = G.m; }
        e = k_put(k_num(a, G.m), " METRES"); e = k_num(k_put(b, G.new_best ? "A NEW BEST" : "YOUR BEST IS "), SV.best_m); if (G.new_best) b[10] = 0;
        if (!own && !K.demo) k_put(b, "THE COMPUTER HAD A HAND IN IT. NO BEST KEPT.");
    } else if (G.finish) {
        if (own && (!SV.best_t || G.wt < SV.best_t)) { G.new_best = 1; SV.best_t = G.wt; }
        e = k_put(put_tenths(a, G.wt), " SECONDS"); if (G.new_best) k_put(b, "A NEW BEST"); else if (SV.best_t) put_tenths(k_put(b, "YOUR BEST IS "), SV.best_t); else b[0] = 0;
        if (!own && !K.demo) k_put(b, "THE COMPUTER HAD A HAND IN IT. NO BEST KEPT.");
        for (int i = 0; i < 5; i++) { int x = k_vrr(WALL_L + 40, WALL_R - 40); int y = k_vrr(80, 300); k_burst(x, y, i & 1 ? C_VIOLET : C_GREEN, 30, 1300); }
    } else { e = k_put(a, "THE DARK TOOK YOU"); e = k_put(k_num(b, G.m), " OF 100 METRES"); }
    if (G.new_best) { SV.gn[mode] = n; memcpy(SV.g[mode], cur_g, sizeof(GS) * (size_t)n); k_save(); }
    k_say(a, b, 600, G.new_best ? C_GREEN : C_BONE); if (G.new_best) k_snd_run(up, 7, 8, 1000, 110); else k_snd_run(down, 5, 12, 1400, 100);
    (void)e;
}
static void play_frame(void) {
    G.t++;
    for (int i = 0; i < 2; i++) if (!K.demo && (K.pad[i] & 15)) { if (!G.human[i]) { G.human[i] = 1; if (G.ai_hand == i) G.ai_hand = -1; } G.quiet = 0; }   // a pushed stick takes that hand from the computer
    G.quiet++;
    if (G.phase == PH_INTRO) { world_frame(0); if (G.t == 60 || G.t == 90 || G.t == 120) k_snd(4, 440, 440, 140, 100, 128);
        if (G.t >= 150) { G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; k_snd(4, 880, 880, 400, 110, 128); } return; }
    if (G.phase == PH_END) { world_frame(0);
        if (G.t > 600 || (G.t > 120 && ((K.hit[0] | K.hit[1]) & (P_ANY | P_START)))) { if (K.demo && G.rerun) start(G.mode); else title_enter(); } return; }
    world_frame(1); if (G.name_t > 0) G.name_t--;
    if (!G.fall && !G.dead && G.wt % GHOST_EVERY == 0 && G.wt / GHOST_EVERY < NGHOST) { GS *g = &cur_g[G.wt / GHOST_EVERY]; g->x = (s16)(G.x >> 8); g->y = G.y >> 8;
        for (int i = 0; i < 2; i++) { g->hx[i] = (s8)k_clamp((G.h[i].x - G.x) / 512, -127, 127); g->hy[i] = (s8)k_clamp((G.h[i].y - G.y) / 512, -127, 127); } }
    else if (G.wt % GHOST_EVERY == 0 && G.wt / GHOST_EVERY < NGHOST) { GS *g = &cur_g[G.wt / GHOST_EVERY]; g->x = (s16)(G.x >> 8); g->y = G.y >> 8; g->hx[0] = g->hx[1] = g->hy[0] = g->hy[1] = 0; }
    if (G.mode == M_CLIMB && SV.best_m > 0 && !G.passed && G.m > SV.best_m) { G.passed = 1; k_snd(4, 880, 1320, 260, 80, 128); k_snd_after(8, 4, 1320, 1760, 360, 80, 128); }
    if (G.wt % 1800 == 0) k_note("%d m at %d s, the dark %d px under, %d falls", G.m, G.wt / 60, tide_px() - (G.y >> 8), G.falls);
    if (G.finish) { k_note("the top in %d frames (%d.%d s), %d falls", G.wt, G.wt / 60, G.wt % 60 / 6, G.falls); end_run(); }
    else if (G.dead) end_run();
}
static void g_init(void) { rock_make(); K.grid = 0; K.smear = 0; K.base[0] = 22; K.base[1] = 44; K.base[2] = 86; title_enter(); }
static void g_frame(void) {
    if (G.state == ST_TITLE) {
        G.t++; world_frame(1);
        if ((G.dead && ++G.done_t > 150) || G.t > 9000) title_enter();
        int c = k_menu_frame(&MENU, &G.sel);
        if (c == 0) start(M_CLIMB); else if (c == 1) start(M_SPRINT);
    } else { if (k_held_start()) { title_enter(); return; } play_frame(); }
    // the strain: a hold that is going, or a hand that is; and the wind, stronger with height and in a fall
    int worst = 0, wx = 480, sp = k_abs(G.vy) >> 8, m = (Y0 - (G.y >> 8)) / PXM;
    for (int i = 0; i < 2; i++) if (G.h[i].st == HS_HOLD && !G.dead) { const Hold *t = H(G.h[i].hold); int w = t->kind == KD_AMBER ? t->wear : t->kind == KD_RED ? t->heat * 2 : 0;
        if (G.h[i].grip < 120 && 120 - G.h[i].grip > w) w = 120 - G.h[i].grip; if (w > worst) { worst = w; wx = t->x; } }
    k_hum(0, 110 + worst * 3, worst && !quiet() ? 16 + worst / 3 : 0, pan_of(wx));
    k_hum(2, 260 + sp * 150 + k_clamp(m, 0, 400) * 3, quiet() ? 8 : G.dead ? 0 : k_clamp(8 + m / 5, 8, 50) + sp * 9, 128);
    int base = k_clamp(m, 0, 300);                                // the air darkens and goes bluer with height
    K.base[0] = (u16)(22 - base / 25); K.base[1] = (u16)(44 - base / 12); K.base[2] = (u16)(86 - base / 30);
}
// K_ARG: the computer's dial. 1000 more keeps its run as the ghost and goes again; 2000 more prints what it thinks;
// 3000 more puts a clumsy pretend person on the left stick, to watch the computer as the other hand.
static void g_demo(int mode, int arg) { int how = arg / 1000; arg %= 1000; G.rerun = how == 1; G.fake = how == 3; start(mode == 1 ? M_SPRINT : M_CLIMB); G.dbg = how == 2; if (arg) G.lazy = arg; }
static u32 g_sum(void) {
    u32 h = K.rng ^ (u32)G.cam ^ (u32)(G.gen_n * 7919) ^ (u32)G.tide;
    h = h * 31 + (u32)G.x; h = h * 31 + (u32)G.y; h = h * 31 + (u32)G.vx; h = h * 31 + (u32)G.vy; h = h * 31 + (u32)G.wt;
    for (int i = 0; i < 2; i++) { const Hand *p = &G.h[i]; h = h * 31 + (u32)(p->st * 1024 + p->hold); h = h * 31 + (u32)p->x; h = h * 31 + (u32)p->y; h = h * 31 + (u32)p->grip; }
    return h + (u32)(G.dead * 3 + G.fall) + (u32)G.top * 13u;
}

// ---- the picture
static int lamp(int x, int y) {                                   // how much of the climber's light reaches a place on the screen, 0..256
    int dx = x - G.bsx, dy = y - G.bsy, d2 = dx * dx + dy * dy; if (d2 >= 90000) return 0;
    int f = (90000 - d2) * 256 / 90000; return (f * f >> 8) * G.lamp >> 8;
}
// The rock is a square of grain made once, 256 pixels a side and repeated, and the lamp is a round falloff made
// once. Each frame the part of the wall inside the lamp is written straight into the light planes as their product,
// before anything else: about thirty thousand texels, and the only wholesale filling the game does.
#define ROCK 128
#define RWIDE 512               // the grain is kept four times across, so a row of the wall is one plain run of bytes
#define POOL 92
static u8 rock[ROCK * RWIDE], pool[POOL * 2 * POOL];
static void rock_make(void) {
    u32 r = 77u; static u8 lat[17 * 17];
    for (int i = 0; i < 17 * 17; i++) { r = r * 1664525u + 1013904223u; lat[i] = (u8)(r >> 24); }
    for (int j = 0; j < 16; j++) { lat[j * 17 + 16] = lat[j * 17]; lat[16 * 17 + j] = lat[j]; } lat[16 * 17 + 16] = lat[0];
    for (int y = 0; y < ROCK; y++) for (int x = 0; x < ROCK; x++) {                                  // soft lumps eight texels across, and a finer grain on top
        int gx = x >> 3, gy = y >> 3, fx = x & 7, fy = y & 7, a = lat[gy * 17 + gx], b = lat[gy * 17 + gx + 1], c = lat[(gy + 1) * 17 + gx], d = lat[(gy + 1) * 17 + gx + 1];
        int v = ((a * (8 - fx) + b * fx) * (8 - fy) + (c * (8 - fx) + d * fx) * fy) >> 6; r = r * 1664525u + 1013904223u; v = 70 + v / 2 + (int)(r >> 27);
        rock[y * RWIDE + x] = (u8)k_clamp(v, 0, 255); }
    for (int n = 0; n < 26; n++) {                                                                   // cracks: dark threads that wander, each with a lit lip
        r = r * 1664525u + 1013904223u; int x = (int)(r >> 9) % ROCK, y = (int)(r >> 17) % ROCK, len = 14 + (int)(r >> 28) * 3, side = (r >> 5) & 1;
        for (int k = 0; k < len; k++) { r = r * 1664525u + 1013904223u; int i = (y & (ROCK - 1)) * RWIDE + (x & (ROCK - 1)), j = (y & (ROCK - 1)) * RWIDE + ((x + 1) & (ROCK - 1));
            rock[i] = 20; rock[j] = (u8)k_clamp(rock[j] + 70, 0, 255); if (side) { x++; if ((r >> 12) % 3 == 0) y++; } else { y++; if ((r >> 12) % 3 == 0) x += (r >> 20 & 1) ? 1 : -1; } } }
    for (int y = 0; y < ROCK; y++) for (int x = ROCK; x < RWIDE; x++) rock[y * RWIDE + x] = rock[y * RWIDE + (x & (ROCK - 1))];
    for (int y = 0; y < POOL; y++) for (int x = 0; x < 2 * POOL; x++) { int dx = x - POOL, d2 = dx * dx + y * y, f = d2 >= POOL * POOL ? 0 : (POOL * POOL - d2) * 255 / (POOL * POOL); pool[y * 2 * POOL + x] = (u8)(f * f / 255); }
}
static void rock_lights(int bx, int by, int ce, int ty) {
    u8 *pr = k_plane(0), *pg = k_plane(1), *pb = k_plane(2); int cx = (bx + MARGIN) >> 1, cy = (by + MARGIN) >> 1, wy = ce / 2, lamp = G.lamp;
    int x0 = cx - POOL + 1, x1 = cx + POOL - 1, y0 = cy - POOL + 1, y1 = cy + POOL - 1, xl = (WALL_L + MARGIN + 2) >> 1, xr = (WALL_R + MARGIN - 2) >> 1, yb = (ty + MARGIN - 4) >> 1;
    if (x0 < xl) x0 = xl; if (x1 > xr) x1 = xr; if (y0 < 0) y0 = 0; if (y1 > TH - 1) y1 = TH - 1; if (y1 > yb) y1 = yb;
    int n = x1 - x0 + 1; if (n <= 0) return;
    for (int y = y0; y <= y1; y++) {
        const u8 *restrict pl = pool + k_abs(y - cy) * 2 * POOL + (x0 - cx + POOL), *restrict rk = rock + ((y + wy) & (ROCK - 1)) * RWIDE + x0;
        u8 *restrict ob = pb + y * TW + x0, *restrict og = pg + y * TW + x0, *restrict orr = pr + y * TW + x0;
        if (lamp >= 256) for (int x = 0; x < n; x++) { u16 v = (u16)(pl[x] * rk[x] >> 8); ob[x] = (u8)(v * 3 >> 5); og[x] = (u8)(v >> 4); orr[x] = (u8)(v * 3 >> 6); }
        else for (int x = 0; x < n; x++) { int v = pl[x] * rk[x] * lamp >> 16; ob[x] = (u8)(v * 3 >> 5); og[x] = (u8)(v >> 4); orr[x] = (u8)(v * 3 >> 6); } }
}
static const GS *ghost_at(void) {
    if (G.state != ST_PLAY || G.phase == PH_INTRO) return 0;
    int gi = G.wt / GHOST_EVERY; return gi < SV.gn[G.mode] ? &SV.g[G.mode][gi] : 0;
}
static void g_lights(void) {
    int ce = G.cam_e, tp = tide_px(), ty = tp - ce, bx = G.x >> 8, by = (G.y >> 8) - ce, near = tp - (G.y >> 8);
    G.bsx = bx; G.bsy = by;
    if (G.lamp > 0) rock_lights(bx, by, ce, ty < SH ? ty : SH);
    if (ty < SH + 12) {                                           // the dark: a pale rim that rolls, a breath of mist over it, red when it is close
        for (int x = -4; x < SW + 8; x += 4) { int y = ty + (k_sin(x * 5 + (int)K.tick * 4) * 4 >> 12) + (k_sin(x * 11 - (int)K.tick * 3) * 3 >> 12); k_cell(x, y, C_BONE, 64); }
        k_hrow(0, SW - 1, ty - 10, C_BLUE, 24, 256); k_hrow(0, SW - 1, ty - 26, C_BLUE, 10, 256);
        if (near < 220 && !G.dead) k_hrow(0, SW - 1, ty - 4, C_RED, (220 - near) / 3 + ((K.tick & 16) ? 20 : 0), 256);
    }
    if (-ce < ty && -ce < SH + 8) k_hrow(WALL_L - 30, WALL_R + 30, -ce, C_BONE, 60, 256);                    // the ground the wall stands on
    for (int s = first_seq(); s < G.gen_n; s++) { const Hold *h = H(s); int y = h->y - ce, col = KCOL[h->kind];
        if (y < -24 || y > SH + 24 || h->dark == GONE || h->y >= tp - 2) continue;
        int f = lamp(h->x, y), a = 96 + (f * 220 >> 8), tw = k_sin((int)K.tick * 7 + h->ph) * 14 >> 12;
        if (h->amp) { if (h->axis) k_line(h->x0, h->y0 - h->amp - ce, h->x0, h->y0 + h->amp - ce, C_BONE, 20 + f / 6); else k_line(h->x0 - h->amp, y, h->x0 + h->amp, y, C_BONE, 20 + f / 6); }   // the track a moving hold runs on
        if (h->dark) { k_ring(h->x, y, 8, C_AMBER, 24 + f / 6); continue; }
        if (h->kind == KD_AMBER) k_blob(h->x, y, col, (a + 30 + tw) * (AMBER_LIFE + 30 - h->wear) / (AMBER_LIFE + 30) + (h->wear && (K.tick & 2) ? 60 : 0), 4);
        else if (h->kind == KD_RED) k_blob(h->x, y, col, a + 40 + h->heat * 6 + tw * 2, 4 + h->heat / 16);
        else if (h->kind == KD_BLUE) { k_blob(h->x, y, col, a + 40, 4); k_hrow(h->x - 14, h->x + 14, y + 6, col, a / 2, 128); }
        else if (h->kind == KD_TOP) { k_blob(h->x, y, col, 240 + tw * 3, 5); k_hrow(h->x - 30, h->x + 30, y, C_BONE, 120, 256); }
        else k_blob(h->x, y, col, a, 4); }
    const GS *g = ghost_at();                                     // the ghost of the best run: a pale climber
    if (g && g->y - ce > -40 && g->y - ce < ty) { int gx = g->x, gy = g->y - ce; k_blob(gx, gy, C_BONE, 120, 4);
        for (int i = 0; i < 2; i++) if (g->hx[i] || g->hy[i]) { k_line(gx, gy, gx + g->hx[i] * 2, gy + g->hy[i] * 2, C_BONE, 60); k_blob(gx + g->hx[i] * 2, gy + g->hy[i] * 2, C_BONE, 90, 2); } }
    if (G.lamp > 0) {
        for (int i = G.tn - 1; i >= 2; i -= 2) k_cell(G.tx[i], G.ty[i] - ce, C_BONE, 10 + 60 * (G.tn - i) / G.tn);
        for (int i = 0; i < 2; i++) { const Hand *h = &G.h[i]; int hx = h->x >> 8, hy = (h->y >> 8) - ce;
            k_rope(bx, by - 6, hx, hy, HCOL[i], 64 * G.lamp >> 8);
            k_blob(hx, hy, HCOL[i], (h->st == HS_REACH ? 520 : h->st == HS_LOOSE ? 200 : 380) * G.lamp >> 8, 3);
            if ((h->st == HS_REACH || h->st == HS_FLY) && h->mark >= 0) { const Hold *t = H(h->mark); k_ring(t->x, t->y - ce, 22, HCOL[i], 230); k_ring(t->x, t->y - ce, 20, HCOL[i], 120); }   // the ring: where this hand will land
            if (h->deny > 0) k_ring(hx, hy, 10 + (16 - h->deny) * 2, C_RED, h->deny * 14);             // it was asked to let go and would not: it is the only hand on the wall
            if (h->st == HS_HOLD && h->grip < 100 && (K.tick & 4)) k_ring(hx, hy, 12, C_RED, 200); }
        k_line(bx, by + 4, G.fx >> 8, by + 30, C_BONE, 150 * G.lamp >> 8);                          // the legs trail behind a swing
        k_blob(bx, by, C_BONE, 560 * G.lamp >> 8, 5);
    }
    if (G.state == ST_TITLE) k_menu_lights("HANDHOLD");
    else {
        char b[12]; k_num(b, G.m > 999 ? 999 : G.m); k_glow_text_at(10, 8, b, C_BONE, 150);
        if (G.phase == PH_INTRO && G.t >= 60) { char d[2] = { (char)('3' - (G.t - 60) / 30), 0 }; int f = 30 - (G.t - 60) % 30; k_glow_text(96, d, C_BONE, 80 + f * 6); }
    }
}
static void g_sharp(void) {
    int ce = G.cam_e, tp = tide_px(), ty = tp - ce, bx = G.bsx, by = G.bsy, hz = 430, climbed = Y0 - (G.y >> 8); char b[72], *e;
    // the sky either side of the wall: stars over a horizon that stays put, and the lights of a far town that spread
    // out under it the higher the climber is
    for (int i = 0; i < 90; i++) { u32 h1 = (u32)(i + 1) * 2654435761u; int side = i & 1, x = (int)((h1 >> 8) % 188u) + (side ? WALL_R + 8 : 4), y = (int)((h1 >> 17) % 420u) - 6 + (climbed >> 7), v = 60 + (int)((h1 >> 3) % 120u);
        y %= hz - 6; if (y < ty) { k_px(x, y, v, v, v + 30); if (v > 150) { k_px(x + 1, y, v / 2, v / 2, v / 2 + 20); k_px(x, y + 1, v / 2, v / 2, v / 2 + 20); } } }
    for (int i = 0; i < 70; i++) { u32 h1 = (u32)(i + 7) * 2246822519u; int side = i & 1, x = (int)((h1 >> 8) % 190u) + (side ? WALL_R + 6 : 4), c = 6 + (int)((h1 >> 16) % 250u), y = hz + (climbed > 0 ? climbed * c >> 11 : 0), v = 90 + c / 2;
        if (y < ty && y < SH) { if ((h1 & 7) == 0) k_px(x, y, v, v / 4, v / 5); else k_px(x, y, v, v * 3 / 4, v / 3); if (c > 120) { k_px(x + 1, y, v, v * 3 / 4, v / 3); k_px(x, y + 1, v / 2, v / 3, v / 6); } } }
    for (int x = 0; x < WALL_L - 6; x += 3) if (hz < ty) { k_px(x, hz, 22, 34, 60); k_px(WALL_R + 6 + x, hz, 22, 34, 60); }
    // the rock: faint strokes, lit only near the climber
    for (int y = (ty < SH ? ty : SH) - 1; y >= 0; y -= 2) { int f = 40 + (lamp(WALL_L, y) >> 1); k_px(WALL_L, y, f, f, f + 12); k_px(WALL_L - 1, y, f / 3, f / 3, f / 2); f = 40 + (lamp(WALL_R, y) >> 1); k_px(WALL_R, y, f, f, f + 12); k_px(WALL_R + 1, y, f / 3, f / 3, f / 2); }
    for (int cy = (ce - 60) / 48 - 1; cy * 48 < ce + SH; cy++) for (int cxn = 0; cxn < 9; cxn++) {
        u32 h1 = (u32)cxn * 73856093u ^ (u32)cy * 19349663u; h1 ^= h1 >> 13; h1 *= 0x5bd1e995u; h1 ^= h1 >> 15;
        int x0 = WALL_L + 8 + cxn * 61 + (int)(h1 & 31), y0 = cy * 48 + (int)((h1 >> 5) % 48u) - ce, len = 12 + (int)((h1 >> 11) & 31), f = lamp(x0, y0), a = 20 - (f >> 4);
        if (y0 < -40 || y0 > ty || x0 + len > WALL_R - 4) continue;
        if (h1 >> 17 & 1) { k_seg(x0, y0, x0 + len, y0 + (int)((h1 >> 19) & 7) - 3, C_BONE, a); }
        else k_seg(x0, y0, x0 + (int)((h1 >> 19) & 15) - 7, y0 + len, C_BONE, a); }
    if (G.state == ST_PLAY && G.mode == M_CLIMB && SV.best_m > 0) { int y = Y0 - SV.best_m * PXM - ce;                    // the height to beat, drawn across the wall
        if (y > 0 && y < ty) { for (int x = WALL_L + 6; x < WALL_R - 6; x += 14) k_seg(x, y, x + 6, y, C_GREEN, 110); k_text(0, WALL_L + 10, y - 26, "YOUR BEST", C_GREEN, 130); } }
    for (int s = first_seq(); s < G.gen_n; s++) { const Hold *h = H(s); int y = h->y - ce, col = KCOL[h->kind];
        if (y < -24 || y > SH + 24 || h->dark || h->y >= tp - 2) continue;
        int f = lamp(h->x, y), a = 96 + (f * 160 >> 8);
        k_dot(h->x, y, col, h->kind == KD_AMBER ? a * (AMBER_LIFE + 40 - h->wear) / (AMBER_LIFE + 40) : a);
        if (h->kind == KD_BLUE) k_seg(h->x - 13, y + 6, h->x + 13, y + 6, col, a);
        else if (h->kind == KD_RED) { int r = 5 + (h->heat >> 3); k_seg(h->x - r, y - r, h->x + r, y + r, col, a); k_seg(h->x - r, y + r, h->x + r, y - r, col, a); }
        else if (h->kind == KD_AMBER && h->wear) k_circle(h->x, y, 6 + (AMBER_LIFE - h->wear) / 10, col, 200);        // closing in: how long it has left
        else if (h->kind == KD_TOP) k_seg(h->x - 30, y, h->x + 30, y, col, 255);
        if (h->amp) { k_pip(h->x0 + (h->axis ? 0 : -h->amp), h->y0 - ce + (h->axis ? -h->amp : 0), C_BONE, 0); k_pip(h->x0 + (h->axis ? 0 : h->amp), h->y0 - ce + (h->axis ? h->amp : 0), C_BONE, 0); } }
    if (G.h[0].st == HS_HOLD && G.h[1].st == HS_HOLD && !G.dead) for (int i = 0; i < 2; i++) {      // before a hand lets go: a small mark in its colour under each hold it could take
        const Hold *o = H(G.h[1 - i].hold);
        for (int s = first_seq(); s < G.gen_n; s++) { const Hold *h = H(s); int dx = h->x - o->x, dy = h->y - o->y; if (k_abs(dy) > REACH || s == G.h[0].hold || s == G.h[1].hold || dx * dx + dy * dy > REACH * REACH || !hold_live(s)) continue;
            int x = h->x + (i ? 3 : -9), y = h->y - ce + 12; for (int v = 0; v < 3; v++) for (int u = 0; u < 7; u++) k_px(x + u, y + v, k_col8(HCOL[i], 0) * 3 / 4, k_col8(HCOL[i], 1) * 3 / 4, k_col8(HCOL[i], 2) * 3 / 4); } }
    for (int m = (Y0 - ce - SH) / (10 * PXM); m <= (Y0 - ce) / (10 * PXM) + 1; m++) { int y = Y0 - m * 10 * PXM - ce; if (m <= 0 || y < 8 || y > ty - 8 || y > SH) continue;   // every ten metres, a mark on the wall's edge
        k_seg(WALL_L - 8, y, WALL_L + 8, y, C_BONE, 120); k_seg(WALL_R - 8, y, WALL_R + 8, y, C_BONE, 120); k_num(b, m * 10); k_text_right(0, WALL_L - 14, y - 16, b, C_BONE, 100); }
    const GS *g = ghost_at();
    if (g) { int gy = g->y - ce, gi = G.wt / GHOST_EVERY;
        if (gy > -40 && gy < ty) { k_dot(g->x, gy, C_BONE, 200); for (int j = 1; j < 9 && gi - j >= 0; j++) { const GS *q = &SV.g[G.mode][gi - j]; k_dot(q->x, q->y - ce, C_BONE, 110 - j * 12); } }
        else if (gy <= -40) { k_pip(WALL_L - 16, 14, C_BONE, 1); k_text_right(0, WALL_L - 28, 2, "GHOST", C_BONE, 150); } }
    if (G.lamp > 0) {
        int free = G.h[0].st == HS_REACH ? 0 : G.h[1].st == HS_REACH ? 1 : -1;
        if (free >= 0) { int r = k_col8(HCOL[free], 0) * 5 / 8, gg = k_col8(HCOL[free], 1) * 5 / 8, bl = k_col8(HCOL[free], 2) * 5 / 8;       // the reach: a dotted circle that swings with the body
            for (int a = 0; a < 1024; a += 16) { int x = G.cx + (k_cos(a + (int)K.tick) * REACH >> 12), y = G.cy - ce + (k_sin(a + (int)K.tick) * REACH >> 12); if (y < ty) { k_px(x, y, r, gg, bl); k_px(x + 1, y, r, gg, bl); k_px(x, y + 1, r / 2, gg / 2, bl / 2); k_px(x + 1, y + 1, r / 2, gg / 2, bl / 2); } } }
        for (int i = 0; i < 2; i++) { const Hand *h = &G.h[i]; int hx = h->x >> 8, hy = (h->y >> 8) - ce;
            k_core(bx, by - 6, hx, hy, HCOL[i], 170 * G.lamp >> 8); k_dot(hx, hy, HCOL[i], 256); k_dot(hx, hy, C_BONE, 160);
            if ((h->st == HS_REACH || h->st == HS_FLY) && h->mark >= 0) { const Hold *t = H(h->mark); k_circle(t->x, t->y - ce, 14, HCOL[i], 255); k_circle(t->x, t->y - ce, 15, HCOL[i], 150); }
            if (h->st == HS_HOLD && h->grip < GRIP_MAX * 2 / 3) k_circle(hx, hy, 9 + h->grip * 20 / GRIP_MAX, h->grip < 100 ? C_RED : C_AMBER, 220); }   // a tiring hand: the ring closes
        k_seg(bx, by + 4, G.fx >> 8, by + 30, C_BONE, 200 * G.lamp >> 8); k_flare(bx, by, C_BONE, G.lamp);
    }
    if (G.state == ST_TITLE) { k_menu_sharp(&MENU, G.sel);
        e = k_put(k_num(k_put(b, "BEST CLIMB "), SV.best_m), " M"); k_text(0, 30, 22, b, C_BONE, 130);
        if (SV.best_t) { e = k_put(put_tenths(k_put(b, "BEST SPRINT "), SV.best_t), " S"); k_text_right(0, SW - 30, 22, b, C_BONE, 130); }
        (void)e; return; }
    int Lx = 16, Rx = SW - 16;
    if (G.mode == M_CLIMB) { k_text(0, Lx, 100, "METRES", C_BONE, 170);
        e = k_put(k_num(k_put(b, "BEST "), SV.best_m), " M"); k_text_right(0, Rx, 22, b, G.passed ? C_GREEN : C_BONE, G.passed ? 230 : 150);
        k_time(b, G.wt); k_text_right(0, Rx, 52, b, C_BONE, 110);
    } else { k_text(0, Lx, 100, "METRES OF 100", C_BONE, 170);
        put_tenths(b, G.wt); k_text_right(1, Rx, 16, b, C_BONE, 230);
        if (SV.best_t) { put_tenths(k_put(b, "BEST "), SV.best_t); k_text_right(0, Rx, 66, b, C_BONE, 140); } }
    if (g && G.phase == PH_LIVE) { int d = ((G.y >> 8) - g->y) / PXM; e = k_put(k_num(k_put(b, d > 0 ? "GHOST +" : "GHOST -"), k_abs(d)), " M"); if (d == 0) k_put(b, "GHOST LEVEL"); k_text_right(0, Rx, 82 + (G.mode == M_SPRINT ? 30 : 0), b, d > 0 ? C_AMBER : C_GREEN, 200); }
    if (G.phase == PH_LIVE && G.name_t > 0 && !G.fall) { int a = G.name_t > 30 ? 255 : G.name_t * 8;
        k_text_mid(1, 590, SNAME[G.name_k], C_BONE, a * 200 >> 8); if (G.hint_on) k_text_mid(0, 644, SHINT[G.name_k], C_BONE, a * 190 >> 8); }
    if (G.fall && !G.dead && G.phase == PH_LIVE && G.fall_t > STUN - 10) k_text_mid(1, 590, "PUSH A STICK TO CATCH A HOLD", (K.tick & 8) ? C_AMBER : C_BONE, 255);
    if ((!K.demo || G.fake) && G.phase != PH_END) for (int i = 0; i < 2; i++) if (comp(i)) {       // a hand nobody has taken
        if (i) { k_text_right(0, Rx, SH - 86, "RIGHT HAND", HCOL[i], 150); k_text_right(0, Rx, SH - 60, "COMPUTER", HCOL[i], 110); k_text_right(0, Rx, SH - 34, "PUSH TO TAKE", HCOL[i], 110); }
        else { k_text(0, Lx, SH - 86, "LEFT HAND", HCOL[i], 150); k_text(0, Lx, SH - 60, "COMPUTER", HCOL[i], 110); k_text(0, Lx, SH - 34, "PUSH TO TAKE", HCOL[i], 110); } }
    (void)e;
}
const KitGame kit_game = { "Handhold", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, &SV, sizeof SV };
