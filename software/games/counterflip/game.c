// Counterflip: pinball for two. One table lying on its side with a pair of flippers at each end, and a floor that
// slopes away from the middle line, so the ball always rolls toward somebody. Let it past your flippers and the
// other side scores. The three bumpers on the middle line kick harder each time they are hit in a rally.
// MATCH is first to seven against a friend or the computer. SOLO is the plain table: the whole floor slopes to your
// end, the far end is a wall of five targets, there are three balls and a best score is kept.
// The top row of buttons works a side's upper flipper, the bottom row its lower one, and the stick shoves the table.
//
// The table. At rest a flipper droops toward its own end and the two tips stand four balls apart, so a ball left alone
// rolls down the guide, along the flipper, off its tip and out: every ball that reaches an end needs a stroke, and the
// only way to lose one is between the flippers. A guide struck hard kicks back, once, until a flipper or a bumper has
// had the ball. A ball sent across the middle line along the top rail or the bottom rail lights that lane for the
// side that sent it; both lanes lit in one rally raise that side's post, which stands in its gap and saves one ball.
// (A ball that gets round the post behind a raised flipper is thrown back from it at the end line: one ball, as promised.)
// Nothing may stop the game: a ball that lies still for 200 frames (held on a raised flipper is the usual way), stays
// among the bumpers for 600 or goes 1200 with no flipper touching it is kicked loose, and the screen says so.
//
// The rules are whole numbers. The ball is a circle met against lines (guides, flippers) and circles (bumpers,
// posts), eight sub-steps a frame, so that at top speed it moves three pixels a step and a flipper's tip under three:
// nothing can pass through anything. A flipper turns about its pivot, and the ball takes the speed of the point it
// touches, so a ball met near the tip of a rising flipper flies and one met near the pivot is only lifted.
// The ball leaves a flipper at the flipper's own speed, never slower: the top speed is above the tip's, so nothing
// holds it back. A rising flipper is rubber: it grips, so the ball does not slip out to the tip on every stroke.
// Where the flipper meets the ball is therefore the shot. On the inner half it is the strength (too near the pivot
// and the ball will not climb the ridge); on the outer third the strength is full and it is the aim, from the near
// rail round to the far one as the ball nears the tip. A ball that was flying in gets part of its own speed back too.
// (Until then every shot left at one speed, the old top
// speed of 16, after being carried on the flipper faster than that, so it slowed as it left.)
//
// Light effects:
//   - The floor on springs (the Geometry Wars grid, known from the Tuts+ recreation; the notes suggest it for versus
//     pinball). Each bumper pushes it by its charge and each nudge shoves it, so the floor says where the table was
//     struck and how hard. The floor lines also pulse with each bumper (the notes' "table lighting pulses"). The net
//     is coarse, 80 pixels a square, because it is the dearest thing in the frame, and it is off behind the title.
//   - A trail behind the ball (Celeste's dash trail), as long as the ball is fast and in the colour of the side whose
//     flipper last struck it. With the hot head on the ball it keeps the ball the brightest thing on the table.
//   - Time running slow as a ball slips past the last flipper (Peggle's slowed final stretch): four frames become
//     sixteen, long enough to see that it is lost and whose it was. Then one flash along that end and the rails,
//     once a point, well inside the three-a-second limit the notes quote from WCAG.
//   - A ring and sparks at each bumper, sized by its charge (the shockwave ring, without the screen warp).
// The slope is shown two ways: the floor is lit along its ridge and darkens downhill, and arrow heads of light run
// down it from the ridge, gathering speed as a ball would. They run faster when the table steepens.
// A flipper is dim at rest and bright with a lit tip while its button is held. Each bumper's charge is its light and
// a dial inside its rim, amber turning red when full. Behind the title the table is turned down so the words read.
#include "kit.h"

#define SUB 8                   // sub-steps a frame
#define PS (256 * SUB)          // one pixel in the units places are kept in, so adding a speed once a sub-step is exact
#define TOP 92                  // the rails
#define BOT 652
#define CX 480                  // the middle line, the ridge of the floor
#define CY 372
#define RB 10                   // the ball's radius
#define FR 6                    // half a flipper's thickness
#define FL 92                   // a flipper's length
#define PIVX 140                // a flipper's pivot: this far in from its end
#define PIVY 106                // and this far above or below the middle
#define DROOP 128               // 1024ths of a turn: a flipper rests this far toward its own end (an eighth of a turn),
#define RISE 84                 // and rises this far toward the middle. At rest the tips stand 82 apart, four balls wide; in
                                // mid stroke they close to 28, so a ball bound for the gap is saved by a stroke timed to meet it
#define FUP 5                   // 1024ths a sub-step going up (five frames for the stroke)
#define FDOWN 3                 // and coming back
#define GUIDE_X (PIVX + CY - PIVY - TOP)   // where the guides leave the rails: a guide lies in line with its flipper at rest and is
                                // as thick, so a ball rolls from one onto the other with nothing to climb
#define GOAL 54                 // a ball whose middle is nearer an end than this is past the flippers
#define SLOWX 88                // nearer than this and going out: time runs slow
#define POSTX 72                // the post that can stand between a pair of flippers
#define POSTR 18
#define GRAV 38                 // the floor's pull, pixels/256 a frame, a frame
#define RIDGE 48                // within this of the middle line the pull grows from nothing
#define VMAX (24 * 256)         // the ball's top speed. It must stay above the speed of a flipper's tip (22.6 pixels a frame at FUP 5),
                                // or a ball is carried on the flipper faster than it may leave and slows as it parts
#define SOFT 300                // a touch slower than this does not bounce: the ball settles and rolls
#define WALL_E 140              // of 256: how much speed a rail or guide gives back
#define REST_E 110              // a flipper that is not rising
#define RISE_E 100              // one that is: this much of the ball's own speed comes back, on top of the flipper's
#define GRIP 48                 // of 256, a sub-step: how much of the ball's slide along a rising flipper the rubber takes off. Less and every
                                // ball slips out to the tip and leaves at full speed; more and the tip's cross shots go
#define GUIDE_E 80               // a guide gives back less, so a ball settles on it and rolls down to the flipper
#define SLING (10 * 256)        // but a guide struck hard kicks back at this
#define SLING_AT 2400           // hard: met faster than this, square on
#define NBUMP 3
#define BR 30
#define CHARGE_MAX 8
#define KICK0 (7 * 256)         // a bumper's kick with no charge
#define KICK1 290               // and what each charge adds
#define NUDGE 520               // what a shove of the table gives the ball
#define NUDGE_REST 70           // frames before a side can shove again
#define REST_MAX 200            // a ball that has not left a small circle in this long is kicked loose
#define MID_MAX 600             // and so is one that has stayed among the bumpers this long,
#define IDLE_MAX 1200           // or that no flipper has touched in this long
#define TRAIL 30
#define SOLO_WALL 904           // the far wall of the solo table
#define WIN 7
#define LAZY 6                  // the computer's hands in a match: a stroke comes up to two thirds of this many frames late, and twice
                                // this many times in a hundred it does not see the ball at all. A guess: against itself at 6 a point takes
                                // about seven seconds and four strokes (half are over in four seconds); at 3, eighteen seconds and ten strokes.
#define HOLD 10                 // frames the computer keeps a flipper up

