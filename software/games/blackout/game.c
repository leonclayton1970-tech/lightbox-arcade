// Blackout: they are the only light in the room, and every one you put out makes the rest faster and the room
// darker, until the last is a spark crossing the dark at a run.
//   The marchers do not move on a clock. They move when the band's guitar is struck (song.c), so a slow heavy riff
//   is a slow heavy march, and as their numbers fall the band plays harder and faster and so do they. They fire on
//   the snare. Your gun, held down, fires on the band's eighth notes.
//   Kills in quick succession build a chain (it multiplies the score) and fill the meter; a full meter and a top
//   button is the solo: the lead guitar takes off and for a bar and a half your ship is a column of lightning.
//   Every fourth wave is a headliner, a thing of two hundred lamps with its heart in the middle.
// One or two players, side by side. Whole numbers only; places are pixels times 256.
// The effects, and where each idea came from:
//   the floor net that a blast pushes and the drum kicks (the warping grid of twin-stick shooters, in the kit);
//   a marcher is a matrix of lamps and flies apart into those same lamps, which fall and feed the fire;
//   the fire along the floor is the old demo fire (each cell the mean of those under it, less a little);
//   light that lingers (the kit's slow phosphor) so everything fast leaves its path behind;
//   lightning as a broken line redrawn every other frame; stage lamps that sweep only when the band earns them.
#include "bo.h"
Game G; Save SV;
const int PCOL[2] = { C_VIOLET, C_GREEN };
const char *const PWNAME[5] = { "", "TWIN", "PIERCE", "ARC", "SHIELD" };
static const int RING[8] = { 294, 311, 349, 392, 440, 466, 523, 587 };     // the song's own mode: each kill in a chain rings the next note up
static const int WORTH[5] = { 0, 10, 20, 40, 30 };
// the waves: 1 a grunt, 2 a bomber (it aims), 3 an elite (two hits), 4 a diver (it leaves the ranks)
static const char *const WAVES[9][ROWS] = {
    { "..........", "2222222222", "2222222222", "1111111111", "1111111111", "1111111111" },
    { "4..3333..4", "22.2222.22", "2222222222", "1111111111", "11.1111.11", ".........." },
    { "....33....", "...3223...", "..422224..", ".42211224.", "4221111224", ".11111111." },
    { "3333..3333", "2222..2222", "2222..2222", "1111441111", "1111..1111", "1111..1111" },
    { "3.3.3.3.3.", ".2.2.2.2.2", "2.2.2.2.2.", ".4.4.4.4.4", "1.1.1.1.1.", ".1.1.1.1.1" },
    { "3333333333", "3222222223", "3244444423", "3211111123", "3211111123", ".11111111." },
    { "....44....", "...4334...", "..433334..", ".22222222.", "1111111111", "1.1.11.1.1" },
    { "4444444444", "3.3.33.3.3", "2222222222", ".22222222.", "1111111111", "1111111111" },
    { "3.3.3.3.3.", "3.3.3.3.3.", "2.2.2.2.2.", "2.2.2.2.2.", "1.4.1.4.1.", "1.4.1.4.1." } };
// the headliners: # a lamp, A armour (three hits), G a gun, C the heart
static const char *const BOSSMAP[2][BSH] = {
    { "..A..........A..", ".AA#........#AA.", ".A###.####.###A.", "A####G####G####A", "A######CC######A", ".####G#CC#G####.", "..###.####.###..", "...#...##...#..." },
    { "....AAAAAAAA....", "..AA########AA..", ".A###G####G###A.", "A#####CCCC#####A", "A#####CCCC#####A", ".A###G####G###A.", "..AA########AA..", "....A######A...." } };
const KMenu BO_MENU = { 3, { "1 PLAYER", "2 PLAYERS  TOGETHER", "1 PLAYER AND COMPUTER" },
    { "THEY ARE THE ONLY LIGHT. PUT THEM OUT.", "PLAYER 1 IS VIOLET. PLAYER 2 IS GREEN. SHARE THE DARK.", "THE COMPUTER FLIES BESIDE YOU. A BUTTON ON ITS SIDE TAKES OVER." },
    "STICK MOVES. HOLD ANY BOTTOM BUTTON TO FIRE.", "METER FULL: ANY TOP BUTTON PLAYS THE SOLO.", 84 };

static int quiet(void) { return G.state == ST_TITLE; }
static void sfx(int type, int f, int f2, int ms, int gain, int x) { k_snd(type, f, f2, ms, quiet() ? gain / 5 : gain, k_clamp(x * 256 / SW, 0, 256)); }
static void music(int m) { if (G.state == ST_PLAY) seq_mode(m); }
static void big(const char *s, int frames) { int i = 0; for (; s[i] && i < 23; i++) G.big[i] = s[i]; G.big[i] = 0; G.big_t = frames; }
static void pop(int x, int y, int val, int col) { Pop *o = &G.pop[0]; for (int i = 0; i < NPOP; i++) if (G.pop[i].t < o->t) o = &G.pop[i]; o->t = 50; o->x = x; o->y = y; o->val = val; o->col = col; }
int slot_x(int c) { return (G.fx >> 8) + c * CX; }
int slot_y(int r) { return (G.fy >> 8) + r * CY; }
int bar_x(int i) { return 120 + i * 240 - BW * BCELL / 2; }
int boss_cx(int c) { return (G.boss.x >> 8) + (2 * c - (BSW - 1)) * BSC / 2; }
int boss_cy(int r) { return (G.boss.y >> 8) + (2 * r - (BSH - 1)) * BSC / 2; }
int inv_col(int type) { return type == T_GRUNT ? C_BLUE : type == T_BOMBER ? C_AMBER : type == T_ELITE ? C_BONE : C_RED; }
int mult_of(const Ship *p) { int m = 1 + p->chain / 4; return m > 9 ? 9 : m; }
int frac_alive(void) { if (G.boss.on) { int a = G.boss.total ? G.boss.cells * 256 / G.boss.total : 0, b = G.boss.heart0 ? G.boss.heart * 256 / G.boss.heart0 : 0; return a < b ? a : b; }   // the headliner: its lamps or its heart, whichever is nearer gone
    return G.total ? G.alive * 256 / G.total : 0; }
static int divers_out(void) { int n = 0; for (int i = 0; i < NDIVE; i++) n += G.dv[i].on; return n; }
static int bombs_out(void) { int n = 0; for (int i = 0; i < NBOMB; i++) n += G.bomb[i].on; return n; }
static int nearest_ship(int x) { int best = -1, bd = 1 << 30; for (int k = 0; k < 2; k++) if (G.p[k].in && G.p[k].alive) { int d = k_abs((G.p[k].x >> 8) - x); if (d < bd) { bd = d; best = k; } } return best; }

