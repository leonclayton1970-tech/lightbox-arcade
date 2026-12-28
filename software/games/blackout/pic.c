// Blackout: the picture. Everything here is only looked at; none of it feeds the rules.
#include "bo.h"

// ---- the marchers: each a matrix of lamps, seven across and five down, in two poses
static const char *const GLYPH[5][2][5] = {
    { { ".......", ".......", ".......", ".......", "......." }, { ".......", ".......", ".......", ".......", "......." } },
    { { "X.....X", "XX.X.XX", "XXXXXXX", ".X.X.X.", "......." }, { ".......", "X..X..X", "XXXXXXX", "XX.X.XX", "X.....X" } },     // a grunt: wings up, wings down
    { { ".XXXXX.", "XXXXXXX", "X..X..X", "XXXXXXX", ".X.X.X." }, { ".XXXXX.", "XXXXXXX", "X..X..X", ".XXXXX.", "X.X.X.X" } },     // a bomber: a skull, the jaw working
    { { "X..X..X", "XX.X.XX", "XXXXXXX", "X.XXX.X", ".XX.XX." }, { ".X.X.X.", "XX.X.XX", "XXXXXXX", "X.XXX.X", "XX...XX" } },     // an elite: a crown
    { { "X.....X", "XX...XX", ".XXXXX.", "..XXX..", "...X..." }, { ".X...X.", "XX...XX", ".XXXXX.", "..XXX..", "...X..." } } };  // a diver: a blade
static struct { int n; signed char dx[35], dy[35]; } GL[5][2];
static void lamp_inv(int type, int f, int x, int y, int r, int g, int b) { for (int i = 0; i < GL[type][f].n; i++) { int px = x + GL[type][f].dx[i], py = y + GL[type][f].dy[i]; k_px(px, py, r, g, b); k_px(px + 1, py, r, g, b); k_px(px, py + 1, r, g, b); k_px(px + 1, py + 1, r, g, b); } }
static void draw_inv(int type, int f, int x, int y, int col, int a) { for (int i = 0; i < GL[type][f].n; i++) k_cell(x + GL[type][f].dx[i], y + GL[type][f].dy[i], col, a); }

// ---- sparks, embers and lamps knocked loose
#define NPART 1500
typedef struct { s32 x, y, vx, vy; s16 life, life0; u8 col, kind; } Part;
static Part pt[NPART]; static int pt_next;
void part(int x8, int y8, int vx8, int vy8, int life, int col, int kind) {
    Part *p = &pt[pt_next]; pt_next = (pt_next + 1) % NPART;
    p->x = x8; p->y = y8; p->vx = vx8; p->vy = vy8; p->life = p->life0 = (s16)(life < 1 ? 1 : life); p->col = (u8)col; p->kind = (u8)kind;
}
void part_burst(int x, int y, int col, int n, int speed, int kind) {
    for (int i = 0; i < n; i++) { int a = k_vrr(0, 1023); int s = k_vrr(speed / 4, speed); int life = k_vrr(18, 46); part(x * 256, y * 256, k_cos(a) * s >> 12, k_sin(a) * s >> 12, life, col, kind); }
}
void glyph_burst(int type, int f, int x, int y, int col, int up) {
    for (int i = 0; i < GL[type][f].n; i++) { int dx = GL[type][f].dx[i], dy = GL[type][f].dy[i]; int rx = k_vrr(-260, 260); int ry = k_vrr(-260, 260); int life = k_vrr(45, 100);
        part((x + dx) * 256, (y + dy) * 256, dx * 34 + rx, dy * 34 + ry - (up ? 520 : 0), life, col, 2); }
}
void part_clear(void) { memset(pt, 0, sizeof pt); }
void part_frame(void) {
    for (int i = 0; i < NPART; i++) { Part *p = &pt[i]; if (p->life <= 0) continue;
        p->life--; if (p->kind) p->vy += p->kind == 2 ? 22 : 30; p->x += p->vx; p->y += p->vy; p->vx -= p->vx >> (p->kind ? 6 : 5); if (!p->kind) p->vy -= p->vy >> 5;
        if (p->kind && p->y >= (FLOOR_Y + 30) << 8) { fire_add(p->x >> 8, p->kind == 2 ? 110 : 40); p->life = 0; } }
}