enum { ST_TITLE, ST_PLAY };
enum { M_MATCH, M_SOLO };
enum { PH_INTRO, PH_LIVE, PH_POINT, PH_END };
typedef struct { s32 x, y, vx, vy, ax, ay; int live, owner, side, rest_t, mid_t, idle_t, slung; int tx[TRAIL], ty[TRAIL], tn; } Ball;
typedef struct { int px, py, rest, up, dir, a, w, side, upper, held, hit_t; int ai_hold, ai_wait, ai_t, aim; } Flip;
typedef struct { int ax, ay, bx, by, sling, hot; } Wall;
static struct {
    int state, mode, phase, t, sel, solo, lazy;
    Ball b; Flip f[4]; int nf; Wall w[8]; int nw; u32 subn;
    int charge, bump_t[NBUMP], bump_cd[NBUMP], bumps, hits, rally, steep;
    int lane[2][2], lane_t[2], post[2], post_t[2], throw_t, throw_x, throw_y, throw_s;
    int nudge_cd[2], ai_saw[2], shove_t, shove_x, shove_y;
    int human[2], score[2], serve_to, serve_top, slow, thud_cd;
    int flash_t, flash_end, flash_col, note_t; const char *note; int note_col;
    int pts, balls, target[5], target_t[5], bank_t, new_best;      // the solo table
} G;
static struct { s32 best, rally; } SV;                               // kept beside the game file
static const int RCOL[2] = { C_VIOLET, C_GREEN };
static const char *RNAME[2] = { "VIOLET", "GREEN" };
static const int BY[NBUMP] = { CY - 150, CY, CY + 150 };              // the bumpers stand on the middle line
static const int SCALE[16] = { 165, 196, 220, 247, 294, 330, 392, 440, 494, 587, 659, 784, 880, 988, 1175, 1319 };   // E minor, five notes to the octave
static const KTune T_TITLE = { 84, { 40, 43, 45, 38 }, { 1, 0, 1, 0 }, 0x0101, 0x1111, 0x0000, 0x0000, { 0, 2, 3, 2, 1, 2, 3, 4 }, 240, 160 };
static const KTune T_MATCH = { 126, { 40, 43, 45, 47 }, { 1, 0, 1, 1 }, 0x5555, 0xa6a6, 0x1111, 0x4444, { 0, 2, 1, 3, 2, 4, 1, 2 }, 130, 150 };
static const KTune T_SOLO = { 108, { 45, 41, 48, 43 }, { 1, 0, 0, 0 }, 0x1111, 0x2a2a, 0x0101, 0x4444, { 2, 1, 0, 2, 3, 2, 1, 4 }, 180, 150 };
static const KMenu MENU = { 3, { "1 PLAYER  MATCH VS COMPUTER", "2 PLAYERS  MATCH", "1 PLAYER  SOLO" },
    { "A BALL PAST YOUR FLIPPERS IS THEIR POINT. FIRST TO SEVEN.", "PLAYER 1 IS VIOLET. PLAYER 2 IS GREEN. FIRST TO SEVEN.", "THREE BALLS ALONE. LIGHT THE FAR TARGETS. BEAT YOUR BEST." },
    "TOP ROW: UPPER FLIPPER. BOTTOM ROW: LOWER FLIPPER.", "THE STICK SHOVES THE TABLE. BUMPERS KICK HARDER EACH HIT.", 0 };

static int quiet(void) { return G.state == ST_TITLE; }
static int pan_of(int x) { return k_clamp(x * 256 / SW, 0, 256); }
static int dim(int a) { return quiet() ? a * 2 / 5 : a; }             // behind the title the table is turned down, so the words can be read
static void snd(int type, int f, int f2, int ms, int gain, int x) { k_snd(type, f, f2, ms, quiet() ? gain * 3 / 10 : gain, pan_of(x)); }
static void note(const char *s, int col) { if (!quiet()) { G.note = s; G.note_col = col; G.note_t = 100; } }
static int end_x(int s, int x) { return s ? SW - x : x; }               // a place measured from side s's own end

// ---- the table: two flippers and four walls an end. The solo table has them at the left end only.
static void wall_add(int ax, int ay, int bx, int by, int sling) { Wall *w = &G.w[G.nw++]; w->ax = ax; w->ay = ay; w->bx = bx; w->by = by; w->sling = sling; w->hot = 0; }
static void serve(int to);
static void table_static(void);
static void table_start(int solo, int state) {
    int sel = G.sel; memset(&G, 0, sizeof G); G.sel = sel; G.solo = solo; G.state = state; G.nf = solo ? 2 : 4; G.lazy = LAZY; K.msg_t = 0; K.view_x = K.view_y = 0; k_fx_clear();
    if (state == ST_TITLE) k_net_off(); else k_net_on(80);           // the floor on springs is for play. It is the dearest thing in the frame, so the net is coarse,
                                                                      // and behind the title, where the menu has its own cost, the kit's plain floor lines stand in
    for (int s = 0; s < G.nf / 2; s++) {
        for (int u = 0; u < 2; u++) { Flip *f = &G.f[s * 2 + u]; int q = (s ? -1 : 1) * (u ? -1 : 1), base = u ? 768 : 256;   // u 0 is the upper flipper, which points down the screen
            f->px = end_x(s, PIVX); f->py = u ? CY + PIVY : CY - PIVY; f->rest = base + q * DROOP; f->up = base - q * RISE; f->dir = -q; f->a = f->rest; f->side = s; f->upper = !u; f->aim = 40 + u * 20 + s * 9; }
        wall_add(end_x(s, GUIDE_X), TOP, end_x(s, PIVX), CY - PIVY, 1); wall_add(end_x(s, GUIDE_X), BOT, end_x(s, PIVX), CY + PIVY, 1);   // the guides: they feed the flippers, and kick when struck hard
        wall_add(end_x(s, 8), CY - PIVY, end_x(s, PIVX), CY - PIVY, 0); wall_add(end_x(s, 8), CY + PIVY, end_x(s, PIVX), CY + PIVY, 0);   // the sides of the pocket behind the flippers
    }
    table_static();
}