// ---- blasts
// The whole room may flash brightly at most three times a second (the limit WCAG 2.3.1 sets for flashing:
// https://www.w3.org/WAI/WCAG21/Understanding/three-flashes-or-below-threshold.html); between times a flash is a fifth as strong.
static void flash(int v) { if (G.flash_wait > 0) v /= 5; else if (v >= 40) G.flash_wait = 20; G.flash += v; if (G.flash > 300) G.flash = 300; }
static void blast(int x, int y, int col, int size) {         // size 0 a lamp .. 3 the end of something big
    k_boom(x, y, col, 90 + size * 80); k_net_push(x, y, 800 + size * 900, 90 + size * 55);
    part_burst(x, y, col, 6 + size * 12, 900 + size * 600, 0);
    if (size >= 2) { part_burst(x, y, C_BONE, 22, 2400, 1); k_boom(x, y, C_BONE, 60 + size * 40); }
    flash(8 + size * 34);
}
static void spawn_bomb(int x, int y, int kind, int tx) {
    for (int i = 0; i < NBOMB; i++) if (!G.bomb[i].on) { Bomb *b = &G.bomb[i]; memset(b, 0, sizeof *b); b->on = 1; b->kind = kind; b->x = x * 256; b->y = y * 256;
        int sp = (kind == 2 ? 900 : kind == 1 ? 640 : 760) + G.tier * 70 + (G.wave > 8 ? 80 : G.wave * 10); b->vy = sp;
        if (kind == 2) { int dx = tx - x, dy = SHIP_Y - y; if (dy < 60) dy = 60; b->vx = k_clamp(dx * sp / dy, -sp * 5 / 8, sp * 5 / 8); }
        sfx(2, 0, 0, 24, 26, x); return; }
}

// ---- barricades
static void bars_reset(void) {
    for (int i = 0; i < NBAR; i++) for (int r = 0; r < BH; r++) for (int c = 0; c < BW; c++)
        G.bar[i][r][c] = !((r == 0 && (c < 2 || c >= BW - 2)) || (r == 1 && (c < 1 || c >= BW - 1)) || (r >= BH - 2 && c >= 4 && c < BW - 4));
}
static int bar_hit(int x, int y, int big) {                  // something struck a barricade here: a cell goes (more for a bomb)
    if (y < BAR_Y || y >= BAR_Y + BH * BCELL) return 0;
    for (int i = 0; i < NBAR; i++) { int bx = bar_x(i); if (x < bx || x >= bx + BW * BCELL) continue;
        int c = (x - bx) / BCELL, r = (y - BAR_Y) / BCELL; if (!G.bar[i][r][c]) return 0;
        for (int v = -1; v <= 1; v++) for (int u = -1; u <= 1; u++) { int rr = r + v, cc = c + u; if (rr < 0 || rr >= BH || cc < 0 || cc >= BW) continue;
            if ((u || v) && (!big || (u && v && (k_rnd() & 1)))) continue; G.bar[i][rr][cc] = 0; }
        part_burst(x, y, C_BLUE, big ? 10 : 4, 700, 1); return 1; }
    return 0;
}
static void bars_crush(int x0, int y0, int x1, int y1) {     // a marcher (or the beam) passes through: whatever it covers is gone
    if (y1 < BAR_Y || y0 >= BAR_Y + BH * BCELL) return;
    for (int i = 0; i < NBAR; i++) { int bx = bar_x(i); if (x1 < bx || x0 >= bx + BW * BCELL) continue;
        for (int r = 0; r < BH; r++) for (int c = 0; c < BW; c++) { int cx = bx + c * BCELL, cy = BAR_Y + r * BCELL;
            if (G.bar[i][r][c] && cx + BCELL > x0 && cx < x1 && cy + BCELL > y0 && cy < y1) { G.bar[i][r][c] = 0; int vx = k_vrr(-300, 300); int vy = k_vrr(-500, 0); if (!(vx & 3)) part(cx * 256, cy * 256, vx, vy, 30, C_BLUE, 1); } } }
}

// ---- the score
static void award(int k, int base, int x, int y) {
    if (k < 0) return;
    Ship *p = &G.p[k]; p->chain++; p->chain_t = k_clamp(120 - p->chain * 2, 60, 120);
    int m0 = 1 + (p->chain - 1) / 4, m = mult_of(p), sc = base * m * (p->solo ? 2 : 1); p->score += sc;
    if (m > m0 && (m & 1)) pop(p->x >> 8, SHIP_Y - 20, -m, PCOL[k]);
    if (!p->solo && p->meter < METER) { p->meter += 12 + 3 * m; if (p->meter >= METER) { p->meter = METER; static const int up[4] = { 587, 698, 880, 1175 }; if (!quiet()) k_snd_run(up, 4, 4, 500, 90); } }
    if (p->score >= p->next_life) { p->next_life += 25000; if (p->lives < 5) { p->lives++; if (!quiet()) { k_say("EXTRA SHIP", "", 90, PCOL[k]); static const int up[5] = { 440, 587, 698, 880, 1175 }; k_snd_run(up, 5, 5, 700, 110); } } }
    if (base >= 60) pop(x, y, sc, PCOL[k]);
    sfx(3, RING[(p->chain - 1) & 7] * (((p->chain - 1) >> 3) & 1 ? 2 : 1), RING[(p->chain - 1) & 7] * 3, 240, 120, x);
}
static void kill_slot(int r, int c, int k) {
    Slot *s = &G.s[r][c]; int x = slot_x(c), y = slot_y(r), type = s->type;
    s->type = 0; G.alive--;
    glyph_burst(type, G.anim, x, y, inv_col(type), 1);
    k_boom(x, y, inv_col(type), 120); k_net_push(x, y, 1000, 120); flash(8 + (256 - G.lum) / 24);
    sfx(5, 330, 70, 210, 170, x); award(k, WORTH[type], x, y);
}
static int hurt_slot(int r, int c, int k) {                  // returns 1 if it died
    Slot *s = &G.s[r][c]; if (!s->type || s->away) return 0;
    if (s->hp > 1) { s->hp--; s->flash = 8; sfx(4, 1200, 700, 70, 70, slot_x(c)); part_burst(slot_x(c), slot_y(r), C_BONE, 5, 900, 0); return 0; }
    kill_slot(r, c, k); return 1;
}
static void arc_to(int x0, int y0, int x1, int y1, int col) { Arc *a = &G.arc[0]; for (int i = 0; i < NARC; i++) if (G.arc[i].t < a->t) a = &G.arc[i]; *a = (Arc){ 9, x0, y0, x1, y1, col }; }
static void arc_from(int x, int y, int k) {                  // lightning jumps from a kill to the two nearest marchers
    for (int n = 0; n < 2; n++) { int br = -1, bc = -1, bd = 130 * 130;
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) if (G.s[r][c].type && !G.s[r][c].away) { int dx = slot_x(c) - x, dy = slot_y(r) - y, d = dx * dx + dy * dy; if (d < bd) { bd = d; br = r; bc = c; } }
        if (br < 0) return;
        arc_to(x, y, slot_x(bc), slot_y(br), PCOL[k]); sfx(7, 2400, 600, 90, 50, x); hurt_slot(br, bc, k); }
}

