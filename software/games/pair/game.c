// Pair: a rowing boat seen from above, pulled up a river. One button is the left oar and one is the right.
// Both together drive the boat straight; one alone turns it away from that oar's side. That is all the steering.
//
// Timing beats hammering. The boat has a swing: the oars come forward and are ready at the catch, and a drum sounds
// there. A pull begun near the catch (a little before it, or a good while after: half the swing in all) is a full
// stroke; a pull at any other moment is a splash that costs speed, and leaves that oar in a tangle for a moment.
// The swing bends to the rower: an early full stroke takes the catch at once and a late one makes the swing wait,
// so someone who pulls steadily is in time from the second stroke on, and only somebody who hammers is always
// wrong. The swing quickens as the boat gets up speed (64 frames from catch to catch at rest, 44 at full speed),
// and every stroke in time in a row adds a little power, up to ten, so there is a rhythm to get into and then to
// hold. The drum is the music: each full stroke rings a bell, the right oar a fifth above the left, and every four
// strokes in time the pair of notes moves on. A splash starts it again.
//
// ALONE is both oars up a river of rocks, a narrows and a weir (fast water one side, slack the other) against the
// clock, with the best run rowing beside you as a ghost. A rock stops the boat dead and shoves it aside; it never
// ends the run. RACE is two boats side by side, in legs: a leg goes to the first boat over the line of lamps, and
// three legs win. The screen follows the leader, and nobody is left off it: a boat that falls to the bottom edge is
// towed by it, some three seconds behind, still rowing and still able to come back if the leader finds a rock.
// (Losing the leg by dropping off the screen was tried first. Two missed strokes from a standing start were enough
// to lose a leg in nine seconds, which is no race.) PAIR is one boat with an oar each (violet the left, green the
// right) against the pair's own ghost.
//
// Light that means something, and where each idea came from (research notes, "Coded effects for the cabinet"):
//   Puddles. Every full stroke leaves a ring on the water where the blade went in, and the ring stays in the world
//     and widens as the boat leaves it behind (modern_game_effects.md: "Rowing game: ripple rings at each stroke",
//     the notes' own suggestion; the ring itself is classic_effects.md item 13, a ring source drawn by its radius,
//     not the height-field water of item 14, which would cost a pass over the plane). A row of evenly spaced pairs
//     of rings behind the boat is a rhythm kept, written on the river. A splash leaves a dull blot and no ring.
//   The stroke's own short signals (the Celeste recipe in the same file, sourced from its Player.cs: a trail
//     snapshot every few frames and a stack of small cues on one action; the notes suggest it for "rower (stroke
//     catch)"). The wake is a trail of snapshots kept in the world, not the kit's slow phosphor (K.persist), which
//     holds light still on the screen while the river scrolls under it. The camera follows a little late, so the
//     boat is seen to surge on every full stroke without the picture being shaken.
//   The current as drifting motes (classic_effects.md item 18, flow fields; marked there as lore). Each mote keeps
//     its place across the river and rides the water down it, drawn as a streak as long as the water there is
//     fast. They crowd and lengthen through the narrows and down the fast side of the weir, so the player reads
//     where the river is against the boat before reaching it.
//   The catch is shown three ways at once: the oars' own swing, the blades (lights that swell for as long as a pull
//     would be in time, so the width of the swell is the width of the window), and a ring that closes on the boat
//     and meets it on the drum. The bank's edge and its lamps beat with the drum (K.beat).
//   The bank lamps stand in the water as broken reflections that sway, there to show the river sliding by.
// The computer rows through the same pull() as a person. Its dial is G.lazy, 0 sharpest: how far off the catch its
// pulls land, how often it pulls far too early and splashes, and how often it rows straight on when it should turn.
// It is set to 8 in a race (13 when the computer is well ahead, 4 when it trails), 2 for the computer's oar in PAIR
// and 1 on the title. Every one of those is a guess until people have rowed against it.
// The rules are whole numbers: places and speeds are pixels times 256, headings 1024 to a turn kept 64 times finer.
#include "kit.h"

#define DRIVE 14                // frames an oar is in the water
#define P_SLOW 64               // frames from catch to catch with the boat at rest
#define P_FAST 44               // and at full speed
#define V_TOP 640               // the speed at the catch (pixels/256 a frame) at which the swing stops quickening
#define W_EARLY(b) ((b)->P * 3 / 16)   // a pull this many frames before the catch is in time: 12 at rest, 8 at full speed
#define W_LATE(b) ((b)->P * 5 / 16)    // and this many after: 20 at rest, 13 at full speed. Half the swing is in time.
#define KICK 15                 // what one oar adds to the speed each frame of a full drive
#define SWING 10                // strokes in time in a row that go on adding power
#define SWING_GAIN 5            // of 256, each
#define TURN 136                // what an oar pulling alone turns the boat each frame of its drive (heading times 64)
#define RELAX 110               // the water straightens a boat: one part in this many of its angle to the river, a frame
#define DRAG 50                 // of 4096 of the speed, lost each frame
#define SPLASH 50               // a splash: this much speed gained, an eighth of the speed lost
#define TANGLE 24               // and the oar cannot make a full stroke for this many frames after it
#define CATCH_A 112             // how far forward of square an oar is at the catch, 1024 to a turn
#define OAR 58                  // pixels from the boat's side to the blade
#define RING 48                 // the closing ring meets the boat at this radius
#define NSEG 1250               // the river is kept as a row of numbers every 16 pixels
#define NROCK 40
#define NPUD 40
#define NMOTE 56
#define WK 30
#define T_MAX 18000             // a run is called off after five minutes
#define GHOST_EVERY 6
#define NGHOST (T_MAX / GHOST_EVERY)
#define START 260
#define FINISH 15600            // the line, pixels up the river. Ten pixels are shown as a metre.
#define LEG 3400                // a leg of the race
#define TOW (SH - 36)           // in a race the bottom of the screen carries a boat that has fallen this far down it

enum { ST_TITLE, ST_PLAY };
enum { M_ALONE, M_RACE, M_PAIR };
enum { PH_INTRO, PH_LIVE, PH_POINT, PH_END };
#define B_LEFT (P_B1 | P_B4 | P_LEFT)
#define B_RIGHT (P_B2 | P_B3 | P_B5 | P_B6 | P_RIGHT)
#define B_OAR (P_ANY | P_LEFT | P_RIGHT)
typedef struct { s16 y, mid, hw, flow, side; } Knot;              // the river at one place: its middle, half its width, how fast the water runs down it, and which side runs fast (256 the right, -256 the left)
typedef struct { s16 y, rel, r; } Rock0;                          // a rock: how far across (256 is the right bank, -256 the left) and how big
typedef struct { s16 x, y, a; } GSamp;
typedef struct {
    s32 x, y, v; int a;                       // place, speed along the heading, heading (0 is straight up the screen, more is to the right)
    int ph, P, cyc;                           // the swing: frames since the catch, frames from catch to catch, catches so far
    int drive[2], full[2], pulled[2], since[2];   // each oar: frames of drive left, was that pull a full one, has it pulled at this catch, frames since it last pulled
    int scored, streak, longest, strokes, splashes, beat, early;
    int word, word_t, word_o;                 // EARLY or LATE beside the oar that splashed
    int scrape, shove_n, cool_rock, cool_t; s32 shove_d;
    int ai[2], plan_c, plan_pull[2], plan_off[2], plan_done[2], lane;
    int done, hits, scrapes, towed;
    s16 wx[WK], wy[WK], ws[WK]; int wn;       // the wake: where the boat was, and how fast
} Boat;
static struct {
    int state, mode, phase, t, sel, lazy, hammer, again;
    s32 cam; int cam_e, ox, sy0;                  // the camera: how far up the river, and where on the screen its place is drawn (the title shows the river to one side)
    s16 mid[NSEG], hw[NSEG], flow[NSEG], side[NSEG];
    struct { s32 x, y; int r; } rock[NROCK]; int nrock;
    Boat b[2]; int nb;
    int time, new_best, counted, wins[2], round, leg, line, hum[2], clash;
    struct { s32 x, y; s16 age, col, kind; } pud[NPUD]; int pud_i;
} G;
static struct { s32 best[2], n[2], streak[2]; GSamp g[2][NGHOST]; } SV;    // kept beside the game file: 0 alone, 1 the pair
static GSamp cur_g[NGHOST];
static struct { s32 y16; s16 rel; } mote[NMOTE];                           // the current's motes: only looked at
static const int RCOL[2] = { C_VIOLET, C_GREEN };
static const int NOTE[4][2] = { { 294, 440 }, { 262, 392 }, { 349, 523 }, { 392, 587 } };   // the left oar's note and the right's, a fifth above
static const int KEY[3] = { 256, 192, 288 };                              // of 256: alone in D, the race a fourth lower, the pair a tone higher, as their tunes are
static const KTune T_TITLE = { 60, { 50, 50, 46, 48 }, { 1, 1, 0, 0 }, 0x0001, 0x0101, 0x0000, 0x0000, { 0, 2, 3, 2, 1, 2, 3, 4 }, 256, 110 };
static const KTune T_ALONE = { 60, { 50, 50, 46, 48 }, { 1, 1, 0, 0 }, 0x0000, 0x0000, 0x0000, 0x0000, { 0, 2, 3, 2, 1, 2, 3, 4 }, 230, 0 };   // held chords only: the drum and the bells are the rower's
static const KTune T_RACE = { 66, { 45, 45, 41, 43 }, { 1, 1, 0, 0 }, 0x0000, 0x0000, 0x0000, 0x0000, { 0, 2, 3, 2, 1, 2, 3, 4 }, 210, 0 };
static const KTune T_PAIR = { 60, { 52, 52, 48, 50 }, { 1, 1, 0, 0 }, 0x0000, 0x0000, 0x0000, 0x0000, { 0, 2, 3, 2, 1, 2, 3, 4 }, 230, 0 };
static const KMenu MENU = { 5, { "1 PLAYER  ALONE", "1 PLAYER  RACE VS COMPUTER", "2 PLAYERS  RACE", "1 PLAYER  PAIR WITH COMPUTER", "2 PLAYERS  PAIR" },
    { "BOTH OARS, UP THE RIVER PAST THE ROCKS. BEAT YOUR GHOST.", "YOUR BOAT AGAINST THE COMPUTER'S. THREE LEGS WINS.", "A BOAT EACH. PLAYER 1 IS VIOLET. PLAYER 2 IS GREEN.",
      "ONE BOAT. YOU PULL ONE OAR, THE COMPUTER THE OTHER.", "ONE BOAT, AN OAR EACH. PLAYER 1 THE LEFT OAR. PLAYER 2 THE RIGHT." },
    "LEFT BUTTON LEFT OAR, RIGHT BUTTON RIGHT OAR. PULL ON THE DRUM.", "BOTH OARS GO STRAIGHT. ONE OAR ALONE TURNS THE BOAT.", 40 };