// ---- the ball against things
static int hit_ux, hit_uy, hit_al;      // the last touch: which way the ball was pushed (of 4096), and how far along the line (0..4096)
// The ball against a line from a to b that is rad pixels thick (places in PS units). A flipper turns about a by w
// 1024ths of a turn a sub-step, and the ball takes the speed of the point touched. bounce: of 256, how much of the
// ball's own speed comes back. grip: of 256, how much of its slide along the line is taken off (a rising flipper).
// Returns 0 for no touch, 1 for touching but parting, or how fast they met (pixels/256 a frame).
static int hit_seg(s32 ax, s32 ay, s32 bx, s32 by, int rad, int w, int bounce, int grip) {
    Ball *b = &G.b; s32 R = (RB + rad) * PS;
    if (b->x < (ax < bx ? ax : bx) - R || b->x > (ax > bx ? ax : bx) + R || b->y < (ay < by ? ay : by) - R || b->y > (ay > by ? ay : by) + R) return 0;
    s64 dx = bx - ax, dy = by - ay, rx = b->x - ax, ry = b->y - ay, l2 = dx * dx + dy * dy; if (!l2) return 0;
    s64 t = (rx * dx + ry * dy) * 4096 / l2; if (t < 0) t = 0; if (t > 4096) t = 4096;
    s64 cx = dx * t / 4096, cy = dy * t / 4096, nx = rx - cx, ny = ry - cy; int d = k_sqrt(nx * nx + ny * ny);
    if (d >= R) return 0;
    if (d == 0) { nx = -dy; ny = dx; d = k_sqrt(l2); }                 // the ball's middle is on the line itself: out square to it
    int ux = (int)(nx * 4096 / d), uy = (int)(ny * 4096 / d);
    b->x = (s32)(ax + cx + (s64)ux * R / 4096); b->y = (s32)(ay + cy + (s64)uy * R / 4096);
    s32 sx = (s32)(-cy * w * 6434 / 1048576), sy = (s32)(cx * w * 6434 / 1048576);     // the touched point's own speed: 6434/1048576 is two pi over 1024
    s32 vn = (s32)(((s64)(b->vx - sx) * ux + (s64)(b->vy - sy) * uy) / 4096);
    hit_ux = ux; hit_uy = uy; hit_al = (int)t;
    if (grip) { s32 vt = (s32)(((s64)(b->vx - sx) * -uy + (s64)(b->vy - sy) * ux) / 4096), cut = vt * grip / 256;
        b->vx -= (s32)((s64)-uy * cut / 4096); b->vy -= (s32)((s64)ux * cut / 4096); }
    if (vn >= 0) return 1;
    s32 own = -(s32)(((s64)b->vx * ux + (s64)b->vy * uy) / 4096);      // how fast the ball itself was coming at the thing, whatever the thing was doing:
    s32 dv = -vn + (own < SOFT ? 0 : (s32)((s64)own * bounce / 256));  // the bounce is from that alone, so a ball lying on a flipper leaves at the flipper's speed
    b->vx += (s32)((s64)ux * dv / 4096); b->vy += (s32)((s64)uy * dv / 4096);
    return -vn < 2 ? 2 : -vn;
}
// the ball against a round thing: pushed out of it; 1 if they touch
static int hit_round(int cx, int cy, int rad) {
    Ball *b = &G.b; s64 nx = b->x - (s64)cx * PS, ny = b->y - (s64)cy * PS, R = (s64)(RB + rad) * PS;
    if (nx > R || nx < -R || ny > R || ny < -R) return 0;
    int d = k_sqrt(nx * nx + ny * ny); if (d >= R) return 0;
    if (d == 0) { nx = 1; ny = 0; d = 1; }
    hit_ux = (int)(nx * 4096 / d); hit_uy = (int)(ny * 4096 / d);
    b->x = (s32)((s64)cx * PS + hit_ux * R / 4096); b->y = (s32)((s64)cy * PS + hit_uy * R / 4096);
    return 1;
}
// leave the thing just touched at no less than speed, keeping so much of 256 of the sideways part
static void kick_out(int speed, int keep) {
    Ball *b = &G.b; s32 vn = (s32)(((s64)b->vx * hit_ux + (s64)b->vy * hit_uy) / 4096), tx = b->vx - (s32)((s64)hit_ux * vn / 4096), ty = b->vy - (s32)((s64)hit_uy * vn / 4096);
    if (vn < speed) vn = speed;
    b->vx = tx * keep / 256 + (s32)((s64)hit_ux * vn / 4096); b->vy = ty * keep / 256 + (s32)((s64)hit_uy * vn / 4096);
}
static void thud(int imp, int x) { if (imp > 500 && !G.thud_cd) { G.thud_cd = 5; snd(1, 105, 52, 120, k_clamp(imp / 14, 30, 230), x); } }
static void add(int n) { G.pts += n * (G.steep + 1); }                // the solo score: everything counts for more as the table steepens

static void post_check(int p) {                                       // both lanes lit: the post between that side's flippers comes up
    if (G.post[p] || !G.lane[p][0] || !G.lane[p][1]) return;
    G.lane[p][0] = G.lane[p][1] = 0; G.post[p] = 1; G.post_t[p] = 40; note(p ? "GREEN POST UP" : "VIOLET POST UP", RCOL[p]);
    snd(3, 659, 1318, 500, 110, end_x(p, POSTX)); k_snd_after(7, 3, 988, 1976, 600, quiet() ? 30 : 110, pan_of(end_x(p, POSTX)));
    k_boom(end_x(p, POSTX), CY, RCOL[p], 120); if (G.solo) add(250);
    if (!quiet()) k_note("post up for %d", p);
}
static void post_saved(int s) {                                       // the post has saved its one ball, and drops
    G.post[s] = 0; G.post_t[s] = 30; snd(3, 988, 1976, 400, 120, end_x(s, POSTX)); k_burst(end_x(s, POSTX), CY, RCOL[s], 16, 800);
    note(s ? "GREEN POST SAVES" : "VIOLET POST SAVES", RCOL[s]); if (!quiet()) k_note("post saves for %d", s);
}
// A ball that got round the post, behind a raised flipper, and reached the end all the same: the post was promised to
// save one ball, so it does. The ball is thrown back out from the post.
static void post_throw(int s) {
    Ball *b = &G.b; int vy = k_rr(-300, 300);
    G.throw_t = 12; G.throw_x = b->x / PS; G.throw_y = b->y / PS; G.throw_s = s; k_burst(G.throw_x, G.throw_y, RCOL[s], 8, 400);   // a line of light from where it was to the post, so the eye follows
    b->x = end_x(s, POSTX + POSTR + RB + 2) * PS; b->y = CY * PS; b->vx = (s ? -8 : 8) * 256; b->vy = vy; G.slow = 0; b->tn = 0; post_saved(s);
}
static void bump(int i) {
    Ball *b = &G.b; int ch = G.charge, col = ch >= CHARGE_MAX ? C_RED : C_AMBER, x = CX + hit_ux * BR / 4096, y = BY[i] + hit_uy * BR / 4096;
    kick_out(KICK0 + ch * KICK1, 180); b->slung = 0;
    if (G.bump_cd[i]) return;
    G.bump_cd[i] = 6; G.bump_t[i] = 16; G.bumps++;
    snd(3, SCALE[2 + i * 2 + ch], SCALE[2 + i * 2 + ch] * 2, 520, 90 + ch * 12, CX);                       // each bumper its own note, climbing with the charge
    k_burst(x, y, col, 6 + ch * 3, 600 + ch * 130); k_boom(CX, BY[i], col, 80 + ch * 22); k_net_push(CX, BY[i], 700 + ch * 260, 140 + ch * 10);
    K.beat = 90 + ch * 20; if (ch >= 5 && !quiet()) K.shake = ch - 2;
    if (G.solo) add(10 * (ch + 1));
    if (G.charge < CHARGE_MAX) G.charge++;
}
static void target_hit(int y, int imp) {                              // the far wall of the solo table is five targets
    int i = k_clamp((y - TOP) * 5 / (BOT - TOP), 0, 4), ty = TOP + (BOT - TOP) * (2 * i + 1) / 10, all = 1;
    if (imp < 500) return;
    if (G.target[i]) { add(10); thud(imp, SOLO_WALL); return; }
    G.target[i] = 1; G.target_t[i] = 20; add(100); snd(3, SCALE[6 + i], SCALE[6 + i] * 2, 600, 120, SOLO_WALL); k_burst(SOLO_WALL - 4, ty, C_AMBER, 14, 800); k_boom(SOLO_WALL, ty, C_AMBER, 110);
    for (int j = 0; j < 5; j++) all &= G.target[j];
    if (!all) return;
    add(1000); if (G.steep < 5) G.steep++;                            // the whole bank: a thousand, and the table steepens
    memset(G.target, 0, sizeof G.target); G.bank_t = 50; note("BANK CLEARED. THE TABLE STEEPENS.", C_AMBER); k_note("bank cleared: steep %d, score %d", G.steep, G.pts);
    static const int up[5] = { 330, 494, 659, 988, 1319 }; k_snd_run(up, 5, 6, 800, 110);
}
// one sub-step: the flippers turn, the ball moves and is met against everything. g: the floor's pull this frame
static void step(int g) {
    Ball *b = &G.b; int imp;
    for (int i = 0; i < G.nf; i++) { Flip *f = &G.f[i]; int s = f->held ? FUP : FDOWN; f->w = k_clamp((f->held ? f->up : f->rest) - f->a, -s, s); f->a += f->w; }
    if (!b->live) return;
    int n = (int)(G.subn++ & (SUB - 1)); b->vx += g * (n + 1) / SUB - g * n / SUB;         // an eighth of the pull, with nothing lost to rounding
    b->x += b->vx; b->y += b->vy;
    if (b->y < (TOP + RB) * PS) { b->y = (TOP + RB) * PS; if (b->vy < 0) { thud(-b->vy, b->x / PS); b->vy = -b->vy < SOFT ? 0 : -b->vy * WALL_E / 256; } }
    if (b->y > (BOT - RB) * PS) { b->y = (BOT - RB) * PS; if (b->vy > 0) { thud(b->vy, b->x / PS); b->vy = b->vy < SOFT ? 0 : -b->vy * WALL_E / 256; } }
    if (G.solo && b->x > (SOLO_WALL - RB) * PS) { b->x = (SOLO_WALL - RB) * PS; if (b->vx > 0) { target_hit(b->y / PS, b->vx); b->vx = b->vx < 4 * 256 ? -3 * 256 : -b->vx * 200 / 256; } }
    for (int i = 0; i < G.nw; i++) { Wall *w = &G.w[i]; imp = hit_seg(w->ax * PS, w->ay * PS, w->bx * PS, w->by * PS, w->sling ? FR : 0, 0, w->sling ? GUIDE_E : WALL_E, 0);
        if (imp > SLING_AT && w->sling && !b->slung && hit_al > 700 && hit_al < 3500) { kick_out(SLING, 256); b->slung = 1;      // once, until a flipper or a bumper has had the ball: two guides cannot play catch
            w->hot = 12; snd(7, 420, 860, 70, 80, w->ax); k_burst(b->x / PS, b->y / PS, C_BONE, 6, 500); if (G.solo) add(5); }
        else if (imp > 1) thud(imp, w->ax); }
    for (int i = 0; i < G.nf; i++) { Flip *f = &G.f[i]; int rising = f->w * f->dir > 0;
        imp = hit_seg(f->px * PS, f->py * PS, f->px * PS + k_cos(f->a) * FL / 2, f->py * PS + k_sin(f->a) * FL / 2, FR, f->w, rising ? RISE_E : REST_E, rising ? GRIP : 0);   // FL / 2 is FL * PS / 4096
        if (!imp) continue;
        b->idle_t = 0; b->slung = 0;
        if (rising) { b->owner = f->side; if (!f->hit_t) { G.hits++; snd(1, 250 + hit_al / 40, 100, 70, 150, f->px); snd(2, 0, 0, 26, 70, f->px); k_burst(b->x / PS, b->y / PS, RCOL[f->side], 5, 500); } f->hit_t = 10; }
        else if (imp > 600 && !f->hit_t) { f->hit_t = 6; snd(1, 170, 90, 60, k_clamp(imp / 20, 20, 110), f->px); } }
    for (int i = 0; i < NBUMP; i++) if (hit_round(CX, BY[i], BR)) bump(i);
    for (int s = 0; s < 2; s++) if (G.post[s] && hit_round(end_x(s, POSTX), CY, POSTR)) {                      // the post saves one ball, then drops
        kick_out(7 * 256, 128); post_saved(s); }
    int sp = k_sqrt((s64)b->vx * b->vx + (s64)b->vy * b->vy);
    if (sp > VMAX) { b->vx = (s32)((s64)b->vx * VMAX / sp); b->vy = (s32)((s64)b->vy * VMAX / sp); }
}