// ---- the headliner
static void boss_start(int which) {
    Boss *b = &G.boss; memset(b, 0, sizeof *b); b->on = 1; b->x = 480 << 8; b->y = -(90 << 8);
    for (int r = 0; r < BSH; r++) for (int c = 0; c < BSW; c++) { char ch = BOSSMAP[which][r][c]; int kind = ch == '#' ? 1 : ch == 'A' ? 2 : ch == 'G' ? 3 : ch == 'C' ? 4 : 0;
        b->kind[r][c] = (u8)kind; b->hp[r][c] = (u8)(kind == 1 ? 1 : kind == 2 ? 3 : kind == 3 ? 2 : kind == 4 ? 8 + 2 * G.tier : 0);
        if (kind) { b->total++; b->cells++; } if (kind == 4) { b->cores++; b->heart += b->hp[r][c]; } }
    b->heart0 = b->heart;
}
static void boss_cell_dies(int r, int c, int k) {
    Boss *b = &G.boss; int x = boss_cx(c), y = boss_cy(r), kind = b->kind[r][c], col = kind == 4 ? C_RED : kind == 2 ? C_BONE : C_AMBER;
    b->hp[r][c] = 0; b->kind[r][c] = 0; b->cells--;
    for (int i = 0; i < 4; i++) { int vx = k_vrr(-700, 700); int vy = k_vrr(-900, 300); part(x * 256, y * 256, vx, vy, k_vrr(40, 80), col, 2); }
    k_boom(x, y, col, kind == 4 ? 200 : 70); k_net_push(x, y, 600, 90); flash(kind == 4 ? 80 : 4);
    sfx(5, kind == 4 ? 200 : 400, 60, kind == 4 ? 500 : 120, kind == 4 ? 200 : 60, x); award(k, kind == 4 ? 150 : 5, x, y);
    if (kind == 4 && --b->cores <= 0 && !b->dying) { b->dying = 1; b->t = 0; G.freeze = 10; music(SQ_SILENT); for (int i = 0; i < NBOMB; i++) G.bomb[i].on = 0; if (k >= 0) { G.p[k].score += 3000 * (G.tier + 1); pop(x, y - 30, 3000 * (G.tier + 1), PCOL[k]); } }
}
static int boss_hurt(int x, int y, int k) {                  // a shot at this place: 1 if it struck a lamp
    Boss *b = &G.boss; if (!b->on || b->dying) return 0;
    int x0 = boss_cx(0) - BSC / 2, y0 = boss_cy(0) - BSC / 2; if (x < x0 || y < y0) return 0;
    int c = (x - x0) / BSC, r = (y - y0) / BSC; if (c >= BSW || r >= BSH || !b->kind[r][c]) return 0;
    if (b->kind[r][c] == 4) b->heart--;
    if (b->hp[r][c] > 1) { b->hp[r][c]--; b->flash[r][c] = 6; sfx(4, 900, 500, 60, 60, x); part_burst(x, y, C_BONE, 3, 700, 0); } else boss_cell_dies(r, c, k);
    return 1;
}
static void kill_ship(int k, int forced);
static void spawn_diver(int r, int c, int x, int y);
static void boss_frame(void) {
    Boss *b = &G.boss; if (!b->on) return;
    for (int r = 0; r < BSH; r++) for (int c = 0; c < BSW; c++) if (b->flash[r][c]) b->flash[r][c]--;
    if (b->dying) {                                          // it goes a lamp at a time, faster and faster, then all at once
        b->t++; int every = b->t < 40 ? 4 : b->t < 80 ? 2 : 1;
        if (b->t % every == 0) { int at = k_rr(0, BSW * BSH - 1); for (int i = 0; i < BSW * BSH; i++) { int q = (at + i) % (BSW * BSH); if (b->kind[q / BSW][q % BSW]) { boss_cell_dies(q / BSW, q % BSW, -1); break; } } }
        if (b->cells <= 0 || b->t > 140) { blast(b->x >> 8, b->y >> 8, C_BONE, 3); blast((b->x >> 8) - 70, (b->y >> 8) + 10, C_AMBER, 3); blast((b->x >> 8) + 70, (b->y >> 8) - 10, C_RED, 3);
            for (int i = 0; i < 90; i++) { int a = k_vrr(0, 1023); int s = k_vrr(600, 3800); part(b->x, b->y, k_cos(a) * s >> 12, k_sin(a) * s >> 12, k_vrr(50, 110), i & 1 ? C_AMBER : C_BONE, 1 + (i & 1)); }
            sfx(5, 160, 30, 1400, 330, b->x >> 8); K.shake = 6; G.flash_wait = 0; flash(300); b->on = 0; b->cells = 0; }
        return;
    }
    int f = frac_alive();
    if (G.phase == PH_INTRO) { b->y += ((150 << 8) - b->y) / 24; return; }
    if (SQ.hit & F_GTR) b->ph += 6 + (256 - f) / 40;
    b->phs += (b->ph - b->phs + 3) / 6;
    s32 was = b->x; b->x = (480 << 8) + k_sin(b->phs) * 290 / 16; b->vx += ((b->x - was) * 4 - b->vx) / 8; b->y = (150 << 8) + k_sin((int)K.tick * 5) * 14 / 16;
    if (SQ.hit & F_SNARE) {                                  // the guns answer the snare, in turn; with the guns gone it drops what it can
        int n = 1 + (SQ.level >= 2) + G.tier, t = nearest_ship(b->x >> 8), tx = t >= 0 ? G.p[t].x >> 8 : 480, cap = 5 + G.tier * 2;
        for (int i = 0; i < n && bombs_out() < cap; i++) { int found = 0;
            for (int j = 0; j < BSW * BSH && !found; j++) { int q = (b->gun + 1 + j) % (BSW * BSH); if (b->kind[q / BSW][q % BSW] == 3) { b->gun = q; found = 1; spawn_bomb(boss_cx(q % BSW), boss_cy(q / BSW) + 10, 2, tx); } }
            if (!found) { int c = k_rr(0, BSW - 1); for (int r = BSH - 1; r >= 0; r--) if (b->kind[r][c]) { spawn_bomb(boss_cx(c), boss_cy(r) + 10, i & 1, tx); break; } } }
    }
    if ((SQ.hit & F_BAR) && SQ.level >= 1 && divers_out() < 1 + G.tier + (SQ.level >= 3)) spawn_diver(-1, 0, b->x >> 8, (b->y >> 8) + 40);
    // the beam: four bars round. Two bars of nothing, a bar of a thin line that follows it, a beat where the line holds still, then half a bar of beam
    if (SQ.hit & F_STEP) { b->bt = (b->bt + 1) & 63; if (b->bt == 32) sfx(6, 300, 3000, 900, 70, b->x >> 8); if (b->bt == 52) { sfx(5, 110, 40, 900, 300, b->beam_x); sfx(7, 180, 90, 700, 160, b->beam_x); flash(120); } }
    if (b->bt >= 32 && b->bt < 48) b->beam_x = b->x >> 8;
    if (b->bt >= 52 && b->bt < 60) {
        int x = b->beam_x; bars_crush(x - 22, BAR_Y, x + 22, BAR_Y + BH * BCELL);
        k_net_push(x, 400 + (int)(K.tick % 5) * 60, 500, 120); fire_add(x, 200);
        for (int i = 0; i < 3; i++) { int vx = k_vrr(-900, 900); int vy = k_vrr(-1800, -300); part(x * 256, FLOOR_Y * 256, vx, vy, k_vrr(20, 50), i ? C_RED : C_BONE, 1); }
        for (int k = 0; k < 2; k++) if (G.p[k].in && G.p[k].alive && !G.p[k].inv && !G.p[k].solo && k_abs((G.p[k].x >> 8) - x) < 30) kill_ship(k, 1);
    }
}