// ---- the river: two courses, each a few places joined by easy curves, and its rocks
static const Knot K_ALONE[] = {
    { 0, 480, 235, 0, 0 }, { 1300, 480, 235, 0, 0 }, { 2300, 480, 230, 100, 0 }, { 3300, 570, 215, 115, 0 }, { 4300, 585, 215, 125, 0 },
    { 5000, 550, 122, 190, 0 }, { 5800, 530, 122, 200, 0 },                                                        // the narrows
    { 6400, 480, 240, 100, 0 }, { 8200, 420, 240, 105, 0 }, { 9000, 385, 210, 125, 0 },                            // the pool, full of rocks
    { 9700, 390, 222, 270, 256 }, { 10500, 410, 222, 280, 256 }, { 11000, 440, 222, 280, -256 }, { 11800, 470, 222, 270, -256 },   // the weir: fast on the right, then on the left
    { 12400, 520, 215, 120, 0 }, { 13200, 550, 126, 200, 0 }, { 13900, 520, 140, 200, 0 }, { 14500, 480, 228, 110, 0 },              // the gate
    { 15600, 480, 235, 60, 0 }, { 16600, 480, 235, 0, 0 }, { 20000, 480, 235, 0, 0 } };
static const Rock0 R_ALONE[] = {
    { 1900, -120, 16 }, { 2450, 110, 18 }, { 2950, -10, 16 }, { 3500, 140, 16 }, { 4000, -130, 18 }, { 4500, 60, 16 },
    { 6500, -60, 18 }, { 6850, 120, 16 }, { 7200, -150, 16 }, { 7500, 30, 20 }, { 7900, -100, 16 }, { 8250, 130, 18 }, { 9000, 20, 16 },
    { 10150, -130, 16 }, { 11450, 120, 16 }, { 12300, -40, 18 }, { 12800, 120, 16 },
    { 14300, -110, 16 }, { 14650, 60, 18 }, { 15000, -30, 16 }, { 15300, 130, 16 } };
// the race's river treats both sides alike: its rocks stand in the middle or in pairs, and its fast water is in the middle
static const Knot K_RACE[] = {
    { 0, 480, 230, 0, 0 }, { 800, 480, 230, 60, 0 }, { 1700, 530, 225, 90, 0 }, { 2600, 440, 225, 100, 0 }, { 3400, 480, 230, 100, 0 },
    { 4300, 400, 220, 110, 0 }, { 5200, 420, 215, 120, 0 }, { 6100, 550, 220, 120, 0 }, { 6800, 520, 225, 120, 0 },
    { 7500, 500, 220, 130, 0 }, { 8200, 480, 150, 190, 0 }, { 9000, 480, 150, 200, 0 }, { 9600, 460, 225, 120, 0 }, { 10200, 480, 230, 120, 0 },
    { 10900, 440, 225, 250, 0 }, { 11900, 520, 225, 270, 0 }, { 12900, 450, 225, 250, 0 }, { 13600, 480, 230, 120, 0 },                // the rapids: slack water only under the banks
    { 14300, 550, 210, 140, 0 }, { 15000, 560, 160, 200, 0 }, { 15600, 500, 160, 200, 0 }, { 16200, 430, 215, 150, 0 }, { 17000, 480, 230, 100, 0 }, { 20000, 480, 230, 0, 0 } };
static const Rock0 R_RACE[] = {
    { 1300, 0, 18 }, { 2000, -135, 16 }, { 2000, 135, 16 }, { 2700, 0, 16 },
    { 4300, -75, 16 }, { 4300, 75, 16 }, { 5000, 0, 18 }, { 5600, -140, 16 }, { 5600, 140, 16 }, { 6250, 0, 16 },
    { 7500, -110, 16 }, { 7500, 110, 16 }, { 8600, 0, 14 }, { 9600, -100, 16 }, { 9600, 100, 16 },
    { 10900, 0, 18 }, { 11400, -120, 16 }, { 11400, 120, 16 }, { 12000, -40, 16 }, { 12000, 40, 16 }, { 12600, 0, 18 }, { 13100, -130, 16 }, { 13100, 130, 16 },
    { 14200, -80, 16 }, { 14200, 80, 16 }, { 14700, 0, 18 }, { 15300, 0, 14 }, { 16000, -130, 16 }, { 16000, 130, 16 }, { 16500, 0, 18 } };
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))
static int cv(const s16 *a, int y) { if (y < 0) y = 0; int i = y >> 4; if (i >= NSEG - 1) return a[NSEG - 1]; return a[i] + (a[i + 1] - a[i]) * (y & 15) / 16; }
static int mid_at(int y) { return cv(G.mid, y); }
static int hw_at(int y) { return cv(G.hw, y); }
static int dir_at(int y) { int a = k_atan(mid_at(y + 40) - mid_at(y - 40), 80); return a > 512 ? a - 1024 : a; }   // which way the river runs there, as a heading
// the water's speed down the river at a place. On a plain reach there is none at the banks and most in the middle.
// At a weir one half runs fast from the middle to the bank and the other half hardly moves.
static int cur_at(int x, int y) {
    int rel = k_clamp((x - mid_at(y)) * 256 / hw_at(y), -256, 256), sd = cv(G.side, y), as = k_abs(sd);
    int plain = 256 - rel * rel / 256, weir = 40 + 216 * k_clamp(((sd < 0 ? -rel : rel) + 64) * 2, 0, 256) / 256;
    return cv(G.flow, y) * ((256 - as) * plain + as * weir) / 65536;
}
static void course_build(const Knot *k, int n, const Rock0 *r, int nr) {
    for (int i = 0, j = 0; i < NSEG; i++) {
        int y = i * 16; while (j < n - 2 && y >= k[j + 1].y) j++;
        int t = k_clamp((y - k[j].y) * 256 / (k[j + 1].y - k[j].y), 0, 256), e = (4096 - k_cos(t * 2)) / 2;
        G.mid[i] = (s16)(k[j].mid + (k[j + 1].mid - k[j].mid) * e / 4096); G.hw[i] = (s16)(k[j].hw + (k[j + 1].hw - k[j].hw) * e / 4096);
        G.flow[i] = (s16)(k[j].flow + (k[j + 1].flow - k[j].flow) * e / 4096); G.side[i] = (s16)(k[j].side + (k[j + 1].side - k[j].side) * e / 4096);
    }
    G.nrock = nr; for (int i = 0; i < nr; i++) { G.rock[i].y = r[i].y; G.rock[i].x = mid_at(r[i].y) + r[i].rel * hw_at(r[i].y) / 256; G.rock[i].r = r[i].r; }
}