// ---- the computer's hands
// would a stroke begun now meet the ball? The flipper turns 32 a frame; the ball is looked for one and two frames on.
static int ai_sees(const Flip *f) {
    const Ball *b = &G.b; if (!b->live) return 0;
    for (int la = 1; la <= 2; la++) {
        int dx = (b->x + b->vx * SUB * la) / PS - f->px, dy = (b->y + b->vy * SUB * la) / PS - f->py, rr = k_sqrt((s64)dx * dx + (s64)dy * dy);
        if (rr < f->aim || rr > FL + RB + 4) continue;                // it waits for a rolling ball to come out along the flipper to where it means to strike
        int off = ((k_atan(dy, dx) - f->rest) * f->dir) & 1023; if (off >= 512) off -= 1024;
        int gap = off - (RB + FR) * 163 / rr;                         // how far the flipper must turn to touch it
        if (gap >= -48 && gap <= FUP * SUB * la + 8) return 1;
    }
    return 0;
}
static int lazy_of(int s) {                                           // slow hands: slower when it is well ahead, quicker when it trails
    if (quiet()) return 5;
    if (K.demo || G.solo) return G.lazy;
    int lead = G.score[s] - G.score[!s]; return lead >= 2 ? G.lazy + 3 : lead <= -2 ? G.lazy - 2 : G.lazy;
}
static int ai_hold(Flip *f) {
    if (f->ai_hold > 0) { f->ai_hold--; return 1; }
    if (f->ai_wait > 0) { f->ai_wait--; return 0; }
    int go = 0;
    if (f->ai_t > 0) go = --f->ai_t == 0;                             // what it decided some frames ago happens now
    else if (f->a == f->rest && ai_sees(f)) { int lz = lazy_of(f->side); int d = lz > 0 ? k_rr(lz / 3, lz * 2 / 3) : 0;
        if (k_rr(0, 99) < lz * 2) { f->ai_wait = 24; return 0; }       // and now and then it does not see the ball at all
        if (d) f->ai_t = d; else go = 1; }
    if (!go) return 0;
    f->ai_hold = HOLD; f->ai_wait = 6; f->aim = k_rr(38, 84);         // and where along the flipper it will wait for the next one
    return 1;
}
static void nudge(int k, int dx, int dy) {                            // a side shoves the table: the ball is pushed a little, then the stick rests
    Ball *b = &G.b; G.nudge_cd[k] = NUDGE_REST; G.shove_t = 9; G.shove_x = dx; G.shove_y = dy;
    snd(1, 80, 40, 160, 170, end_x(k, 100)); snd(2, 0, 0, 40, 50, end_x(k, 100));
    if (!b->live) { k_net_push(end_x(k, 200), CY, 900, 260); return; }
    b->vx += dx * NUDGE; b->vy += dy * NUDGE; k_net_push(b->x / PS - dx * 40, b->y / PS - dy * 40, 1700, 230);
}
// a ball coming straight for the middle of the gap between its flippers, where no stroke would reach it: the computer
// shoves it off line toward a tip, if its hands are quick enough
static void ai_nudge(int s) {
    Ball *b = &G.b; int bx = end_x(s, b->x / PS), vx = s ? -b->vx : b->vx, tip = PIVX - 65;
    if (!b->live || bx > 360 || bx < tip + 20 || vx > -3 * 256) { G.ai_saw[s] = 0; return; }
    int t = (bx - tip) * 256 / -vx, y = b->y / PS + b->vy * t / 256;                         // where it will be when it reaches the tips
    if (k_abs(y - CY) > 16 || G.ai_saw[s] || G.nudge_cd[s]) return;
    G.ai_saw[s] = 1; int lz = lazy_of(s); if (k_rr(0, 99) < 96 - lz * 8) nudge(s, 0, y >= CY ? 1 : -1);
}
static void hands(void) {
    for (int k = 0; k < G.nf / 2; k++) {
        int hit = G.solo ? K.hit[0] | K.hit[1] : K.hit[k];
        if (G.nudge_cd[k] > 0) G.nudge_cd[k]--;
        if (!G.human[k]) { ai_nudge(k); continue; }
        int dx = (hit & P_RIGHT ? 1 : 0) - (hit & P_LEFT ? 1 : 0), dy = (hit & P_DOWN ? 1 : 0) - (hit & P_UP ? 1 : 0);
        if ((dx || dy) && !G.nudge_cd[k] && G.phase == PH_LIVE) nudge(k, dx, dy);
    }
    for (int i = 0; i < G.nf; i++) { Flip *f = &G.f[i]; int was = f->held, pad = G.solo ? K.pad[0] | K.pad[1] : K.pad[f->side];
        f->held = G.human[f->side] ? (pad & (f->upper ? P_HIGH : P_LOW)) != 0 : ai_hold(f);
        if (f->held && !was && !f->hit_t) snd(2, 0, 0, 22, 45, f->px); }                                       // a flipper clacks whether or not it finds the ball
}