// ---- divers
static void spawn_diver(int r, int c, int x, int y) {
    for (int i = 0; i < NDIVE; i++) if (!G.dv[i].on) { Diver *d = &G.dv[i]; memset(d, 0, sizeof *d); d->on = 1; d->r = r; d->c = c; d->x = x * 256; d->y = y * 256;
        d->vx = (x < 480 ? -1 : 1) * 500; d->vy = -400; if (r >= 0) G.s[r][c].away = 1; sfx(6, 900, 200, 420, 70, x); return; }
}
static void diver_dies(Diver *d, int k) {
    int x = d->x >> 8, y = d->y >> 8; d->on = 0;
    if (d->r >= 0) { G.s[d->r][d->c].type = 0; G.s[d->r][d->c].away = 0; G.alive--; }
    glyph_burst(T_DIVER, G.anim, x, y, C_RED, 1); blast(x, y, C_RED, 1); sfx(5, 420, 80, 260, 110, x); award(k, 80, x, y);
}
static void divers_frame(void) {
    for (int i = 0; i < NDIVE; i++) { Diver *d = &G.dv[i]; if (!d->on) continue;
        d->t++; int x = d->x >> 8, y = d->y >> 8;
        if (d->state == 0) { d->vy += 34; d->x += d->vx; d->y += d->vy; if (d->t > 34) d->state = 1; }   // it peels up and out of the ranks
        else if (d->state == 1) {                            // then comes down at whoever is nearest, weaving
            int t = nearest_ship(x), tx = t >= 0 ? G.p[t].x >> 8 : x, top = 760 + G.tier * 60;
            d->vx += (tx > x ? 30 : -30) + (k_sin(d->t * 26) >> 7); d->vx = k_clamp(d->vx, -top, top); if (d->vy < 880 + G.tier * 80) d->vy += 30;
            d->x += d->vx; d->y += d->vy;
            if (d->drops < 2 && y > 250 + d->drops * 130 && y < 520) { d->drops++; spawn_bomb(x, y + 12, 2, tx); }
            if (y > SH + 30) { if (d->r < 0) { d->on = 0; continue; } d->state = 2; d->y = -(40 << 8); d->x = slot_x(d->c) * 256; }
        } else {                                             // gone off the bottom: it comes back in at the top and takes its place again
            int gx = slot_x(d->c), gy = slot_y(d->r), dx = gx - x, dy = gy - y, dist = k_sqrt((s64)dx * dx + (s64)dy * dy);
            if (dist < 8 || !G.s[d->r][d->c].type) { G.s[d->r][d->c].away = 0; d->on = 0; continue; }
            d->x += dx * 1400 / dist; d->y += dy * 1400 / dist;
        }
        x = d->x >> 8; y = d->y >> 8;
        if (d->x < (20 << 8)) { d->x = 20 << 8; d->vx = k_abs(d->vx); } if (d->x > ((SW - 20) << 8)) { d->x = (SW - 20) << 8; d->vx = -k_abs(d->vx); }
        if (d->state == 1) for (int k = 0; k < 2; k++) { Ship *p = &G.p[k]; if (p->in && p->alive && k_abs((p->x >> 8) - x) < 28 && k_abs(SHIP_Y - y) < 22) { if (!p->inv && !p->solo) kill_ship(k, 0); diver_dies(d, -1); break; } }
    }
}

// ---- the marchers
static int lunge_px(void) { int g = 256 - frac_alive(); return 7 + G.tier + (G.wave > 6 ? 2 : 0) + g * g * 21 / 65536; }
static void volley(void) {                                   // on the snare, the lowest of a few columns let go
    int n = 1 + (G.wave > 2) + SQ.level / 2 + G.tier, cap = 4 + G.wave / 2 + G.tier * 2; if (cap > 14) cap = 14; if (quiet()) { n = 1; cap = 3; }
    for (int i = 0; i < n && bombs_out() < cap; i++) { int c0 = k_rr(0, COLS - 1);
        for (int j = 0; j < COLS; j++) { int c = (c0 + j) % COLS, r = ROWS - 1; while (r >= 0 && (!G.s[r][c].type || G.s[r][c].away)) r--; if (r < 0) continue;
            int type = G.s[r][c].type, x = slot_x(c), t = nearest_ship(x); spawn_bomb(x, slot_y(r) + 16, type == T_BOMBER ? 2 : type == T_ELITE ? 1 : 0, t >= 0 ? G.p[t].x >> 8 : x); break; } }
}
static void overrun(void) {                                  // they have landed: every ship is lost and they start again from the top
    for (int k = 0; k < 2; k++) if (G.p[k].in && G.p[k].alive) kill_ship(k, 1);
    G.fy = FY0 << 8; G.fdrop = 0; flash(300); if (!quiet()) k_say("OVERRUN", "THEY LANDED", 100, C_RED); sfx(5, 120, 30, 1200, 300, 480);
}
static void march_frame(void) {
    if (G.boss.on || !G.alive) return;
    int minc = COLS, maxc = -1, low = -1;
    for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) { Slot *s = &G.s[r][c]; if (s->flash) s->flash--; if (!s->type) continue; if (c < minc) minc = c; if (c > maxc) maxc = c; if (!s->away && r > low) low = r; }
    if (SQ.hit & F_GTR) { G.fmove += G.dir * lunge_px() * 256; G.anim ^= 1; }
    if (G.alive <= 3) for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) if (G.s[r][c].type && !G.s[r][c].away) { int vx = k_vrr(-200, 200); int vy = k_vrr(-200, 200); part(slot_x(c) * 256, slot_y(r) * 256, vx - G.dir * 300, vy, 34, inv_col(G.s[r][c].type), 0); }
    s32 was = G.fx;
    if (G.fmove) { s32 d = G.fmove * 3 / 8; if (k_abs(G.fmove) < 400) d = G.fmove; G.fmove -= d;
        s32 nx = G.fx + d, lo = (44 - minc * CX) * 256, hi = (SW - 44 - maxc * CX) * 256;
        if (nx < lo || nx > hi) { nx = nx < lo ? lo : hi; G.dir = nx == lo ? 1 : -1; G.fmove = 0; G.fdrop += (G.wave < 3 ? 12 + G.wave * 2 : 18 + G.tier * 2) << 8; sfx(1, 110, 45, 260, 150, nx == lo ? 60 : 900); k_net_push(nx == lo ? 0 : SW, slot_y(low < 0 ? 0 : low), 1500, 300); }
        G.fx = nx; }
    G.fvel += ((G.fx - was) * 4 - G.fvel) / 8;               // their speed lately, four frames' worth, for the computer to lead its shots by
    if (G.fdrop) { s32 d = G.fdrop / 5; if (d < 160) d = G.fdrop < 160 ? G.fdrop : 160; G.fy += d; G.fdrop -= d; }
    if (SQ.hit & F_SNARE) volley();
    if (low >= 0 && slot_y(low) + 14 >= BAR_Y) for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) if (G.s[r][c].type && !G.s[r][c].away) bars_crush(slot_x(c) - 20, slot_y(r) - 14, slot_x(c) + 20, slot_y(r) + 14);
    if (low >= 0 && slot_y(low) >= LAND_Y) overrun();
    // on a bar line, from the second wave on, a diver may leave the ranks
    if ((SQ.hit & F_BAR) && G.wave >= 2 && SQ.level >= 1 && divers_out() < 1 + G.tier + (G.wave > 5) && k_rr(0, 2)) { int at = k_rr(0, ROWS * COLS - 1);
        for (int i = 0; i < ROWS * COLS; i++) { int q = (at + i) % (ROWS * COLS), r = q / COLS, c = q % COLS; if (G.s[r][c].type == T_DIVER && !G.s[r][c].away) { spawn_diver(r, c, slot_x(c), slot_y(r)); break; } } }
}