// ---- a boat
static int sy_of(int wy) { return G.sy0 - (wy - G.cam_e); }
static int sx_of(int wx) { return wx + G.ox; }
static int quiet(void) { return G.state == ST_TITLE; }
static int vol(int g) { return quiet() ? g * 2 / 5 : g; }
static int pan_of(int k, int o) { return G.mode == M_RACE && !quiet() ? (k ? 196 : 60) : o < 0 ? 128 : o ? 168 : 88; }
static int rowed_by_hand(const Boat *b) { return !b->ai[0] || !b->ai[1]; }
static int aided(const Boat *b) { return rowed_by_hand(b) || quiet() || K.demo; }      // whose rocks are ringed and whose course is dotted: a person's, and the computer's when it is being watched
static void puddle(int x, int y, int col, int kind) { G.pud[G.pud_i].x = x; G.pud[G.pud_i].y = y; G.pud[G.pud_i].col = (s16)col; G.pud[G.pud_i].kind = (s16)kind; G.pud[G.pud_i].age = 0; G.pud_i = (G.pud_i + 1) % NPUD; }
static int oar_col(int k, int o) { return G.mode == M_RACE && !quiet() ? RCOL[k] : RCOL[o]; }
static void boat_reset(Boat *b, int x, int y) {
    memset(b, 0, sizeof *b); b->x = x * 256; b->y = y * 256; b->a = dir_at(y) * 64; b->P = P_SLOW; b->ph = 20; b->since[0] = b->since[1] = 999; b->full[0] = b->full[1] = 1; b->plan_c = -1; b->cool_rock = -1;
}
// the swing reaches the catch: the drum
static void catch_now(Boat *b, int k) {
    if (G.phase == PH_LIVE && !b->scored && !b->done) b->streak = 0;          // a catch nobody took
    b->ph = 0; b->cyc++; b->pulled[0] = b->pulled[1] = 0; b->scored = 0; b->beat = 12;
    b->P = P_SLOW - (P_SLOW - P_FAST) * k_clamp(b->v, 0, V_TOP) / V_TOP;
    if (b->done) return;
    k_snd(1, k ? 176 : 148, k ? 66 : 54, 170, vol(rowed_by_hand(b) || G.nb == 1 ? 235 : 100), pan_of(k, -1));
}
// where an oar's blade is, as an angle forward of square: it sweeps back through the water and swings forward again
static int oar_angle(const Boat *b, int o) {
    int D = b->full[o] ? DRIVE : DRIVE / 2, end = b->full[o] ? -CATCH_A : CATCH_A / 3, t = b->since[o];
    if (t < D) return CATCH_A + (end - CATCH_A) * t / D;
    int rec = b->P - W_EARLY(b) - D - 2; if (rec < 12) rec = 12;
    t -= D; if (t > rec) t = rec;
    return end + (CATCH_A - end) * (rec * rec - (rec - t) * (rec - t)) / (rec * rec);
}
static void blade_at(const Boat *b, int o, int th, int *wx, int *wy) {
    int lx = 12 + (OAR * k_cos(th) >> 12), ly = OAR * k_sin(th) >> 12, a = b->a >> 6, s = k_sin(a), c = k_cos(a); if (!o) lx = -lx;
    *wx = (b->x >> 8) + ((lx * c + ly * s) >> 12); *wy = (b->y >> 8) + ((ly * c - lx * s) >> 12);
}
// an oar is pulled
static void pull(Boat *b, int k, int o) {
    if (b->since[o] < 5 || b->done) return;                                   // a button that bounces is not a second stroke
    int in = 0, px, py, late = b->ph * 2 < b->P + W_LATE(b);
    if (b->since[o] < TANGLE && !b->full[o]) in = 0;                          // an oar that has just splashed is not ready: hammering is all splashes
    else if (b->ph >= b->P - W_EARLY(b)) { catch_now(b, k); in = 1; }                  // a little early: the catch is taken now
    else if (b->ph <= W_LATE(b) && !b->pulled[o]) { in = 1; if (!b->pulled[!o]) b->ph = 0; }   // a little late: the swing waits for the rower
    b->since[o] = 0; blade_at(b, o, 0, &px, &py);
    if (in) {
        b->pulled[o] = 1; b->drive[o] = DRIVE; b->full[o] = 1; b->strokes++;
        if (!b->scored) { b->scored = 1; b->streak++; if (b->streak > b->longest) b->longest = b->streak;
            if (b->streak % 10 == 0 && rowed_by_hand(b)) { k_snd_after(10, 4, 1175, 1175, 160, 46, 128); k_snd_after(18, 4, 1760, 1760, 260, 46, 128); } }
        int f = NOTE[((b->streak - 1) / 4) & 3][o] * KEY[G.mode] >> 8, soft = G.nb == 2 && !rowed_by_hand(b);
        if (G.mode == M_RACE && k) k_snd(4, f, f, 520, vol(soft ? 70 : 170), pan_of(k, o)); else k_snd(3, f, f * 2, 950, vol(soft ? 60 : 150), pan_of(k, o));
        k_snd(6, 0, 0, 240, vol(soft ? 12 : 30), pan_of(k, o));
        puddle(px, py, oar_col(k, o), 0);
    } else {
        b->drive[o] = DRIVE / 2; b->full[o] = 0; b->splashes++; b->streak = 0; b->v += SPLASH - b->v / 8; b->a += o ? -300 : 300;
        b->word = b->pulled[o] || !late; b->word_t = 40; b->word_o = o;
        k_snd(2, 0, 0, 80, vol(95), pan_of(k, o)); k_snd(1, 96, 44, 130, vol(110), pan_of(k, o));
        puddle(px, py, C_BLUE, 1);
        for (int i = 0; i < 5; i++) { int a = k_vrr(0, 1023); int s = k_vrr(200, 600); k_spark(sx_of(px) * 256, sy_of(py) * 256, k_cos(a) * s >> 12, k_sin(a) * s >> 12, k_vrr(12, 26), C_BLUE, 0); }
    }
}
static void rock_hit(Boat *b, int k, int i) {
    int x = b->x >> 8, y = b->y >> 8, rx = G.rock[i].x, r = G.rock[i].r, m = mid_at(y), s = x > rx ? 1 : x < rx ? -1 : rx > m ? -1 : 1;
    if (hw_at(y) - s * (rx - m) - r < 46) s = -s;                             // no room between the rock and that bank: go round the other side
    int need = r + 30 - s * (x - rx); if (need < 8) need = 8;
    b->v = 0; b->streak = 0; b->hits++; b->cool_rock = i; b->cool_t = 50; b->shove_n = 24; b->shove_d = s * need * 256 / 24; b->y -= 8 * 256; b->a = dir_at(y) * 64;
    k_burst(sx_of(x), sy_of(y) - 26, C_AMBER, 26, 1100); k_boom(sx_of(rx), sy_of(G.rock[i].y), C_AMBER, 150);
    if (!quiet()) { K.shake = 11; k_snd(5, 170, 38, 650, 240, pan_of(k, -1)); } else k_snd(5, 170, 38, 400, 50, 128);
    k_note("boat %d hit rock %d at %d m", k, i, y / 10);
}
static void boat_step(Boat *b, int k, int press) {                // press: bit 0 the left oar, bit 1 the right, pulled this frame
    for (int o = 0; o < 2; o++) if (press >> o & 1) pull(b, k, o);
    if (++b->ph >= b->P) catch_now(b, k);
    if (b->beat > 0) b->beat--;
    if (b->word_t > 0) b->word_t--;
    int power = KICK * (256 + k_clamp(b->streak, 0, SWING) * SWING_GAIN);
    for (int o = 0; o < 2; o++) {
        if (b->drive[o] > 0) { b->drive[o]--; if (b->full[o]) { b->v += power >> 8; b->a += o ? -TURN : TURN; } }
        if (b->since[o] < 999) b->since[o]++;
    }
    b->v -= b->v * DRAG / 4096 + (b->v > 0);
    int x = b->x >> 8, y = b->y >> 8, dir = dir_at(y);
    b->a += (dir * 64 - b->a) / RELAX; b->a = k_clamp(b->a, (dir - 170) * 64, (dir + 170) * 64);
    int a = b->a >> 6;
    b->x += (s32)((s64)b->v * k_sin(a) >> 12); b->y += (s32)((s64)b->v * k_cos(a) >> 12) - cur_at(x, y);
    if (b->shove_n > 0) { b->shove_n--; b->x += b->shove_d; }
    if (b->y < 100 * 256) b->y = 100 * 256;
    x = b->x >> 8; y = b->y >> 8;
    int m = mid_at(y), lim = hw_at(y) - 15;
    if (k_abs(x - m) > lim) {                                     // the bank: it takes half the speed and turns the boat along it
        int s = x > m ? 1 : -1; b->x = (m + s * lim) * 256; x = b->x >> 8;
        if (!b->scrape) { b->v /= 2; b->streak = 0; b->scrapes++; k_note("boat %d scraped the bank at %d m", k, y / 10); k_snd(1, 120, 46, 240, vol(150), pan_of(k, -1));
            for (int i = 0; i < 8; i++) { int vx = k_vrr(100, 500); int vy = k_vrr(-300, 300); k_spark(sx_of(x + s * 10) * 256, (sy_of(y) - 10) * 256, -s * vx, vy, k_vrr(14, 30), C_BONE, 0); } }
        else b->v -= b->v / 24;
        b->scrape = 20; if (s * (b->a - dir * 64) > -12 * 64) b->a = (dir - s * 12) * 64;
    } else if (b->scrape > 0) b->scrape--;
    if (b->cool_t > 0) b->cool_t--;
    for (int i = 0; i < G.nrock; i++) {                           // rocks: the bow, the middle and the stern are tried
        int dy = G.rock[i].y - y; if (dy < -50 || dy > 50 || (i == b->cool_rock && b->cool_t > 0)) continue;
        for (int p = -28; p <= 28; p += 28) { int px = x + (p * k_sin(a) >> 12) - G.rock[i].x, py = y + (p * k_cos(a) >> 12) - G.rock[i].y, rr = G.rock[i].r + 11;
            if (px * px + py * py < rr * rr) { rock_hit(b, k, i); break; } }
    }
    if (K.tick % 3 == 0) { for (int i = WK - 1; i > 0; i--) { b->wx[i] = b->wx[i - 1]; b->wy[i] = b->wy[i - 1]; b->ws[i] = b->ws[i - 1]; }
        b->wx[0] = (s16)(b->x >> 8); b->wy[0] = (s16)(b->y >> 8); b->ws[0] = (s16)(b->v / 8); if (b->wn < WK) b->wn++; }
}