// ---- a ball: served from a lane on the middle line, top and bottom in turn, toward one side
static void serve(int to) {
    Ball *b = &G.b; memset(b, 0, sizeof *b); G.serve_top ^= 1; G.serve_to = to;
    b->x = CX * PS; b->y = (G.serve_top ? TOP + 50 : BOT - 50) * PS; b->ax = b->x; b->ay = b->y; b->owner = -1; b->side = to;
    G.charge = 0; G.rally = 0; G.bumps = 0; G.hits = 0; G.slow = 0; if (!G.solo) G.steep = 0;
    memset(G.lane, 0, sizeof G.lane);                                 // both lanes must be lit in one rally; a post once up stays until it has saved a ball
}
static void launch(void) {
    Ball *b = &G.b; int vx = k_rr(720, 980); int vy = k_rr(120, 500);
    b->vx = G.serve_to ? vx : -vx; b->vy = G.serve_top ? vy : -vy; b->live = 1; snd(4, 880, 880, 300, 100, CX);
}
static void kick_loose(int why) {                                     // why: 0 it lay still, 1 it stayed among the bumpers, 2 it got where no ball should be, 3 no flipper has had it
    Ball *b = &G.b; int right = G.solo ? 0 : b->x >= CX * PS, out = why == 1 || why == 3; int vy = k_rr(-700, 700);
    if (why == 2) { b->x = CX * PS; b->y = (TOP + 50) * PS; }
    if (why == 3) vy = (CY - b->y / PS) * 4;                           // sent toward the flippers of the end it is at
    b->vx = (right == out ? 1 : -1) * 7 * 256; b->vy = vy; b->rest_t = b->mid_t = b->idle_t = 0; b->slung = 0; b->ax = b->x; b->ay = b->y;
    note("KICKED LOOSE", C_AMBER); snd(7, 300, 700, 120, 110, b->x / PS); k_boom(b->x / PS, b->y / PS, C_AMBER, 90);
    k_note("kicked loose (%d) at %d,%d", why, b->x / PS, b->y / PS);
}
static void lane_lit(int p, int lane) {                               // a ball sent across the middle line along a rail lights that lane for the side that sent it
    if ((G.solo && p) || G.lane[p][lane] || G.post[p]) return;      // with its post up a side's lanes stay dark
    G.lane[p][lane] = 1; G.lane_t[p] = 30; snd(4, 880, 1320, 160, 90, CX); if (G.solo) add(50);
    note(G.lane[p][!lane] ? "BOTH LANES LIT" : "ONE LANE LIT", RCOL[p]);
    post_check(p);
}
static void table_frame(void) {
    Ball *b = &G.b; int px = b->x / PS, py = b->y / PS;
    hands();
    int g = GRAV * (100 + 12 * G.steep) / 100, d = px - CX;
    g = G.solo ? -g : d >= RIDGE ? g : d <= -RIDGE ? -g : g * d / RIDGE;
    int ex = px < CX || G.solo ? px : SW - px, out = px < CX || G.solo ? b->vx < 0 : b->vx > 0;
    int slow = b->live && ex < SLOWX && out && !G.post[!G.solo && px >= CX];               // slipping past the last flipper with no post to save it: a quarter speed, to see it go
    if (slow && !G.slow) snd(4, 640, 150, 520, 120, px);
    G.slow = slow;
    for (int i = 0; i < (slow ? SUB / 4 : SUB); i++) step(g);
    for (int i = 0; i < G.nf; i++) if (G.f[i].hit_t > 0) G.f[i].hit_t--;
    for (int i = 0; i < NBUMP; i++) { if (G.bump_t[i] > 0) G.bump_t[i]--; if (G.bump_cd[i] > 0) G.bump_cd[i]--; }
    for (int i = 0; i < G.nw; i++) if (G.w[i].hot > 0) G.w[i].hot--;
    for (int i = 0; i < 5; i++) if (G.target_t[i] > 0) G.target_t[i]--;
    for (int k = 0; k < 2; k++) { if (G.post_t[k] > 0) G.post_t[k]--; if (G.lane_t[k] > 0) G.lane_t[k]--; }
    if (G.thud_cd > 0) G.thud_cd--; if (G.flash_t > 0) G.flash_t--; if (G.note_t > 0) G.note_t--; if (G.bank_t > 0) G.bank_t--;
    if (G.shove_t > 0) G.shove_t--;
    if (G.throw_t > 0) G.throw_t--;
    K.view_x = G.shove_x * (G.shove_t > 5 ? 3 : G.shove_t / 2); K.view_y = G.shove_y * (G.shove_t > 5 ? 3 : G.shove_t / 2);   // the whole table is seen to move
    K.beat = K.beat * 7 / 8;
    if (!b->live) { b->tn = 0; return; }
    px = b->x / PS; py = b->y / PS;
    for (int i = TRAIL - 1; i > 0; i--) { b->tx[i] = b->tx[i - 1]; b->ty[i] = b->ty[i - 1]; }
    b->tx[0] = px; b->ty[0] = py; if (b->tn < TRAIL) b->tn++;
    int side = px >= CX;
    if (side != b->side) { b->side = side; if (py < BY[0] - BR) lane_lit(!side, 0); else if (py > BY[NBUMP - 1] + BR) lane_lit(!side, 1); }
    // nothing may stop the game: a ball that lies still, circles where no flipper can reach it or gets behind a guide is kicked loose, and the screen says so
    int dx = (b->x - b->ax) / PS, dy = (b->y - b->ay) / PS;
    if (dx * dx + dy * dy > 28 * 28) { b->ax = b->x; b->ay = b->y; b->rest_t = 0; } else if (++b->rest_t >= REST_MAX) kick_loose(0);
    b->mid_t = k_abs(px - CX) < 150 ? b->mid_t + 1 : 0; if (b->mid_t > MID_MAX) kick_loose(1);
    if (++b->idle_t > IDLE_MAX) kick_loose(3);
    int e = px < CX ? px : SW - px, yy = py < CY ? py : 2 * CY - py;
    if ((px < CX || !G.solo) && yy < CY - PIVY && e < PIVX + (CY - PIVY - yy) - 4) kick_loose(2);
    if (G.phase == PH_LIVE) { G.rally++; if (!G.solo && G.rally % 900 == 0 && G.steep < 4) { G.steep++; note("THE TABLE STEEPENS", C_AMBER); } }   // a long rally: the slope grows
}

