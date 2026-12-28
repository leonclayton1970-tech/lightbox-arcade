// Sounding: a ship on the surface hunts a submarine that nobody can see, her own captain included.
// A ping is a ring of sound that spreads from the ship. Where it meets the seabed the rock lights and slowly fades;
// where it meets the submarine it leaves a mark at the place she was at that moment. That is all anyone gets.
// The ship drops charges (hold the button to let one sink, let go to burst it). The submarine fires straight up.
// A burst close by sinks her; one a little further off stuns her, shows her for half a second and springs a leak
// that puffs for the rest of the round. When her air is gone she must come up and be seen, and it is settled there.
// HUNT is one player as the ship against five computer submarines, RUN is one player as the submarine against five
// computer ships, DUEL is two players who swap sides each round, first to three.
//
// What the blind captain has to go on, all of it on the one screen both players share:
//   the mark of every ping that found her; a puff of bubbles at her true place whenever she starts, stops or
//   turns (so a steady hand is silent, and a wiggle is a way to find yourself at a price); a depth read-out in
//   tens of metres that matches the chart's lines; the beat of her own screw in the speakers on her side of the
//   sea; sparks when she touches rock; the place her own torpedo left from. Her heading is never shown: which way
//   she turned is the one thing the captain knows that the hunter does not, and a read-out would give it away.
//   Tried with the computer on both sides at equal dials (rules only, about 1,000 rounds a setting): the depth
//   read-out leaves the split between ship and submarine where it was (57 to 42 with it, 57 to 42 without), so
//   it is fair to show; the bubbles help the submarine more than the hunter (without them the ship wins 64 to 35).
//
// Light effects, and where each came from:
//   1. The ping is a fan of rays, and each lights the rock at the moment and the place it touches it, into a
//      memory that fades (Scanner Sombre's ray reveal, modern_game_effects.md, sourced; the ring that lights edges
//      as it crosses them is that note's own suggestion). It is the rule: you see only what a ping has touched.
//   2. A ray stops at rock, so a ridge throws a sound shadow and a submarine behind it returns no echo (radial
//      ray march into a polar depth array, classic_effects.md item 25 route c, after Red Blob Games' visibility
//      notes). It makes the shape of the seabed matter: there are places to hide, and the ship must move to see.
//   3. The slow phosphor (K.persist; classic_effects.md items 12 and 29, marked there as general lore): the ring,
//      the torpedo, the lamp's beam and the bubbles all leave an afterglow, which shows which way a thing is going.
//      The rock's own memory is kept by the game and fades over eight seconds, longer than the phosphor can hold.
// The rules are whole numbers: places and speeds are pixels times 256.
#include "kit.h"

#define SURF 136                // the sea's surface, pixels down the screen
#define NCOL (SW / 4)           // the seabed is a height every 4 pixels
#define NRAY 360                // rays in a ping, spread over the half turn below the ship
#define NPING 3
#define PING_V 5                // a ping spreads this many pixels a frame
#define PING_SLOW 190           // frames between pings when a round starts
#define PING_FAST 100           // and when the air is gone
#define SHIP_V 486
#define SHIP_ACC 10
#define SHIP_HALF 30
#define SUB_V 270
#define SUB_VY 230
#define SUB_ACC 40
#define SUB_TOP (SURF + 40)     // she cannot come shallower than this
#define CH_V 860                // a charge sinks this fast
#define CH_MIN (SURF + 44)      // and cannot burst shallower than this
#define KILL 48                 // a burst this near sinks her
#define SHAKE 100               // a burst this near shakes her, shows her and springs a leak
#define TP_V0 200               // a torpedo starts slow
#define TP_ACC 10
#define TP_VMAX 1500
#define TP_SLOW 260             // frames to load the next one when a round starts
#define TP_FAST 150
#define LAMP 120                // how far down the ship's lamp reaches
#define AIR 4200                // frames of air: after that she must come up and be seen
#define OVER 1500               // frames of that before the round is called off
#define FATHOM 12               // pixels to a step of the depth read-out: ten metres. The chart has a line every fifty
#define PERSIST 208             // of 256: how much light stays from one frame to the next
#define ST(a) ((a) * 3 / 16)    // a light that stands still is written this much fainter, and the phosphor adds it up to a
#define NMARK 8
#define NBUB 160
#define NBLIP 4
#define NBLAST 4

enum { ST_TITLE, ST_PLAY };
enum { M_HUNT, M_RUN, M_DUEL };
enum { PH_INTRO, PH_LIVE, PH_POINT, PH_END };
enum { MK_NONE, MK_ECHO, MK_LAUNCH };
enum { RV_ECHO, RV_PUFF, RV_NEAR, RV_ROCK, RV_LAUNCH, RV_LAMP };
typedef struct { s16 on, r, ox, heard, bed; u8 dead[NRAY]; } Ping;
typedef struct { s16 x, y, kind, age; } Mark;
typedef struct { s32 x, y; s16 vy, life, a, col; } Bub;
typedef struct { s16 x, y, ox, t, n; } Blip;
typedef struct { s32 x, y; int t; } Seen;
static struct {
    int state, mode, phase, t, sel, opt, demo_lazy;
    u32 crng; s16 bed[NCOL + 1]; u8 kind[NCOL + 1], lit[NCOL + 1], known[NCOL + 1];
    int ship, me, human[2], ai[2], lazy[2], was[2], wins[2], round, score, new_best, drawn;
    int air, over, pings, drops, shots, nears;
    s32 kx, kv; int k_alive, ping_t, ch_on, ch_wait; s32 ch_x, ch_y;                         // the ship and her charge
    s32 sx, sy, svx, svy; int s_alive, s_dir, puff_due, puff_wait, stun, flash, run, bump_wait, lamp_wait, leak, leak_t;   // the submarine
    int tp_on, tp_age, tp_wait; s32 tp_x, tp_y, tp_v, tp_y0;                                 // and her torpedo
    Ping pg[NPING]; Mark mk[NMARK]; int mk_n; Bub bub[NBUB]; int bub_n; Blip blip[NBLIP]; int blip_n;
    struct { s16 x, y, t; } blast[NBLAST]; int blast_n;
    // what the computer players go on. The ship knows only the places the submarine has shown herself; the
    // submarine knows the same, and what she has done with her own stick since, which she adds up with an error.
    Seen seen[2];
    s32 bx, by, bvx, bvy; int berr_x, berr_y, as_think, as_pad, as_gx, as_gy, as_jink;
    int ak_err, ak_derr, ak_depth, ak_ping;
} G;
static struct { s32 best_hunt, best_run; } SV;                  // kept beside the game file
static int RC[NRAY], RS[NRAY];                                 // each ray's direction
static const int RCOL[2] = { C_VIOLET, C_GREEN };
static const char *RNAME[2] = { "VIOLET", "GREEN" };
static const KTune T_TITLE = { 60, { 38, 41, 36, 33 }, { 1, 0, 0, 1 }, 0x0001, 0x0101, 0x0000, 0x0000, { 0, 2, 3, 2, 1, 2, 3, 4 }, 230, 110 };
static const KTune T_HUNT = { 84, { 45, 45, 41, 43 }, { 1, 1, 0, 0 }, 0x0101, 0x1010, 0x0001, 0x0000, { 0, 2, 1, 3, 2, 4, 3, 1 }, 150, 90 };
static const KTune T_RUN = { 72, { 40, 40, 43, 38 }, { 1, 1, 0, 1 }, 0x0001, 0x0404, 0x0101, 0x0000, { 3, 2, 1, 0, 1, 2, 4, 2 }, 180, 80 };
static const KTune T_DUEL = { 96, { 43, 46, 41, 38 }, { 1, 0, 0, 1 }, 0x0101, 0x2424, 0x0001, 0x4040, { 0, 3, 2, 1, 4, 2, 3, 1 }, 130, 100 };
static const KMenu MENU = { 4, { "1 PLAYER  HUNT", "1 PLAYER  RUN", "1 PLAYER  DUEL VS COMPUTER", "2 PLAYERS  DUEL" },
    { "YOU ARE THE SHIP. FIVE SUBMARINES THAT NOBODY CAN SEE.", "YOU ARE THE SUBMARINE, UNSEEN EVEN BY YOU. FIVE SHIPS.", "SHIP AGAINST SUBMARINE. SWAP SIDES EACH ROUND. FIRST TO THREE.", "PLAYER 1 IS VIOLET. PLAYER 2 IS GREEN. SWAP SIDES EACH ROUND." },
    "SHIP: BUTTON 1 PINGS. HOLD 2 TO SINK A CHARGE, LET GO TO BURST.", "SUBMARINE: STEER BLIND. A TURN SHOWS BUBBLES. ANY BUTTON FIRES UP.", 44 };