// ---- the computer at the oars
// which way to turn: it looks a little way up the river, tries nine places across it and takes the cheapest, where a
// rock near the straight line to a place, fast water there and a long way across all cost. 1 right, -1 left, 0 neither.
static int ai_steer(Boat *b, int k) {
    int x = b->x >> 8, y = b->y >> 8, look = 240, ty = y + look, m = mid_at(ty), h = hw_at(ty) - 52, best = 0, bx = x, bc = 1 << 30, wr = k_abs(cv(G.side, ty)), fy = y + 620, far = k_abs(cv(G.side, fy));
    const Boat *q = G.nb == 2 ? &G.b[!k] : 0;
    for (int n = -4; n <= 4; n++) {                               // each boat tries its own side first, so neither is favoured when two ways cost the same
        int lane = k ? -n : n, tx = m + h * lane / 4, cost = k_abs(tx - x) * (wr > 64 ? 2 : 3) + cur_at(tx, ty) * (256 + wr * 2) / 256 - (lane == b->lane ? 40 : 0);   // at a weir the slack side is worth crossing for
        cost += k_abs(lane) * 14;                                  // the middle is where the next turn is cheapest
        if (far > 64) cost += cur_at(mid_at(fy) + (hw_at(fy) - 52) * lane / 4, fy) * 2;                    // and worth being on before the weir is reached
        for (int i = 0; i < G.nrock; i++) { int ry = G.rock[i].y, dy = ry - y, r = G.rock[i].r; if (dy < -30 || dy > look + 300) continue;
            int px = dy >= look ? mid_at(ry) + (hw_at(ry) - 52) * lane / 4 : x + (tx - x) * (dy < 0 ? 0 : dy) / look, d = k_abs(G.rock[i].x - px);   // where this way would pass the rock
            if (d < r + 30) cost += 6000 + (r + 30 - d) * 60; else if (d < r + 62) cost += (r + 62 - d) * 16; }
        if (q && k_abs((q->y >> 8) - y) < 110 && k_abs((q->x >> 8) - tx) < 64) cost += 500;   // not through the other boat
        if (cost < bc) { bc = cost; best = lane; bx = tx; }
    }
    b->lane = best;
    int want = k_atan(bx - x, look); if (want > 512) want -= 1024;
    int err = want - (b->a >> 6);
    return err > 17 ? 1 : err < -17 ? -1 : 0;
}
static void ai_plan(Boat *b, int k) {
    int s = ai_steer(b, k), lz = G.lazy, j = lz / 2 + 1; if (j > 8) j = 8;
    int r = k_rr(0, 99); if (r < lz * 2) s = 0;                   // a dull one sometimes rows straight on
    b->plan_pull[0] = s >= 0; b->plan_pull[1] = s <= 0;
    int off = k_rr(-j, j);
    r = k_rr(0, 99); if (r < lz) off = -(W_EARLY(b) + 6);            // and sometimes pulls far too early
    b->plan_off[0] = off; r = k_rr(0, 2); b->plan_off[1] = off + r;
}
static int ai_press(Boat *b, int k) {
    if (G.hammer) return (K.tick % 8 == 0 ? 1 : 0) | (K.tick % 8 == 4 ? 2 : 0);   // a test: the two buttons hammered in turn
    int T = b->ph * 2 >= b->P ? b->cyc + 1 : b->cyc, press = 0;   // the catch it is thinking about: the next one, from half way round
    if (b->plan_c != T) { ai_plan(b, k); b->plan_c = T; b->plan_done[0] = b->plan_done[1] = 0; }
    for (int o = 0; o < 2; o++) { if (!b->ai[o] || !b->plan_pull[o] || b->plan_done[o]) continue;
        int d = b->cyc == T ? b->ph : b->ph - b->P;               // frames after that catch (before it, if less than nothing)
        if (d >= b->plan_off[o]) { press |= 1 << o; b->plan_done[o] = 1; } }
    return press;
}

// ---- the world, one frame of it
static int presses(int k) {                                       // the oars of boat k that a person pulled this frame
    if (K.demo) return 0;
    if (G.mode == M_PAIR) return ((K.hit[0] & B_OAR) ? 1 : 0) | ((K.hit[1] & B_OAR) ? 2 : 0);
    int h = G.mode == M_ALONE ? K.hit[0] | K.hit[1] : K.hit[k];
    return ((h & B_LEFT) ? 1 : 0) | ((h & B_RIGHT) ? 2 : 0);
}
static s32 cam_want(void) {                                       // the camera follows the leader, and gives up some of the river ahead to keep the other in sight
    if (G.nb < 2) return G.b[0].y;
    s32 lead = G.b[0].y > G.b[1].y ? G.b[0].y : G.b[1].y, gap = lead - (G.b[0].y < G.b[1].y ? G.b[0].y : G.b[1].y), off = gap * 3 / 4;
    return lead - (off > 280 * 256 ? 280 * 256 : off);
}
static void mote_new(int i, int sy) { mote[i].y16 = (G.cam_e + G.sy0 - sy) * 16; mote[i].rel = (s16)k_vrr(-236, 236); }
static void cam_view(void) { G.sy0 = quiet() ? 440 : 600; G.ox = quiet() ? (170 - mid_at(G.cam_e + 100)) & ~1 : 0; }
static void cam_snap(void) { G.cam = cam_want(); G.cam_e = (G.cam >> 8) & ~1; cam_view(); for (int i = 0; i < NMOTE; i++) mote_new(i, k_vrr(-20, SH + 20)); }
static void world_frame(int live) {
    for (int k = 0; k < G.nb && live >= 0; k++) { Boat *b = &G.b[k]; int press = 0;      // live: 1 rowed, 0 left to run on, -1 held still for the count in
        if (live) { int hp = presses(k), ap = b->ai[0] || b->ai[1] ? ai_press(b, k) : 0; for (int o = 0; o < 2; o++) press |= (b->ai[o] ? ap : hp) & (1 << o); }
        boat_step(b, k, press); }
    if (G.nb == 2) { Boat *a = &G.b[0], *c = &G.b[1]; int dx = (c->x - a->x) >> 8, dy = (c->y - a->y) >> 8;   // two boats cannot share the water
        if (k_abs(dx) < 36 && k_abs(dy) < 78) { int s = dx >= 0 ? 1 : -1; a->x -= s * 400; c->x += s * 400; if (!G.clash && !quiet()) k_snd(2, 0, 0, 50, 90, 128); G.clash = 30; }
        else if (G.clash > 0) G.clash--; }
    G.cam += (cam_want() - G.cam) / 10;
    int e = (G.cam >> 8) & ~1; if (e != G.cam_e) { k_fx_scroll(0, G.cam_e - e); G.cam_e = e; }
    K.view_y = -((G.cam >> 8) & 1); cam_view();
    for (int i = 0; i < NPUD; i++) if (G.pud[i].age < 200) G.pud[i].age++;
    for (int i = 0; i < NMOTE; i++) { int y = mote[i].y16 >> 4, x = mid_at(y) + mote[i].rel * hw_at(y) / 256, sy;
        mote[i].y16 -= cur_at(x, y) / 16; sy = sy_of(mote[i].y16 >> 4);
        if (sy > SH + 40) mote_new(i, -k_vrr(8, 40)); else if (sy < -60) mote_new(i, SH + 30); }
}