// ---- the title, with the computer playing both ends behind it
static void title_enter(void) {
    table_start(0, ST_TITLE); G.mode = M_MATCH; G.phase = PH_INTRO; G.t = 90; serve(k_rr(0, 1)); k_music(&T_TITLE);
}
static void start_match(int who, int two) {                       // two: a person at each end from the start
    table_start(0, ST_PLAY); G.mode = M_MATCH; G.phase = PH_INTRO; G.t = 0; G.human[who] = !K.demo; if (two) G.human[!who] = !K.demo; serve(k_rr(0, 1));
    k_say("FIRST TO SEVEN", "TOP ROW: UPPER FLIPPER. BOTTOM ROW: LOWER FLIPPER.", 150, C_BONE); k_music(&T_MATCH);
}
static void start_solo(void) {
    table_start(1, ST_PLAY); G.mode = M_SOLO; G.phase = PH_INTRO; G.t = 0; G.human[0] = !K.demo; G.balls = 3; serve(0);
    k_say("THREE BALLS", "LIGHT THE FIVE TARGETS AT THE FAR END.", 150, C_BONE); k_music(&T_SOLO);
}
static void lost_fx(int end, int col) {                               // the ball has gone out at an end
    int x = end_x(end, GOAL - 20), y = G.b.y / PS;
    G.b.live = 0; G.slow = 0; G.flash_t = 60; G.flash_end = end; G.flash_col = col; G.charge = 0;
    k_burst(x, y, col, 46, 1500); k_boom(x, y, col, 220); k_net_push(end_x(end, 0), y, 2600, 300);
    snd(5, 150, 36, 800, 250, x); snd(4, 330, 82, 700, 120, x); if (!quiet()) K.shake = 12;
}
static void scores_line(char *b) { k_num(k_put(k_num(k_put(b, "VIOLET "), G.score[0]), "   GREEN "), G.score[1]); }
static void point(int w) {                                            // the ball is past the other side's flippers
    char b[40];
    if (!quiet()) k_note("point to %d after %d frames: %d flipper strokes, %d bumper hits, steep %d (%d-%d) %s", w, G.rally, G.hits, G.bumps, G.steep, G.score[0] + !w, G.score[1] + w, k_abs(G.b.y / PS - CY) < PIVY ? "between the flippers" : "ELSEWHERE");
    if (!quiet() && !K.demo && G.hits > SV.rally) { SV.rally = G.hits; k_save(); }
    lost_fx(!w, RCOL[w]); G.note_t = 0; G.score[w]++; G.serve_to = !w; G.phase = PH_POINT; G.t = 0;
    if (quiet()) { if (G.score[w] >= WIN) G.score[0] = G.score[1] = 0; return; }
    scores_line(b);
    if (G.score[w] >= WIN) { G.phase = PH_END; k_say(w ? "GREEN WINS" : "VIOLET WINS", b, 600, RCOL[w]); k_note("match over at frame %u", K.tick);
        static const int fan[7] = { 330, 494, 659, 494, 659, 784, 988 }; k_snd_run(fan, 7, 8, 1000, 110); }
    else k_say(w ? "GREEN SCORES" : "VIOLET SCORES", b, 100, RCOL[w]);
}
static void count_in(void) { if (G.t == 60 || G.t == 90 || G.t == 120) snd(4, 440, 440, 140, 100, CX); }
static int any_button(void) { return ((K.hit[0] | K.hit[1]) & (P_ANY | P_START)) != 0; }
static void match_frame(void) {                                       // also the title's own match, with the words left off
    G.t++;
    if (G.phase == PH_INTRO) { table_frame(); count_in(); if (G.t >= 150) { G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; launch(); } return; }
    if (G.phase == PH_END) { table_frame(); if (G.t > 600 || (G.t > 120 && any_button())) title_enter(); return; }
    if (G.phase == PH_POINT) { table_frame(); if (G.t >= 100) { serve(G.serve_to); G.phase = PH_INTRO; G.t = 75; } return; }
    for (int k = 0; k < 2; k++) if (!quiet() && !K.demo && !G.human[k] && (K.hit[k] & P_ANY)) G.human[k] = 1;   // a second player takes the computer's end
    table_frame();
    int px = G.b.x / PS; if (!G.b.live || (px >= GOAL && px <= SW - GOAL)) return;
    if (G.post[px >= GOAL]) post_throw(px >= GOAL); else point(px < GOAL);
}
static void solo_frame(void) {
    G.t++;
    if (G.phase == PH_INTRO) { table_frame(); count_in(); if (G.t >= 150) { G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; launch(); } return; }
    if (G.phase == PH_END) { table_frame(); if (G.t > 600 || (G.t > 120 && any_button())) title_enter(); return; }
    if (G.phase == PH_POINT) { table_frame(); if (G.t >= 110) { serve(0); G.phase = PH_INTRO; G.t = 75; } return; }
    table_frame();
    if (!G.b.live || G.b.x / PS >= GOAL) return;
    if (G.post[0]) { post_throw(0); return; }
    char b[40]; lost_fx(0, C_RED); G.balls--; G.t = 0; k_note("ball lost after %d frames: score %d, steep %d, %d strokes, %d bumper hits, %s", G.rally, G.pts, G.steep, G.hits, G.bumps, k_abs(G.b.y / PS - CY) < PIVY ? "between the flippers" : "ELSEWHERE");
    if (G.balls > 0) { G.phase = PH_POINT; k_say("BALL LOST", G.balls == 1 ? "ONE LEFT" : "TWO LEFT", 100, C_RED); return; }
    G.phase = PH_END;
    if (!K.demo && G.pts > SV.best) { G.new_best = 1; SV.best = G.pts; k_save(); }
    k_num(k_put(b, G.new_best ? "A NEW BEST " : "SCORE "), G.pts); k_say("TABLE CLOSED", b, 600, C_BONE);
    static const int up[7] = { 330, 494, 659, 494, 659, 784, 988 }, down[5] = { 494, 392, 330, 247, 165 };
    if (G.new_best) k_snd_run(up, 7, 8, 1000, 110); else k_snd_run(down, 5, 12, 1400, 110);
}
static void g_init(void) { K.smear = 0; K.base[0] = 44; K.base[1] = 104; K.base[2] = 190; title_enter(); }
static void g_frame(void) {
    if (G.state == ST_TITLE) {
        match_frame();
        int c = k_menu_frame(&MENU, &G.sel); int who = (K.hit[1] & (P_ANY | P_START)) && !(K.hit[0] & (P_ANY | P_START)) ? 1 : 0;
        if (c == 0 || c == 1) start_match(who, c == 1); else if (c == 2) start_solo();
    } else {
        if (k_held_start()) { title_enter(); return; }
        if (G.mode == M_SOLO) solo_frame(); else match_frame();
    }
    // the ball rolling: a hiss that rises with its speed
    int sp = G.b.live ? k_sqrt((s64)G.b.vx * G.b.vx + (s64)G.b.vy * G.b.vy) >> 8 : 0;
    k_hum(2, 500 + (sp > 16 ? 16 : sp) * 150, quiet() ? sp / 2 : sp * 2, pan_of(G.b.x / PS));           // past 16 it only gets louder
}
static void g_demo(int mode, int arg) { if (mode == 1) start_solo(); else start_match(0, 0); G.lazy = arg > 0 ? arg : mode == 1 ? 3 : 5; }   // K_ARG: how slow the computer's hands are, to measure it
static u32 g_sum(void) {
    u32 h = K.rng; const Ball *b = &G.b;
    h = h * 31 + (u32)b->x; h = h * 31 + (u32)b->y; h = h * 31 + (u32)b->vx; h = h * 31 + (u32)b->vy; h = h * 31 + (u32)(b->live * 4 + G.phase);
    for (int i = 0; i < G.nf; i++) h = h * 31 + (u32)(G.f[i].a * 2 + G.f[i].held);
    return h + (u32)(G.score[0] * 8 + G.score[1]) * 131u + (u32)G.charge * 17u + (u32)G.pts * 7u + (u32)(G.post[0] + G.post[1] * 2 + G.steep * 4);
}

