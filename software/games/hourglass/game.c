// Hourglass: a digging game in which every grain is real. The dune is a grid of cells of sand, water and rock,
// and the rules are the dune's own (sim.c): packed sand over nothing shimmers for a second and a half and comes
// down, loose sand slides to a slope, water runs down whatever tunnel is left for it. Creatures sleep in the sand,
// wake and hunt the diggers. Nothing a digger carries hurts them: dig under one and keep going, and the roof you
// leave buries it; or let water down on it. The same roof buries a digger who stands under it, and a prop
// (any button) holds a roof up for as long as it is left in. Sand runs in at the top all the while, so a stage is
// its own clock: clear the creatures before the pile reaches the neck. Six stages; one digger or two in one dune.
// The rules are whole numbers and the only dice are the kit's, so every machine plays the same dune.
// ONE DIGGER is alone against the six dunes, played twice, the second time quicker. TWO DIGGERS share one dune
// and one score, and each can bring the roof down on the other; the computer digs for whoever has not touched a
// button. The computer's skill is one dial, W.lazy: how many frames it takes to change its mind, and (times 14)
// how long it rests between runs. It is 6 when the computer plays alone, 5 on the title and 16 beside a person,
// so that the person leads. All three are guesses.
//
// The light effects, and where each came from (research notes, "Coded effects for the cabinet"):
//   the dune itself is the falling-sand automaton of classic_effects 26, kept cheap the way the notes say Noita
//     does it (modern_game_effects 5): only stretches with something awake in them are worked, and only cells that
//     changed are drawn again. A grain keeps its own shade, so a fall shows afterwards as broken strata.
//   a roof about to go shimmers and sheds dust for its last two thirds of a second, and when it goes the grains
//     thrown up are sized by how much came down (the picture does not shake) ("chunked automaton with sparks on collapse", and
//     the notes' reading of Celeste and Vlambeer: short, caused by the player, scaled to the event).
//   each digger carries a lamp (the low-resolution light bitmap of classic_effects 25, without the shadows): the
//     sand round it is lit and the deep dune is not, and under water the lamp is short and blue.
#include "world.h"
#include <time.h>

enum { ST_TITLE, ST_PLAY };
enum { M_ONE, M_TWO };
enum { PH_INTRO, PH_LIVE, PH_CLEAR, PH_END };
static struct { int state, mode, phase, t, sel, new_best, pause; } G;
static struct { s32 best[2]; } SV;                               // kept beside the game file: the best alone and the best together
static const int DCOL[2] = { C_VIOLET, C_GREEN };
static const KTune T_TITLE = { 70, { 45, 41, 48, 43 }, { 1, 0, 0, 0 }, 0x0101, 0x1010, 0x0000, 0x0000, { 0, 2, 3, 1, 2, 4, 3, 2 }, 240, 150 };
static const KTune T_ONE = { 96, { 45, 48, 43, 40 }, { 1, 0, 0, 1 }, 0x1111, 0x4924, 0x0101, 0x4444, { 0, 1, 2, 3, 2, 1, 4, 2 }, 170, 150 };
static const KTune T_TWO = { 108, { 43, 46, 41, 45 }, { 1, 0, 0, 1 }, 0x1515, 0xa5a5, 0x1111, 0x4444, { 2, 0, 1, 3, 4, 3, 1, 2 }, 150, 170 };
static const KMenu MENU = { 3, { "1 PLAYER", "1 PLAYER AND COMPUTER", "2 PLAYERS" },
    { "ONE DIGGER. CLEAR THE CREATURES BEFORE THE GLASS FILLS.", "TWO DIGGERS IN ONE DUNE. THE COMPUTER DIGS BESIDE YOU.", "TWO DIGGERS IN ONE DUNE. PLAYER 1 IS VIOLET. PLAYER 2 IS GREEN." },
    "THE STICK DIGS. A BUTTON SETS A PROP, OR KNOCKS ONE OUT.", "DIG UNDER A CREATURE AND GO. THE ROOF YOU LEAVE BURIES IT.", 0 };
