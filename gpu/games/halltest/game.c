// halltest: a timing test on the engine, not a game, made before a first-person corridor game
// in flat-shaded faces with pictures for the creatures. What do the halls cost on the cabinet, and the pictures?
// A walk through a made-up maze of rooms and passages, the same thirty cells in every stage. Stages of 600 frames, so
// each falls in one of the engine's ten-second log windows:
//   set 1                                                   set 2 (HT_SET=2)
//   0 halls alone, no glow, only the cells seen            0 halls alone, every cell in range, in no order (no culling)
//   1 the same with the glow on and torches                1 halls alone, seen twice as far
//   2 halls and 40 pictures, cut out                       2 halls and 150 pictures, cut out
//   3 halls and 40 pictures, laid over                     3 halls and 150 pictures, laid over
//   4 halls and 12 pictures close up, cut out              4 halls and 12 pictures close up, laid over
//   5 everything: glow, 40 laid over, a weapon, words      5 halls, 40 cut out, a weapon, words, no glow (the lean game)
// The pictures are test cards made here (a figure in bands of colour), not art. Run with E_DEMO=1 E_FRAMES=3600.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "eng.h"

#define MW 48
#define CELL 2.0f
#define TALL 2.0f
#define EYE 1.0f
#define FOCAL 512.0f
#define MAXVIS 1400
#define MAXSP 150
typedef struct { const char *name; int glow, npic, cut, close, gun, far, all; } Stage;
static const Stage ST1[6] = {
    { "HALLS ALONE", 0, 0, 1, 0, 0, 12, 0 }, { "HALLS, GLOW AND TORCHES", 1, 0, 1, 0, 0, 12, 0 }, { "40 PICTURES, CUT OUT", 0, 40, 1, 0, 0, 12, 0 },
    { "40 PICTURES, LAID OVER", 0, 40, 0, 0, 0, 12, 0 }, { "12 CLOSE UP, CUT OUT", 0, 12, 1, 1, 0, 12, 0 }, { "EVERYTHING", 1, 40, 0, 0, 1, 12, 0 } };
static const Stage ST2[6] = {
    { "HALLS, EVERY CELL IN RANGE", 0, 0, 1, 0, 0, 12, 1 }, { "HALLS, SEEN TWICE AS FAR", 0, 0, 1, 0, 0, 24, 0 }, { "150 PICTURES, CUT OUT", 0, 150, 1, 0, 0, 12, 0 },
    { "150 PICTURES, LAID OVER", 0, 150, 0, 0, 0, 12, 0 }, { "12 CLOSE UP, LAID OVER", 0, 12, 0, 1, 0, 12, 0 }, { "THE LEAN GAME", 0, 40, 1, 0, 1, 12, 0 } };
static const Stage *ST = ST1;
static u8 map[MW][MW];                          // 1 wall, 0 open; [z][x]
static u16 seen[MW][MW], stamp;
static struct { u8 x, z; } vis[MAXVIS]; static int nvis;
static struct { int x, z; } tour[600]; static int ntour;
static struct { float x, z; int kind; } sp[MAXSP]; static int nsp;
static int stage = -1, t0, mostf, mostp; static float px, pz, yaw;
static u8 figs[256 * 128 * 4], gun[256 * 256 * 4]; static int sh_fig, sh_gun;
static u32 lcg = 12345; static int rnd(int n) { lcg = lcg * 1664525u + 1013904223u; return (int)((lcg >> 10) % (u32)n); }