static int quiet(void) { return G.state == ST_TITLE; }
static int pan_of(int x) { return k_clamp(x * 256 / SW, 0, 256); }
static void snd(int type, int f, int f2, int ms, int gain, int x) { k_snd(type, f, f2, ms, quiet() ? gain / 3 : gain, pan_of(x)); }
static int bed_at(int x) { return G.bed[k_clamp(x, 0, SW - 1) >> 2]; }
static int ping_need(void) { return G.air <= 0 ? PING_FAST : PING_FAST + (PING_SLOW - PING_FAST) * G.air / AIR; }

// ---- the sea: a bed of rock with two ridges, a trench and a wreck, made from its own dice so HUNT and RUN are
// the same sea every time and can be learned
static u32 crnd(void) { G.crng = G.crng * 1664525u + 1013904223u; return G.crng >> 8; }
static int crr(int a, int b) { return a + (int)(crnd() % (u32)(b - a + 1)); }
static void sea_make(u32 seed) {
    int slot[5] = { 0, 0, 1, 2, 3 }, ph1, ph2;                  // 0 a ridge, 1 the trench, 2 the wreck, 3 open bed
    G.crng = seed; for (int i = 4; i > 0; i--) { int j = crr(0, i), s = slot[i]; slot[i] = slot[j]; slot[j] = s; }
    ph1 = crr(0, 1023); ph2 = crr(0, 1023);
    for (int c = 0; c <= NCOL; c++) { int x = c * 4; G.bed[c] = (s16)(592 + (k_sin(x * 2 + ph1) * 16 >> 12) + (k_sin(x * 5 + ph2) * 7 >> 12) + crr(-2, 2)); G.kind[c] = 0; }
    for (int s = 0; s < 5; s++) {
        int cx = 96 + s * 192 + crr(-36, 36), kind = slot[s];
        if (kind == 0 || kind == 1) { int h = kind ? -crr(75, 100) : crr(110, 180), w = kind ? crr(50, 68) : crr(60, 95);
            for (int c = 0; c <= NCOL; c++) { int d = k_abs(c * 4 - cx); if (d < w) G.bed[c] = (s16)(G.bed[c] - h * (k_cos(d * 512 / w) + 4096) / 8192); } }
        if (kind == 2) for (int c = 0; c <= NCOL; c++) { int u = c * 4 - cx + 48, top; if (u < 0 || u > 96) continue;
            top = 12 + u * 10 / 96; if (u < 12) top = top * u / 12; if (u > 86) top = top * (96 - u) / 10;         // a hull lying a little bow up
            if (u >= 54 && u <= 64) top += 20; if (u == 28) top += 30;                                           // her funnel and one mast
            G.bed[c] = (s16)(G.bed[c] - top); G.kind[c] = 1; }
    }
    for (int c = 0; c <= NCOL; c++) G.bed[c] = (s16)k_clamp(G.bed[c], 400, 706);
    memset(G.known, 0, sizeof G.known);
}

// ---- small things that are only looked at: bubbles, the kill ring of a burst, the echo going home
static void bub(s32 x8, s32 y8, int vy, int life, int a, int col) { Bub *b = &G.bub[G.bub_n++ % NBUB]; b->x = x8; b->y = y8; b->vy = (s16)vy; b->life = (s16)life; b->a = (s16)a; b->col = (s16)col; }
static void bubbles(int x, int y, int n, int spread, int a, int col) {
    for (int i = 0; i < n; i++) { int ox = k_vrr(-spread, spread); int oy = k_vrr(-spread, spread); int vy = k_vrr(90, 200); bub((x + ox) * 256, (y + oy) * 256, vy, k_vrr(40, 80), a, col); }
}
static void mark_add(int x, int y, int kind) { Mark *m = &G.mk[G.mk_n++ % NMARK]; m->x = (s16)x; m->y = (s16)y; m->kind = (s16)kind; m->age = 0; }

// ---- the submarine shows herself: every way she can be seen comes through here
static void sight(void) { G.seen[0] = G.seen[1]; G.seen[1].x = G.sx; G.seen[1].y = G.sy; G.seen[1].t = (int)K.tick; }
static void reveal(int why) {
    int x = G.sx >> 8, y = G.sy >> 8, e = (6 + G.lazy[!G.ship] * 3) * 256 / 100, miss;
    if (why == RV_ECHO) mark_add(x, y, MK_ECHO); else if (why == RV_LAUNCH) mark_add(x, y, MK_LAUNCH);
    else if (why == RV_NEAR) G.flash = 28; else if (why == RV_LAMP) G.flash = 14;
    miss = k_rr(0, 99); if (why != RV_PUFF || miss >= G.lazy[G.ship] * 5) sight();      // a slow hunter misses some of the bubbles
    G.bx = G.sx; G.by = G.sy;                                                            // her captain sees it too, and starts adding up afresh
    G.berr_x = k_rr(-e, e); G.berr_y = k_rr(-e, e); G.as_think = 0; if (why == RV_ECHO || why == RV_NEAR) G.as_jink = 1;
}

// ---- how a round ends
static void finish_solo(void);
static void round_over(int winner) {                               // winner: a player's number, or -1 for nobody
    char b[48], *e; int was_live = G.phase == PH_LIVE;
    if (!was_live) return;
    G.phase = PH_POINT; G.t = 0; G.drawn = winner < 0;
    k_note("round %d over: %s after %d frames (air %d). pings %d, charges %d, near misses %d, torpedoes %d. dials %d %d", G.round,
           winner < 0 ? "nobody" : winner == G.ship ? "the ship wins" : "the submarine wins", AIR - G.air + G.over, G.air, G.pings, G.drops, G.nears, G.shots, G.lazy[G.ship], G.lazy[!G.ship]);
    if (G.state == ST_TITLE) return;
    if (winner < 0) { k_say("NO POINT", G.mode == M_DUEL ? "NOBODY HIT ANYTHING. THE SAME SIDES AGAIN." : "NOBODY HIT ANYTHING", 160, C_BONE); return; }
    if (G.mode == M_DUEL) {
        G.wins[winner]++; e = k_num(k_put(b, "VIOLET "), G.wins[0]); k_num(k_put(e, "   GREEN "), G.wins[1]);
        if (G.wins[winner] >= 3) { G.phase = PH_END; k_say(winner ? "GREEN WINS" : "VIOLET WINS", b, 600, RCOL[winner]);
            static const int fan[7] = { 294, 440, 587, 440, 587, 698, 880 }; k_snd_run(fan, 7, 8, 1000, 110); }
        else { k_say(winner == G.ship ? "SUBMARINE SUNK" : "SHIP SUNK", b, 160, RCOL[winner]); k_snd(3, 587, 1174, 900, 120, 128); }
    } else if (winner == G.me) {
        int gain = 100 + (G.air > 0 ? G.air / 30 : 0); G.score += gain; k_put(k_num(b, gain), " POINTS");
        k_say(G.mode == M_HUNT ? "SUBMARINE SUNK" : "SHIP SUNK", b, 160, RCOL[G.me]); k_snd(3, 587, 1174, 900, 120, 128);
    } else k_say(G.mode == M_HUNT ? "YOUR SHIP IS SUNK" : "YOU ARE SUNK", "NO POINTS", 160, C_RED);
}
static void sub_dies(void) {
    int x = G.sx >> 8, y = G.sy >> 8, c = RCOL[!G.ship]; G.s_alive = 0; G.tp_wait = 9999;
    k_burst(x, y, c, 60, 1500); k_burst(x, y, C_BONE, 20, 700); k_boom(x, y, C_RED, 200); bubbles(x, y, 40, 22, 130, C_BONE);
    snd(5, 150, 30, 1100, 300, x); snd(3, 98, 147, 1600, 160, x); if (!quiet()) K.shake = 16;
    round_over(G.ship);
}
static void ship_dies(void) {
    int x = G.kx >> 8, c = RCOL[G.ship]; G.k_alive = 0;
    for (int i = 0; i < 50; i++) { int a = k_vrr(560, 976); int s = k_vrr(500, 1900); k_spark(x * 256, (SURF - 4) * 256, k_cos(a) * s >> 12, k_sin(a) * s >> 12, k_vrr(30, 75), i & 3 ? c : C_BONE, 36); }
    k_boom(x, SURF, C_RED, 230); k_burst(x, SURF - 8, C_AMBER, 30, 1200);
    snd(5, 220, 36, 1000, 300, x); snd(6, 200, 2400, 600, 130, x); if (!quiet()) K.shake = 16;
    round_over(!G.ship);
}