// ---- the fire along the floor: a strip of heat, each cell the mean of the cells under it less a little, so heat
// put in at the bottom climbs and thins. Half the light grid's width; red and green planes only.
#define FC (TW / 2)
#define FR 34
static u8 heat[FR + 2][FC + 2], seed[FC + 2], pal[3][256]; static u32 frng = 99u;
void fire_add(int x, int amount) {
    int c = (x + MARGIN) / 4 + 1;
    for (int d = -3; d <= 3; d++) { int q = c + d; if (q < 1 || q > FC) continue; int v = seed[q] + amount * (4 - k_abs(d)) / 4; seed[q] = (u8)(v > 255 ? 255 : v); }
}
static void fire_lights(void) {
    if (G.state == ST_TITLE) return;                         // no fire behind the menu: the title is the costliest screen
    int base = (G.state == ST_TITLE ? 22 : G.phase == PH_DARK ? 0 : 26 + SQ.level * 7) + G.fire / 9 + G.spot / 8;
    for (int x = 1; x <= FC; x++) { frng = frng * 1664525u + 1013904223u; int v = seed[x] + ((frng >> 20 & 7) ? base / 2 : base * 3); seed[x] = (u8)(seed[x] - (seed[x] >> 3) - (seed[x] > 0)); heat[FR][x] = heat[FR + 1][x] = (u8)(v > 255 ? 255 : v); }
    u8 *pr = k_plane(0), *pg = k_plane(1), *pb = k_plane(2);
    for (int y = 0; y < FR; y++) { u8 *o = heat[y]; const u8 *a = heat[y + 1], *b = heat[y + 2]; int i0 = (364 - FR + y) * TW;
        for (int x = 1; x <= FC; x++) { frng = frng * 1664525u + 1013904223u; int v = ((a[x - 1] + a[x] + a[x + 1] + b[x]) >> 2) - (int)(frng >> 29); if (v < 0) v = 0; o[x] = (u8)v;
            if (v < 6) continue;
            int i = i0 + 2 * (x - 1), r = pr[i] + pal[0][v], g = pg[i] + pal[1][v]; pr[i] = pr[i + 1] = (u8)(r > 255 ? 255 : r); pg[i] = pg[i + 1] = (u8)(g > 255 ? 255 : g);
            if (pal[2][v]) { int bl = pb[i] + pal[2][v]; pb[i] = pb[i + 1] = (u8)(bl > 255 ? 255 : bl); } } }
    // its glow on the room: a few wide slabs, as bright as the fire under them
    for (int s = 0; s < 16; s++) { int sum = 0; for (int x = 1 + s * 15; x < 16 + s * 15; x++) sum += heat[FR - 4][x] + heat[FR - 10][x]; int a = sum / 30; if (a > 4) k_hrow(s * 60 - 8, s * 60 + 52, SH - 10, C_AMBER, a > 110 ? 110 : a, 700); }
}
void pic_init(void) {
    for (int t = 1; t < 5; t++) for (int f = 0; f < 2; f++) { GL[t][f].n = 0;
        for (int r = 0; r < 5; r++) for (int c = 0; c < 7; c++) if (GLYPH[t][f][r][c] == 'X') { int n = GL[t][f].n++; GL[t][f].dx[n] = (signed char)((c - 3) * 7); GL[t][f].dy[n] = (signed char)((r - 2) * 7); } }
    for (int h = 0; h < 256; h++) { pal[0][h] = (u8)(h < 110 ? h * 100 / 110 : 100); pal[1][h] = (u8)(h < 60 ? 0 : h > 210 ? 90 : (h - 60) * 90 / 150); pal[2][h] = (u8)(h < 200 ? 0 : (h - 200)); }
}