static s64 now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (s64)t.tv_sec * 1000000000 + t.tv_nsec; }   // for the tuning notes only

static void stage_enter(int n) {
    pic_shade = 130; world_start(n, G.mode == M_TWO); G.phase = PH_INTRO; G.t = 0;      // the dune is dim under the words, and lit when the digging starts
    char b[24]; k_num(k_put(b, "STAGE "), n + 1); k_say(b, W.si->name, 150, C_BONE);
}
static void title_enter(void) {
    memset(&W, 0, sizeof W); G.state = ST_TITLE; G.phase = PH_LIVE; G.t = G.pause = 0; K.msg_t = 0;
    W.quiet = 1; W.lazy = 5; W.d[0].ai = W.d[1].ai = 1; W.d[0].lives = W.d[1].lives = 9;
    int n = k_rr(0, 4); pic_shade = 120; world_start(n, n & 1); k_music(&T_TITLE);
}
static void start_game(int mode, int who, int stage, int two) {   // two: a person on each digger from the start
    memset(&W, 0, sizeof W); G.state = ST_PLAY; G.mode = mode; G.new_best = 0;
    W.lazy = K.demo ? 6 : 16; pic_shade = 256;                         // the computer beside a person is slower than the computer alone, so the person leads: a guess
    for (int k = 0; k < 2; k++) { W.d[k].human = !K.demo && (mode == M_ONE ? k == 0 : two || k == who); W.d[k].ai = !W.d[k].human; W.d[k].lives = 2; }
    stage_enter(stage); k_music(mode == M_TWO ? &T_TWO : &T_ONE);
}
static void finish(const char *msg, int won) {
    char b[48]; G.phase = PH_END; G.t = 0; pic_shade = 130; pic_all();
    if (!K.demo && W.score > SV.best[G.mode]) { SV.best[G.mode] = W.score; G.new_best = 1; k_save(); }
    k_num(k_put(b, G.new_best ? "A NEW BEST " : "SCORE "), W.score); k_say(msg, b, 600, won ? C_GREEN : C_BONE);
    k_note("%s: score %d, stage %d, t %d", msg, W.score, W.stage + 1, W.t);
    static const int up[7] = { 294, 440, 587, 440, 587, 698, 880 }, down[5] = { 440, 349, 294, 220, 147 };
    if (won || G.new_best) k_snd_run(up, 7, 8, 1000, 110); else k_snd_run(down, 5, 12, 1400, 110);
}
static void play_frame(void) {
    G.t++;
    if (G.phase == PH_INTRO) { world_frame(0); if (G.t == 60 || G.t == 90 || G.t == 120) k_snd(4, 440, 440, 140, 100, 128);
        if (G.t == 132) { pic_shade = 256; pic_all(); }
        if (G.t >= 150) { G.phase = PH_LIVE; G.t = 0; K.msg_t = 0; k_snd(4, 880, 880, 400, 110, 128); } return; }
    if (G.phase == PH_END) { world_frame(0); if (G.t > 600 || (G.t > 120 && ((K.hit[0] | K.hit[1]) & (P_ANY | P_START)))) title_enter(); return; }
    if (G.phase == PH_CLEAR) { world_frame(0); if (G.t >= 230) { if (W.stage + 1 < NSTAGE * NLAP) stage_enter(W.stage + 1); else { W.score += (W.d[0].lives + W.d[1].lives * (G.mode == M_TWO)) * 500; finish("THE GLASS IS YOURS", 1); } } return; }
    if (G.mode == M_TWO) for (int k = 0; k < 2; k++) if (!K.demo && !W.d[k].human && (K.hit[k] & P_ANY)) { W.d[k].human = 1; W.d[k].ai = 0; K.hit[k] = 0; }   // a second player takes the computer's digger
    world_frame(1);
    if (W.t % 600 == 0) k_note("stage %d t %d: %d creatures left, room %d of %d, score %d, lives %d %d", W.stage + 1, W.t, W.left, W.room, W.room0, W.score, W.d[0].lives, W.d[1].lives);
    if (W.left == 0) { char b[48]; int bonus = W.room * 10; W.score += bonus; G.phase = PH_CLEAR; G.t = 0; pic_shade = 130; pic_all();
        k_num(k_put(b, "ROOM LEFT IN THE GLASS  + "), bonus); k_say("THE DUNE IS STILL", b, 220, C_GREEN);
        k_note("stage %d clear at t %d, room %d, score %d", W.stage + 1, W.t, W.room, W.score);
        static const int fan[5] = { 392, 523, 587, 784, 1046 }; k_snd_run(fan, 5, 7, 900, 100); }
    else if (W.full) finish("THE GLASS IS FULL", 0);
    else if (W.out) finish("NO DIGGERS LEFT", 0);
    else if (W.room * 5 < W.room0 && W.t % 45 == 0) k_snd(4, 1046, 1046, 90, 80, 128);            // the pile is near the neck
}
static void g_init(void) { K.grid = 0; K.smear = 0; K.base[0] = 30; K.base[1] = 40; K.base[2] = 70; pic_init(); title_enter(); }
static void g_frame(void) {
    if (G.state == ST_TITLE) {
        G.t++; world_frame(1);
        if ((G.t > 4500 || W.left == 0 || W.full || W.out) && ++G.pause > 150) title_enter();              // a pause, then another dune
        int c = k_menu_frame(&MENU, &G.sel), who = (K.hit[1] & (P_ANY | P_START)) && !(K.hit[0] & (P_ANY | P_START)) ? 1 : 0;
        if (c == 0) start_game(M_ONE, who, 0, 0); else if (c == 1 || c == 2) start_game(M_TWO, who, 0, c == 2);
    } else { if (k_held_start()) { title_enter(); return; } play_frame(); }
}
static void g_demo(int mode, int arg) { start_game(mode == 1 ? M_TWO : M_ONE, 0, k_clamp(arg / 100, 0, NSTAGE * NLAP - 1), 0); if (arg % 100) W.lazy = arg % 100; }   // K_ARG: the stage to start at, times 100, plus how slow the computer is
static u32 g_sum(void) {
    u32 h = sim_sum() ^ K.rng;
    for (int k = 0; k < 2; k++) { const Digger *d = &W.d[k]; h = h * 31 + (u32)(d->x * 256 + d->y); h = h * 31 + (u32)(d->alive + d->bury * 2 + d->breath * 512); }
    for (int i = 0; i < NCRE; i++) { const Crea *c = &W.c[i]; h = h * 31 + (u32)(c->x * 256 + c->y); h = h * 31 + (u32)(c->alive + c->awake * 2 + c->bury * 4); }
    return h + (u32)W.score * 13u + (u32)W.t;
}