// ---- pings
static void ping_send(void) {
    Ping *p = &G.pg[0]; for (int i = 0; i < NPING; i++) { if (!G.pg[i].on) { p = &G.pg[i]; break; } if (G.pg[i].r > p->r) p = &G.pg[i]; }
    memset(p, 0, sizeof *p); p->on = 1; p->ox = (s16)(G.kx >> 8); G.ping_t = 0; G.pings++; K.beat = 256;
    snd(4, 1480, 1040, 1100, 150, p->ox);                           // the ping: a clear falling note
}
static void pings_frame(void) {
    for (int k = 0; k < NPING; k++) { Ping *p = &G.pg[k]; int alive = 0, oy = SURF + 4; if (!p->on) continue;
        p->r = (s16)(p->r + PING_V);
        if (!p->heard && G.s_alive) {                               // has the ring reached her, and was there rock in the way?
            int dx = (G.sx >> 8) - p->ox, dy = (G.sy >> 8) - oy, d = k_sqrt((s64)dx * dx + (s64)dy * dy);
            if (d <= p->r) { int i = k_clamp(k_atan(dy, dx) * NRAY / 512, 0, NRAY - 1); p->heard = 1;
                if (!p->dead[i] && G.phase != PH_INTRO) {
                    int n = d / PING_V, gain = k_clamp(40 + 230 * (900 - d) / 900, 40, 270); Blip *b = &G.blip[G.blip_n++ % NBLIP];
                    reveal(RV_ECHO); b->x = (s16)(G.sx >> 8); b->y = (s16)(G.sy >> 8); b->ox = p->ox; b->t = 0; b->n = (s16)(n < 1 ? 1 : n);
                    k_snd_after(n, 4, 2100, 1900, 260, quiet() ? gain / 3 : gain, pan_of(G.sx >> 8));   // the echo comes home later and fainter the further she is
                } } }
        for (int i = 0; i < NRAY; i++) { if (p->dead[i]) continue;
            int x = p->ox + (RC[i] * p->r >> 12), y = oy + (RS[i] * p->r >> 12);
            if ((unsigned)x >= SW) { p->dead[i] = 1; continue; }
            if (y >= G.bed[x >> 2]) { int c = x >> 2; p->dead[i] = 1;                              // the ray ends on rock, and the rock is seen
                for (int j = c > 0 ? c - 1 : c; j <= c + 1 && j < NCOL; j++) { G.lit[j] = 255; G.known[j] = 1; }
                if (!p->bed) { p->bed = 1; snd(4, 430, 380, 700, 34, x); } }                      // the bottom answers
            else alive++; }
        if (!alive || p->r > 1300) p->on = 0; }
}

// ---- the charge
static void burst(void) {
    int x = G.ch_x >> 8, y = G.ch_y >> 8, dx = (G.sx >> 8) - x, dy = (G.sy >> 8) - y, d = k_sqrt((s64)dx * dx + (s64)dy * dy);
    G.ch_on = 0; G.ch_wait = 50; G.as_think = 0;
    G.blast[G.blast_n % NBLAST].x = (s16)x; G.blast[G.blast_n % NBLAST].y = (s16)y; G.blast[G.blast_n++ % NBLAST].t = 24;
    k_boom(x, y, C_AMBER, 150); bubbles(x, y, 14, 16, 90, C_BONE);
    snd(1, 110, 26, 560, 260, x); snd(5, 80, 30, 380, 70, x);        // a dull thump
    if (G.tp_on && k_abs((G.tp_x >> 8) - x) < KILL && k_abs((G.tp_y >> 8) - y) < KILL) { G.tp_on = 0; k_burst(G.tp_x >> 8, G.tp_y >> 8, RCOL[!G.ship], 16, 900); }   // a burst stops a torpedo
    if (!G.s_alive || G.phase != PH_LIVE) return;
    if (d < KILL) { k_note("charge at %d,%d kills at %d", x, y, d); sub_dies(); }
    else if (d < SHAKE) {                                           // near: she is thrown, stunned and seen for a moment
        G.nears++; G.leak++; G.leak_t = 0; reveal(RV_NEAR); G.stun = 34; G.svx += dx * 520 / d; G.svy += dy * 400 / d;
        snd(3, 196, 293, 500, 60 + (SHAKE - d) * 2, G.sx >> 8); if (!quiet()) K.shake = 5;
    }
}

// ---- the ship: the stick moves her, one button pings, another lets a charge sink for as long as it is held
static void ship_frame(int pad) {
    int hit = pad & ~G.was[G.ship], want = ((pad & P_RIGHT) != 0) - ((pad & P_LEFT) != 0), drop = P_COL2 | P_COL3;
    if (G.ch_wait > 0) G.ch_wait--;
    if (G.k_alive) {
        if (want) G.kv = k_clamp(G.kv + want * SHIP_ACC, -SHIP_V, SHIP_V); else G.kv -= k_abs(G.kv) < 24 ? G.kv : G.kv / 24;
        G.kx += G.kv; if (G.kx < 44 * 256) { G.kx = 44 * 256; G.kv = 0; } if (G.kx > (SW - 44) * 256) { G.kx = (SW - 44) * 256; G.kv = 0; }
        if (G.phase == PH_LIVE) G.ping_t++;
        if ((hit & P_COL1) && G.phase == PH_LIVE) { if (G.ping_t >= ping_need()) ping_send(); else snd(2, 0, 0, 20, 30, G.kx >> 8); }
        if ((hit & drop) && !G.ch_on && !G.ch_wait && G.phase == PH_LIVE) { G.ch_on = 1; G.ch_x = G.kx; G.ch_y = (SURF + 6) * 256; G.drops++; G.as_think = 0;
            snd(2, 0, 0, 60, 70, G.kx >> 8); for (int i = 0; i < 6; i++) { int vx = k_vrr(-260, 260); k_spark(G.ch_x, SURF * 256, vx, k_vrr(-500, -200), 22, C_BLUE, 30); } }
    }
    if (G.ch_on) { int y; G.ch_y += CH_V; y = G.ch_y >> 8;
        if ((K.tick & 7) == 0) bub(G.ch_x, G.ch_y - 6 * 256, 120, 50, 60, C_AMBER);
        if ((!(pad & drop) && y >= CH_MIN) || y >= bed_at(G.ch_x >> 8) - 3) burst(); }
}