// ---- bombs, the comet and what it drops
static void hit_ship(int k) {
    Ship *p = &G.p[k];
    if (p->shield) { p->shield = 0; p->inv = 50; k_boom(p->x >> 8, SHIP_Y, PCOL[k], 200); sfx(3, 880, 1320, 400, 120, p->x >> 8); return; }
    kill_ship(k, 0);
}
static void bombs_frame(void) {
    for (int i = 0; i < NBOMB; i++) { Bomb *b = &G.bomb[i]; if (!b->on) continue;
        b->t++; b->x += b->vx + (b->kind == 1 ? k_cos(b->t * 22) * 3 / 8 : 0); b->y += b->vy;
        int x = b->x >> 8, y = b->y >> 8;
        if (y >= FLOOR_Y) { b->on = 0; part_burst(x, FLOOR_Y, C_RED, 5, 800, 1); fire_add(x, 90); continue; }
        if (x < -20 || x > SW + 20 || bar_hit(x, y, 1)) { b->on = 0; continue; }
        for (int k = 0; k < 2; k++) { Ship *p = &G.p[k]; if (p->in && p->alive && !p->inv && !p->solo && k_abs((p->x >> 8) - x) < 17 && k_abs(SHIP_Y - y) < 13) { b->on = 0; hit_ship(k); break; } }
    }
}
static void comet_frame(void) {
    if (!G.comet.on) { if (G.phase == PH_LIVE && --G.comet_in <= 0) { G.comet.on = 1; G.comet.dir = k_rr(0, 1) ? 1 : -1; G.comet.x = (G.comet.dir > 0 ? -40 : SW + 40) * 256; G.comet_in = k_rr(900, 1500); } k_hum(0, 600, 0, 128); return; }
    G.comet.x += G.comet.dir * 820; int x = G.comet.x >> 8;
    k_hum(0, 700 + (k_sin((int)K.tick * 40) >> 5), quiet() ? 4 : 26, k_clamp(x * 256 / SW, 0, 256));
    if ((K.tick & 1) == 0) part(G.comet.x, 62 * 256, -G.comet.dir * 300, k_vrr(-80, 80), 26, C_BONE, 0);
    if (x < -60 || x > SW + 60) G.comet.on = 0;
}
static void comet_dies(int k) {
    int x = G.comet.x >> 8; G.comet.on = 0; blast(x, 62, C_BONE, 2); sfx(5, 500, 90, 400, 150, x); award(k, 150, x, 62);
    if (!G.pick.on) { G.pick.on = 1; G.pick.kind = 1 + (G.pick_n++ + G.wave) % 4; G.pick.x = x * 256; G.pick.y = 70 * 256; }
}
static void pick_frame(void) {
    if (!G.pick.on) return;
    G.pick.y += 600; int x = (G.pick.x >> 8) + (k_sin((int)K.tick * 12) * 24 >> 12), y = G.pick.y >> 8;
    if (y > FLOOR_Y + 20) { G.pick.on = 0; return; }
    for (int k = 0; k < 2; k++) { Ship *p = &G.p[k]; if (!p->in || !p->alive || k_abs((p->x >> 8) - x) > 36 || k_abs(SHIP_Y - y) > 24) continue;
        G.pick.on = 0; if (G.pick.kind == PW_SHIELD) p->shield = 1; else { p->pw = G.pick.kind; p->pw_t = 840; }
        if (!quiet()) { k_say(PWNAME[G.pick.kind], G.pick.kind == PW_TWIN ? "TWO SHOTS AT A TIME" : G.pick.kind == PW_PIERCE ? "SHOTS GO THROUGH" : G.pick.kind == PW_ARC ? "KILLS JUMP TO THE NEAREST" : "ONE HIT FORGIVEN", 80, PCOL[k]);
            static const int up[4] = { 587, 880, 1175, 1760 }; k_snd_run(up, 4, 3, 400, 100); }
        k_boom(x, SHIP_Y, PCOL[k], 160); return; }
}