static u32 shade(u32 rgb, float s) { if (s < 0) s = 0; if (s > 1) s = 1; int k = (int)(s * 256); return ((((rgb >> 16) & 255) * k >> 8) << 16) | ((((rgb >> 8) & 255) * k >> 8) << 8) | ((rgb & 255) * k >> 8); }
static void carve(int x0, int z0, int x1, int z1) { for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) if (x > 0 && z > 0 && x < MW - 1 && z < MW - 1) map[z][x] = 0; }
static int path(int ax, int az, int bx, int bz) {                // breadth first through the open cells; adds the cells after a to the tour
    static short from[MW * MW]; static short q[MW * MW]; int h = 0, t = 0; for (int i = 0; i < MW * MW; i++) from[i] = -1;
    q[t++] = (short)(az * MW + ax); from[az * MW + ax] = (short)(az * MW + ax);
    while (h < t) { int c = q[h++], x = c % MW, z = c / MW; if (x == bx && z == bz) break;
        static const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int k = 0; k < 4; k++) { int nx = x + d[k][0], nz = z + d[k][1]; if (map[nz][nx] || from[nz * MW + nx] >= 0) continue; from[nz * MW + nx] = (short)c; q[t++] = (short)(nz * MW + nx); } }
    if (from[bz * MW + bx] < 0) return 0;
    int rev[MW * MW], n = 0; for (int c = bz * MW + bx; c != az * MW + ax; c = from[c]) rev[n++] = c;
    while (n-- > 0 && ntour < 600) { tour[ntour].x = rev[n] % MW; tour[ntour].z = rev[n] / MW; ntour++; }
    return 1;
}
static void init(void) {
    const char *e = getenv("HT_SET"); if (e && atoi(e) == 2) ST = ST2;
    E.solid = 1; E.trail = 0; E.back = 0x000000; E.music = 0; E.glow_near = 0.8f; E.glow_wide = 1.4f;
    // the maze: nine rooms on a three by three plan, the middle one a wide hall with pillars, joined by passages
    memset(map, 1, sizeof map); int cx[9], cz[9];
    for (int r = 0; r < 9; r++) { int bx = (r % 3) * 16, bz = (r / 3) * 16, w = r == 4 ? 13 : 5 + rnd(6), h = r == 4 ? 11 : 5 + rnd(6), x0 = bx + 1 + rnd(15 - w), z0 = bz + 1 + rnd(15 - h);
        carve(x0, z0, x0 + w - 1, z0 + h - 1); cx[r] = x0 + w / 2; cz[r] = z0 + h / 2;
        if (r == 4) for (int z = z0 + 2; z < z0 + h - 1; z += 3) for (int x = x0 + 2; x < x0 + w - 1; x += 3) if (x != cx[r] || z != cz[r]) map[z][x] = 1; }
    static const int join[12][2] = { { 0, 1 }, { 1, 2 }, { 3, 4 }, { 4, 5 }, { 6, 7 }, { 7, 8 }, { 0, 3 }, { 3, 6 }, { 1, 4 }, { 4, 7 }, { 2, 5 }, { 5, 8 } };
    for (int j = 0; j < 12; j++) { int a = join[j][0], b = join[j][1], wide = j % 3 == 0;
        int x0 = cx[a] < cx[b] ? cx[a] : cx[b], x1 = cx[a] < cx[b] ? cx[b] : cx[a], z0 = cz[a] < cz[b] ? cz[a] : cz[b], z1 = cz[a] < cz[b] ? cz[b] : cz[a];
        carve(x0, cz[a], x1, cz[a] + wide); carve(cx[b], z0, cx[b] + wide, z1); }
    static const int order[] = { 3, 4, 5, 2, 1, 4, 7, 6, 3 }; tour[0].x = cx[3]; tour[0].z = cz[3]; ntour = 1;
    for (int i = 0; i + 1 < (int)(sizeof order / sizeof *order); i++) if (!path(cx[order[i]], cz[order[i]], cx[order[i + 1]], cz[order[i + 1]])) e_note("NO PATH between rooms %d and %d", order[i], order[i + 1]);
    // where the pictures stand: open cells near the first 34 cells of the walk, spread evenly
    static struct { u8 x, z; } near[MW * MW]; int nn = 0;
    for (int z = 1; z < MW - 1; z++) for (int x = 1; x < MW - 1; x++) { if (map[z][x]) continue; int ok = 0;
        for (int i = 2; i < 34 && i < ntour && !ok; i++) ok = abs(tour[i].x - x) <= 4 && abs(tour[i].z - z) <= 4 && (tour[i].x != x || tour[i].z != z);
        if (ok) { near[nn].x = (u8)x; near[nn].z = (u8)z; nn++; } }
    nsp = MAXSP; for (int i = 0; i < nsp; i++) { int k = nn ? (int)((long)i * nn / nsp) : 0; sp[i].x = ((float)near[k].x + 0.3f + 0.4f * (float)rnd(100) / 100) * CELL; sp[i].z = ((float)near[k].z + 0.3f + 0.4f * (float)rnd(100) / 100) * CELL; sp[i].kind = i & 3; }
    // the test cards: four figures 64 by 128, a head, a body and two legs in bands of colour; and a weapon 256 by 256
    static const u32 hue[4] = { 0xd04838, 0x48a058, 0x4878d0, 0xc8a040 };
    for (int f = 0; f < 4; f++) for (int y = 0; y < 128; y++) for (int x = 0; x < 64; x++) {
        float dx = (float)x - 31.5f, hy = (float)y - 20; int in = dx * dx + hy * hy < 17 * 17;
        if (y >= 36 && y < 86) in = fabsf(dx) < 24 - (float)(y - 36) * 0.12f + (f == 1 ? 5 : 0);
        if (y >= 86) in = fabsf(fabsf(dx) - 11) < 8;
        u8 *o = figs + ((size_t)y * 256 + (size_t)(f * 64 + x)) * 4; float s = 0.55f + 0.45f * (float)((y / 8) & 1) - 0.25f * fabsf(dx) / 32; u32 c = shade(hue[f], s);
        o[0] = (u8)(c >> 16); o[1] = (u8)(c >> 8); o[2] = (u8)c; o[3] = in ? 255 : 0; }
    for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) { float dx = fabsf((float)x - 127.5f), w = 26 + (float)y * 0.34f; int in = y > 30 && dx < w; float s = 0.9f - dx / w * 0.6f + 0.1f * (float)((y / 16) & 1);
        u8 *o = gun + ((size_t)y * 256 + (size_t)x) * 4; u32 c = shade(0x9098a8, s); o[0] = (u8)(c >> 16); o[1] = (u8)(c >> 8); o[2] = (u8)c; o[3] = in ? 255 : 0; }
    sh_fig = e_sheet(figs, 256, 128, 0); sh_gun = e_sheet(gun, 256, 256, 0);
    e_note("halltest set %d: walk of %d cells, %d places for pictures", ST == ST2 ? 2 : 1, ntour, nn);
}
static void frame(void) {
    int s = (int)(E.tick - 1) / 600 % 6;
    if (s != stage) { if (stage >= 0) e_note("stage %d (%s): most in a frame %d faces, %d pictures in view", stage, ST[stage].name, mostf, mostp);
        stage = s; t0 = (int)E.tick; mostf = mostp = 0; E.no_glow = !ST[s].glow; E.pic_cut = ST[s].cut; yaw = 0; e_note("stage %d begins: %s", s, ST[s].name); }
    float u = 1.0f + (float)((int)E.tick - t0) * 0.05f; int i = (int)u; float f = u - (float)i; if (i + 4 >= ntour) i = ntour - 5;
    px = ((float)tour[i].x + 0.5f + (float)(tour[i + 1].x - tour[i].x) * f) * CELL; pz = ((float)tour[i].z + 0.5f + (float)(tour[i + 1].z - tour[i].z) * f) * CELL;
    float tx = ((float)tour[i + 3].x + 0.5f) * CELL - px, tz = ((float)tour[i + 3].z + 0.5f) * CELL - pz, want = atan2f(tx, tz), d = want - yaw;      // look three cells along the walk
    while (d > 3.14159f) d -= 6.28318f; while (d < -3.14159f) d += 6.28318f;
    if ((int)E.tick == t0) yaw = want; else yaw += e_clampf(d * 0.08f, -0.05f, 0.05f);
    yaw += 0.0015f * sinf((float)E.tick * 0.02f);                   // and sway a little, as a hand on the stick would
}
static void look(int far) {                                      // which cells can be seen: a fan of rays stepped through the grid until each strikes a wall
    nvis = 0; if (++stamp == 0) { memset(seen, 0, sizeof seen); stamp = 1; }
    for (int r = 0; r < 240; r++) { float a = yaw + ((float)r / 239.0f - 0.5f) * 1.95f, dx = sinf(a), dz = cosf(a);
        int x = (int)(px / CELL), z = (int)(pz / CELL), sx = dx > 0 ? 1 : -1, sz = dz > 0 ? 1 : -1;
        float gx = px / CELL, gz = pz / CELL, tdx = dx != 0 ? fabsf(1.0f / dx) : 1e9f, tdz = dz != 0 ? fabsf(1.0f / dz) : 1e9f;
        float tx = (dx > 0 ? (float)(x + 1) - gx : gx - (float)x) * tdx, tz = (dz > 0 ? (float)(z + 1) - gz : gz - (float)z) * tdz;
        for (int n = 0; n < far * 2; n++) { if (x < 0 || z < 0 || x >= MW || z >= MW) break;
            if (seen[z][x] != stamp) { seen[z][x] = stamp; if (!map[z][x] && nvis < MAXVIS) { vis[nvis].x = (u8)x; vis[nvis].z = (u8)z; nvis++; } }
            if (map[z][x]) break;
            if (tx < tz) { if (tx > (float)far) break; tx += tdx; x += sx; } else { if (tz > (float)far) break; tz += tdz; z += sz; } } }
}
static float sy, cy;
static void quad(float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2, float x3, float y3, float z3, u32 rgb) {
    float w[4][3] = { { x0, y0, z0 }, { x1, y1, z1 }, { x2, y2, z2 }, { x3, y3, z3 } }, v[4][3];
    for (int k = 0; k < 4; k++) { float dx = w[k][0] - px, dz = w[k][2] - pz; v[k][0] = dx * cy - dz * sy; v[k][1] = w[k][1]; v[k][2] = dx * sy + dz * cy; }
    e_face3((const float (*)[3])v, 4, rgb);
}
static void cell(int x, int z, float far) {
    float x0 = (float)x * CELL, z0 = (float)z * CELL, x1 = x0 + CELL, z1 = z0 + CELL, d = hypotf(x0 + 1 - px, z0 + 1 - pz), s = e_clampf(1.08f - d / (far * CELL), 0.1f, 1);
    u32 tone = ((x / 16 + z / 16) & 1) ? 0x8a7a66 : 0x6c7a8c;      // rooms differ in hue
    quad(x0, 0, z0, x1, 0, z0, x1, 0, z1, x0, 0, z1, shade(tone, s * (((x + z) & 1) ? 0.42f : 0.36f)));
    quad(x0, TALL, z0, x1, TALL, z0, x1, TALL, z1, x0, TALL, z1, shade(tone, s * 0.24f));
    if (map[z][x + 1] && px < x1) quad(x1, 0, z0, x1, 0, z1, x1, TALL, z1, x1, TALL, z0, shade(tone, s * 0.78f));
    if (map[z][x - 1] && px > x0) quad(x0, 0, z0, x0, 0, z1, x0, TALL, z1, x0, TALL, z0, shade(tone, s * 0.66f));
    if (map[z + 1][x] && pz < z1) quad(x0, 0, z1, x1, 0, z1, x1, TALL, z1, x0, TALL, z1, shade(tone, s));
    if (map[z - 1][x] && pz > z0) quad(x0, 0, z0, x1, 0, z0, x1, TALL, z0, x0, TALL, z0, shade(tone, s * 0.9f));
}
static void draw(void) {
    if (stage < 0) return; const Stage *S = &ST[stage]; sy = sinf(yaw); cy = cosf(yaw);
    e_cam(0, EYE, 0, FOCAL, SH / 2);
    look(S->far);
    if (S->all) { int cx = (int)(px / CELL), cz = (int)(pz / CELL);      // no culling: every open cell in range
        for (int z = cz - S->far; z <= cz + S->far; z++) for (int x = cx - S->far; x <= cx + S->far; x++) if (x > 0 && z > 0 && x < MW - 1 && z < MW - 1 && !map[z][x]) cell(x, z, (float)S->far);
    } else {                                                        // the cells seen, nearest first, so the chip can refuse what is hidden
        static u16 order[MAXVIS]; static u8 key[MAXVIS]; int cnt[64] = { 0 }, at[64], cx = (int)(px / CELL), cz = (int)(pz / CELL);
        for (int i = 0; i < nvis; i++) { int d = abs(vis[i].x - cx) + abs(vis[i].z - cz); if (d > 63) d = 63; key[i] = (u8)d; cnt[d]++; }
        at[0] = 0; for (int d = 1; d < 64; d++) at[d] = at[d - 1] + cnt[d - 1];
        for (int i = 0; i < nvis; i++) order[at[key[i]]++] = (u16)i;
        for (int i = 0; i < nvis; i++) cell(vis[order[i]].x, vis[order[i]].z, (float)S->far);
    }
    int inview = 0;
    if (S->close) for (int i = 0; i < S->npic; i++) { float vz = 1.0f + (float)i * 0.14f, vx = ((float)(i * 5 % 12) - 5.5f) * 0.36f; e_pic3(sh_fig, (float)((i & 3) * 64), 0, (float)((i & 3) * 64 + 64), 128, vx, 0.1f, vz, 0.75f, 1.5f, 0xffffff, 1); inview++; }
    else for (int i = 0; i < S->npic; i++) { int k = S->npic == MAXSP ? i : i * (MAXSP / S->npic); float dx = sp[k].x - px, dz = sp[k].z - pz, vx = dx * cy - dz * sy, vz = dx * sy + dz * cy;
        if (vz < 0.4f || fabsf(vx) > vz + 1 || seen[(int)(sp[k].z / CELL)][(int)(sp[k].x / CELL)] != stamp) continue;
        float s = e_clampf(1.1f - vz / ((float)S->far * CELL), 0.15f, 1); e_pic3(sh_fig, (float)(sp[k].kind * 64), 0, (float)(sp[k].kind * 64 + 64), 128, vx, 0, vz, 0.75f, 1.5f, shade(0xffffff, s), 1); inview++; }
    if (S->glow) for (int i = 0; i < nvis; i++) { int x = vis[i].x, z = vis[i].z; if ((x * 7 + z * 13) % 5 || !(map[z][x + 1] || map[z][x - 1] || map[z + 1][x] || map[z - 1][x])) continue;      // a torch on some wall cells
        float wx = ((float)x + 0.5f) * CELL + (map[z][x + 1] ? 0.9f : map[z][x - 1] ? -0.9f : 0), wz = ((float)z + 0.5f) * CELL + (!map[z][x + 1] && !map[z][x - 1] ? (map[z + 1][x] ? 0.9f : -0.9f) : 0);
        float dx = wx - px, dz = wz - pz, vx = dx * cy - dz * sy, vz = dx * sy + dz * cy; EP p; if (!e_proj(vx, 1.4f, vz, &p)) continue;
        float k = FOCAL / vz, fl = 0.8f + 0.2f * sinf((float)E.tick * 0.3f + (float)(x * 3 + z)); e_glow(p.x, p.y, e_clampf(1.6f * k, 6, 200), 0xff9040, fl); e_spark(p.x, p.y, e_clampf(0.3f * k, 3, 60), 0xffd080, 1); }
    if (S->gun) { float bob = 8.0f * sinf((float)E.tick * 0.16f); e_pic(sh_gun, 0, 0, 256, 256, SW / 2 - 200, SH - 380 + bob, 400, 400, 0xffffff, 1);
        e_text(1, 24, 14, 0xe9e4d6, 1, 0, "12450"); e_text(1, 24, SH - 50, 0xff5d6c, 1, 0, "HEALTH 84"); e_text(1, SW - 220, SH - 50, 0xffb45e, 1, 0, "SHELLS 31"); }
    char b[96]; snprintf(b, sizeof b, "%d  %s   %d FACES  %d PICTURES", stage, S->name, e_faces(), inview); e_text(0, 24, 60, 0x80ffc0, 0.9f, 0, b);
    if (e_faces() > mostf) mostf = e_faces(); if (inview > mostp) mostp = inview;
}
const EngGame eng_game = { .name = "Hall test", .ext = "hall", .init = init, .frame = frame, .draw = draw, .depth = 1 };