// ---- the submarine: the stick moves her, any button fires a torpedo straight up
static void sub_frame(int pad) {
    int hit = pad & ~G.was[!G.ship], dx = ((pad & P_RIGHT) != 0) - ((pad & P_LEFT) != 0), dy = ((pad & P_DOWN) != 0) - ((pad & P_UP) != 0), dir = dx * 3 + dy;
    int x = G.sx >> 8, y = G.sy >> 8, col = RCOL[!G.ship];
    if (G.tp_wait > 0) G.tp_wait--;
    if (G.bump_wait > 0) G.bump_wait--;
    if (!G.s_alive) return;
    if (dir != G.s_dir) { G.s_dir = dir; G.puff_due = 1; }
    if (G.puff_wait > 0) G.puff_wait--;
    else if (G.puff_due && G.phase == PH_LIVE) { G.puff_due = 0; G.puff_wait = 24;                // starting, stopping or turning lets out bubbles
        if (!(G.opt & 2)) { bubbles(x, y - 4, 5, 5, 90, C_BONE); reveal(RV_PUFF); } }
    // where her captain believes she is: the stick's own sum, a little wrong
    G.bvx += k_clamp(dx * SUB_V - G.bvx, -SUB_ACC, SUB_ACC); G.bvy += k_clamp(dy * SUB_VY - G.bvy, -SUB_ACC, SUB_ACC);
    G.bx = k_clamp(G.bx + G.bvx * (256 + G.berr_x) / 256, 14 * 256, (SW - 14) * 256); G.by = k_clamp(G.by + G.bvy * (256 + G.berr_y) / 256, SUB_TOP * 256, 700 * 256);
    if (!(G.opt & 1)) { int lo = (SURF + (y - SURF) / FATHOM * FATHOM) * 256; G.by = k_clamp(G.by, lo, lo + FATHOM * 256 - 1); }   // the depth read-out puts her right, to its own step
    if (G.flash > 0 || G.air <= 0) { G.bx = G.sx; G.by = G.sy; }
    if (G.stun > 0) { G.stun--; dx = dy = 0; }
    G.svx += k_clamp(dx * SUB_V - G.svx, -SUB_ACC, SUB_ACC); G.svy += k_clamp(dy * SUB_VY - G.svy, -SUB_ACC, SUB_ACC);
    s32 nx = k_clamp(G.sx + G.svx, 14 * 256, (SW - 14) * 256), ny = G.sy + G.svy; if (ny < SUB_TOP * 256) ny = SUB_TOP * 256;
    int px = nx >> 8, py = ny >> 8;
    if (py + 7 >= bed_at(px) || py + 4 >= bed_at(px - 12) || py + 4 >= bed_at(px + 12)) {         // rock: a thud, sparks, and she is seen
        if (!G.bump_wait) { G.bump_wait = 40; snd(1, 140, 50, 160, 200, x); snd(2, 0, 0, 50, 80, x); reveal(RV_ROCK);
            for (int i = 0; i < 12; i++) { int a = k_vrr(560, 976); int s = k_vrr(300, 900); k_spark(G.sx, G.sy + 7 * 256, k_cos(a) * s >> 12, k_sin(a) * s >> 12, k_vrr(14, 30), i & 1 ? C_AMBER : col, 0); } }
        G.svx = -G.svx / 2; G.svy = -G.svy / 2 - 100; G.stun = 14;
        if (y + 7 >= bed_at(x)) G.sy -= 512;                         // never left inside the rock
    } else { G.sx = nx; G.sy = ny; }
    if (G.air <= 0 && G.sy > (SURF + 190) * 256) G.sy -= 400;        // out of air: she comes up whether she likes it or not
    if ((hit & P_ANY) && !G.tp_on && !G.tp_wait && G.phase == PH_LIVE) {
        G.tp_on = 1; G.tp_age = 0; G.tp_x = G.sx; G.tp_y = G.sy - 8 * 256; G.tp_y0 = G.sy; G.tp_v = TP_V0; G.shots++;
        G.tp_wait = G.air <= 0 ? TP_FAST : TP_FAST + (TP_SLOW - TP_FAST) * G.air / AIR; reveal(RV_LAUNCH); G.as_think = 0; snd(6, 300, 1200, 420, 110, x);
    }
    if (G.leak && G.phase == PH_LIVE && ++G.leak_t >= 200 / (G.leak > 4 ? 4 : G.leak)) { G.leak_t = 0; bubbles(G.sx >> 8, (G.sy >> 8) - 4, 6, 4, 100, C_BONE); reveal(RV_PUFF); }   // a shaken hull leaks: a puff every so often for the rest of the round
    G.run += k_abs(G.svx) + k_abs(G.svy); if (G.run >= 44 * 256) { G.run = 0; snd(1, 92, 58, 80, 44, x); }   // the beat of her screw, from her side of the sea
}
static void torpedo_frame(void) {
    if (!G.tp_on) return;
    G.tp_age++; if (G.tp_v < TP_VMAX) G.tp_v += TP_ACC; G.tp_y -= G.tp_v;
    if (G.tp_age & 1) bub(G.tp_x + k_vrr(-500, 500), G.tp_y + 10 * 256, 40, 110, 80, C_BONE);         // her wake points back to where it came from
    if ((G.tp_y >> 8) <= SURF + 2) { int x = G.tp_x >> 8; G.tp_on = 0;
        if (G.k_alive && G.phase == PH_LIVE && k_abs(G.tp_x - G.kx) < SHIP_HALF * 256) { k_note("torpedo from depth %d hits, %d off centre", (G.tp_y0 >> 8) - SURF, (G.tp_x - G.kx) / 256); ship_dies(); }
        else { k_note("torpedo from depth %d misses by %d", (G.tp_y0 >> 8) - SURF, (G.tp_x - G.kx) / 256);
            for (int i = 0; i < 14; i++) { int vx = k_vrr(-300, 300); k_spark(G.tp_x, SURF * 256, vx, k_vrr(-900, -300), 26, C_BLUE, 34); } snd(6, 400, 2000, 260, 70, x); } }
}

// ---- the computer as the ship. It goes on the marks alone: the last place she showed, and the one before for a line.
static void sub_guess(int ahead, int *px, int *py) {
    const Seen *a = &G.seen[0], *b = &G.seen[1]; int dt = b->t - a->t, vx = 0, vy = 0, T = (int)K.tick - b->t + ahead, y;
    if (a->t > 0 && dt >= 12 && dt < 400) { vx = k_clamp((b->x - a->x) / dt, -SUB_V, SUB_V); vy = k_clamp((b->y - a->y) / dt, -SUB_VY, SUB_VY); }
    if (T > 150) T = 150;                                           // she will have turned by then: no sense following the old line further
    y = (b->y + vy * T) >> 8;
    if (!(G.opt & 1)) y = SURF + ((G.sy >> 8) - SURF) / FATHOM * FATHOM + FATHOM / 2 + (vy * ahead >> 8);   // the depth read-out is on the screen for anyone to read
    *px = k_clamp((b->x + vx * T) >> 8, 20, SW - 20); *py = k_clamp(y, SUB_TOP, 700);
}
static int torp_left(void) { int v = G.tp_v, y = G.tp_y - (SURF + 2) * 256, t = 0; while (y > 0 && t < 400) { if (v < TP_VMAX) v += TP_ACC; y -= v; t++; } return t; }   // frames until the torpedo is up
static int ai_ship(void) {
    int L = G.lazy[G.ship], pad = 0, kx = G.kx >> 8, gx, gy, age = (int)K.tick - G.seen[1].t, dodge = 0, sink, tx, dx, coast;
    sub_guess(0, &gx, &gy); sink = (gy - SURF) * 256 / CH_V; sub_guess(sink, &gx, &gy);
    tx = gx + G.ak_err;
    if (age > 500) tx = SW / 2 + (k_sin((int)K.tick * 2) * 340 >> 12);                    // nothing to go on: sweep the sea
    if (G.tp_on && G.tp_age > 6 + L * 3 / 2) {                                               // a torpedo is rising: will she be over it when it gets here?
        int t = torp_left(), tpx = G.tp_x >> 8, there = kx + (G.kv * t >> 8), lo = kx < there ? kx : there, hi = kx < there ? there : kx;
        if (tpx > lo - 50 && tpx < hi + 50) { int away = kx >= tpx ? 1 : -1;               // then stop short of it, or run on past it, whichever is nearer done
            if (k_abs(tpx - kx) < 40 && k_abs(G.kv) > 150) away = G.kv > 0 ? 1 : -1;
            if (kx > SW - 100 && tpx < kx - 34) away = 1; else if (kx > SW - 100) away = -1; if (kx < 100 && tpx > kx + 34) away = -1; else if (kx < 100) away = 1;
            tx = kx + away * 300; dodge = 1; } }
    dx = tx - kx; coast = k_abs(G.kv) * 24 / 256;
    if (dx > 5 && !(G.kv > 0 && coast >= dx)) pad |= P_RIGHT; else if (dx < -5 && !(G.kv < 0 && coast >= -dx)) pad |= P_LEFT;
    if (G.opt & 4) return dodge ? pad : (k_sin((int)K.tick * 3) > 0 ? P_RIGHT : P_LEFT);   // a test: a ship that only runs
    if (G.ping_t >= ping_need()) { if (++G.ak_ping > L * 3) { pad |= P_B1; G.ak_ping = 0; } }
    if (G.ch_on) { if ((G.ch_y >> 8) < G.ak_depth) pad |= P_B2; }                         // hold it down to the depth it was meant for
    else if (!G.ch_wait && !dodge && age < 300 && k_abs(dx) < 12 + age / 12 && !(G.was[G.ship] & P_B2)) {
        pad |= P_B2; G.ak_depth = gy + G.ak_derr; G.ak_err = k_rr(-4 - L * 3, 4 + L * 3); G.ak_derr = k_rr(-4 - L * 2, 4 + L * 2); }
    return pad;
}