// ---- a ship
static void kill_ship(int k, int forced) {
    Ship *p = &G.p[k]; if (!p->alive || (!forced && (p->inv || p->solo))) return;
    int x = p->x >> 8; if (p->solo) k_hum(3, 110, 0, 128); p->alive = 0; p->lives--; k_note("ship %d lost (forced %d), %d left, wave %d, %d marchers of %d; at %d, beam %d step %d", k, forced, p->lives, G.wave, G.alive, G.total, x, G.boss.beam_x, G.boss.bt); p->dead_t = 100; p->chain = 0; p->pw = 0; p->shield = 0; p->solo = 0; p->meter = p->meter * 3 / 4;
    blast(x, SHIP_Y, PCOL[k], 3); for (int i = 0; i < 40; i++) { int a = k_vrr(540, 1000); int s = k_vrr(700, 3000); part(p->x, SHIP_Y * 256, k_cos(a) * s >> 12, k_sin(a) * s >> 12, k_vrr(40, 90), i & 1 ? PCOL[k] : C_BONE, 1); }
    sfx(5, 190, 34, 900, 300, x); sfx(6, 2000, 150, 600, 110, x); fire_add(x, 255);
    if (!quiet()) { K.shake = 5; G.freeze = 5; seq_ev(EV_DIVE, 0, 0); }
}
static void fire_shot(int k, int dx) {
    Ship *p = &G.p[k];
    for (int i = 0; i < NSHOT; i++) if (!p->shot[i].on) { p->shot[i] = (Shot){ 1, 0, p->x + dx * 256, (SHIP_Y - 18) * 256 }; return; }
}
static int shot_strikes(int k, Shot *s, int y) {             // 1 if the shot is spent on something at this height
    Ship *p = &G.p[k]; int x = s->x >> 8, pierce = p->pw == PW_PIERCE;
    if (bar_hit(x, y, 0)) return 1;
    for (int i = 0; i < NBOMB; i++) { Bomb *b = &G.bomb[i]; if (b->on && k_abs((b->x >> 8) - x) < 9 && k_abs((b->y >> 8) - y) < 12) { b->on = 0; part_burst(x, y, C_RED, 6, 900, 0); sfx(2, 0, 0, 40, 60, x); p->score += 5; if (!pierce) return 1; } }
    if (!G.boss.on && G.alive) { int ox = x - (G.fx >> 8) + CX / 2, oy = y - (G.fy >> 8) + CY / 2;
        if (ox >= 0 && oy >= 0) { int c = ox / CX, r = oy / CY;
            if (c < COLS && r < ROWS && G.s[r][c].type && !G.s[r][c].away && k_abs(x - slot_x(c)) <= 24 && k_abs(y - slot_y(r)) <= 17) {
                int sx = slot_x(c), sy = slot_y(r), died = hurt_slot(r, c, k); if (died && p->pw == PW_ARC) arc_from(sx, sy, k);
                if (!pierce || ++s->hits >= 4) return 1; } } }
    for (int i = 0; i < NDIVE; i++) { Diver *d = &G.dv[i]; if (d->on && k_abs((d->x >> 8) - x) < 22 && k_abs((d->y >> 8) - y) < 18) { diver_dies(d, k); if (!pierce) return 1; } }
    if (G.comet.on && k_abs((G.comet.x >> 8) - x) < 26 && k_abs(62 - y) < 16) { comet_dies(k); return 1; }
    if (boss_hurt(x, y, k)) { if (!pierce || ++s->hits >= 3) return 1; }
    return 0;
}
static void shots_frame(int k) {
    Ship *p = &G.p[k];
    for (int i = 0; i < NSHOT; i++) { Shot *s = &p->shot[i]; if (!s->on) continue;
        s->y -= 16 * 256; int y = s->y >> 8;
        if (y < -10) { s->on = 0; continue; }
        if (shot_strikes(k, s, y + 8) || (s->on && shot_strikes(k, s, y))) s->on = 0; }
}
static void solo_frame(int k) {                              // the column of lightning: whatever stands over the ship is struck, four times a second and more
    Ship *p = &G.p[k]; int x = p->x >> 8;
    if ((K.tick & 3) == 0) {
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) if (G.s[r][c].type && !G.s[r][c].away && k_abs(slot_x(c) - x) < 42) hurt_slot(r, c, k);
        for (int i = 0; i < NDIVE; i++) if (G.dv[i].on && k_abs((G.dv[i].x >> 8) - x) < 40 && (G.dv[i].y >> 8) < SHIP_Y) diver_dies(&G.dv[i], k);
        if (G.comet.on && k_abs((G.comet.x >> 8) - x) < 40) comet_dies(k);
        if (G.boss.on && !G.boss.dying && (K.tick & 4)) for (int c = 0; c < BSW; c++) if (k_abs(boss_cx(c) - x) < 26) for (int r = BSH - 1; r >= 0; r--) if (G.boss.kind[r][c]) { boss_hurt(boss_cx(c), boss_cy(r), k); break; }
    }
    for (int i = 0; i < NBOMB; i++) if (G.bomb[i].on && k_abs((G.bomb[i].x >> 8) - x) < 30) { G.bomb[i].on = 0; part_burst(G.bomb[i].x >> 8, G.bomb[i].y >> 8, C_RED, 5, 900, 0); }
    k_net_push(x, 120 + (int)(K.tick * 97u % 440u), 420, 110); fire_add(x, 120);
    for (int i = 0; i < 2; i++) { int vx = k_vrr(-1400, 1400); int vy = k_vrr(-2600, -400); part(p->x, (SHIP_Y - 10) * 256, vx, vy, k_vrr(18, 44), i ? PCOL[k] : C_BONE, 1); }
    k_hum(3, 110 + (int)(K.tick % 3) * 55, 90, k_clamp(x * 256 / SW, 0, 256));
}
static u16 ai_pad(int k);
static void ship_frame(int k) {
    Ship *p = &G.p[k];
    if (!p->in) return;
    shots_frame(k);
    if (p->chain_t > 0 && --p->chain_t == 0) p->chain = 0;
    if (p->recoil > 0) p->recoil--;
    if (!p->alive) { if (p->lives > 0 && --p->dead_t <= 0) { p->alive = 1; p->inv = 150; p->vx = 0; } return; }
    u16 pad = p->ai ? ai_pad(k) : K.pad[k], hit = p->ai ? (u16)(pad & ~p->ai_out) : K.hit[k]; if (p->ai) p->ai_out = pad;
    if (p->inv > 0) p->inv--;
    if (p->pw && --p->pw_t <= 0) p->pw = 0;
    int want = (pad & P_LEFT ? -1 : 0) + (pad & P_RIGHT ? 1 : 0), top = p->solo ? 1000 : 1700;
    p->vx += (want * top - p->vx) / 3; p->x = k_clamp(p->x + p->vx, 30 << 8, (SW - 30) << 8);
    if (p->solo) { solo_frame(k); if ((SQ.hit & F_STEP) && --p->solo == 0) { p->inv = 40; k_hum(3, 110, 0, 128); } return; }
    if ((pad & P_HIGH) && p->meter >= METER && G.phase == PH_LIVE) {
        k_note("ship %d plays the solo, %d marchers left", k, G.alive); p->solo = SOLO_STEPS; p->meter = 0; G.spot = 256; flash(200); if (!quiet()) { seq_solo(SOLO_STEPS); k_say("SOLO", "", 50, PCOL[k]); }
        sfx(5, 240, 60, 600, 220, p->x >> 8); k_boom(p->x >> 8, SHIP_Y, PCOL[k], 300); return; }
    if (p->fire_t > 0) p->fire_t--;
    int fire = (pad & P_LOW) != 0, fresh = fire && !p->held, n = 0; p->held = fire; (void)hit;
    for (int i = 0; i < NSHOT; i++) n += p->shot[i].on;
    // a fresh press fires at once; a held button fires on the band's eighth notes
    if (fire && p->fire_t <= 0 && n < (p->pw == PW_TWIN ? 6 : 3) && (fresh || ((SQ.hit & F_STEP) && !(SQ.pos & 1)))) {
        if (p->pw == PW_TWIN) { fire_shot(k, -11); fire_shot(k, 11); } else fire_shot(k, 0);
        p->fire_t = 5; p->recoil = 5; sfx(7, 1500, 420, 55, 64, p->x >> 8); }
}

// ---- the computer at a stick
static int unsafe_at(int x) {
    for (int i = 0; i < NBOMB; i++) { const Bomb *b = &G.bomb[i]; if (!b->on) continue; int y = b->y >> 8; if (y < SHIP_Y - 230 || y > SHIP_Y + 14) continue;
        int fr = (SHIP_Y - y) * 256 / b->vy, px = (b->x + b->vx * fr) >> 8; if (k_abs(px - x) < (b->kind == 1 ? 58 : 30) + fr / 6) return 1; }
    for (int i = 0; i < NDIVE; i++) { const Diver *d = &G.dv[i]; if (d->on && d->state == 1 && (d->y >> 8) > SHIP_Y - 240 && k_abs(((d->x + d->vx * 12) >> 8) - x) < 50) return 1; }
    if (G.boss.on && !G.boss.dying && G.boss.bt >= 40 && G.boss.bt < 60 && k_abs(G.boss.beam_x - x) < 74) return 1;
    return 0;
}
static u16 ai_think(int k) {
    Ship *p = &G.p[k]; int x = p->x >> 8, tx = -1, ty = 0, lead = 0; u16 out = 0;
    if (G.pick.on && (G.pick.y >> 8) > 260) tx = G.pick.x >> 8;
    else if (G.boss.on && !G.boss.dying) { int bd = 1 << 30;                // the lowest lamp of the nearest column that still has one
        for (int c = 0; c < BSW; c++) for (int r = BSH - 1; r >= 0; r--) if (G.boss.kind[r][c]) { int d = k_abs(boss_cx(c) - x) - r * 6 - (G.boss.kind[r][c] == 4 ? 200 : 0); if (d < bd) { bd = d; tx = boss_cx(c); ty = boss_cy(r); } break; }
        if (tx >= 0) lead = G.boss.vx * ((SHIP_Y - ty) / 16) / 1024;
    } else { int bs = -(1 << 30);                                           // the lowest marcher, and of those the nearest; two ships take different ends
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) if (G.s[r][c].type && !G.s[r][c].away) { int sx = slot_x(c), sc = r * 200 - k_abs(sx - x) + (G.p[!k].in && G.p[!k].alive ? (k ? c : COLS - c) * 30 : 0); if (sc > bs) { bs = sc; tx = sx; ty = slot_y(r); } }
        for (int i = 0; i < NDIVE; i++) if (G.dv[i].on && G.dv[i].state == 1 && (G.dv[i].y >> 8) < SHIP_Y - 120) { tx = (G.dv[i].x + G.dv[i].vx * 10) >> 8; ty = SHIP_Y; }
        if (tx >= 0 && ty < SHIP_Y) lead = G.fvel * ((SHIP_Y - ty) / 16) / 1024;
        if (tx < 0 && G.comet.on) { tx = (G.comet.x >> 8); lead = G.comet.dir * 3 * ((SHIP_Y - 62) / 16); }
    }
    if (tx >= 0 && G.p[!k].in && G.p[!k].alive && k_abs((G.p[!k].x >> 8) - x) < 46) tx += k ? 46 : -46;      // two ships do not sit on top of one another
    if (tx >= 0) tx = k_clamp(tx + lead + p->ai_tx, 30, SW - 30);
    int beam = G.boss.on && !G.boss.dying && G.boss.bt >= 40 && G.boss.bt < 60, bx = G.boss.beam_x;       // never dodge a bomb by crossing the beam
    if (unsafe_at(x)) { for (int d = 10; d < 400; d += 10) { int l = x - d >= 30 && !unsafe_at(x - d) && !(beam && x > bx && x - d < bx), r = x + d <= SW - 30 && !unsafe_at(x + d) && !(beam && x < bx && x + d > bx);
            if (l && r) { out |= (tx >= 0 && tx < x) ? P_LEFT : P_RIGHT; break; } if (l) { out |= P_LEFT; break; } if (r) { out |= P_RIGHT; break; } } }
    else if (tx >= 0) { if (x < tx - 5 && !unsafe_at(x + 16)) out |= P_RIGHT; else if (x > tx + 5 && !unsafe_at(x - 16)) out |= P_LEFT; }
    if (tx >= 0 && k_abs(x - tx) < 9 + G.ai_lazy * 2 && (K.tick % 9) < 6) out |= P_B1;
    if (p->meter >= METER && (G.alive > 4 || G.boss.on)) out |= P_B4;
    return out;
}
static u16 ai_pad(int k) {                                   // slow hands: it looks again only every few frames, and its aim is a little off
    Ship *p = &G.p[k];
    if (--p->ai_t <= 0) { p->ai_t = 1 + G.ai_lazy; if (G.ai_lazy && !(k_rnd() & 15)) p->ai_tx = k_rr(-G.ai_lazy * 3, G.ai_lazy * 3); return ai_think(k); }
    return p->ai_out;
}