// a broken line between two places, different every other frame: lightning
static void bolt(int x0, int y0, int x1, int y1, int col, int a, int wide, int seed_, int sharp) {
    int dx = x1 - x0, dy = y1 - y0, len = k_abs(dx) + k_abs(dy), n = len / 44 + 2, px = x0, py = y0; u32 h = (u32)seed_ * 2654435761u + (K.tick >> 1) * 40503u;
    for (int i = 1; i <= n; i++) { h = h * 1664525u + 1013904223u; int j = i == n ? 0 : (int)(h >> 16) % (2 * wide + 1) - wide; h = h * 1664525u + 1013904223u; int j2 = i == n ? 0 : (int)(h >> 16) % (2 * wide + 1) - wide;
        int qx = x0 + dx * i / n + (k_abs(dy) > k_abs(dx) ? j : j2 / 3), qy = y0 + dy * i / n + (k_abs(dy) > k_abs(dx) ? j2 / 3 : j);
        if (sharp) k_core(px, py, qx, qy, col, a); else k_rope(px, py, qx, qy, col, a);
        px = qx; py = qy; }
}
static const int SPOTX[4] = { 120, 360, 600, 840 }, SPOTC[4] = { C_VIOLET, C_AMBER, C_BLUE, C_GREEN };

void g_lights(void) {
    int lum = G.lum, fl = G.flash > 256 ? 256 : G.flash, quiet = G.state == ST_TITLE;
    K.base[0] = (u16)(5 + 34 * lum / 256 + 170 * fl / 256); K.base[1] = (u16)(7 + 58 * lum / 256 + 150 * fl / 256); K.base[2] = (u16)(12 + 150 * lum / 256 + 140 * fl / 256);
    K.persist = G.mode == M_JUKE ? 0 : 118; K.beat = G.pulse; K.grid_y = G.pulse * G.pulse * 7 >> 16;      // the floor jumps with the kick drum and settles
    if (G.mode == M_JUKE) { fire_lights(); k_glow_text(250, "THE BAND", C_BONE, 120 + G.pulse / 3); return; }
    fire_lights();
    // the barricades: bars of light
    for (int i = 0; i < NBAR; i++) for (int r = 0; r < BH; r++) { int bx = bar_x(i), c = 0;
        while (c < BW) { if (!G.bar[i][r][c]) { c++; continue; } int c1 = c; while (c1 + 1 < BW && G.bar[i][r][c1 + 1]) c1++;
            k_hrow(bx + c * BCELL, bx + c1 * BCELL + BCELL - 1, BAR_Y + r * BCELL + 3, C_BLUE, quiet ? 26 : 54, 200); c = c1 + 1; } }
    // the marchers: the only light there is, brighter on the beat
    if (!G.boss.on) for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) { const Slot *s = &G.s[r][c]; if (!s->type || s->away) continue;
        int up = G.reveal - r * 34; if (up <= 0) continue; if (up > 52) up = 52;
        int a = (70 + G.pulse * 56 / 256) * up / 52, col = inv_col(s->type); if (quiet) continue;        // behind the menu: the lamp middles only, the title is the costliest screen
        if (s->type == T_ELITE && s->hp < 2) a = a * 5 / 8 + ((K.tick >> 1) & 1) * 16;
        if (s->flash) { col = C_BONE; a = 260; }
        draw_inv(s->type, G.anim, slot_x(c), slot_y(r), col, a); }
    if (!G.boss.on && G.alive && G.phase == PH_LIVE) { int low = -1; for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) if (G.s[r][c].type && !G.s[r][c].away) low = r;      // the line they must not reach, shown when they are near it
        if (low >= 0 && slot_y(low) > LAND_Y - 110) k_hrow(0, SW - 1, LAND_Y + 18, C_RED, 30 + G.pulse / 4 + (slot_y(low) - (LAND_Y - 110)) / 2, 300); }
    for (int i = 0; i < NDIVE; i++) { const Diver *d = &G.dv[i]; if (d->on) { draw_inv(T_DIVER, (K.tick >> 3) & 1, d->x >> 8, d->y >> 8, C_RED, 150); k_emit((d->x >> 8), (d->y >> 8) - 18, C_RED, 200); } }
    // the headliner: lamps, armour paler, guns red, the heart beating
    if (G.boss.on) { const Boss *b = &G.boss;
        for (int r = 0; r < BSH; r++) for (int c = 0; c < BSW; c++) { int kind = b->kind[r][c]; if (!kind) continue; int x = boss_cx(c), y = boss_cy(r);
            int col = kind == 1 ? C_AMBER : kind == 2 ? C_BONE : C_RED, a = kind == 4 ? 120 + G.pulse / 2 : kind == 2 ? 46 + b->hp[r][c] * 22 : kind == 3 ? 130 : 78 + G.pulse / 6;
            if (b->flash[r][c]) { col = C_BONE; a = 300; } if (G.phase == PH_INTRO) a = a * G.reveal / 256;
            k_cell(x - 3, y - 3, col, a); k_cell(x + 3, y - 3, col, a); k_cell(x - 3, y + 3, col, a); k_cell(x + 3, y + 3, col, a); }
        if (!b->dying && b->bt >= 32 && b->bt < 60) { int x = b->beam_x, y0 = boss_cy(BSH - 1) + 10;
            if (b->bt < 48) { if ((K.tick & 7) < 5) k_line(x, y0, x, FLOOR_Y, C_RED, 150); }
            else if (b->bt < 52) k_rope(x, y0, x, FLOOR_Y, C_RED, (K.tick & 2) ? 380 : 120);
            else { for (int j = -2; j <= 2; j++) k_rope(x + j * 9, y0, x + j * 9, FLOOR_Y + 30, j ? C_RED : C_BONE, 520 - k_abs(j) * 120); bolt(x, y0, x, FLOOR_Y, C_BONE, 300, 26, 77, 0); k_blob(x, FLOOR_Y, C_BONE, 500, 9); } } }
    if (G.comet.on) { int x = G.comet.x >> 8; k_blob(x, 62, C_BONE, 420, 5); k_ring(x, 62, 16 + (int)(K.tick & 7), C_BLUE, 150); }
    if (G.pick.on) { int x = (G.pick.x >> 8) + (k_sin((int)K.tick * 12) * 24 >> 12), y = G.pick.y >> 8; k_ring(x, y, 17, C_BONE, 230); k_blob(x, y, G.pick.kind == PW_SHIELD ? C_BLUE : C_AMBER, 260, 4); }
    for (int i = 0; i < NBOMB; i++) { const Bomb *b = &G.bomb[i]; if (b->on) { int x = b->x >> 8, y = b->y >> 8; k_blob(x, y, C_RED, 400, 2); if (b->kind == 2) k_cell(x, y - 6, C_AMBER, 200); else if (b->kind == 1) k_ring(x, y, 7, C_RED, 150); } }
    for (int k = 0; k < 2; k++) { const Ship *p = &G.p[k]; if (!p->in) continue; int x = p->x >> 8;
        for (int i = 0; i < NSHOT; i++) if (p->shot[i].on) { int sx = p->shot[i].x >> 8, sy = p->shot[i].y >> 8; k_rope(sx, sy, sx, sy + 22, PCOL[k], p->pw == PW_PIERCE ? 420 : 280); }
        if (!p->alive) continue;
        if (p->inv && (K.tick & 4) && !p->solo) continue;
        k_blob(x, SHIP_Y, PCOL[k], 330, 5); k_cell(x - 9, SHIP_Y + 16, PCOL[k], 120 + (int)(K.tick * 53u % 90u)); k_cell(x + 9, SHIP_Y + 16, PCOL[k], 120 + (int)(K.tick * 37u % 90u));
        if (p->shield) k_ring(x, SHIP_Y, 30 + (int)((K.tick >> 2) & 1), C_BLUE, 230);
        if (p->recoil) k_blob(x, SHIP_Y - 22, C_BONE, p->recoil * 70, 3);
        if (p->meter >= METER && !p->solo && (K.tick & 8)) k_ring(x, SHIP_Y, 36, PCOL[k], 150);
        if (p->solo) {                                       // the solo: a column of lightning from the ship to the top of the room
            k_rope(x, SHIP_Y - 20, x, -8, C_BONE, 520); k_rope(x - 7, SHIP_Y - 20, x - 7, -8, PCOL[k], 360); k_rope(x + 7, SHIP_Y - 20, x + 7, -8, PCOL[k], 360);
            bolt(x, SHIP_Y - 20, x, -8, PCOL[k], 330, 30, 11 + k, 0); bolt(x, SHIP_Y - 20, x, -8, C_BONE, 260, 44, 23 + k, 0); bolt(x, SHIP_Y - 20, x, -8, PCOL[k], 200, 64, 37 + k, 0);
            k_blob(x, SHIP_Y - 8, C_BONE, 600, 9); } }
    for (int i = 0; i < NARC; i++) if (G.arc[i].t > 0) { const Arc *a = &G.arc[i]; bolt(a->x0, a->y0, a->x1, a->y1, a->col, a->t * 44, 16, 50 + i, 0); k_blob(a->x1, a->y1, C_BONE, a->t * 40, 4); }
    for (int i = 0; i < NPART; i++) { const Part *p = &pt[i]; if (p->life <= 0) continue; int a = p->life * 3 > p->life0 ? 256 : p->life * 768 / p->life0;
        if (p->kind == 2) k_cell(p->x >> 8, p->y >> 8, p->col, a * 150 >> 8); else k_emit(p->x >> 8, p->y >> 8, p->col, p->kind ? a : a * 340 >> 8); }
    // the stage lamps: only when the band has earned them (a solo, a wave put out)
    if (G.spot > 8) for (int i = 0; i < 4; i++) { int ex = SPOTX[i] + (k_sin((int)K.tick * (5 + i) + i * 300) * 330 >> 12), a = G.spot * 46 >> 8;
        for (int j = -1; j <= 1; j += 2) k_line(SPOTX[i], -6, ex + j * 13, FLOOR_Y + 40, SPOTC[i], a);   /* two lines a lamp: a third cost a third more */ k_blob(SPOTX[i], 0, SPOTC[i], G.spot, 5); }
    if (quiet) k_menu_lights("BLACKOUT");
    else if (G.big_t > 0) { int a = G.big_t > 30 ? 250 : G.big_t * 8, shown = G.phase == PH_CLEAR || G.phase == PH_INTRO;
        if (shown) k_glow_text_at((SW - k_text_w(2, G.big)) / 2 + (G.big_t > 135 ? (int)(K.tick * 7919u % 9u) - 4 : 0), G.phase == PH_CLEAR ? 220 : 380, G.big, G.phase == PH_CLEAR ? C_BONE : G.boss.on ? C_RED : C_BONE, a); }
}