// ---- the picture
// The walls never move, so their light is written once and kept. The ridge is lit and the floor darkens downhill.
static void table_static(void) {
    k_static_begin();
    for (int y = TOP + 6; y < BOT - 2; y += 4) for (int i = 1; i <= 6; i++) { if (G.solo) k_hrow(SOLO_WALL - i * 56, SOLO_WALL, y, C_BLUE, 5, 90); else k_hrow(CX - i * 30, CX + i * 30, y, C_BLUE, 5, 90); }
    k_hrow(8, SW - 8, TOP - 5, C_BONE, dim(110), 256); k_hrow(8, SW - 8, BOT + 5, C_BONE, dim(110), 256);
    for (int i = 0; i < G.nw; i++) { Wall *w = &G.w[i]; k_rope(w->ax, w->ay, w->bx, w->by, C_BONE, dim(w->sling ? 60 : 50)); }
    for (int s = 0; s < 2; s++) for (int y = TOP; y <= BOT; y += 4) {
        int mouth = k_abs(y - CY) < PIVY;
        if (G.solo && s) k_cell(SOLO_WALL + 10, y, C_BONE, 60); else k_cell(end_x(s, 12), y, mouth ? RCOL[s] : C_BONE, dim(mouth ? 150 : 60));     // each end's mouth is in the colour of the side that guards it
    }
    k_static_end();
}
// the slope, as marks of light that run down it from the ridge, gathering speed as a ball would
static void slope_marks(void) {
    int span = G.solo ? 760 : 380, rate = 3 + G.steep;
    for (int j = 0; j < 7; j++) { int y = TOP + 22 + j * 86, yy = y < CY ? y : 2 * CY - y, room = yy < CY - PIVY ? PIVX + (CY - PIVY - yy) + 22 : GOAL;
        for (int n = 0; n < 3; n++) { int p = (int)((K.tick * (u32)rate + (u32)(n * 341 + j * 150)) & 1023);
            int d = 44 + span * p / 1024 * p / 1024, h = 6 + 6 * p / 1024, a = dim(p < 160 ? p : p > 863 ? 1023 - p : 160);                       // an arrow head that points downhill
            for (int sd = G.solo ? 0 : -1; sd <= 1; sd += 2) { int x = G.solo ? SOLO_WALL - d : CX + sd * d, o = sd > 0 ? -h : h;
                if ((sd > 0 ? SW - x : x) > room) { k_seg(x + o, y - h, x, y, C_BLUE, a); k_seg(x + o, y + h, x, y, C_BLUE, a); } } } }
}
static void tip_of(const Flip *f, int *x, int *y) { *x = f->px + k_cos(f->a) * FL / 4096; *y = f->py + k_sin(f->a) * FL / 4096; }
static int trail_len(void) { const Ball *b = &G.b; int n = k_sqrt((s64)b->vx * b->vx + (s64)b->vy * b->vy) * 2 / 256; return k_clamp(n, 3, b->tn - 1); }
static void g_lights(void) {
    const Ball *b = &G.b; int tx, ty, px = b->x / PS, py = b->y / PS;
    if (G.flash_t > 0) {                                              // a point: that end lights, and the light runs along both rails
        int a = G.flash_t * G.flash_t / 100, run = (60 - G.flash_t) * 30, r0 = end_x(G.flash_end, run - 260), r1 = end_x(G.flash_end, run);
        for (int i = 1; i <= 4; i++) { int x0 = end_x(G.flash_end, 0), x1 = end_x(G.flash_end, i * 30);                                      // brightest at the mouth the ball left by, and kept small
            for (int y = CY - PIVY + 6; y < CY + PIVY; y += 8) k_hrow(x0 < x1 ? x0 : x1, x0 < x1 ? x1 : x0, y, G.flash_col, a, 256); }
        k_hrow(r0 < r1 ? r0 : r1, r0 < r1 ? r1 : r0, TOP - 5, G.flash_col, a * 4 + 40, 256); k_hrow(r0 < r1 ? r0 : r1, r0 < r1 ? r1 : r0, BOT + 5, G.flash_col, a * 4 + 40, 256);
    }
    for (int i = 0; i < NBUMP; i++) { int ch = G.charge, hot = G.bump_t[i], col = ch >= CHARGE_MAX ? C_RED : C_AMBER, pulse = ch >= CHARGE_MAX ? k_sin((int)K.tick * 40) * 40 >> 12 : 0;
        int back = quiet() && i == 1 ? 3 : 1;                         // the middle bumper stands behind the menu's words, so there it is fainter still
        k_ring(CX, BY[i], BR, col, dim(130 + ch * 14 + hot * 12 + pulse) / back); k_ring(CX, BY[i], BR - 3, col, dim(60 + ch * 10 + hot * 8) / back);
        k_blob(CX, BY[i], col, dim(30 + ch * 26 + hot * 22 + pulse) / back, 5 + ch / 2 + (hot > 8)); }                     // its charge is its light
    for (int i = 0; i < G.nw; i++) { Wall *w = &G.w[i]; if (w->hot) k_rope(w->ax + (w->bx - w->ax) / 4, w->ay + (w->by - w->ay) / 4, w->bx - (w->bx - w->ax) / 8, w->by - (w->by - w->ay) / 8, C_BONE, w->hot * 22); }
    for (int p = 0; p < (G.solo ? 1 : 2) && !quiet(); p++) for (int l = 0; l < 2; l++) {                       // the lane lights, each side's own on its own side of the line
        int x = CX + (p ? 22 : -22), y = l ? BOT - 50 : TOP + 50, on = G.lane[p][l] || (G.lane_t[p] && (K.tick & 4));
        if (on) k_blob(x, y, RCOL[p], 230, 3); else k_ring(x, y, 10, RCOL[p], 60); }
    for (int s = 0; s < 2; s++) { int x = end_x(s, POSTX);
        if (G.post[s]) { k_blob(x, CY, RCOL[s], 300 + G.post_t[s] * 8, 4); k_ring(x, CY, 16 + G.post_t[s], RCOL[s], 170); } else if (G.post_t[s]) k_ring(x, CY, 46 - G.post_t[s], RCOL[s], G.post_t[s] * 6); }
    if (G.throw_t) k_rope(G.throw_x, G.throw_y, end_x(G.throw_s, POSTX), CY, RCOL[G.throw_s], G.throw_t * 28);
    if (G.solo) for (int i = 0; i < 5; i++) { int y0 = TOP + (BOT - TOP) * i / 5 + 10, y1 = TOP + (BOT - TOP) * (i + 1) / 5 - 10, lit = G.target[i], f = G.target_t[i] * 14 + (G.bank_t ? ((G.bank_t & 4) ? 240 : 0) : 0);
        if (lit || f) { k_rope(SOLO_WALL, y0, SOLO_WALL, y1, C_AMBER, (lit ? 260 : 0) + f); k_rope(SOLO_WALL + 6, y0, SOLO_WALL + 6, y1, C_AMBER, (lit ? 160 : 0) + f); } else k_line(SOLO_WALL, y0, SOLO_WALL, y1, C_AMBER, 60); }
    for (int i = 0; i < G.nf; i++) { const Flip *f = &G.f[i]; tip_of(f, &tx, &ty);                             // a flipper lights when it is held
        k_rope(f->px, f->py, tx, ty, RCOL[f->side], f->held ? 330 : 150); if (f->held) k_blob(tx, ty, RCOL[f->side], 300, 3); if (f->hit_t > 4) k_blob(tx, ty, C_BONE, f->hit_t * 40, 4); }
    if (b->live) {
        int n = trail_len(), col = b->owner < 0 ? C_BONE : RCOL[b->owner];
        for (int i = n; i >= 1; i--) k_cell(b->tx[i], b->ty[i], col, 20 + 170 * (n - i) / n);
        k_blob(px, py, C_BONE, 620, 5);
        if (b->rest_t > REST_MAX - 100) k_ring(px, py, 14 + (REST_MAX - b->rest_t) / 3, C_AMBER, 220);        // lying still: the ring closes, then it is kicked loose
        if (G.slow) k_ring(px, py, 22, C_RED, 200);
    } else if (G.phase == PH_INTRO) {                                 // waiting to be served: a ring closes on it, and a line of light says which way it will go
        int r = 14 + (150 - G.t) / 2, d = G.serve_to ? 1 : -1, col = G.solo ? C_BONE : RCOL[G.serve_to];
        k_blob(px, py, C_BONE, 380 + (k_sin((int)K.tick * 24) * 120 >> 12), 5); k_ring(px, py, r, col, 200);
        for (int i = 0; i < 4; i++) k_cell(px + d * (26 + i * 12 + (int)(K.tick >> 2 & 3) * 3), py + (G.serve_top ? 1 : -1) * (5 + i * 3), col, 200 - i * 40);
    }
    if (quiet()) k_menu_lights("COUNTERFLIP");
    else if (G.phase == PH_INTRO && G.t >= 60 && G.t < 150) { char dg[2] = { (char)('3' - (G.t - 60) / 30), 0 }; int f = 30 - (G.t - 60) % 30;      // the count, on the half the ball will be sent to
        k_glow_text_at(G.solo ? CX - 250 : G.serve_to ? CX + 190 : CX - 250, CY + 4, dg, G.solo ? C_BONE : RCOL[G.serve_to], 80 + f * 6); }
}
static void g_sharp(void) {
    const Ball *b = &G.b; int tx, ty, px = b->x / PS, py = b->y / PS; char s[64], *e;
    slope_marks();
    k_seg(8, TOP - 1, SW - 8, TOP - 1, C_BONE, dim(170)); k_seg(8, BOT + 1, SW - 8, BOT + 1, C_BONE, dim(170));
    for (int y = TOP + 8; y < BOT - 8; y += 16) if (!G.solo) k_seg(CX, y, CX, y + 5, C_BLUE, dim(90));              // the ridge
    for (int i = 0; i < G.nw; i++) { const Wall *w = &G.w[i]; k_core(w->ax, w->ay, w->bx, w->by, C_BONE, dim(w->sling ? 110 + w->hot * 12 : 90)); }
    for (int i = 0; i < NBUMP; i++) { int ch = G.charge, col = ch >= CHARGE_MAX ? C_RED : C_AMBER;
        k_circle(CX, BY[i], BR, col, dim(255) / (quiet() && i == 1 ? 3 : 1)); k_circle(CX, BY[i], BR - 1, col, dim(150) / (quiet() && i == 1 ? 3 : 1));
        for (int k = 0; k < ch * 8 && !quiet(); k++) k_dot(CX + k_cos(768 + k * 16) * (BR - 9) / 4096, BY[i] + k_sin(768 + k * 16) * (BR - 9) / 4096, col, 230); }   // the charge again, as a dial that fills
    for (int p = 0; p < (G.solo ? 1 : 2) && !quiet(); p++) for (int l = 0; l < 2; l++) k_pip(CX + (p ? 22 : -22), l ? BOT - 50 : TOP + 50, RCOL[p], G.lane[p][l]);
    for (int k = 0; k < 2; k++) if (G.post[k]) { k_circle(end_x(k, POSTX), CY, POSTR, RCOL[k], 255); k_dot(end_x(k, POSTX), CY, RCOL[k], 256); }
    if (G.solo) for (int i = 0; i < 5; i++) { int y0 = TOP + (BOT - TOP) * i / 5 + 10, y1 = TOP + (BOT - TOP) * (i + 1) / 5 - 10; if (G.target[i]) { k_core(SOLO_WALL, y0, SOLO_WALL, y1, C_AMBER, 255); k_core(SOLO_WALL + 3, y0, SOLO_WALL + 3, y1, C_AMBER, 255); } else k_seg(SOLO_WALL, y0, SOLO_WALL, y1, C_AMBER, 120); }
    for (int i = 0; i < G.nf; i++) { const Flip *f = &G.f[i]; tip_of(f, &tx, &ty); int ox = k_abs(tx - f->px) > k_abs(ty - f->py) ? 0 : 1; k_core(f->px, f->py, tx, ty, RCOL[f->side], f->held ? 255 : 190); k_core(f->px + ox, f->py + 1 - ox, tx + ox, ty + 1 - ox, RCOL[f->side], f->held ? 255 : 150);
        k_dot(f->px, f->py, RCOL[f->side], 256); k_dot(tx, ty, RCOL[f->side], f->held ? 256 : 170); }
    if (b->live) { int n = trail_len(), col = b->owner < 0 ? C_BONE : RCOL[b->owner];
        for (int i = n; i >= 1; i--) k_core(b->tx[i], b->ty[i], b->tx[i - 1], b->ty[i - 1], col, 30 + 200 * (n - i) / n);
        k_flare(px, py, C_BONE, 256); k_circle(px, py, RB, C_BONE, 200); }
    else if (G.phase == PH_INTRO) { k_flare(px, py, C_BONE, 200); k_circle(px, py, RB, C_BONE, 200); }
    if (quiet()) { k_menu_sharp(&MENU, G.sel);
        e = k_num(k_put(s, "SOLO BEST "), SV.best); k_text(0, 30, 22, s, C_BONE, 130); e = k_num(k_put(s, "LONGEST RALLY "), SV.rally); k_text_right(0, SW - 30, 22, s, C_BONE, 130); (void)e; return; }
    int top = 22, bot = SH - 50, Lx = 30, Rx = SW - 30;
    if (G.note_t > 0) k_text_mid(0, bot, G.note, G.note_col, G.note_t > 20 ? 220 : G.note_t * 11);
    if (G.mode == M_SOLO) {
        e = k_num(k_put(s, "SCORE "), G.pts); k_text(1, Lx, top - 8, s, C_VIOLET, 240);
        e = k_num(k_put(s, "BEST "), SV.best); k_text_right(0, Rx, top, s, C_BONE, 150);
        for (int i = 0; i < 3; i++) k_pip(CX - 20 + i * 20, top + 14, C_BONE, i < G.balls);                    // balls left, this one counted
        if (G.steep) { e = k_num(k_put(s, "TIMES "), G.steep + 1); k_text_mid(0, top + 30, s, C_AMBER, 220); }
        k_text(0, Lx, bot, "NUDGE", C_VIOLET, G.nudge_cd[0] ? 50 : 200);
    } else {
        for (int k = 0; k < 2; k++) { int x = k ? Rx : Lx, d = k ? -1 : 1; const char *w = !G.human[k] && !K.demo ? "COMPUTER. PRESS A BUTTON TO TAKE OVER." : "NUDGE"; int a = G.human[k] || K.demo ? (G.nudge_cd[k] ? 50 : 200) : 110;
            if (k) k_text_right(0, x, top, RNAME[k], RCOL[k], 230); else k_text(0, x, top, RNAME[k], RCOL[k], 230);
            for (int i = 0; i < WIN; i++) k_pip(x + d * (8 + i * 20), top + 46, RCOL[k], i < G.score[k]);
            if (k) k_text_right(0, x, bot, w, RCOL[k], a); else k_text(0, x, bot, w, RCOL[k], a); }            // the word NUDGE is lit when that side's shove is ready
        k_text_mid(0, top, "FIRST TO SEVEN", C_BONE, 110);
    }
    (void)e;
}
const KitGame kit_game = { "Counterflip", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, &SV, sizeof SV };