// ---- a wave, start to finish
static void ship_reset(int k, int in, int human) { Ship *p = &G.p[k]; memset(p, 0, sizeof *p); p->in = in; p->alive = in; p->human = human; p->ai = in && !human; p->lives = 3; p->next_life = 25000; p->inv = 60; p->x = 480 << 8; }
static void wave_start(void) {
    memset(G.s, 0, sizeof G.s); memset(G.bomb, 0, sizeof G.bomb); memset(G.dv, 0, sizeof G.dv); memset(&G.comet, 0, sizeof G.comet); memset(&G.pick, 0, sizeof G.pick); memset(&G.boss, 0, sizeof G.boss);
    G.tier = (G.wave - 1) / 12; int idx = (G.wave - 1) % 12; G.total = G.alive = 0;
    if (idx % 4 == 3) boss_start((idx / 4 + G.tier) & 1);
    else { const char *const *m = WAVES[idx - idx / 4];
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) { int t = m[r][c] == '.' ? 0 : m[r][c] - '0'; if (quiet() && t == T_DIVER) t = T_GRUNT; G.s[r][c].type = (u8)t; G.s[r][c].hp = (u8)(t == T_ELITE ? 2 : 1); if (t) G.total++; }
        G.alive = G.total; }
    G.fx = FX0 << 8; G.fy = FY0 << 8; G.dir = 1; G.fmove = G.fdrop = G.fvel = 0; G.comet_in = k_rr(500, 900); bars_reset();
    for (int k = 0; k < 2; k++) memset(G.p[k].shot, 0, sizeof G.p[k].shot);
    G.phase = PH_INTRO; G.t = 0; G.reveal = 0; SQ.want = 0; SQ.want_boss = G.boss.on; music(SQ_SILENT);
    int b0 = 112 + 4 * (G.wave > 10 ? 10 : G.wave); if (!quiet()) SQ.bpm_to = b0 * 16;
    char b[24]; k_num(k_put(b, G.boss.on ? "HEADLINER " : "WAVE "), G.boss.on ? (G.wave / 4) : G.wave); big(b, 150);
    k_note("wave %d starts: %d marchers, scores %d %d, ships left %d %d", G.wave, G.total, G.p[0].score, G.p[1].score, G.p[0].lives, G.p[1].lives);
}
static void pace(void) {                                     // how hard the band plays, and how fast, follows how few are left
    int f = frac_alive(), lv = f > 205 ? 0 : f > 141 ? 1 : f > 77 ? 2 : f > 26 ? 3 : 4;
    if (!G.boss.on && G.alive <= 3) lv = 4;
    if (quiet()) return;
    if (lv > SQ.want) { SQ.want = lv; G.spot = 150; flash(60); k_note("the band steps up to level %d", lv); }
    int b0 = 112 + 4 * (G.wave > 10 ? 10 : G.wave), b1 = b0 + 60; SQ.bpm_to = (b0 + (b1 - b0) * (256 - f) / 256) * 16;
}
static void title_enter(void);
static void game_frame(void) {
    if (G.freeze > 0) { G.freeze--; return; }
    G.t++;
    for (int i = 0; i < NARC; i++) if (G.arc[i].t > 0) G.arc[i].t--;
    for (int i = 0; i < NPOP; i++) if (G.pop[i].t > 0) { G.pop[i].t--; G.pop[i].y--; }
    if (G.big_t > 0) G.big_t--;
    int target = 0;
    if (G.phase == PH_INTRO) {                               // the lights come up, the drummer counts four, and it starts
        if (G.reveal < 256) G.reveal += 2; target = G.reveal;
        boss_frame();
        if (G.t == 40) music(SQ_COUNT);
        if (G.state == ST_PLAY ? (SQ.mode == SQ_PLAY && !SQ.mode_to && G.t > 60) : G.t > 150) { G.phase = PH_LIVE; G.t = 0; G.reveal = 256; flash(160); }
        for (int k = 0; k < 2; k++) ship_frame(k);
    } else if (G.phase == PH_LIVE) {
        pace(); target = frac_alive();
        march_frame(); boss_frame(); divers_frame(); bombs_frame(); comet_frame(); pick_frame();
        for (int k = 0; k < 2; k++) ship_frame(k);
        int left = 0; for (int k = 0; k < 2; k++) if (G.p[k].in && (G.p[k].alive || G.p[k].lives > 0)) left++;
        if (!left) { k_note("game over in wave %d, scores %d %d", G.wave, G.p[0].score, G.p[1].score); G.phase = PH_OVER; G.t = 0; music(SQ_OVER); k_hum(0, 600, 0, 128); k_hum(3, 110, 0, 128);
            int best = 0; for (int k = 0; k < 2; k++) if (G.p[k].in && G.p[k].score > best) best = G.p[k].score;
            if (G.state == ST_PLAY && !K.demo) { int nb = best > SV.best; if (nb) SV.best = best; if (G.wave > SV.wave) SV.wave = G.wave; k_save(); char b[40]; k_num(k_put(b, nb ? "A NEW BEST " : "SCORE "), best); k_say("GAME OVER", b, 600, C_BONE); }
        } else if (!G.boss.on && G.alive <= 0 && !divers_out()) {   // the last light is out
            k_note("wave %d put out at level %d, %d bpm", G.wave, SQ.level, SQ.bpm / 16); G.phase = PH_DARK; G.t = 0; G.freeze = 14; music(SQ_SILENT); k_hum(0, 600, 0, 128);
            for (int i = 0; i < NBOMB; i++) if (G.bomb[i].on) { G.bomb[i].on = 0; part_burst(G.bomb[i].x >> 8, G.bomb[i].y >> 8, C_RED, 4, 600, 0); }
            for (int k = 0; k < 2; k++) { G.p[k].solo = 0; } k_hum(3, 110, 0, 128); }
    } else if (G.phase == PH_DARK) {                         // a held breath in the dark, with the band stopped dead
        for (int k = 0; k < 2; k++) ship_frame(k);
        if (G.t >= 52) { G.phase = PH_CLEAR; G.t = 0; music(SQ_CLEAR); big("BLACKOUT", 84); G.spot = 0; G.flash_wait = 0; flash(300); G.bonus = 250 * G.wave;
            for (int x = 20; x < SW; x += 40) fire_add(x, 255);
            for (int k = 0; k < 2; k++) if (G.p[k].in && (G.p[k].alive || G.p[k].lives > 0)) { G.p[k].score += G.bonus; k_boom(G.p[k].x >> 8, SHIP_Y, PCOL[k], 260); }
        }
    } else if (G.phase == PH_CLEAR) {
        for (int k = 0; k < 2; k++) ship_frame(k);
        // The word stands alone in the dark first; then the stage lamps come on and the fireworks go up. One after the other,
        // because all at once took the frame past what the cabinet shows on time and the sound stuttered (docs/KIT.md, Speed).
        if (G.t == 66) { G.spot = 256; flash(120); }
        if (G.t >= 70 && G.t < 186 && (G.t % 10) == 0) { int x = k_vrr(80, SW - 80); int y = k_vrr(90, 380); blast(x, y, (int)(k_vrnd() % C_NCOL), 2); }
        if (G.t > 160) G.spot = G.spot * 15 / 16;
        if (G.t >= 215) { if (quiet()) title_enter(); else { G.wave++; wave_start(); } }
    } else {
        if (G.state == ST_TITLE) { if (G.t > 200) title_enter(); }
        else if (G.t > 620 || (G.t > 150 && ((K.hit[0] | K.hit[1]) & (P_ANY | P_START)))) title_enter();
    }
    G.lum += (target - G.lum + (target > G.lum ? 7 : 0)) / 8;
}
static void title_enter(void) {
    int sel = G.sel, was = G.state; memset(&G, 0, sizeof G); G.sel = sel; G.state = ST_TITLE; K.msg_t = 0; k_fx_clear(); part_clear();
    G.wave = 1 + (int)(k_rnd() % 3u); G.ai_lazy = 2; ship_reset(0, 1, 0); wave_start(); G.big_t = 0; G.reveal = 200;
    if (was != ST_TITLE || SQ.mode != SQ_TITLE) { seq_mode(SQ_TITLE); SQ.bpm_to = 96 * 16; }
    bo_mf.gain = 190; k_hum(0, 600, 0, 128); k_hum(3, 110, 0, 128);
}
static void start_game(int mode, int who) {
    int sel = G.sel; memset(&G, 0, sizeof G); G.sel = sel; G.state = ST_PLAY; G.mode = mode; G.wave = 1; G.ai_lazy = K.demo ? 2 : 5; K.msg_t = 0; k_fx_clear(); part_clear(); bo_mf.gain = 220;
    if (K.demo) { ship_reset(0, 1, 0); ship_reset(1, mode != M_ONE, 0); }
    else if (mode == M_ONE) ship_reset(who, 1, 1); else if (mode == M_TWO) { ship_reset(0, 1, 1); ship_reset(1, 1, 1); } else { ship_reset(who, 1, 1); ship_reset(!who, 1, 0); }
    if (G.p[0].in && G.p[1].in) { G.p[0].x = 360 << 8; G.p[1].x = 600 << 8; }
    wave_start();
}
// The floor is the kit's plain grid, which costs nothing extra; the net on springs cost 2 ms a frame on the cabinet and
// pushed the game past what the cabinet can show on time (docs/KIT.md, Speed). pic.c makes the grid jump on the kick.
static void g_init(void) { K.grid = 40; K.smear = 2; k_snd_game = bo_synth; seq_reset(); pic_init(); G.state = ST_PLAY; title_enter(); }
static void g_frame(void) {
    seq_frame();
    if (SQ.hit & F_KICK) { G.pulse = 256; k_net_push(480, 820, 380, 620); G.fire = 255; }
    G.pulse -= (G.pulse >> 3) + (G.pulse > 0); G.fire -= (G.fire >> 4) + (G.fire > 0); G.flash -= (G.flash >> 3) + (G.flash > 0); if (G.flash_wait > 0) G.flash_wait--;
    if (!G.p[0].solo && !G.p[1].solo && G.phase != PH_CLEAR) G.spot -= (G.spot >> 4) + (G.spot > 0);
    part_frame();
    if (G.state == ST_TITLE) {
        game_frame();
        int c = k_menu_frame(&BO_MENU, &G.sel), who = (K.hit[1] & (P_ANY | P_START)) && !(K.hit[0] & (P_ANY | P_START)) ? 1 : 0;
        if (c >= 0) start_game(c, who);
        return;
    }
    if (k_held_start()) { title_enter(); return; }
    if (G.mode == M_JUKE) {                                  // K_MODE=9: nothing but the band, for listening to it
        if ((SQ.hit & F_BAR) && (SQ.pos & 127) == 65 && G.juke) seq_solo(SOLO_STEPS);
        return; }
    // a second player can walk up at any time: a press on the idle side puts a ship in, or takes the computer's
    if (!K.demo && G.phase != PH_OVER) for (int k = 0; k < 2; k++) if ((K.hit[k] & (P_ANY | P_START)) && !G.p[k].human) {
        if (!G.p[k].in) { ship_reset(k, 1, 1); G.p[k].x = (k ? 600 : 360) << 8; k_boom(G.p[k].x >> 8, SHIP_Y, PCOL[k], 240); sfx(3, 587, 1175, 500, 110, G.p[k].x >> 8); } else { G.p[k].human = 1; G.p[k].ai = 0; G.p[k].held = 1; } }
    game_frame();
}
static void g_demo(int mode, int arg) {                      // K_MODE: 0 one ship, 1 two, 3 two ships from wave K_ARG, 9 the band alone at level K_ARG (add 10 for the headliner's riffs, 100 for a solo)
    if (mode == 9) { int sel = G.sel; memset(&G, 0, sizeof G); G.sel = sel; G.state = ST_PLAY; G.mode = M_JUKE; G.juke = arg >= 100; arg %= 100; SQ.want = arg % 10 > 4 ? 4 : arg % 10; SQ.want_boss = arg >= 10; SQ.bpm_to = (116 + 16 * SQ.want) * 16; bo_mf.gain = 256; seq_mode(SQ_JUKE); return; }
    start_game(mode == 0 ? M_ONE : M_TWO, 0); if (mode == 3 && arg > 1) { G.wave = arg; wave_start(); }
}
static u32 g_sum(void) {
    u32 h = K.rng ^ (u32)G.fx ^ ((u32)G.fy * 31u) ^ ((u32)G.alive * 7919u) ^ ((u32)G.wave << 20) ^ SQ.frac ^ ((u32)SQ.pos << 8);
    for (int k = 0; k < 2; k++) { const Ship *p = &G.p[k]; h = h * 31 + (u32)p->x; h = h * 31 + (u32)p->score; h = h * 31 + (u32)(p->lives * 4 + p->alive * 2 + p->in); h = h * 31 + (u32)p->meter; }
    for (int i = 0; i < NBOMB; i++) if (G.bomb[i].on) h = h * 31 + (u32)G.bomb[i].x + (u32)G.bomb[i].y;
    return h + (u32)G.boss.cells * 13u + (u32)G.phase;
}
const KitGame kit_game = { "Blackout", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, &SV, sizeof SV };