// ---- the title, with the computer rowing behind it
static void title_enter(void) {
    memset(G.b, 0, sizeof G.b); memset(G.pud, 0, sizeof G.pud); for (int i = 0; i < NPUD; i++) G.pud[i].age = 200;
    G.state = ST_TITLE; G.mode = M_ALONE; G.phase = PH_LIVE; G.t = 0; G.lazy = 1; G.hammer = G.again = 0; G.nb = 1; K.msg_t = 0; k_fx_clear();
    course_build(K_ALONE, COUNT(K_ALONE), R_ALONE, COUNT(R_ALONE));
    int y = 350 + k_rr(0, 9) * 1150; boat_reset(&G.b[0], mid_at(y), y); G.b[0].ai[0] = G.b[0].ai[1] = 1; cam_snap(); k_music(&T_TITLE);
}
static void play_enter(int mode) {
    memset(G.b, 0, sizeof G.b); for (int i = 0; i < NPUD; i++) G.pud[i].age = 200;
    G.state = ST_PLAY; G.mode = mode; G.phase = PH_INTRO; G.t = 0; G.time = 0; G.new_best = 0; G.hum[0] = G.hum[1] = 0; G.clash = 0; k_fx_clear();
}
static void start_row(int mode, int who, int two) {               // alone, or the pair in one boat. two: in the pair, a person on each oar from the start
    play_enter(mode); G.nb = 1; G.lazy = 2;
    course_build(K_ALONE, COUNT(K_ALONE), R_ALONE, COUNT(R_ALONE)); boat_reset(&G.b[0], mid_at(START), START);
    if (mode == M_PAIR && !two) G.hum[who] = !K.demo; else G.hum[0] = G.hum[1] = !K.demo;
    for (int o = 0; o < 2; o++) G.b[0].ai[o] = !G.hum[o];
    cam_snap(); k_music(mode == M_PAIR ? &T_PAIR : &T_ALONE);
    if (mode == M_PAIR) k_say("ONE BOAT", "VIOLET THE LEFT OAR. GREEN THE RIGHT. PULL ON THE DRUM.", 232, C_BONE);
    else k_say("UP THE RIVER", "PULL BOTH OARS ON THE DRUM. ONE OAR ALONE TURNS.", 232, C_BONE);
}
static void race_round(void) {
    int y = G.leg * LEG + 80; k_fx_clear();
    for (int k = 0; k < 2; k++) { boat_reset(&G.b[k], mid_at(y) + (k ? 100 : -100), y); G.b[k].ai[0] = G.b[k].ai[1] = !G.hum[k]; }
    G.line = (G.leg + 1) * LEG; G.phase = PH_INTRO; G.t = 0; cam_snap();
    char m[24]; k_num(k_put(m, "LEG "), G.round); k_say(m, "FIRST OVER THE LINE OF LAMPS. THREE LEGS WINS.", 232, C_BONE);
}
static void start_race(int who, int two) {                        // two: a person in each boat from the start
    play_enter(M_RACE); G.nb = 2; G.lazy = 8; G.hum[who] = !K.demo; if (two) G.hum[!who] = !K.demo; G.wins[0] = G.wins[1] = 0; G.round = 1; G.leg = 0;
    course_build(K_RACE, COUNT(K_RACE), R_RACE, COUNT(R_RACE)); race_round(); k_music(&T_RACE);
}
// the count in: three beats of the drum, and the fourth is the first catch. A pull a moment early is kept for it.
static int intro(void) {
    int t = G.t - 40;
    for (int k = 0; k < G.nb; k++) { Boat *b = &G.b[k]; if (t >= 0) { b->ph = t % P_SLOW; if (b->ph == 0) catch_now(b, k); }
        if (b->beat > 0) b->beat--;
        for (int o = 0; o < 2; o++) if (b->since[o] < 999) b->since[o]++;
        if (t >= 3 * P_SLOW - 12) b->early |= presses(k); }
    if (t == 0 || t == P_SLOW || t == 2 * P_SLOW) k_snd(4, 440, 440, 140, 120, 128);
    world_frame(-1);
    if (t < 3 * P_SLOW) return 0;
    G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; k_snd(4, 880, 880, 400, 150, 128);
    for (int k = 0; k < G.nb; k++) for (int o = 0; o < 2; o++) if ((G.b[k].early >> o & 1) && !G.b[k].ai[o]) pull(&G.b[k], k, o);
    return 1;
}
static char *tenths(char *p, int frames) { int t = frames / 6; p = k_num(p, t / 600); *p++ = ':'; if (t / 10 % 60 < 10) *p++ = '0'; p = k_num(p, t / 10 % 60); *p++ = '.'; return k_num(p, t % 10); }
static int end_wait(void) { return G.t > 600 || (G.t > 120 && ((K.hit[0] | K.hit[1]) & (P_ANY | P_START))); }
static void row_frame(void) {
    Boat *b = &G.b[0]; int w = G.mode == M_PAIR; G.t++;
    if (G.phase == PH_INTRO) { intro(); return; }
    if (G.phase == PH_END) { world_frame(0); if (G.again && G.t > 200) { start_row(G.mode, 0, 0); G.lazy = 0; } else if (end_wait()) title_enter(); return; }
    if (w) for (int o = 0; o < 2; o++) if (!K.demo && !G.hum[o] && (K.hit[o] & B_OAR)) { G.hum[o] = 1; b->ai[o] = 0; }   // the second rower takes the computer's oar
    world_frame(1);
    if (G.time % GHOST_EVERY == 0 && G.time / GHOST_EVERY < NGHOST) { GSamp *g = &cur_g[G.time / GHOST_EVERY]; g->x = (s16)(b->x >> 8); g->y = (s16)(b->y >> 8); g->a = (s16)(b->a >> 6); }
    G.time++;
    if (G.time % 600 == 0) k_note("%d m, speed %d, swing %d frames, %d in time (longest %d), %d strokes, %d splashes, %d rocks", (b->y >> 8) / 10, b->v, b->P, b->streak, b->longest, b->strokes, b->splashes, b->hits);
    int home = (b->y >> 8) >= FINISH;
    if (!home && G.time < T_MAX) return;
    G.phase = PH_END; G.t = 0; b->done = 1; G.counted = G.again || (!K.demo && G.hum[0] && G.hum[1]);
    char m[24], s[64], *e;
    k_note("%s after %d frames: %d strokes, %d splashes, longest %d, %d rocks", home ? "home" : "out of time", G.time, b->strokes, b->splashes, b->longest, b->hits);
    if (G.counted && b->longest > SV.streak[w]) { SV.streak[w] = b->longest; if (!home) k_save(); }
    if (!home) { e = k_num(k_put(s, "YOU REACHED "), (b->y >> 8) / 10); k_put(k_num(k_put(e, " OF "), FINISH / 10), " METRES"); k_say("TOO DARK TO ROW", s, 600, C_AMBER);
        static const int down[5] = { 440, 349, 294, 220, 147 }; k_snd_run(down, 5, 12, 1400, 110); return; }
    if (G.counted && (SV.best[w] == 0 || G.time < SV.best[w])) { G.new_best = 1; SV.best[w] = G.time; SV.n[w] = (G.time + GHOST_EVERY - 1) / GHOST_EVERY; memcpy(SV.g[w], cur_g, sizeof cur_g); }
    if (G.counted) k_save();
    tenths(m, G.time); e = k_put(s, G.new_best ? "A NEW BEST. " : G.counted ? "" : "THE COMPUTER HELPED. "); k_put(k_num(k_put(e, "LONGEST RUN "), b->longest), " STROKES IN TIME"); k_say(m, s, 600, G.new_best ? C_GREEN : C_BONE);
    static const int up[7] = { 294, 440, 587, 440, 587, 698, 880 }, flat[4] = { 294, 440, 392, 587 };
    if (G.new_best) k_snd_run(up, 7, 8, 1000, 110); else k_snd_run(flat, 4, 10, 1100, 100);
}
static void race_frame(void) {
    G.t++;
    if (G.phase == PH_INTRO) { intro(); return; }
    if (G.phase == PH_END) { world_frame(0); if (end_wait()) title_enter(); return; }
    if (G.phase == PH_POINT) { world_frame(0); if (G.t >= 130) { G.round++; G.leg = (G.leg + 1) % 5; race_round(); } return; }
    for (int k = 0; k < 2; k++) if (!K.demo && !G.hum[k] && (K.hit[k] & B_OAR)) { G.hum[k] = 1; G.b[k].ai[0] = G.b[k].ai[1] = 0; }   // a second player takes the computer's boat
    if (K.demo) { if (!G.hammer && G.lazy > 15) G.lazy = 3; }
    else { int h = G.hum[0] ? 0 : 1, c = !h; s32 lead = G.b[c].y - G.b[h].y;                                           // the computer's hands: duller when it is well ahead, sharper when it trails
        G.lazy = lead > (140 << 8) ? 13 : lead < -(160 << 8) ? 4 : 8; }
    world_frame(1); G.time++;
    int l = G.b[1].y > G.b[0].y, w = l; Boat *tr = &G.b[!l];
    if (sy_of(tr->y >> 8) > TOW) { tr->y = (G.cam_e + G.sy0 - TOW) * 256; tr->towed = 1; } else tr->towed = 0;     // nobody is left behind: the screen's edge tows the boat that is
    if ((G.b[l].y >> 8) < G.line) return;
    G.wins[w]++; G.b[0].done = G.b[1].done = 1; char m[40], *e;
    e = k_num(k_put(m, "VIOLET "), G.wins[0]); k_num(k_put(e, "   GREEN "), G.wins[1]);
    k_note("leg %d to boat %d by %d m after %d frames: %d to %d. strokes %d/%d splashes %d/%d rocks %d/%d", G.round, w, ((G.b[w].y - G.b[!w].y) >> 8) / 10, G.t, G.wins[0], G.wins[1], G.b[0].strokes, G.b[1].strokes, G.b[0].splashes, G.b[1].splashes, G.b[0].hits, G.b[1].hits);
    if (G.wins[w] >= 3) { G.phase = PH_END; G.t = 0; k_say(w ? "GREEN WINS" : "VIOLET WINS", m, 600, RCOL[w]);
        static const int fan[7] = { 220, 330, 440, 330, 440, 523, 660 }; k_snd_run(fan, 7, 8, 1000, 110); }
    else { G.phase = PH_POINT; G.t = 0; k_say(w ? "GREEN TAKES THE LEG" : "VIOLET TAKES THE LEG", m, 120, RCOL[w]); k_snd(3, 440, 880, 900, 180, 128); }
}
static void g_init(void) { K.grid = 0; K.smear = 0; K.base[0] = 10; K.base[1] = 26; K.base[2] = 30; title_enter(); }
static void g_frame(void) {
    if (G.state == ST_TITLE) {
        G.t++; world_frame(1);
        if (G.t > 3600 || (G.b[0].y >> 8) >= FINISH) title_enter();
        int c = k_menu_frame(&MENU, &G.sel), who = (K.hit[1] & (P_ANY | P_START)) && !(K.hit[0] & (P_ANY | P_START)) ? 1 : 0;
        if (c == 0) start_row(M_ALONE, who, 0); else if (c == 1 || c == 2) start_race(who, c == 2); else if (c == 3 || c == 4) start_row(M_PAIR, who, c == 4);
    } else {
        if (k_held_start()) { title_enter(); return; }
        if (G.mode == M_RACE) race_frame(); else row_frame();
    }
    // the drum is felt in the bank lamps, and the water is heard: louder the faster the boat and the water under it
    int bt = 0, sp = 0; for (int k = 0; k < G.nb; k++) { if (G.b[k].beat > bt && !G.b[k].done) bt = G.b[k].beat; int s = G.b[k].v + cur_at(G.b[k].x >> 8, G.b[k].y >> 8); if (s > sp) sp = s; }
    K.beat = bt * 20;
    k_hum(2, 260 + sp / 2, quiet() ? sp / 50 : sp / 12, 128);
}
// K_ARG: the computer's dial, to measure it. 99 hammers the two buttons in turn. 98 rows the river again and again,
// each run against the best so far as its ghost (in a demo nothing is read from or written to the save file).
static void g_demo(int mode, int arg) {
    if (mode == M_RACE) start_race(0, 0); else start_row(mode == M_PAIR ? M_PAIR : M_ALONE, 0, 0);
    G.hammer = arg == 99; G.again = arg == 98 && mode != M_RACE; G.lazy = G.hammer ? 0 : G.again ? 4 : mode == M_RACE && !arg ? 3 : mode == M_PAIR && !arg ? 2 : arg;   // with no dial given, a demo shows what a player will meet
}
static u32 g_sum(void) {
    u32 h = K.rng ^ (u32)G.cam ^ (u32)(G.time * 13);
    for (int k = 0; k < G.nb; k++) { const Boat *b = &G.b[k]; h = h * 31 + (u32)b->x; h = h * 31 + (u32)b->y; h = h * 31 + (u32)b->v; h = h * 31 + (u32)b->a; h = h * 31 + (u32)(b->ph * 64 + b->streak); }
    return h + (u32)(G.wins[0] * 5 + G.wins[1]);
}