// ---- the picture
static int px_of(int x, int m, int acc) { return x * 4 + 2 + m * (acc * 4 >> 8); }
static void g_lights(void) {
    static s64 sum, worst; static int n; s64 t0 = now_ns();
    pic_cells();
    for (int k = 0; k < 2; k++) { const Digger *d = &W.d[k]; if (d->alive) pic_lamp(d->x, d->y, DCOL[k], d->wet, 256); }
    s64 e = now_ns() - t0; sum += e; if (e > worst) worst = e; if (++n == 600) { k_note("drawing the dune and the lamps: %d ns a frame, longest %d", (int)(sum / n), (int)worst); sum = worst = 0; n = 0; }
    for (int j = 0; j < W.si->nneck; j++) { int x = W.si->neck[j] * 4 + 2, near = W.room * 4 < W.room0, a = near ? 90 + (k_sin((int)K.tick * 40) * 80 >> 12) : 60;
        k_line(x - 30, -4, x - 8, 14, C_BONE, 170); k_line(x + 30, -4, x + 8, 14, C_BONE, 170);                 // the neck the sand runs in by
        for (int u = 14; u <= 62; u += 12) { k_cell(x - u, FULL_ROW * 4, C_RED, a); k_cell(x + u, FULL_ROW * 4, C_RED, a); } }   // and how high the pile may come
    for (int i = 0; i < NCRE; i++) { const Crea *c = &W.c[i]; if (!c->alive) continue; int x = px_of(c->x, 0, 0), y = c->y * 4 + 2;
        if (!c->awake) { int p = k_sin((int)K.tick * 6 + i * 200); k_blob(x, y, C_RED, 120 + (p * 50 >> 12), 5); k_ring(x, y, 20, C_RED, 70 + (p * 40 >> 12)); }   // asleep: a slow breath
        else { k_blob(x, y, C_RED, c->inside ? 130 : 190, 5); if (c->drown > 8) k_ring(x, y, 22, C_BLUE, 60 + c->drown * 2); } }
    for (int k = 0; k < 2; k++) { const Digger *d = &W.d[k]; if (!d->alive) continue; int x = px_of(d->x, d->mx, d->acc), y = px_of(d->y, d->my, d->acc);
        k_blob(x, y, d->wet ? C_BLUE : DCOL[k], d->safe && (K.tick & 4) ? 200 : 560, 5); if (d->wet) k_blob(x, y, DCOL[k], 260, 3); }
    if (G.state == ST_TITLE) k_menu_lights("HOURGLASS");
    else if (G.phase == PH_INTRO && G.t >= 60 && G.t < 150) { char dgt[2] = { (char)('3' - (G.t - 60) / 30), 0 }; int f = 30 - (G.t - 60) % 30; k_glow_text(400, dgt, C_BONE, 80 + f * 6); }
}
static void glass(int x, int y, int room, int room0) {           // a small hourglass that fills as the pile nears the neck
    int full = room0 > 0 ? 16 - k_clamp(room * 16 / room0, 0, 16) : 16, col = full >= 13 ? C_RED : C_AMBER;
    for (int j = 0; j <= 16; j++) { int w = 12 - j * 10 / 16;
        k_px(x - w, y + j, 150, 146, 136); k_px(x + w, y + j, 150, 146, 136); k_px(x - w, y + 33 - j, 150, 146, 136); k_px(x + w, y + 33 - j, 150, 146, 136);
        if (j < full) k_seg(x - w + 2, y + 33 - j, x + w - 2, y + 33 - j, col, 230); else if (j > full + 1) k_seg(x - w + 2, y + j - full, x + w - 2, y + j - full, C_AMBER, 90); }
    k_seg(x - 13, y - 1, x + 13, y - 1, C_BONE, 200); k_seg(x - 13, y + 34, x + 13, y + 34, C_BONE, 200);
}
static void g_sharp(void) {
    char b[64], *e;
    for (int j = 0; j < 5; j++) { int x, y; if (pic_glint(&x, &y)) { k_px(x - 2, y, 70, 110, 150); k_px(x - 1, y, 150, 200, 240); k_px(x, y, 190, 230, 255); k_px(x + 1, y, 150, 200, 240); k_px(x + 2, y, 70, 110, 150); } }   // glints on the water
    for (int i = 0; i < NPROP; i++) { const Prop *p = &W.prop[i]; if (!p->on) continue;                              // a prop: a lit beam on two legs that stand on whatever is under them
        k_core(p->x0 * 4, p->y * 4 + 1, p->x1 * 4 + 3, p->y * 4 + 1, C_BONE, 230);
        for (int s = 0; s < 2; s++) { int x = s ? p->x1 - 1 : p->x0 + 1, y = p->y + 1, n = 0; while (n < 16 && !((1 << kind_at(x, y + n)) & (1 << SAND | 1 << ROCK | 1 << PROP))) n++;
            int fx = x * 4 + 2 + (s ? 5 : -5); k_seg(x * 4 + 2, p->y * 4 + 4, fx, (y + n) * 4, C_BONE, 220); k_seg(x * 4 + 3, p->y * 4 + 4, fx + 1, (y + n) * 4, C_BONE, 120); k_dot(x * 4 + 2, p->y * 4 + 3, C_BONE, 200); } }
    for (int i = 0; i < NCRE; i++) { const Crea *c = &W.c[i]; if (!c->alive) continue; int x = c->x * 4 + 2, y = c->y * 4 + 2;
        if (!c->awake) { for (int v = 0; v < 2; v++) { k_seg(x - 9, y + v, x - 3, y + v, C_BONE, 170); k_seg(x + 3, y + v, x + 9, y + v, C_BONE, 170); } continue; }                 // asleep: two shut eyes
        k_dot(x - 5 + c->dx * 2, y - 1 + c->dy * 2, C_BONE, 256); k_dot(x + 5 + c->dx * 2, y - 1 + c->dy * 2, C_BONE, 256);
        k_circle(x, y, 13, C_RED, c->inside ? 110 : 240);
        if (c->bury > 20) k_circle(x, y, 16, C_AMBER, k_clamp(c->bury * 3, 0, 255)); }
    for (int k = 0; k < 2; k++) { const Digger *d = &W.d[k]; if (!d->alive) continue; int x = px_of(d->x, d->mx, d->acc), y = px_of(d->y, d->my, d->acc);
        if (d->safe && (K.tick & 4)) { k_circle(x, y, 15, DCOL[k], 200); continue; }
        k_flare(x, y, DCOL[k], 256); k_dot(x + d->dx * 10, y + d->dy * 10, C_BONE, 230);                                         // its pick, the way it faces
        if (d->bury > 12) k_circle(x, y, 16, C_RED, k_clamp(d->bury * 3, 0, 255));                                               // sand is landing on it
        if (d->breath < BREATH) { int w = 30 * d->breath / BREATH; k_seg(x - 15, y - 20, x - 15 + w, y - 20, C_BLUE, 255); k_seg(x - 15, y - 19, x - 15 + w, y - 19, C_BLUE, 255); } }
    for (int i = 0; i < NPOP; i++) { const Pop *p = &W.pop[i]; if (p->t > 0) k_text(0, k_clamp(p->x - 20, 8, SW - 120), k_clamp(p->y - 20, 60, SH - 40), p->s, p->col, p->t > 30 ? 255 : p->t * 8); }
    if (G.state == ST_TITLE) { k_menu_sharp(&MENU, G.sel);
        e = k_num(k_put(b, "BEST ALONE "), SV.best[0]); k_text(0, 30, 22, b, C_BONE, 130); e = k_num(k_put(b, "BEST TOGETHER "), SV.best[1]); k_text_right(0, SW - 30, 22, b, C_BONE, 130); (void)e; return; }
    int top = 22, row2 = 62, Lx = 30, Rx = SW - 30;                                                                     // all the words are in the sky, clear of the digging
    e = k_num(k_put(b, "SCORE "), W.score); k_text(0, Lx, top, b, C_BONE, 230);
    e = k_num(k_put(b, "BEST "), SV.best[G.mode]); k_text_right(0, Rx, top, b, C_BONE, 150);
    glass(292, 14, W.room, W.room0);
    for (int i = 0; i < W.si->ncre; i++) k_pip(620 + i * 20, top + 12, C_RED, i < W.left);                               // creatures still in the dune
    for (int k = 0; k < 2; k++) { const Digger *d = &W.d[k]; if (k && G.mode == M_ONE) break; int x = k ? Rx : Lx, s = k ? -1 : 1;
        if (k) k_text_right(0, x, row2, "PROPS", DCOL[k], 200); else k_text(0, x, row2, "PROPS", DCOL[k], 200);
        int w = k_text_w(0, "PROPS") + 18; for (int i = 0; i < 4; i++) k_pip(x + s * (w + i * 20), row2 + 13, DCOL[k], i < d->props);
        for (int i = 0; i < d->lives; i++) { k_dot(x + s * (w + 104 + i * 24), row2 + 13, DCOL[k], 256); k_circle(x + s * (w + 104 + i * 24), row2 + 13, 7, DCOL[k], 170); }   // diggers in hand: small lamps
        if (!d->human && !K.demo && G.mode == M_TWO) { if (k) k_text_right(0, x, row2 + 36, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", DCOL[k], 110); else k_text(0, x, row2 + 36, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", DCOL[k], 110); } }
    (void)e;
}
const KitGame kit_game = { "Hourglass", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, &SV, sizeof SV };