// ---- the computer as the submarine. It steers by where it believes it is (G.bx, G.by), never by where it is, and
// knows only the rock that a ping has lit.
static int torp_time(int rise) { int v = TP_V0, y = 0, t = 0; while (y < rise * 256 && t < 400) { if (v < TP_VMAX) v += TP_ACC; y += v; t++; } return t; }
static int ai_sub(void) {
    int L = G.lazy[!G.ship], bx = G.bx >> 8, by = G.by >> 8, kx = G.kx >> 8, fd = 132 + L * 5, pad = G.as_pad, fire = 0, gx, gy, lim = SURF + 250;
    int T = torp_time(by - SURF), aim = k_clamp(kx + (G.kv * T >> 8), 44, SW - 44);
    if (!G.tp_on && !G.tp_wait && k_abs(bx - aim) < 16 && by - SURF < fd + 50 && !(G.was[!G.ship] & P_B1)) fire = P_B1;   // she believes the ship will be overhead when it gets there
    if ((pad & P_RIGHT) && bx >= G.as_gx) pad &= ~P_RIGHT; if ((pad & P_LEFT) && bx <= G.as_gx) pad &= ~P_LEFT;
    if ((pad & P_DOWN) && by >= G.as_gy) pad &= ~P_DOWN; if ((pad & P_UP) && by <= G.as_gy) pad &= ~P_UP;
    G.as_pad = pad;
    if (--G.as_think > 0) return pad | fire;
    G.as_think = 10 + L * 2;
    if (G.ch_on && k_abs((G.ch_x >> 8) - bx) < 150 && (G.ch_y >> 8) < by + 60) {          // a charge is sinking near: get out from under it
        gx = bx + (bx >= (G.ch_x >> 8) ? 220 : -220); if (gx > SW - 30) gx = bx - 220; if (gx < 30) gx = bx + 220; gy = by; }
    else if (G.tp_wait < 70) { int T2 = torp_time(fd); gx = k_clamp(kx + (G.kv * T2 >> 8), 44, SW - 44); gy = SURF + fd; G.as_jink = 0; }   // a torpedo is ready: get under where the ship is going
    else if (G.as_jink) { int side = k_rr(0, 1); int deep = k_rr(-90, 90); G.as_jink = 0; G.as_think = 70; gx = k_clamp(bx + (side ? 170 : -170), 40, SW - 40); gy = k_clamp(by + deep, SURF + 150, 700); }   // found: turn off the line
    else { gx = kx < SW / 2 ? kx + 320 : kx - 320; gy = SURF + 290; }                    // loading: go deep and stand off
    for (int c = (bx - 28) >> 2; c <= (bx + 28) >> 2; c++) if (c >= 0 && c < NCOL && G.known[c] && G.bed[c] - 26 < lim) lim = G.bed[c] - 26;
    { int all = 1; for (int c = (bx - 28) >> 2; c <= (bx + 28) >> 2; c++) if (c < 0 || c >= NCOL || !G.known[c]) all = 0;
      if (all) { lim = 9999; for (int c = (bx - 28) >> 2; c <= (bx + 28) >> 2; c++) if (G.bed[c] - 26 < lim) lim = G.bed[c] - 26; } }   // she goes deep only over rock she has seen
    if (gy > lim) gy = lim;
    pad = 0; if (gx > bx + 6) pad |= P_RIGHT; else if (gx < bx - 6) pad |= P_LEFT; if (gy > by + 6) pad |= P_DOWN; else if (gy < by - 6) pad |= P_UP;
    G.as_pad = pad; G.as_gx = gx; G.as_gy = gy; return pad | fire;
}

// ---- one frame of the sea
static void world(int live) {
    int pk = 0, ps = 0;
    if (live) { pk = G.ai[G.ship] ? ai_ship() : K.pad[G.ship]; ps = G.ai[!G.ship] ? ai_sub() : K.pad[!G.ship]; }
    ship_frame(pk); sub_frame(ps);
    for (int k = 0; k < 2; k++) G.was[k] = live ? (k == G.ship ? pk : ps) : G.ai[k] ? 0 : K.pad[k];   // a button held through the count is not a press
    torpedo_frame(); pings_frame();
    if (G.lamp_wait > 0) G.lamp_wait--;
    else if (G.k_alive && G.s_alive && G.phase == PH_LIVE) {         // the lamp: its beam swings under the ship and shows her if she is shallow and it crosses her
        int dx = (G.sx - G.kx) >> 8, dy = (G.sy >> 8) - (SURF + 6), beam = 256 + (k_sin((int)K.tick * 5) * 160 >> 12);
        if (dy < LAMP && k_abs(dx) < LAMP && dx * dx + dy * dy < LAMP * LAMP && k_abs(k_atan(dy, dx) - beam) < 12) { G.lamp_wait = 50; reveal(RV_LAMP); snd(3, 1318, 1976, 200, 50, G.sx >> 8); } }
    if (G.flash > 0 && --G.flash == 0 && G.s_alive) { sight(); sight(); }   // as she goes dark again: the last anyone saw, and no line to follow from it
    for (int i = 0; i < NMARK; i++) { Mark *m = &G.mk[i]; if (m->kind && ++m->age >= (m->kind == MK_ECHO ? 330 : 150)) m->kind = MK_NONE; }
    if (K.tick & 1) for (int c = 0; c < NCOL; c++) if (G.lit[c]) G.lit[c]--;
    for (int i = 0; i < NBUB; i++) { Bub *b = &G.bub[i]; if (b->life <= 0) continue; b->life--; b->y -= b->vy; b->x += k_sin((int)K.tick * 20 + i * 97) >> 6; if (b->y < (SURF + 3) * 256) b->life = 0; }
    for (int i = 0; i < NBLIP; i++) if (G.blip[i].n && ++G.blip[i].t >= G.blip[i].n) G.blip[i].n = 0;
    for (int i = 0; i < NBLAST; i++) if (G.blast[i].t > 0) G.blast[i].t--;
    if (live && G.phase == PH_LIVE) {
        if (G.air > 0) { G.air--;
            if (G.air == 0) { if (!quiet()) k_say("OUT OF AIR", "THE SUBMARINE MUST COME UP", 120, C_AMBER); snd(4, 660, 330, 500, 120, SW / 2); k_note("out of air"); }
            else if (G.air == 900 || G.air == 600 || G.air == 300) { snd(4, 1046, 1046, 100, 80, SW / 2); k_snd_after(8, 4, 1046, 1046, 100, quiet() ? 26 : 80, 128); } }
        else { G.flash = 2; if (K.tick % 20 == 0) sight(); if (++G.over >= OVER) round_over(-1); }
    }
}