// ---- the picture
// how nearly it is time to pull, 0 to 256: full for as long as a pull would be a full stroke
static int swell(const Boat *b) {
    if (b->done || (G.phase != PH_LIVE && G.phase != PH_INTRO)) return 0;
    if (b->ph <= W_LATE(b)) return b->scored ? 0 : 256;
    int tc = b->P - b->ph - W_EARLY(b); return tc <= 0 ? 256 : tc < 20 ? (20 - tc) * 256 / 20 : 0;
}
static void wpt(int x, int y, int a, int lx, int ly, int *sx, int *sy) {   // a point of a boat on the screen: lx to its right, ly towards its bow
    int s = k_sin(a), c = k_cos(a); *sx = sx_of(x) + ((lx * c + ly * s) >> 12); *sy = sy_of(y) - ((ly * c - lx * s) >> 12);
}
static const signed char HULL[10][2] = { { 0, 42 }, { 8, 20 }, { 11, -3 }, { 8, -28 }, { 4, -39 }, { -4, -39 }, { -8, -28 }, { -11, -3 }, { -8, 20 }, { 0, 42 } };
static void hull_sharp(int x, int y, int a, int col, int br) {
    int px, py, qx, qy; wpt(x, y, a, HULL[0][0], HULL[0][1], &px, &py);
    for (int i = 1; i < 10; i++) { wpt(x, y, a, HULL[i][0], HULL[i][1], &qx, &qy); k_seg(px, py, qx, qy, col, br); px = qx; py = qy; }
}
// the river itself: each row of texels between the banks is filled with a little blue, more where the water runs fast
static void water(void) {
    u8 *pr = k_plane(0), *pg = k_plane(1), *pb = k_plane(2);
    int pl = (G.nb == 2 ? G.b[0].beat : K.beat / 20) * 3, pq = (G.nb == 2 ? G.b[1].beat : K.beat / 20) * 3;
    for (int ty = 1; ty < TH - 1; ty++) {
        int wy = G.cam_e + G.sy0 - (ty * 2 - MARGIN), m = mid_at(wy) + G.ox, h = hw_at(wy), f = cv(G.flow, wy), sd = cv(G.side, wy);
        int x0 = k_clamp((m - h + MARGIN) >> 1, 2, TW - 3), x1 = k_clamp((m + h + MARGIN) >> 1, 2, TW - 3), xm = k_clamp((m + MARGIN) >> 1, x0, x1), row = ty * TW;
        int d = (ty & 1) * 8 + (ty & 2) * 2, vl = (7 * 16 + f * 2 / 5 - sd * 5 / 16 + d) >> 4, vr = (7 * 16 + f * 2 / 5 + sd * 5 / 16 + d) >> 4; if (vl < 4) vl = 4; if (vr < 4) vr = 4;   // d: rows take turns, so the blue deepens without steps
        int sh = k_abs(sd) > 64 ? 0 : (x1 - x0) / 9;               // the slack water under each bank is a shade darker
        memset(pb + row + x0, vl, (size_t)(xm - x0)); memset(pb + row + xm, vr, (size_t)(x1 - xm + 1)); memset(pb + row + x0, vl - 2, (size_t)sh); memset(pb + row + x1 - sh + 1, vr - 2, (size_t)sh);
        memset(pg + row + x0, vl * 3 / 8, (size_t)(xm - x0)); memset(pg + row + xm, vr * 3 / 8, (size_t)(x1 - xm + 1));
        for (int i = 0; i < 2; i++) { int a = row + x0 - i, c = row + x1 + i, el = (22 + pl) >> i, er = (22 + pq) >> i;        // the banks' edges, which beat with the drum
            pr[a] = (u8)(el * 3 / 4); pg[a] = (u8)el; pb[a] = (u8)el; pr[c] = (u8)(er * 3 / 4); pg[c] = (u8)er; pb[c] = (u8)er; }
        if (x0 > 22) { pg[row + x0 - 20] = 7; pb[row + x0 - 20] = 4; } if (x1 < TW - 23) { pg[row + x1 + 20] = 7; pb[row + x1 + 20] = 4; }   // and a towpath along each
    }
}
static void boat_lights(const Boat *b, int k) {
    int x = b->x >> 8, y = b->y >> 8, a = b->a >> 6, sx, sy, px, py, hull = G.mode == M_RACE && !quiet() ? RCOL[k] : C_BONE, sw = swell(b);
    for (int i = 1; i < b->wn; i++) {                             // the wake: two lines that part behind the boat
        int a0 = b->ws[i] * (WK - i) / WK, y0 = sy_of(b->wy[i - 1]), y1 = sy_of(b->wy[i]), s0 = 5 + (i - 1), s1 = 6 + i, x0 = sx_of(b->wx[i - 1]), x1 = sx_of(b->wx[i]); if (a0 < 6 || y1 > SH + 20) continue;
        k_line(x0 - s0, y0, x1 - s1, y1, hull == C_BONE ? C_BLUE : hull, a0); k_line(x0 + s0, y0, x1 + s1, y1, hull == C_BONE ? C_BLUE : hull, a0); }
    wpt(x, y, a, 0, -36, &px, &py); wpt(x, y, a, 0, 38, &sx, &sy); k_rope(px, py, sx, sy, hull, 120);
    wpt(x, y, a, 0, 0, &sx, &sy); k_blob(sx, sy, hull, 220 + b->beat * 36, 5);
    for (int o = 0; o < 2; o++) {
        int th = oar_angle(b, o), wx, wy, col = oar_col(k, o), wet = b->drive[o] > 0 && b->full[o];
        blade_at(b, o, th, &wx, &wy); wx = sx_of(wx); wpt(x, y, a, o ? 11 : -11, 0, &px, &py); k_line(px, py, wx, sy_of(wy), col, 150);
        k_blob(wx, sy_of(wy), col, wet ? 520 : 130 + sw * 3 / 2, wet ? 5 : 2 + sw * 4 / 256);    // the blade: a light that swells at the catch
    }
    if (b->done || G.phase == PH_POINT || G.phase == PH_END) return;
    if (aided(b)) for (int i = 0; i < 6; i++) { wpt(x, y, a, 0, 70 + i * 34, &px, &py); k_cell(px, py, hull, 70 - i * 10); }      // where the bow points
    wpt(x, y, a, 0, 0, &sx, &sy);
    int tc = b->ph <= W_LATE(b) ? 0 : b->P - b->ph;               // the ring that closes on the boat and meets it on the drum
    if (!(b->ph <= W_LATE(b) && b->scored) && tc <= 36) k_ring(sx, sy, RING + tc * 2, hull, 50 + sw * 150 / 256);
}
static void boat_sharp(const Boat *b, int k) {
    int x = b->x >> 8, y = b->y >> 8, a = b->a >> 6, sx, sy, px, py, hull = G.mode == M_RACE && !quiet() ? RCOL[k] : C_BONE, sw = swell(b);
    hull_sharp(x, y, a, hull, 255); wpt(x, y, a, 0, -32, &px, &py); wpt(x, y, a, 0, 34, &sx, &sy); k_core(px, py, sx, sy, hull, 110 + b->beat * 10);
    for (int o = 0; o < 2; o++) {
        int th = oar_angle(b, o), wx, wy, col = oar_col(k, o), wet = b->drive[o] > 0 && b->full[o];
        blade_at(b, o, th, &wx, &wy); wx = sx_of(wx); wpt(x, y, a, o ? 11 : -11, 0, &px, &py); k_core(px, py, wx, sy_of(wy), col, 200);
        if (wet || sw > 200) k_flare(wx, sy_of(wy), col, wet ? 256 : sw); else k_dot(wx, sy_of(wy), col, 200);
        if (b->word_t > 0 && b->word_o == o && aided(b) && !quiet()) { const char *w = b->word ? "EARLY" : "LATE"; wpt(x, y, a, 0, 0, &sx, &sy);
            k_text(0, o ? sx + 84 : sx - 84 - k_text_w(0, w), sy - 12, w, C_AMBER, b->word_t > 12 ? 230 : b->word_t * 19); }
    }
    if (b->done || G.phase == PH_POINT || G.phase == PH_END) return;
    wpt(x, y, a, 0, 0, &sx, &sy);
    if (b->towed) k_text(0, sx - k_text_w(0, "IN TOW") / 2, sy - 92, "IN TOW", C_AMBER, 150 + (int)(K.tick >> 4 & 1) * 60);
    if (b->ph <= W_LATE(b) && !b->scored) k_circle(sx, sy, RING, hull, 230);
    if (aided(b)) for (int i = 0; i < 6; i++) { wpt(x, y, a, 0, 70 + i * 34, &px, &py); k_dot(px, py, hull, 210 - i * 30); }   // where the bow points
}
// the best run at this moment of this one, or 0 if it was home by now
static int ghost_at(GSamp *o) {
    int w = G.mode == M_PAIR, gi = G.time / GHOST_EVERY, f = G.time % GHOST_EVERY;
    if (G.state != ST_PLAY || G.mode == M_RACE || G.phase != PH_LIVE || gi + 1 >= SV.n[w]) return 0;
    const GSamp *g = &SV.g[w][gi]; o->x = (s16)(g->x + (g[1].x - g->x) * f / GHOST_EVERY); o->y = (s16)(g->y + (g[1].y - g->y) * f / GHOST_EVERY); o->a = g->a;
    return 1;
}
#define LAMP_GAP 300
static void g_lights(void) {
    int ce = G.cam_e, top = ce + G.sy0 + 40; GSamp gh; water();
    // the lamps on the banks, each with its light lying across the water
    for (int n = (ce - 200) / LAMP_GAP; n * LAMP_GAP + 150 < top; n++) { if (n < 0) continue; int wy = n * LAMP_GAP + 150, s = (n & 1) ? 1 : -1, x = sx_of(mid_at(wy) + s * (hw_at(wy) + 40)), y = sy_of(wy);
        int p = 170 + K.beat / 2 + (k_sin((int)K.tick * 7 + n * 131) * 24 >> 12); k_blob(x, y, C_BONE, p, 4);
        for (int j = 1; j <= 9; j++) k_cell(x - s * (40 + j * 11), y + (k_sin((int)K.tick * 9 + j * 210 + n * 77) * 3 >> 12), C_BONE, (170 - j * 17) * p >> 8); }
    // the line to cross
    int line = G.mode == M_RACE && !quiet() ? G.line : FINISH, ly = sy_of(line);
    if (ly > -20 && ly < SH + 20) { int m = sx_of(mid_at(line)), h = hw_at(line); k_hrow(m - h, m + h, ly, C_BONE, 90 + K.beat / 4, 200); k_blob(m - h - 16, ly, C_AMBER, 420, 5); k_blob(m + h + 16, ly, C_AMBER, 420, 5); }
    // the current: each mote a streak as long as the water there is fast
    for (int i = 0; i < NMOTE; i++) { int wy = mote[i].y16 >> 4, wx = mid_at(wy) + mote[i].rel * hw_at(wy) / 256, c = cur_at(wx, wy), x = sx_of(wx), y = sy_of(wy); k_line(x, y - 3 - c / 8, x, y, C_BLUE, 34 + c / 3); }
    // puddles: a full stroke's ring widens and fades where it was left; a splash is a blot
    for (int i = 0; i < NPUD; i++) { int age = G.pud[i].age, x = sx_of(G.pud[i].x), y = sy_of(G.pud[i].y); if (y < -60 || y > SH + 60) continue;
        if (G.pud[i].kind) { if (age < 28) k_blob(x, y, C_BLUE, (28 - age) * 5, 3); continue; }
        if (age >= 130) continue;
        int f = 130 - age; k_ring(x, y, 8 + age * 2 / 5, G.pud[i].col, f * f * 250 / 16900); if (age < 24) k_blob(x, y, G.pud[i].col, (24 - age) * 16, 3); }
    for (int i = 0; i < G.nrock; i++) { int x = sx_of(G.rock[i].x), y = sy_of(G.rock[i].y), r = G.rock[i].r; if (y < -40 || y > SH + 40) continue;
        k_blob(x, y, C_AMBER, 70, r / 2 + 1); k_ring(x, y, r, C_AMBER, 230); k_ring(x, y, r - 2, C_AMBER, 120);
        for (int k = 0; k < G.nb; k++) { const Boat *b = &G.b[k]; int dy = G.rock[i].y - (b->y >> 8), a = b->a >> 6; if (dy < 20 || dy > 420 || b->done || !aided(b)) continue;   // a rock the bow points at is ringed in red
            if (k_abs(G.rock[i].x - (b->x >> 8) - dy * k_sin(a) / (k_cos(a) > 1000 ? k_cos(a) : 1000)) < r + 16) k_ring(x, y, r + 8 + (int)(K.tick >> 2 & 3) * 2, C_RED, 230); } }
    if (ghost_at(&gh)) { int px, py, qx, qy; wpt(gh.x, gh.y, gh.a, 0, -36, &px, &py); wpt(gh.x, gh.y, gh.a, 0, 38, &qx, &qy); k_rope(px, py, qx, qy, C_BONE, 56); }      // the best run, rowing beside this one
    for (int k = 0; k < G.nb; k++) boat_lights(&G.b[k], k);
    if (G.state == ST_TITLE) k_menu_lights("PAIR");
    else if (G.phase == PH_INTRO && G.t >= 40) { int t = G.t - 40; char d[2] = { (char)('3' - t / P_SLOW), 0 }; k_glow_text(390, d, C_BONE, 70 + (P_SLOW - t % P_SLOW) * 3); }
}
static void hud_count(const Boat *b, int x, int right, int col) {  // strokes in time in a row, large
    char s[32]; int y = SH - 104; k_num(s, b->streak);
    if (right) { k_text_right(1, x, y, s, col, 255); k_text_right(0, x, y + 50, "IN TIME", col, 170); } else { k_text(1, x, y, s, col, 255); k_text(0, x, y + 50, "IN TIME", col, 170); }
}
static const struct { s16 y; const char *name; } PLACE[] = { { 4900, "THE NARROWS" }, { 6400, "THE POOL" }, { 9650, "THE WEIR" }, { 13100, "THE GATE" }, { FINISH, "HOME" } };
static void g_sharp(void) {
    int ce = G.cam_e, top = ce + G.sy0 + 40; char s[64], *e; GSamp gh;
    // reeds along the banks, to judge speed by
    for (int wy = (ce - 130) / 36 * 36; wy < top; wy += 36) { if (wy < 0) continue; u32 h = (u32)wy * 2654435761u; int y = sy_of(wy), m = sx_of(mid_at(wy)), hw = hw_at(wy), n = 5 + (int)(h >> 20 & 7);
        k_seg(m - hw - 4, y, m - hw - 4 - n, y - 3, C_GREEN, 70); k_seg(m + hw + 4, y, m + hw + 4 + (int)(h >> 24 & 7) + 5, y - 3, C_GREEN, 70); }
    for (int n = (ce - 200) / LAMP_GAP; n * LAMP_GAP + 150 < top; n++) { if (n < 0) continue; int wy = n * LAMP_GAP + 150, sd = (n & 1) ? 1 : -1; k_dot(sx_of(mid_at(wy) + sd * (hw_at(wy) + 40)), sy_of(wy), C_BONE, 256); }
    if (G.state == ST_PLAY && G.mode != M_RACE) {                 // the river's places are named on its left bank, and every hundred metres is marked on its right
        for (int i = 0; i < COUNT(PLACE); i++) { int y = sy_of(PLACE[i].y); if (y > -30 && y < SH + 30) k_text_right(0, mid_at(PLACE[i].y) - hw_at(PLACE[i].y) - 56, y - 13, PLACE[i].name, C_BONE, 170); }
        for (int wy = (ce - 150) / 1000 * 1000; wy < top; wy += 1000) { if (wy <= 0 || wy >= FINISH) continue; k_num(s, wy / 10); k_text(0, mid_at(wy) + hw_at(wy) + 56, sy_of(wy) - 13, s, C_BONE, 90); } }
    for (int i = 0; i < G.nrock; i++) { int x = sx_of(G.rock[i].x), y = sy_of(G.rock[i].y); if (y < -40 || y > SH + 40) continue; k_circle(x, y, G.rock[i].r, C_AMBER, 255); k_circle(x, y, G.rock[i].r - 5, C_AMBER, 110); }
    for (int i = 0; i < NPUD; i++) { int age = G.pud[i].age, y = sy_of(G.pud[i].y); if (G.pud[i].kind || age >= 36 || y < -60 || y > SH + 60) continue; k_circle(sx_of(G.pud[i].x), y, 8 + age * 2 / 5, G.pud[i].col, 230 - age * 6); }
    int ghost = ghost_at(&gh), w = G.mode == M_PAIR;
    if (ghost) hull_sharp(gh.x, gh.y, gh.a, C_BONE, 120);
    for (int k = 0; k < G.nb; k++) boat_sharp(&G.b[k], k);
    if (G.state == ST_TITLE) { k_menu_sharp(&MENU, G.sel);
        if (SV.best[0]) { tenths(k_put(s, "ALONE BEST "), SV.best[0]); k_text_right(0, SW - 30, 22, s, C_BONE, 150); }
        if (SV.best[1]) { tenths(k_put(s, "PAIR BEST "), SV.best[1]); k_text_right(0, SW - 30, 56, s, C_BONE, 150); }
        return; }
    int tp = 22, bot = SH - 50, Lx = 30, Rx = SW - 30;
    // how far up the leg or the river each boat is, on a strip at the right-hand edge
    int y0 = G.mode == M_RACE ? G.line - LEG : 0, y1 = G.mode == M_RACE ? G.line : FINISH, sx = SW - 22;
    k_seg(sx, 170, sx, 530, C_BONE, 70); k_pip(sx, 164, C_AMBER, 1);
    if (ghost) k_pip(sx, 530 - k_clamp((gh.y - y0) * 360 / (y1 - y0), 0, 360), C_BONE, 0);
    for (int k = 0; k < G.nb; k++) k_dot(sx + (G.nb == 2 ? k * 8 - 4 : 0), 530 - k_clamp(((G.b[k].y >> 8) - y0) * 360 / (y1 - y0), 0, 360), G.mode == M_RACE ? RCOL[k] : C_BONE, 256);
    if (G.mode == M_RACE) {
        for (int k = 0; k < 2; k++) { int x = k ? Rx : Lx, d = k ? -1 : 1;
            if (k) k_text_right(0, x, tp, "GREEN", RCOL[k], 230); else k_text(0, x, tp, "VIOLET", RCOL[k], 230);
            for (int i = 0; i < 3; i++) k_pip(x + d * (8 + i * 20), tp + 46, RCOL[k], i < G.wins[k]);
            hud_count(&G.b[k], x, k, RCOL[k]);
            if (!G.hum[k] && !K.demo) { if (k) k_text_right(0, x, bot - 96, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[k], 120); else k_text(0, x, bot - 96, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[k], 120); } }
        e = k_num(k_put(s, "LEG "), G.round); k_text_mid(0, tp, s, C_BONE, 150);
    } else {
        const Boat *b = &G.b[0];
        tenths(s, G.time); k_text(1, Lx, tp - 8, s, G.time > T_MAX - 1800 ? C_AMBER : C_BONE, 240);
        if (SV.best[w]) { tenths(k_put(s, "BEST "), SV.best[w]); k_text_right(0, Rx, tp, s, C_BONE, 160); }
        hud_count(b, Lx, 0, C_BONE);
        e = k_num(k_put(s, "RATE "), 3600 / b->P); k_text_right(0, Rx, bot, s, C_BONE, 150);
        if (ghost) { int d = ((b->y >> 8) - gh.y) / 10; e = k_put(k_num(k_put(s, d >= 0 ? "AHEAD OF YOUR GHOST " : "BEHIND YOUR GHOST "), d >= 0 ? d : -d), " M"); k_text_right(0, Rx, bot - 40, s, d >= 0 ? C_GREEN : C_AMBER, 200); }
        if (w && !K.demo) for (int o = 0; o < 2; o++) if (!G.hum[o]) { if (o) k_text_right(0, Rx, bot - 96, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[o], 120); else k_text(0, Lx, bot - 96, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[o], 120); }
    }
    (void)e;
}
const KitGame kit_game = { "Pair", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, &SV, sizeof SV };