static void hud(int k) {
    const Ship *p = &G.p[k]; char b[48], *e; int left = k == 0, x = left ? 30 : SW - 30, y = 16, col = PCOL[k], d = left ? 1 : -1;
    if (!p->in) { if (G.state == ST_PLAY && !K.demo && G.phase != PH_OVER && (K.tick & 32)) { const char *s = k ? "PLAYER 2: PRESS A BUTTON TO JOIN" : "PLAYER 1: PRESS A BUTTON TO JOIN"; if (left) k_text(0, x, y, s, col, 120); else k_text_right(0, x, y, s, col, 120); } return; }
    k_num(b, p->score); if (left) k_text(1, x, y - 6, b, col, 240); else k_text_right(1, x, y - 6, b, col, 240);
    for (int i = 0; i < p->lives; i++) k_pip(x + d * (8 + i * 18), y + 50, col, 1);
    int mw = p->solo ? p->solo * 150 / SOLO_STEPS : p->meter * 150 / METER, mx = left ? x + 100 : x - 100 - 150, full = p->meter >= METER;
    for (int j = 0; j < 5; j++) { k_seg(mx, y + 46 + j, mx + mw, y + 46 + j, full || p->solo ? C_BONE : col, full ? ((K.tick & 8) ? 256 : 120) : 200); }
    k_seg(mx, y + 53, mx + 150, y + 53, col, 90); k_seg(mx + 150, y + 44, mx + 150, y + 53, col, 90);
    if (full || p->solo) { const char *w = p->solo ? "SOLO" : "SOLO READY"; if (left) k_text(0, mx + 160, y + 34, w, C_BONE, (K.tick & 8) ? 255 : 140); else k_text_right(0, mx - 10, y + 34, w, C_BONE, (K.tick & 8) ? 255 : 140); }
    int m = mult_of(p);
    e = b; if (m > 1) { *e++ = 'X'; e = k_num(e, m); *e++ = ' '; *e++ = ' '; } if (p->pw) { e = k_put(e, PWNAME[p->pw]); *e++ = ' '; e = k_num(e, (p->pw_t + 59) / 60); } else if (p->shield) e = k_put(e, "SHIELD"); *e = 0;
    if (b[0]) { if (left) k_text(0, x, y + 62, b, m > 4 ? C_AMBER : C_BONE, 220); else k_text_right(0, x, y + 62, b, m > 4 ? C_AMBER : C_BONE, 220); }
    if (!p->human && !K.demo && G.state == ST_PLAY && (p->alive || p->lives > 0)) { if (left) k_text(0, x, SH - 44, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", col, 120); else k_text_right(0, x, SH - 44, "COMPUTER. PRESS A BUTTON TO TAKE OVER.", col, 120); }
}
void g_sharp(void) {
    char b[48], *e; int quiet = G.state == ST_TITLE;
    // stars that fall faster as the band speeds up
    for (int i = 0; i < 70; i++) { u32 h = (u32)(i + 1) * 2654435761u; int sp = 1 + (int)(h >> 29), x = (int)((h >> 8) % SW), y = (int)(((h >> 4) % 640u + (K.tick * (u32)sp * (u32)(SQ.bpm / 480) >> 3)) % 640u) + 10, v = 26 + (int)(h >> 26); k_px(x, y, v, v, v + 20); if (G.spot > 60) k_px(x, y - 2, v / 2, v / 2, v / 2 + 10); }
    if (G.mode == M_JUKE) { e = k_num(k_put(b, "LEVEL "), SQ.level); k_text_mid(1, 420, b, C_BONE, 200); k_text_mid(0, 480, SQ.boss ? "THE HEADLINER'S RIFFS" : "THE MARCH", C_BONE, 150); return; }
    // each lamp of a marcher has a hot middle, so the shapes stay crisp inside their glow
    if (!G.boss.on) for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) { const Slot *s = &G.s[r][c]; if (!s->type || s->away) continue;
        int up = G.reveal - r * 34; if (up <= 0) continue; if (up > 52) up = 52;
        int a = (190 + G.pulse * 66 / 256) * up / 52, col = s->flash ? C_BONE : inv_col(s->type); if (quiet) a = a / 4; if (s->type == T_ELITE && s->hp < 2) a = a * 5 / 8;
        lamp_inv(s->type, G.anim, slot_x(c), slot_y(r), k_col8(col, 0) * a >> 8, k_col8(col, 1) * a >> 8, k_col8(col, 2) * a >> 8); }
    for (int i = 0; i < NDIVE; i++) if (G.dv[i].on) lamp_inv(T_DIVER, (K.tick >> 3) & 1, G.dv[i].x >> 8, G.dv[i].y >> 8, 255, 110, 100);
    if (G.boss.on) for (int r = 0; r < BSH; r++) for (int c = 0; c < BSW; c++) { int kind = G.boss.kind[r][c]; if (!kind) continue; int x = boss_cx(c), y = boss_cy(r), col = G.boss.flash[r][c] ? C_BONE : kind == 1 ? C_AMBER : kind == 2 ? C_BONE : C_RED, a = kind == 4 ? 160 + G.pulse / 3 : 150; if (G.phase == PH_INTRO) a = a * G.reveal / 256;
        int cr = k_col8(col, 0) * a >> 8, cg = k_col8(col, 1) * a >> 8, cb = k_col8(col, 2) * a >> 8; for (int v = -4; v <= 3; v++) { k_px(x - 4, y + v, cr, cg, cb); k_px(x + 3, y + v, cr, cg, cb); k_px(x + v, y - 4, cr, cg, cb); k_px(x + v, y + 3, cr, cg, cb); } }
    for (int i = 0; i < NBOMB; i++) if (G.bomb[i].on) k_dot(G.bomb[i].x >> 8, G.bomb[i].y >> 8, C_BONE, 256);
    if (G.comet.on) k_flare(G.comet.x >> 8, 62, C_BONE, 256);
    if (G.pick.on) { int x = (G.pick.x >> 8) + (k_sin((int)K.tick * 12) * 24 >> 12), y = G.pick.y >> 8; char s[2] = { PWNAME[G.pick.kind][0], 0 }; k_text(0, x - k_text_w(0, s) / 2 + K.view_x, y - 14, s, C_BONE, 255); k_circle(x, y, 17, C_BONE, 200); }
    if (G.boss.on && !G.boss.dying && G.boss.bt >= 52 && G.boss.bt < 60) bolt(G.boss.beam_x, boss_cy(BSH - 1) + 10, G.boss.beam_x, FLOOR_Y, C_BONE, 256, 18, 78, 1);
    for (int k = 0; k < 2; k++) { const Ship *p = &G.p[k]; if (!p->in) continue; int x = p->x >> 8, y = SHIP_Y + (p->recoil > 2 ? 2 : 0), c = PCOL[k];
        for (int i = 0; i < NSHOT; i++) if (p->shot[i].on) { int sx = p->shot[i].x >> 8, sy = p->shot[i].y >> 8; k_core(sx, sy, sx, sy + 20, c, 256); }
        if (!p->alive || (p->inv && (K.tick & 4) && !p->solo)) continue;
        k_core(x - 18, y + 12, x, y - 16, c, 256); k_core(x, y - 16, x + 18, y + 12, c, 256); k_core(x - 18, y + 12, x - 6, y + 5, c, 220); k_core(x - 6, y + 5, x + 6, y + 5, c, 220); k_core(x + 6, y + 5, x + 18, y + 12, c, 220);
        k_flare(x, y - 12, c, 256);
        if (p->solo) { bolt(x, SHIP_Y - 20, x, -8, C_BONE, 256, 30, 11 + k, 1); k_flare(x, y - 30, C_BONE, 256); } }
    for (int i = 0; i < NARC; i++) if (G.arc[i].t > 0) bolt(G.arc[i].x0, G.arc[i].y0, G.arc[i].x1, G.arc[i].y1, C_BONE, G.arc[i].t * 28, 16, 50 + i, 1);
    for (int i = 0; i < NPART; i++) { const Part *p = &pt[i]; if (p->life <= 0 || p->kind == 2) continue; int a = p->life * 3 > p->life0 ? 200 : p->life * 600 / p->life0; k_px(p->x >> 8, p->y >> 8, a, a * 3 / 4, a / 2); }
    for (int i = 0; i < NPOP; i++) if (G.pop[i].t > 0) { if (G.pop[i].val < 0) { b[0] = 'X'; k_num(b + 1, -G.pop[i].val); } else k_num(b, G.pop[i].val); k_text(0, G.pop[i].x - k_text_w(0, b) / 2 + K.view_x, G.pop[i].y - 30, b, G.pop[i].col, G.pop[i].t > 20 ? 255 : G.pop[i].t * 12); }
    if (quiet) { k_menu_sharp(&BO_MENU, G.sel); e = k_num(k_put(b, "BEST "), SV.best); if (SV.wave) k_num(k_put(e, "   WAVE "), SV.wave); k_text(0, 30, 22, b, C_BONE, 130); return; }
    hud(0); hud(1);
    e = k_num(k_put(b, G.boss.on ? "HEADLINER " : "WAVE "), G.boss.on ? G.wave / 4 : G.wave); k_text_mid(0, 14, b, C_BONE, 170);
    e = k_num(k_put(b, "BEST "), SV.best); k_text_mid(0, 44, b, C_BONE, 110);
    if (G.phase == PH_CLEAR && G.t < 200) { e = k_num(k_put(b, "THE LAST LIGHT IS OUT. WAVE BONUS "), G.bonus); k_text_mid(0, 330, b, C_BONE, 220); }
    (void)e;
}