// ---- rounds, modes, the title
static void dial(void) {                                            // how slow the computer's hands and eyes are: 0 sharp, 16 dull. All of these are guesses.
    static const int step[2][5] = { { 14, 11, 9, 7, 5 }, { 16, 13, 10, 8, 6 } };   // the five submarines of HUNT, the five ships of RUN
    if (G.state == ST_TITLE || K.demo) { G.lazy[0] = G.lazy[1] = G.demo_lazy; return; }
    if (G.mode == M_DUEL) for (int k = 0; k < 2; k++) { int d = G.wins[k] - G.wins[!k]; G.lazy[k] = d > 0 ? 12 : d < 0 ? 5 : 8; }   // slower when it is ahead
    else { G.lazy[G.me] = 8; G.lazy[!G.me] = step[G.mode == M_RUN][k_clamp(G.round - 1, 0, 4)]; }                                                   // each of the five is sharper than the last
}
static void round_start(void) {
    int sx, sy, off; char b[24], s[64], *e;
    k_fx_clear(); memset(G.pg, 0, sizeof G.pg); memset(G.mk, 0, sizeof G.mk); memset(G.bub, 0, sizeof G.bub); memset(G.blip, 0, sizeof G.blip); memset(G.blast, 0, sizeof G.blast); memset(G.lit, 0, sizeof G.lit);
    G.phase = PH_INTRO; G.t = 0; G.air = AIR; G.over = 0; G.pings = G.drops = G.shots = G.nears = 0; G.drawn = 0;
    sx = k_rr(180, SW - 180); sy = k_rr(SURF + 215, SURF + 285); off = k_rr(330, 420);     // she starts in the middle water, the ship well to one side
    if (sy + 30 > bed_at(sx)) sy = bed_at(sx) - 30;
    G.sx = sx * 256; G.sy = sy * 256; G.svx = G.svy = 0; G.s_alive = 1; G.s_dir = 0; G.puff_due = G.puff_wait = G.stun = G.flash = G.run = G.bump_wait = G.lamp_wait = G.leak = G.leak_t = 0;
    G.tp_on = 0; G.tp_wait = 120; G.kx = k_clamp(sx < SW / 2 ? sx + off : sx - off, 60, SW - 60) * 256; G.kv = 0; G.k_alive = 1; G.ch_on = G.ch_wait = 0;
    for (int k = 0; k < 2; k++) { G.ai[k] = K.demo || G.state == ST_TITLE || !G.human[k]; G.was[k] = 0; }
    dial(); G.ping_t = ping_need() - 60;
    G.seen[0].t = 0; G.seen[1].t = 0; sight(); G.bx = G.sx; G.by = G.sy; G.bvx = G.bvy = 0; G.berr_x = G.berr_y = 0; G.as_think = G.as_pad = G.as_jink = 0; G.as_gx = sx; G.as_gy = sy; G.ak_err = G.ak_derr = G.ak_ping = 0; G.ak_depth = 0;
    if (G.state == ST_TITLE) return;
    if (G.mode == M_DUEL) { k_num(k_put(b, "ROUND "), G.round); e = k_put(s, RNAME[G.ship]); e = k_put(e, " IS THE SHIP. "); e = k_put(e, RNAME[!G.ship]); k_put(e, " IS THE SUBMARINE."); }
    else { k_num(k_put(k_num(k_put(b, G.mode == M_HUNT ? "SUBMARINE " : "SHIP "), G.round), " OF "), 5); k_put(s, G.mode == M_HUNT ? "SHE IS THERE NOW. AT GO SHE GOES DARK. PING TO FIND HER." : "THAT IS YOU. AT GO YOU GO DARK. STEER BY MEMORY."); }
    k_say(b, s, 170, C_BONE);
}
static void title_enter(void) {
    G.state = ST_TITLE; G.human[0] = G.human[1] = 0; G.round = 0; K.msg_t = 0;
    G.ship = (int)(k_rnd() & 1); sea_make(k_rnd() | 1); round_start(); k_music(&T_TITLE);
}
static void start_mode(int mode, int who, int two) {              // two: a person on each side from the start
    G.state = ST_PLAY; G.mode = mode; G.me = who; G.human[0] = G.human[1] = 0; if (!K.demo) { G.human[who] = 1; if (two) G.human[!who] = 1; }
    G.wins[0] = G.wins[1] = 0; G.round = 1; G.score = 0; G.new_best = 0;
    sea_make(mode == M_DUEL ? k_rnd() | 1 : 20261221u + (u32)mode * 7u);
    G.ship = mode == M_HUNT ? who : mode == M_RUN ? !who : 0;       // in a duel violet hunts first
    round_start(); k_music(mode == M_HUNT ? &T_HUNT : mode == M_RUN ? &T_RUN : &T_DUEL);
}
static void finish_solo(void) {
    char b[40]; s32 *best = G.mode == M_HUNT ? &SV.best_hunt : &SV.best_run;
    G.phase = PH_END; G.t = 0;
    if (!K.demo && G.score > *best) { G.new_best = 1; *best = G.score; k_save(); }
    k_num(k_put(b, G.new_best ? "A NEW BEST " : "SCORE "), G.score); k_say(G.mode == M_HUNT ? "FIVE SUBMARINES" : "FIVE SHIPS", b, 600, C_BONE);
    static const int up[7] = { 294, 440, 587, 440, 587, 698, 880 }, down[5] = { 440, 349, 294, 220, 147 };
    if (G.new_best) k_snd_run(up, 7, 8, 1000, 110); else k_snd_run(down, 5, 12, 1400, 110);
    k_note("series over: score %d", G.score);
}
static void play_frame(void) {
    int title = G.state == ST_TITLE, intro = title ? 70 : 170;
    G.t++;
    if (G.phase == PH_INTRO) { world(0);
        if (!title && (G.t == intro - 90 || G.t == intro - 60 || G.t == intro - 30)) k_snd(4, 440, 440, 140, 100, 128);
        if (G.t >= intro) { G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; G.seen[1].t = (int)K.tick; mark_add(G.sx >> 8, G.sy >> 8, MK_ECHO); if (!title) k_snd(4, 880, 880, 400, 110, 128); }
        return; }
    if (G.phase == PH_END) { world(0); if (G.t > 600 || (G.t > 120 && ((K.hit[0] | K.hit[1]) & (P_ANY | P_START)))) title_enter(); return; }
    if (G.phase == PH_POINT) { world(0); if (G.t < 170) return;
        if (title) { G.ship ^= 1; round_start(); }
        else if (G.mode == M_DUEL) { if (!G.drawn) { G.round++; G.ship ^= 1; } round_start(); }
        else if (G.round >= 5) finish_solo(); else { G.round++; round_start(); }
        return; }
    if (!title && G.mode == M_DUEL) for (int k = 0; k < 2; k++) if (!K.demo && !G.human[k] && (K.hit[k] & P_ANY)) { G.human[k] = 1; G.ai[k] = 0; G.was[k] = K.pad[k]; }   // a second player takes the computer's side
    dial(); world(1);
}
static void g_init(void) {
    K.grid = 60; K.grid_x = 0; K.grid_y = 16; K.smear = 0; K.persist = PERSIST; K.base[0] = 14; K.base[1] = 74; K.base[2] = 124; K.beat = 96;
    for (int i = 0; i < NRAY; i++) { int a = (i * 512 + 256) / NRAY; RC[i] = k_cos(a); RS[i] = k_sin(a); }
    G.demo_lazy = 6; title_enter();
}
static void g_frame(void) {
    if (G.state == ST_TITLE) {
        play_frame();
        int c = k_menu_frame(&MENU, &G.sel); int who = (K.hit[1] & (P_ANY | P_START)) && !(K.hit[0] & (P_ANY | P_START)) ? 1 : 0;
        if (c >= 0 && c < 4) start_mode(c < 3 ? c : M_DUEL, who, c == 3);
    } else { if (k_held_start()) { title_enter(); return; } play_frame(); }
    if (K.beat > 96) K.beat -= 2;                                   // the chart's lines, lit by each ping, settle again
    // a deep drone that rises as the air runs down, and the torpedo's whine, higher the faster it runs
    k_hum(0, 55 + (AIR - G.air) * 18 / AIR, quiet() ? 22 : 64, 128); k_hum(1, 110 + (AIR - G.air) * 36 / AIR, quiet() ? 6 : 18, 128);
    k_hum(3, G.tp_on ? 230 + G.tp_v * 2 / 5 : 230, G.tp_on ? (quiet() ? 22 : 80) : 0, pan_of(G.tp_x >> 8));
}
// K_MODE 0 HUNT, 1 RUN, 2 DUEL, 3 the title. K_ARG: the dial plus one (so 1 is the sharpest), and in the hundreds
// a test: 1 no depth read-out, 2 no bubbles, 4 a ship that only runs, 8 show the submarine
static void g_demo(int mode, int arg) { G.opt = arg / 100; if (arg % 100) G.demo_lazy = arg % 100 - 1; if (mode >= 0 && mode < 3) start_mode(mode, 0, 0); else title_enter(); }
static u32 g_sum(void) {
    u32 h = K.rng ^ (u32)G.kx ^ (u32)(G.air * 7919);
    h = h * 31 + (u32)G.kv; h = h * 31 + (u32)G.sx; h = h * 31 + (u32)G.sy; h = h * 31 + (u32)G.svx; h = h * 31 + (u32)G.svy; h = h * 31 + (u32)G.bx; h = h * 31 + (u32)G.by;
    h = h * 31 + (u32)G.tp_y; h = h * 31 + (u32)G.ch_y; h = h * 31 + (u32)(G.phase * 4 + G.ship * 2 + G.tp_on); h = h * 31 + (u32)G.ping_t;
    return h + (u32)G.score * 13u + (u32)(G.wins[0] * 5 + G.wins[1]) + (u32)G.round * 101u;
}

// ---- the picture
static int wave(int x) { return (k_sin(x * 3 + (int)K.tick * 5) * 4 >> 12) + (k_sin(x * 7 - (int)K.tick * 3) * 2 >> 12); }
static void halo(int x, int y, int col, int a) { for (int c = 0; c < 3; c++) k_plane_wide((x + MARGIN) >> 1, (y + MARGIN) >> 1, c, k_col8(col, c) * a >> 8); }   // wide glow only: the phosphor does not keep it
// outlines as lists of points: 127 lifts the pen, 126 ends. The submarine is the same from both ends, so her mark says nothing of her heading.
static const signed char BOAT[] = { -30, -8, 30, -8, 22, 2, -22, 2, -30, -8, 127, -8, -8, -8, -17, 6, -17, 6, -8, 127, 0, -17, 0, -26, 126 };
static const signed char HULL[] = { -18, 0, -10, -5, 10, -5, 18, 0, 10, 5, -10, 5, -18, 0, 127, -3, -5, -3, -10, 3, -10, 3, -5, 126 };
static void shape(const signed char *p, int x, int y, int col, int a, int half, int hot) {
    int pen = 0, lx = 0, ly = 0;
    for (; *p != 126; p++) { if (*p == 127) { pen = 0; continue; }
        int px = x + p[0] / (half ? 2 : 1), py = y + p[1] / (half ? 2 : 1); p++;
        if (pen) { if (hot) k_core(lx, ly, px, py, col, a); else k_seg(lx, ly, px, py, col, a); }
        lx = px; ly = py; pen = 1; }
}
static int sub_shown(void) { return G.s_alive && (G.phase == PH_INTRO || G.flash > 0 || (G.opt & 8)); }
static void g_lights(void) {
    int kx = G.kx >> 8, kc = RCOL[G.ship], sc = RCOL[!G.ship];
    // the surface: a line of light that rolls, and a little of it reaching down into the water
    for (int x = 2; x < SW; x += 4) k_cell(x, SURF + wave(x), C_BLUE, ST(170));
    for (int j = 1; j <= 3; j++) k_hrow(0, SW - 1, SURF + 4 + j * 12, C_BLUE, ST(40 - j * 10), 1400);
    // the seabed, as far as a ping has shown it, fading as the news gets old
    for (int c = 0; c < NCOL; c++) { int l = G.lit[c], x = c * 4 + 2, y = G.bed[c], y2 = G.bed[c + 1], col = G.kind[c] ? C_AMBER : C_BONE, a; if (!l) continue;
        a = ST(24 + l * 190 / 255); if (G.state == ST_TITLE) a = a * 2 / 5;                        // fainter behind the title's words
        k_cell(x, y, col, a); k_cell(x, y + 6, col, a / 3);
        if (G.lit[c + 1]) { for (int yy = y + 4; yy < y2 - 1; yy += 4) k_cell(x + 2, yy, col, a); for (int yy = y - 4; yy > y2 + 1; yy -= 4) k_cell(x + 2, yy, col, a); }
        if (l >= 252) { k_cell(x, y, C_BONE, 150); halo(x, y, col, 200); } }                        // the moment a ray touches it
    // the pings: each ray that has not yet met rock, dragging a little where the bed is near
    for (int k = 0; k < NPING; k++) { const Ping *p = &G.pg[k]; if (!p->on) continue;
        int a = k_clamp(250 - p->r / 5, 60, 250), step = p->r < 90 ? 4 : p->r < 240 ? 2 : 1;
        for (int i = 0; i < NRAY; i += step) { if (p->dead[i]) continue;
            int r = p->r, x = p->ox + (RC[i] * r >> 12), y = SURF + 4 + (RS[i] * r >> 12), gap;
            if ((unsigned)x >= SW) continue;
            gap = G.bed[x >> 2] - y; if (gap < 44) { r -= (44 - gap) / 4; x = p->ox + (RC[i] * r >> 12); y = SURF + 4 + (RS[i] * r >> 12); }
            k_cell(x, y, kc, a); } }
    for (int i = 0; i < NBLIP; i++) { const Blip *b = &G.blip[i]; if (!b->n) continue; k_cell(b->x + (b->ox - b->x) * b->t / b->n, b->y + (SURF + 4 - b->y) * b->t / b->n, sc, 150); }   // an echo on its way home
    // the ship, her lamp, her charge
    if (G.k_alive) { int y = SURF + wave(kx), beam = 256 + (k_sin((int)K.tick * 5) * 160 >> 12);
        k_blob(kx, y - 6, kc, ST(420), 4); halo(kx, y - 6, kc, 500); k_hrow(kx - 24, kx + 24, y - 3, kc, ST(120), 600);
        k_line(kx, y + 6, kx + (k_cos(beam) * LAMP >> 12), SURF + 6 + (k_sin(beam) * LAMP >> 12), C_BONE, 34); }
    if (G.ch_on) { k_blob(G.ch_x >> 8, G.ch_y >> 8, C_AMBER, 150, 2); halo(G.ch_x >> 8, G.ch_y >> 8, C_AMBER, 300); }
    for (int i = 0; i < NBLAST; i++) if (G.blast[i].t > 0) k_ring(G.blast[i].x, G.blast[i].y, KILL, C_RED, G.blast[i].t * 8);
    // what has been seen of the submarine, and the submarine herself for the moments she shows
    for (int i = 0; i < NMARK; i++) { const Mark *m = &G.mk[i]; int life = m->kind == MK_ECHO ? 330 : 150, f = (life - m->age) * 256 / life; if (!m->kind) continue;
        if (m->kind == MK_ECHO) { k_hrow(m->x - 14, m->x + 14, m->y, sc, ST(f * 150 >> 8) + (m->age < 10 ? 120 : 0), 900); if (m->age < 10) halo(m->x, m->y, sc, 500); }
        else k_ring(m->x, m->y, 10 + m->age / 8, sc, f * 40 >> 8); }
    if (sub_shown()) { int x = G.sx >> 8, y = G.sy >> 8; k_hrow(x - 14, x + 14, y, sc, ST(300), 1400); k_blob(x, y, sc, ST(300), 3); }
    if (!G.s_alive) { k_hrow((G.sx >> 8) - 14, (G.sx >> 8) + 14, G.sy >> 8, C_RED, ST(120), 700); }
    if (G.tp_on) { k_blob(G.tp_x >> 8, G.tp_y >> 8, sc, 260, 2); halo(G.tp_x >> 8, G.tp_y >> 8, sc, 400); }
    for (int i = 0; i < NBUB; i++) { const Bub *b = &G.bub[i]; if (b->life > 0) k_emit(b->x >> 8, b->y >> 8, b->col, b->life > 30 ? b->a : b->a * b->life / 30); }
    if (G.state == ST_TITLE) k_glow_text(150, "SOUNDING", C_BONE, ST(250));
    else if (G.phase == PH_INTRO && G.t >= 80 && G.t < 170) { char d[2] = { (char)('3' - (G.t - 80) / 30), 0 }; int f = 30 - (G.t - 80) % 30; k_glow_text(440, d, C_BONE, ST(80 + f * 6)); }
}
static void bar(int x, int y, int w, int f, int col) {             // a gauge: f of 256 full
    int on = w * k_clamp(f, 0, 256) / 256;
    for (int j = 0; j < 6; j++) { if (on > 0) k_seg(x, y + j, x + on, y + j, col, 210); if (on < w && (j == 0 || j == 5)) k_seg(x + on, y + j, x + w, y + j, col, 60); }
    k_seg(x + w, y, x + w, y + 5, col, 60);
}
static void g_sharp(void) {
    int kx = G.kx >> 8, kc = RCOL[G.ship], sc = RCOL[!G.ship], top = 14; char b[64], *e;
    if (G.k_alive) { int y = SURF + wave(kx); shape(BOAT, kx, y, kc, 255, 0, 1); k_dot(kx, y - 26, C_BONE, 200); }
    if (G.ch_on) { int x = G.ch_x >> 8, y = G.ch_y >> 8; k_dot(x, y, C_AMBER, 256); k_circle(x, y, KILL, C_AMBER, 60 + (y >= CH_MIN ? 50 : 0)); }   // the ring is what a burst here would sink
    for (int i = 0; i < NBLAST; i++) if (G.blast[i].t > 0) k_circle(G.blast[i].x, G.blast[i].y, KILL, C_RED, G.blast[i].t * 10);
    for (int i = 0; i < NMARK; i++) { const Mark *m = &G.mk[i]; int life = m->kind == MK_ECHO ? 330 : 150, f = (life - m->age) * 255 / life; if (!m->kind) continue;
        if (m->kind == MK_ECHO) shape(HULL, m->x, m->y, sc, 40 + (f * 200 >> 8), 0, m->age < 14); else { k_seg(m->x - 6, m->y, m->x + 6, m->y, sc, f); k_seg(m->x, m->y - 6, m->x, m->y + 6, sc, f); } }
    if (sub_shown()) { int x = G.sx >> 8, y = G.sy >> 8; shape(HULL, x, y, sc, 255, 0, 1); k_dot(x, y, sc, 256);
        if (G.phase == PH_INTRO) k_circle(x, y, 26 + (G.t & 31) / 2, sc, 200 - (G.t & 31) * 5); }
    if (!G.s_alive) shape(HULL, G.sx >> 8, G.sy >> 8, C_RED, 150, 0, 0);
    if (G.tp_on) { int x = G.tp_x >> 8, y = G.tp_y >> 8; k_core(x, y, x, y + 16, sc, 255); k_flare(x, y, sc, 200); }
    for (int i = 0; i < NBUB; i++) { const Bub *u = &G.bub[i]; int a; if (u->life <= 0) continue; a = (u->life > 30 ? u->a : u->a * u->life / 30); k_px(u->x >> 8, u->y >> 8, k_col8(u->col, 0) * a >> 8, k_col8(u->col, 1) * a >> 8, k_col8(u->col, 2) * a >> 8); }
    if (G.state == ST_TITLE) { k_menu_sharp(&MENU, G.sel);
        k_num(k_put(b, "HUNT BEST "), SV.best_hunt); k_text(0, 30, top, b, C_BONE, 130); k_num(k_put(b, "RUN BEST "), SV.best_run); k_text_right(0, SW - 30, top, b, C_BONE, 130); return; }
    for (int i = 1; i <= 7; i++) { k_num(b, i * 50); k_text(0, 6, SURF + i * 60 - 14, b, C_BLUE, 70); k_text_right(0, SW - 6, SURF + i * 60 - 14, b, C_BLUE, 70); }   // the chart's depths
    // each side of the screen says what that player is this round, in their colour, with what they need to read
    for (int k = 0; k < 2; k++) { int ship = k == G.ship, x = k ? SW - 30 : 30, d = k ? -1 : 1, w, ix;
        e = k_put(b, RNAME[k]); k_put(e, ship ? ": SHIP" : ": SUBMARINE"); w = k_text_w(0, b); ix = x + d * (w + 44);
        if (k) k_text_right(0, x, top, b, RCOL[k], 230); else k_text(0, x, top, b, RCOL[k], 230);
        shape(ship ? BOAT : HULL, ix, top + (ship ? 24 : 16), RCOL[k], 255, 0, 0);
        if (G.mode == M_DUEL) for (int i = 0; i < 3; i++) k_pip(x + d * (8 + i * 20), top + 46, RCOL[k], i < G.wins[k]);
        else { if (k == G.me) k_num(k_put(b, "SCORE "), G.score); else k_put(b, "COMPUTER"); if (k) k_text_right(0, x, top + 30, b, RCOL[k], 170); else k_text(0, x, top + 30, b, RCOL[k], 170); }
        if (ship) { int need = ping_need(), bx; w = k_text_w(0, "PING"); bx = k ? x - w - 12 - 70 : x + w + 12;
            if (k) k_text_right(0, x, top + 60, "PING", RCOL[k], G.ping_t >= need ? 255 : 120); else k_text(0, x, top + 60, "PING", RCOL[k], G.ping_t >= need ? 255 : 120);
            bar(bx, top + 71, 70, G.ping_t * 256 / need, RCOL[k]); k_pip(k ? bx - 18 : bx + 88, top + 74, C_AMBER, !G.ch_on && !G.ch_wait); }
        else { int depth = ((G.sy >> 8) - SURF) / FATHOM * 10;                                     // it reads in tens of metres, to match the chart's lines
            if (G.opt & 1) k_put(b, "DEPTH"); else k_num(k_put(b, "DEPTH "), depth); w = k_text_w(0, b);
            if (k) k_text_right(0, x, top + 60, b, RCOL[k], 230); else k_text(0, x, top + 60, b, RCOL[k], 230);
            k_pip(x + d * (w + 18), top + 74, RCOL[k], !G.tp_on && !G.tp_wait); }
        if (G.mode == M_DUEL && !G.human[k] && !K.demo) { if (k) k_text_right(0, x, SH - 50, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[k], 110); else k_text(0, x, SH - 50, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", RCOL[k], 110); } }
    if (G.mode == M_DUEL) k_num(k_put(b, "ROUND "), G.round); else k_num(k_put(k_num(k_put(b, G.mode == M_HUNT ? "SUBMARINE " : "SHIP "), G.round), " OF "), 5);
    k_text_mid(0, top, b, C_BONE, 150);
    if (G.mode != M_DUEL) { k_num(k_put(b, "BEST "), G.mode == M_HUNT ? SV.best_hunt : SV.best_run); k_text_mid(0, top + 60, b, C_BONE, 110); }
    if (G.air > 0) { int low = G.air < 900; k_text(0, SW / 2 - 100 - k_text_w(0, "AIR") - 10, top + 30, "AIR", low ? C_AMBER : C_BONE, 170); bar(SW / 2 - 100, top + 41, 200, G.air * 256 / AIR, low ? C_AMBER : C_BONE); }
    else if ((K.tick >> 4) & 1) k_text_mid(0, top + 30, "OUT OF AIR", C_AMBER, 230);
}
const KitGame kit_game = { "Sounding", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, &SV, sizeof SV };
