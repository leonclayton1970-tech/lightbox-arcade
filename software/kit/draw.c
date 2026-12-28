// The kit: the picture. Whole numbers only, so every machine draws the same frame. Taken from Wardlight's draw.c.
//   1. Everything that gives off light is written twice, already soft: into T, a grid of 2-pixel texels (the tight
//      glow), and into EL, a grid of 4-pixel texels (the start of the wide glow). One plane a colour.
//   2. Each colour's wide glow is made on a thread of its own: EL is halved and blurred, halved and blurred again,
//      and the sizes are added up, with a smear down the screen that reads as a reflection in a wet floor, the
//      floor's own colour and the darkening towards the corners. The result is LW.
//   3. The full-size pass is the only one that touches every pixel: T and LW are added, the brightest rolled off
//      towards white, and each texel row is written as two rows of the picture. In bands, on all the threads.
//   4. The sharp things go on top, straight onto the picture.
//   5. While they are drawn, the spare threads settle T for the next frame: cleared, faded (K.persist) or put back
//      to the light that stays (K.use_static).
// The cabinet's memory is slow next to its processor (measured: about 450 MB a second copied), so the planes are
// small, and the full-size pass works a row at a time with the rows in hand kept in the processor's cache.
#include "kit.h"
#include "font.h"
#include <pthread.h>
#include <semaphore.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#define W1 (TW / 2)
#define H1 (TH / 2)
#define W2 (W1 / 2)
#define H2 (H1 / 2)
#define W3 (W2 / 2)
#define H3 (H2 / 2)
#define KT 85             // how much of each glow reaches the picture: tight, wide, wider, widest
#define K1 30
#define K2 12
#define K3 5
#define SMEAR 12          // rows of the 8-pixel grid the smear runs down
u16 k_fb[FW * FH];
static const u8 COL8[C_NCOL][3] = { { 184, 144, 255 }, { 93, 255, 196 }, { 255, 180, 94 }, { 233, 228, 214 }, { 111, 195, 255 }, { 255, 104, 92 } };
static u8 COLE[C_NCOL][3];                                   // the same, of 96
// T is a byte a texel: 96 is a colour at full strength, so 255 leaves room for lights that overlap. EL holds the
// same light added up over each 4-pixel texel (384 is full), and each smaller plane is the sum of four texels of
// the one above. ST and STAT2 are the light that stays.
static u8 T[3][TW * TH], ST[3][TW * TH];
static u16 EL[3][W1 * H1], SEL[3][W1 * H1], L2[3][W2 * H2], L2b[3][W2 * H2], L3[3][W3 * H3], L3b[3][W3 * H3], M2[3][W2 * H2], LW[3][W1 * H1];
static u16 STAT2[3][W2 * H2], vig2[W2 * H2], dith5[4][TW], dith6[4][TW]; static u8 flare[21 * 21];
static u8 (*TP)[TW * TH] = T; static u16 (*EP)[W1 * H1] = EL;   // where light is being written: the frame, or the light that stays
static int vox, voy, net_on;                                // this frame's view offset; the floor net hides the plain lines

static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
int k_col8(int col, int c) { return COL8[col][c]; }

// ---- the small blurs: each is a plain loop over a row, which the compiler turns into vector code
static void blur_h(u16 *restrict d, const u16 *restrict s, int w, int h) {
    for (int y = 0; y < h; y++, d += w, s += w) {
        d[0] = (3 * s[0] + s[1]) >> 2; d[w - 1] = (3 * s[w - 1] + s[w - 2]) >> 2;
        for (int x = 1; x < w - 1; x++) d[x] = (s[x - 1] + 2 * s[x] + s[x + 1]) >> 2;
    }
}
static void blur_v(u16 *restrict d, const u16 *restrict s, int w, int h) {
    for (int y = 0; y < h; y++) {
        const u16 *a = s + (y ? y - 1 : 0) * w, *b = s + y * w, *c = s + (y < h - 1 ? y + 1 : y) * w; u16 *o = d + y * w;
        for (int x = 0; x < w; x++) o[x] = (a[x] + 2 * b[x] + c[x]) >> 2;
    }
}
static void down2(u16 *restrict d, const u16 *restrict s, int w, int h) {   // w, h of the source; the result is the sum
    for (int y = 0; y < h / 2; y++) {
        const u16 *a = s + 2 * y * w, *b = a + w; u16 *o = d + y * (w / 2);
        for (int x = 0; x < w / 2; x++) o[x] = a[2 * x] + a[2 * x + 1] + b[2 * x] + b[2 * x + 1];
    }
}
// one row of a plane drawn up to twice the size: row yy of the big plane from the small plane s (w wide, h high)
static void up2_row(u16 *restrict o, const u16 *restrict s, int w, int h, int yy) {
    int j = yy >> 1, jn = (yy & 1) ? (j < h - 1 ? j + 1 : j) : (j ? j - 1 : 0);
    const u16 *a = s + j * w, *b = s + jn * w; u16 v[W1 + 2];
    for (int x = 0; x < w; x++) v[x + 1] = (3 * a[x] + b[x]) >> 2;
    v[0] = v[1]; v[w + 1] = v[w];
    for (int x = 0; x < w; x++) { o[2 * x] = (3 * v[x + 1] + v[x]) >> 2; o[2 * x + 1] = (3 * v[x + 1] + v[x + 2]) >> 2; }
}
// One colour's wide light, from what was written into EL.
static void light(int c) {
    u32 acc[W2]; u16 row[W1]; u32 ks = (u32)K.smear, base = K.base[c];
    down2(L2[c], EL[c], W1, H1);
    if (K.use_static) { u16 *restrict d = L2[c]; const u16 *restrict s = STAT2[c]; for (int i = 0; i < W2 * H2; i++) d[i] += s[i]; }
    blur_h(L2b[c], L2[c], W2, H2); blur_v(L2[c], L2b[c], W2, H2);
    down2(L3[c], L2[c], W2, H2);
    blur_h(L3b[c], L3[c], W3, H3); blur_v(L3[c], L3b[c], W3, H3); blur_h(L3b[c], L3[c], W3, H3); blur_v(L3[c], L3b[c], W3, H3);
    memset(acc, 0, sizeof acc);
    for (int y = 0; y < H2; y++) {                           // acc: the sum of the rows above, the smear down the screen
        const u16 *restrict l = L2[c] + y * W2, *restrict vg = vig2 + y * W2; u16 *restrict o = M2[c] + y * W2;
        up2_row(row, L3[c], W3, H3, y);
        for (int x = 0; x < W2; x++) { u32 v = (((K2 * l[x] + K3 * row[x] + ks * acc[x]) >> 2) + base) * vg[x] >> 8; o[x] = v > 14000 ? 14000 : (u16)v; }
        for (int x = 0; x < W2; x++) acc[x] += l[x];
        if (y >= SMEAR) { const u16 *restrict old = L2[c] + (y - SMEAR) * W2; for (int x = 0; x < W2; x++) acc[x] -= old[x]; }
    }
    for (int y = 0; y < H1; y++) {
        const u16 *restrict l = EL[c] + y * W1; u16 *restrict o = LW[c] + y * W1;
        up2_row(row, M2[c], W2, H2, y);
        for (int x = 0; x < W1; x++) { u16 a = l[x] > 600 ? 600 : l[x]; o[x] = (u16)(a * K1 + row[x]); }
    }
    memset(EL[c], 0, sizeof EL[c]);
}
// The full-size pass. One texel row at a time: add the tight and the wide light, roll the brightest off towards
// white, then write two rows of the picture from it (the second half way to the next texel row).
static inline void add_px(int x, int y, int r, int g, int b) {   // frame pixels; 0 to 255 each, added to what is there
    if ((unsigned)x >= FW || (unsigned)y >= FH) return;
    u16 *p = &k_fb[y * FW + x]; int pr = (*p >> 11) + (r >> 3), pg = ((*p >> 5) & 63) + (g >> 2), pb = (*p & 31) + (b >> 3);
    *p = (u16)((pr > 31 ? 31 : pr) << 11 | (pg > 63 ? 63 : pg) << 5 | (pb > 31 ? 31 : pb));
}
static void comp_row(u16 v[3][TW], int ty) {
    u16 row[TW];
    for (int c = 0; c < 3; c++) {
        const u8 *restrict t = T[c] + ty * TW; u16 *restrict o = v[c];
        up2_row(row, LW[c], W1, H1, ty);
        for (int x = 0; x < TW; x++) { u16 s = (u16)(t[x] * KT + row[x]); if (s > 8191) s = 8191; u16 s4 = (u16)(s << 2); o[x] = (u16)(s - (u16)(((u32)s * s4) >> 16)); }
    }
}
static inline __attribute__((always_inline)) void out_row_(u16 *restrict o, const u16 *restrict r, const u16 *restrict g, const u16 *restrict b, int k, int groove, const u16 *add) {
    const u16 *restrict d5 = dith5[k], *restrict d6 = dith6[k];
    u16 ar = add[0], ag = add[1], ab = add[2];
    for (int x = 0; x < TW; x++) {
        u16 r0 = r[x], g0 = g[x], b0 = b[x];
        if (groove) { r0 += (r0 >> 1) + ar; g0 += (g0 >> 1) + ag; b0 += (b0 >> 1) + ab; }
        r0 += d5[x]; g0 += d6[x]; b0 += d5[x];
        if (r0 > 4095) r0 = 4095; if (g0 > 4095) g0 = 4095; if (b0 > 4095) b0 = 4095;
        u16 p = (u16)((r0 >> 7) << 11 | (g0 >> 6) << 5 | (b0 >> 7));
        o[2 * x] = p; o[2 * x + 1] = p;
    }
}
static void out_plain(u16 *o, const u16 *r, const u16 *g, const u16 *b, int k, const u16 *add) { out_row_(o, r, g, b, k, 0, add); }
static void out_groove(u16 *o, const u16 *r, const u16 *g, const u16 *b, int k, const u16 *add) { out_row_(o, r, g, b, k, 1, add); }
static int grid_n, grid_ox, grid_oy;                        // this frame's floor lines
static void out_row(int y, u16 v[3][TW], const u16 *add) {
    u16 *o = k_fb + y * FW; int ay = y - MARGIN, k = y & 3;
    int groove = grid_n && (ay + grid_oy) % grid_n == 0;
    if (groove) out_groove(o, v[0], v[1], v[2], k, add); else out_plain(o, v[0], v[1], v[2], k, add);
    if (groove || !grid_n) return;
    for (int X = MARGIN + grid_ox; X < FW; X += grid_n) {      // the grid's upright lines, a pixel each
        int tx = X >> 1; u32 r = v[0][tx], g = v[1][tx], b = v[2][tx];
        r += (r >> 1) + add[0] + dith5[k][tx]; g += (g >> 1) + add[1] + dith6[k][tx]; b += (b >> 1) + add[2] + dith5[k][tx];
        if (r > 4095) r = 4095; if (g > 4095) g = 4095; if (b > 4095) b = 4095;
        o[X] = (u16)((r >> 7) << 11 | (g >> 6) << 5 | (b >> 7));
    }
}
static void band(int ty0, int ty1) {
    u16 va[3][TW], vb[3][TW], m[3][TW], add[3]; u16 (*cur)[TW] = va, (*nxt)[TW] = vb;
    for (int c = 0; c < 3; c++) add[c] = (u16)(K.base[c] * (120 + K.beat) >> 8);
    comp_row(cur, ty0);
    for (int ty = ty0; ty < ty1; ty++) {
        comp_row(nxt, ty + 1 < TH ? ty + 1 : ty);
        for (int c = 0; c < 3; c++) { const u16 *restrict p = cur[c], *restrict q = nxt[c]; u16 *restrict o = m[c]; for (int x = 0; x < TW; x++) o[x] = (u16)((p[x] + q[x]) >> 1); }
        out_row(2 * ty, cur, add); out_row(2 * ty + 1, m, add);
        u16 (*s)[TW] = cur; cur = nxt; nxt = s;
    }
}
// T made ready for the next frame
static void settle(int c) {
    u8 *restrict t = T[c]; const u8 *restrict s = ST[c]; int p = K.persist;
    if (!p) { if (K.use_static) memcpy(t, s, sizeof T[0]); else memset(t, 0, sizeof T[0]); return; }
    if (K.use_static) for (int i = 0; i < TW * TH; i++) { u8 f = (u8)(t[i] * p >> 8); t[i] = f > s[i] ? f : s[i]; }
    else for (int i = 0; i < TW * TH; i++) t[i] = (u8)(t[i] * p >> 8);
}

// ---- threads: up to three helpers beside the main one. Job 0 is the wide glow, a colour a thread, with the
// caller's side job (the sound) on the fourth; job 1 is the full-size pass in bands; job 2 settles T for the next
// frame on the helpers while the main thread draws the sharp things.
static sem_t go[3], done[3]; static pthread_t th[3]; static int nth = 1, quit, job;
void (*k_draw_side_job)(void);
static void run(int k) {
    if (job == 0) { if (k < 3) light(k); else if (k_draw_side_job) k_draw_side_job(); }
    else if (job == 1) band(TH * k / nth, TH * (k + 1) / nth);
    else if (k >= 1) settle(k - 1);
}
static void *worker(void *a) { int k = (int)(long)a; for (;;) { sem_wait(&go[k - 1]); if (quit) return 0; run(k); sem_post(&done[k - 1]); } }
static void kick(int j) { job = j; for (int k = 1; k < nth; k++) sem_post(&go[k - 1]); }
static void join(void) { for (int k = 1; k < nth; k++) sem_wait(&done[k - 1]); }
static void all(int j) {
    kick(j); run(0);
    if (j == 0) { for (int c = nth; c < 3; c++) light(c); if (nth < 4 && k_draw_side_job) k_draw_side_job(); }   // fewer than four threads: the main one does the rest
    join();
}
void k_draw_start(void) {
    const char *e = getenv("K_THREADS"); long n = sysconf(_SC_NPROCESSORS_ONLN);
    nth = e ? atoi(e) : (n >= 4 ? 4 : (int)n); if (nth < 1) nth = 1; if (nth > 4) nth = 4;
    quit = 0;
    for (int k = 1; k < nth; k++) { sem_init(&go[k - 1], 0, 0); sem_init(&done[k - 1], 0, 0); pthread_create(&th[k - 1], 0, worker, (void *)(long)k); }
    for (int i = 0; i < C_NCOL; i++) for (int c = 0; c < 3; c++) COLE[i][c] = (u8)((COL8[i][c] * 96 + 127) / 255);
    for (int y = 0; y < H2; y++) for (int x = 0; x < W2; x++) {
        int dx = (x - W2 / 2) * 256 / (W2 / 2), dy = (y - H2 / 2) * 256 / (H2 / 2), d = (dx * dx + dy * dy) >> 8;   // 0 centre, 512 corner
        vig2[y * W2 + x] = (u16)(256 - (d > 150 ? (d - 150) * 150 / 362 : 0));
    }
    static const u8 bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    for (int y = 0; y < 4; y++) for (int x = 0; x < TW; x++) { dith5[y][x] = bayer[y][x & 3] * 8; dith6[y][x] = bayer[y][x & 3] * 4; }
    for (int y = 0; y < 21; y++) for (int x = 0; x < 21; x++) { int d2 = (x - 10) * (x - 10) + (y - 10) * (y - 10), v = d2 >= 100 ? 0 : (100 - d2) * (100 - d2) * 255 / 10000; flare[y * 21 + x] = (u8)v; }
    memset(T, 0, sizeof T); memset(EL, 0, sizeof EL); TP = T; EP = EL;
}
void k_draw_stop(void) { quit = 1; for (int k = 1; k < nth; k++) { sem_post(&go[k - 1]); pthread_join(th[k - 1], 0); } nth = 1; }
// the picture to show: the frame less its margin, moved by the shake and the fine scroll
const u16 *k_draw_view(void) { return k_fb + (MARGIN + voy) * FW + MARGIN + vox; }

// ---- light that stays
void k_static_begin(void) { memset(ST, 0, sizeof ST); memset(SEL, 0, sizeof SEL); TP = ST; EP = SEL; K.use_static = 1; }
void k_static_end(void) {
    for (int c = 0; c < 3; c++) down2(STAT2[c], SEL[c], W1, H1);
    TP = T; EP = EL; memcpy(T, ST, sizeof T);
}
u8 *k_plane(int c) { return TP[c]; }
void k_plane_wide(int tx, int ty, int c, int v) { if ((unsigned)tx < TW && (unsigned)ty < TH) EP[c][(ty >> 1) * W1 + (tx >> 1)] += (u16)v; }

// ---- writing light into the two grids (texels)
// Every light goes into both grids. A texel of T at (tx, ty) lies in texel (tx / 2, ty / 2) of EL.
static inline void emit(int tx, int ty, int col, int a) {
    if ((unsigned)tx >= TW || (unsigned)ty >= TH) return;
    for (int c = 0; c < 3; c++) {
        int e = COLE[col][c] * a >> 8, v = TP[c][ty * TW + tx] + e; TP[c][ty * TW + tx] = v > 255 ? 255 : (u8)v;
        u32 w = EP[c][(ty >> 1) * W1 + (tx >> 1)] + (u32)e; EP[c][(ty >> 1) * W1 + (tx >> 1)] = w > 60000 ? 60000 : (u16)w;
    }
}
#define TXL(x) (((x) + MARGIN) >> 1)                          // a pixel's texel
void k_emit(int x, int y, int col, int a) { emit(TXL(x), TXL(y), col, a); }
// four bytes each, added a byte at a time, each byte stopping at 255
static inline u32 sat4(u32 a, u32 b) {
    u32 s = (a & 0x7f7f7f7fu) + (b & 0x7f7f7f7fu), hi = (a ^ b) & 0x80808080u, over = ((a & b) | (hi & s)) & 0x80808080u;
    return (s ^ hi) | (over >> 7) * 255u;
}
// A soft 4-pixel square: in T a 2 x 2 block of texels blurred once (weights 1 3 3 1 each way), in EL one texel
// blurred once (weights 1 2 1 each way).
void k_cell(int x, int y, int col, int a) {
    int tx = TXL(x) - 1, ty = TXL(y) - 1, x1 = (x + MARGIN) >> 2, y1 = (y + MARGIN) >> 2;
    if (tx < 0 || ty < 0 || tx + 3 >= TW || ty + 3 >= TH || x1 < 1 || y1 < 1 || x1 >= W1 - 1 || y1 >= H1 - 1) return;
    for (int c = 0; c < 3; c++) {
        u32 e = (u32)(COLE[col][c] * a), v1 = e >> 12, v3 = 3 * e >> 12, v9 = 9 * e >> 12; if (v3 > 255) v3 = 255; if (v9 > 255) v9 = 255; if (v1 > 255) v1 = 255;
        u32 ka = v1 | v3 << 8 | v3 << 16 | v1 << 24, kb = v3 | v9 << 8 | v9 << 16 | v3 << 24, w; u8 *p = TP[c] + ty * TW + tx;
        memcpy(&w, p, 4); w = sat4(w, ka); memcpy(p, &w, 4); p += TW; memcpy(&w, p, 4); w = sat4(w, kb); memcpy(p, &w, 4); p += TW;
        memcpy(&w, p, 4); w = sat4(w, kb); memcpy(p, &w, 4); p += TW; memcpy(&w, p, 4); w = sat4(w, ka); memcpy(p, &w, 4);
        u16 f = (u16)(e >> 6 > 60000 ? 60000 : e >> 6), *q = EP[c] + y1 * W1 + x1;
        q[-W1 - 1] += f >> 4; q[-W1] += f >> 3; q[-W1 + 1] += f >> 4; q[-1] += f >> 3; q[0] += f >> 2; q[1] += f >> 3; q[W1 - 1] += f >> 4; q[W1] += f >> 3; q[W1 + 1] += f >> 4;
    }
}
// a row of cells at one strength, as k_cell would leave it but written a row of texels at a time
void k_hrow(int x0, int x1, int y, int col, int a, int wide) {
    int tx0 = TXL(x0), tx1 = TXL(x1), ty = TXL(y) - 1, y1 = (y + MARGIN) >> 2;
    if (tx0 < 0) tx0 = 0; if (tx1 >= TW) tx1 = TW - 1; if (tx1 < tx0 || ty < 0 || ty + 3 >= TH || y1 < 1 || y1 >= H1 - 1) return;
    int n = tx1 - tx0 + 1, e0 = tx0 >> 1, e1 = tx1 >> 1;
    for (int c = 0; c < 3; c++) {
        u32 e = (u32)(COLE[col][c] * a);
        for (int j = 0; j < 4; j++) { u32 kk = (j == 0 || j == 3 ? e : 3 * e) >> 10; u8 k = kk > 255 ? 255 : (u8)kk, *restrict p = TP[c] + (ty + j) * TW + tx0;
            for (int i = 0; i < n; i++) { u16 v = (u16)(p[i] + k); p[i] = v > 255 ? 255 : (u8)v; } }
        u16 f = (u16)((e >> 6) * (u32)wide >> 8);
        for (int j = -1; j <= 1; j++) { u16 k = j ? f >> 2 : f >> 1, *restrict q = EP[c] + (y1 + j) * W1; for (int i = e0; i <= e1; i++) q[i] += k; }
    }
}
static void blob(int tx, int ty, int col, int a, int rad) {
    for (int y = -rad; y <= rad; y++) for (int x = -rad; x <= rad; x++) { int d2 = x * x + y * y, r2 = rad * rad + 1; if (d2 < r2) emit(tx + x, ty + y, col, a * (r2 - d2) / r2); }
}
void k_blob(int x, int y, int col, int a, int rad) { blob(TXL(x), TXL(y), col, a, rad); }
void k_ring(int x, int y, int rad, int col, int a) {          // a circle, an eighth at a time
    int cx = TXL(x), cy = TXL(y), r = rad >> 1; if (r < 1) r = 1;
    for (int u = 0, v = r, d = 1 - r; u <= v; u++) {
        emit(cx + u, cy + v, col, a); emit(cx - u, cy + v, col, a); emit(cx + u, cy - v, col, a); emit(cx - u, cy - v, col, a);
        emit(cx + v, cy + u, col, a); emit(cx - v, cy + u, col, a); emit(cx + v, cy - u, col, a); emit(cx - v, cy - u, col, a);
        if (d < 0) d += 2 * u + 3; else { d += 2 * (u - v) + 5; v--; }
    }
}
void k_line(int x0, int y0, int x1, int y1, int col, int a) {
    int dx = x1 - x0, dy = y1 - y0, n = (k_abs(dx) > k_abs(dy) ? k_abs(dx) : k_abs(dy)) / 2 + 1;
    for (int i = 0; i <= n; i++) emit(TXL(x0 + dx * i / n), TXL(y0 + dy * i / n), col, a);
}
void k_rope(int x0, int y0, int x1, int y1, int col, int a) {
    int dx = x1 - x0, dy = y1 - y0, n = (k_abs(dx) > k_abs(dy) ? k_abs(dx) : k_abs(dy)) / 4 + 1;
    for (int i = 0; i <= n; i++) k_cell(x0 + dx * i / n, y0 + dy * i / n, col, a);
}

// ---- sharp light, straight onto the picture
void k_px(int x, int y, int r, int g, int b) { add_px(x + MARGIN, y + MARGIN, r, g, b); }
static inline void cpx(int x, int y, int col, int a) { add_px(x + MARGIN, y + MARGIN, COL8[col][0] * a >> 8, COL8[col][1] * a >> 8, COL8[col][2] * a >> 8); }
void k_dot(int x, int y, int col, int a) {
    for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) { int f = 5 - u * u - v * v; if (f > 0) cpx(x + u, y + v, col, a * f / 5); }
}
void k_flare(int x, int y, int col, int a) {
    for (int v = 0; v < 21; v++) for (int u = 0; u < 21; u++) { int f = flare[v * 21 + u] * a >> 8; if (f) { int wv = f > 150 ? f / 2 : 0;
        add_px(x + MARGIN + u - 10, y + MARGIN + v - 10, (COL8[col][0] * f >> 8) + wv, (COL8[col][1] * f >> 8) + wv, (COL8[col][2] * f >> 8) + wv); } }
}
void k_seg(int x0, int y0, int x1, int y1, int col, int a) {
    int dx = x1 - x0, dy = y1 - y0, n = k_abs(dx) > k_abs(dy) ? k_abs(dx) : k_abs(dy); if (n < 1) n = 1;
    if (n > 2000) return;
    for (int i = 0; i <= n; i++) cpx(x0 + dx * i / n, y0 + dy * i / n, col, a);
}
void k_core(int x0, int y0, int x1, int y1, int col, int a) {
    int dx = x1 - x0, dy = y1 - y0, n = k_abs(dx) > k_abs(dy) ? k_abs(dx) : k_abs(dy); if (n < 1) n = 1;
    if (n > 2000) return;
    int r = (255 * 3 + COL8[col][0]) >> 2, g = (255 * 3 + COL8[col][1]) >> 2, b = (255 * 3 + COL8[col][2]) >> 2, w = a * 154 >> 8, s = a >> 2;
    int sx = k_abs(dx) > k_abs(dy) ? 0 : 1, sy = 1 - sx;      // the soft sides lie across the line
    for (int i = 0; i <= n; i++) { int x = x0 + dx * i / n + MARGIN, y = y0 + dy * i / n + MARGIN;
        add_px(x, y, r * w >> 8, g * w >> 8, b * w >> 8); add_px(x - sx, y - sy, r * s >> 8, g * s >> 8, b * s >> 8); add_px(x + sx, y + sy, r * s >> 8, g * s >> 8, b * s >> 8); }
}
void k_circle(int x, int y, int rad, int col, int a) {
    for (int u = 0, v = rad, d = 1 - rad; u <= v; u++) {
        cpx(x + u, y + v, col, a); cpx(x - u, y + v, col, a); cpx(x + u, y - v, col, a); cpx(x - u, y - v, col, a);
        cpx(x + v, y + u, col, a); cpx(x - v, y + u, col, a); cpx(x + v, y - u, col, a); cpx(x - v, y - u, col, a);
        if (d < 0) d += 2 * u + 3; else { d += 2 * (u - v) + 5; v--; }
    }
}
void k_pip(int x, int y, int col, int on) {
    for (int v = -5; v <= 5; v++) for (int u = -5; u <= 5; u++) { int d = k_abs(u) + k_abs(v); if (d > 5 || (!on && d < 5)) continue; cpx(x + u + vox, y + v + voy, col, on ? (d == 5 ? 150 : 256) : 90); }
}
// ---- words: three sizes of the one typeface. Small and middle go on sharp; the big size is written as light.
static const Glyph *glyph(int size, char ch, const u8 **pix) {
    const Glyph *g = size == 0 ? GLYPH0 : size == 1 ? GLYPH1 : GLYPH2; int n = (int)(size == 0 ? sizeof GLYPH0 / sizeof *g : size == 1 ? sizeof GLYPH1 / sizeof *g : sizeof GLYPH2 / sizeof *g);
    for (int i = 0; i < n; i++) if (g[i].ch == (u8)ch) { *pix = (size == 0 ? FONT0 : size == 1 ? FONT1 : FONT2) + g[i].off; return &g[i]; }
    return 0;
}
int k_text_w(int size, const char *s) { int w = 0; const u8 *p; for (; *s; s++) { const Glyph *g = glyph(size, *s, &p); if (g) w += g->adv; } return w; }
static void text_slow(int size, int x, int y, const char *s, int col, int a) {    // x, y already in frame pixels
    for (; *s; s++) { const u8 *p; const Glyph *g = glyph(size, *s, &p); if (!g) continue;
        for (int v = 0; v < g->h; v++) for (int u = 0; u < g->w; u++) { int w = p[v * g->w + u] * a >> 8; if (w) add_px(x + g->ox + u, y + g->oy + v, COL8[col][0] * w >> 8, COL8[col][1] * w >> 8, COL8[col][2] * w >> 8); }
        x += g->adv; }
}
// Words are kept ready. Walking every letter's box cost the cabinet about 2 ms a frame on a start menu, most of it on
// pixels with nothing in them; and a frame of the game's own has only about 8 ms there (docs/KIT.md, Speed). So the
// first time a line of words is drawn its lit pixels are listed (where, and how much ink), and after that only the list
// is walked. The picture is the same to the pixel: the same sums, from a small table for the colour and strength.
#define TC_N 24
#define TC_PX 4096
#ifndef TC_AHEAD
#define TC_AHEAD 32
#endif
static struct { u8 size, len; char s[62]; int n, x0, y0, x1, y1; u32 age; u32 px[TC_PX]; } tc[TC_N];   // px: place << 8 | ink
static u32 tc_clock;
static struct { int col, a; u32 v[256]; } tl[8]; static int tl_next;                                   // v: red | green << 8 | blue << 16, in picture steps
static const u32 *text_lut(int col, int a) {
    for (int i = 0; i < 8; i++) if (tl[i].a == a && tl[i].col == col && tl[i].v[255]) return tl[i].v;
    int k = tl_next; tl_next = (tl_next + 1) & 7; tl[k].col = col; tl[k].a = a;
    for (int c = 0; c < 256; c++) { int w = c * a >> 8; tl[k].v[c] = w <= 0 ? 0 : (u32)((COL8[col][0] * w >> 8) >> 3) | (u32)((COL8[col][1] * w >> 8) >> 2) << 8 | (u32)((COL8[col][2] * w >> 8) >> 3) << 16; }
    return tl[k].v[255] ? tl[k].v : 0;                       // nothing at full ink: nothing to draw, and nothing worth keeping
}
void k_text(int size, int x, int y, const char *s, int col, int a) {
    x += MARGIN + vox; y += MARGIN + voy;
    size_t L = strlen(s); if (!L || a <= 0) return;
    if (L > sizeof tc[0].s) { text_slow(size, x, y, s, col, a); return; }
    int e = -1, old = 0;
    for (int i = 0; i < TC_N; i++) { if (tc[i].len == L && tc[i].size == size && !memcmp(tc[i].s, s, L)) { e = i; break; } if (tc[i].age < tc[old].age) old = i; }
    if (e < 0) {                                             // list this line's lit pixels, in place of the line least lately used
        int n = 0, cx = 0, x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20), fits = 1;
        for (const char *q = s; *q; q++) { const u8 *p; const Glyph *g = glyph(size, *q, &p); if (!g) continue;      // first its box
            if (g->w > 0 && g->h > 0) { if (cx + g->ox < x0) x0 = cx + g->ox; if (g->oy < y0) y0 = g->oy; if (cx + g->ox + g->w - 1 > x1) x1 = cx + g->ox + g->w - 1; if (g->oy + g->h - 1 > y1) y1 = g->oy + g->h - 1; }
            cx += g->adv; }
        if (x1 < x0) return;                                 // no ink at all
        cx = 0;
        for (const char *q = s; *q && fits; q++) { const u8 *p; const Glyph *g = glyph(size, *q, &p); if (!g) continue;
            for (int v = 0; v < g->h && fits; v++) for (int u = 0; u < g->w; u++) { int c = p[v * g->w + u]; if (!c) continue;
                if (n >= TC_PX) { fits = 0; break; } tc[old].px[n++] = (u32)((g->oy + v - y0) * FW + (cx + g->ox + u - x0)) << 8 | (u32)c; }
            cx += g->adv; }
        if (!fits) { tc[old].len = 0; tc[old].age = 0; text_slow(size, x, y, s, col, a); return; }
        e = old; tc[e].size = (u8)size; tc[e].len = (u8)L; memcpy(tc[e].s, s, L); tc[e].n = n; tc[e].x0 = x0; tc[e].y0 = y0; tc[e].x1 = x1; tc[e].y1 = y1;
    }
    tc[e].age = ++tc_clock;
    if (x + tc[e].x0 < 0 || y + tc[e].y0 < 0 || x + tc[e].x1 >= FW || y + tc[e].y1 >= FH) { text_slow(size, x, y, s, col, a); return; }   // part off the picture: the careful way
    const u32 *lut = text_lut(col, a); if (!lut) return;
    u16 *base = &k_fb[(y + tc[e].y0) * FW + x + tc[e].x0]; const u32 *px = tc[e].px;
    for (int i = 0, n = tc[e].n; i < n; i++) { u32 q = lut[px[i] & 255];
        if (i + TC_AHEAD < n) __builtin_prefetch(base + (px[i + TC_AHEAD] >> 8), 1);    // the picture is too big for the cache: every row of a letter is a miss unless asked for ahead
        if (!q) continue; u16 *p = base + (px[i] >> 8);
        int pr = (*p >> 11) + (int)(q & 255), pg = ((*p >> 5) & 63) + (int)((q >> 8) & 255), pb = (*p & 31) + (int)(q >> 16);
        *p = (u16)((pr > 31 ? 31 : pr) << 11 | (pg > 63 ? 63 : pg) << 5 | (pb > 31 ? 31 : pb)); }
}
void k_text_mid(int size, int y, const char *s, int col, int a) { k_text(size, (SW - k_text_w(size, s)) / 2, y, s, col, a); }
void k_text_right(int size, int x, int y, const char *s, int col, int a) { k_text(size, x - k_text_w(size, s), y, s, col, a); }
void k_glow_text_at(int x, int y, const char *s, int col, int a) {
    for (; *s; s++) { const u8 *p; const Glyph *g = glyph(2, *s, &p); if (!g) continue;
        for (int v = 0; v + 1 < g->h; v += 2) for (int u = 0; u + 1 < g->w; u += 2) { int w = (p[v * g->w + u] + p[v * g->w + u + 1] + p[(v + 1) * g->w + u] + p[(v + 1) * g->w + u + 1]) * a >> 10; if (w > 12) emit(TXL(x + g->ox + u), TXL(y + g->oy + v), col, w); }
        x += g->adv; }
}
void k_glow_text(int y, const char *s, int col, int a) { k_glow_text_at((SW - k_text_w(2, s)) / 2, y, s, col, a); }
char *k_num(char *p, int v) { char t[12]; int n = 0; if (v < 0) { *p++ = '-'; v = -v; } do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) *p++ = t[--n]; *p = 0; return p; }
char *k_put(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
char *k_time(char *p, int frames) { int sec = (frames + 59) / 60; p = k_num(p, sec / 60); *p++ = ':'; if (sec % 60 < 10) *p++ = '0'; return k_num(p, sec % 60); }

// ---- the floor that gives: a net of points on springs. Each point is pulled back to its own place and towards
// the middle of its four neighbours; a push throws the points near it outwards. Drawn as faint lines of light.
#define NETW 34
#define NETH 26
static struct { s32 x, y, vx, vy; } net[NETW * NETH]; static int net_sp, net_w, net_h;
void k_net_on(int spacing) {
    net_sp = spacing < 32 ? 32 : spacing; net_w = SW / net_sp + 2; net_h = SH / net_sp + 2; if (net_w > NETW) net_w = NETW; if (net_h > NETH) net_h = NETH;
    memset(net, 0, sizeof net); net_on = 1;
}
void k_net_off(void) { net_on = 0; }
void k_net_push(int x, int y, int force, int radius) {         // force: pixels/256 a frame given to a point at the middle
    if (!net_on) return;
    for (int j = 0; j < net_h; j++) for (int i = 0; i < net_w; i++) {
        int px = i * net_sp + (net[j * net_w + i].x >> 8), py = j * net_sp + (net[j * net_w + i].y >> 8), dx = px - x, dy = py - y, d = k_sqrt((s64)dx * dx + (s64)dy * dy);
        if (d >= radius) continue; if (d < 1) d = 1;
        int f = force * (radius - d) / radius; net[j * net_w + i].vx += dx * f / d; net[j * net_w + i].vy += dy * f / d;
    }
}
static void net_frame(void) {
    for (int j = 0; j < net_h; j++) for (int i = 0; i < net_w; i++) {
        int k = j * net_w + i; s32 ax = -net[k].x >> 5, ay = -net[k].y >> 5, n = 0, sx = 0, sy = 0;
        if (i > 0) { sx += net[k - 1].x; sy += net[k - 1].y; n++; } if (i < net_w - 1) { sx += net[k + 1].x; sy += net[k + 1].y; n++; }
        if (j > 0) { sx += net[k - net_w].x; sy += net[k - net_w].y; n++; } if (j < net_h - 1) { sx += net[k + net_w].x; sy += net[k + net_w].y; n++; }
        ax += (sx / n - net[k].x) >> 3; ay += (sy / n - net[k].y) >> 3;
        net[k].vx = (net[k].vx + ax) * 236 >> 8; net[k].vy = (net[k].vy + ay) * 236 >> 8;
    }
    for (int k = 0; k < net_w * net_h; k++) { net[k].x += net[k].vx; net[k].y += net[k].vy; }
}
// The net is written into the tight light, not onto the finished picture: the planes are small enough to stay in
// the processor's cache, where the picture is not (drawn on the picture, the upright lines cost 4 ms on the cabinet).
// Each step of a line is shared between the two texels it lies between, so a line moves smoothly.
static inline void net_put(int tx, int ty, const int *v, int w) {   // w of 256 of the light v
    if ((unsigned)tx >= TW || (unsigned)ty >= TH) return;
    for (int c = 0; c < 3; c++) { u8 *p = &T[c][ty * TW + tx]; int q = *p + ((v[c] * w + 128) >> 8); *p = q > 255 ? 255 : (u8)q; }
}
static void net_lights(void) {
    int base[3]; for (int c = 0; c < 3; c++) base[c] = (K.base[c] * (7 + K.beat / 12) + 128) >> 8;
    for (int j = 0; j < net_h; j++) for (int i = 0; i < net_w; i++) {
        int k = j * net_w + i, x0 = (i * net_sp + MARGIN) * 256 + net[k].x, y0 = (j * net_sp + MARGIN) * 256 + net[k].y;
        for (int e = 0; e < 2; e++) {
            if (e ? j == net_h - 1 : i == net_w - 1) continue;
            int q = e ? k + net_w : k + 1, x1 = ((e ? i : i + 1) * net_sp + MARGIN) * 256 + net[q].x, y1 = ((e ? j + 1 : j) * net_sp + MARGIN) * 256 + net[q].y;
            int stretch = k_abs(net[k].vx) + k_abs(net[k].vy) + k_abs(net[q].vx) + k_abs(net[q].vy), hot = stretch >> 9; if (hot > 9) hot = 9;   // a line that is moving is lit
            int v[3] = { base[0] + hot, base[1] + hot, base[2] + hot };
            if (!e) { int a = x0 >> 9, b = x1 >> 9, n = b - a; if (n < 1) continue; int y = y0, dy = (y1 - y0) / n;       // a line across: a texel a step, its height shared between two rows
                for (int t = a; t < b; t++, y += dy) { int f = (y >> 1) & 255; net_put(t, y >> 9, v, 256 - f); net_put(t, (y >> 9) + 1, v, f); } }
            else { int a = y0 >> 9, b = y1 >> 9, n = b - a; if (n < 1) continue; int x = x0, dx = (x1 - x0) / n;
                for (int t = a; t < b; t++, x += dx) { int f = (x >> 1) & 255;
                    if ((unsigned)(t + 8) < TH && (unsigned)(x >> 9) < TW) for (int c = 0; c < 3; c++) __builtin_prefetch(&T[c][(t + 8) * TW + (x >> 9)], 1);   // an upright line misses the cache at every row: ask ahead
                    net_put(x >> 9, t, v, 256 - f); net_put((x >> 9) + 1, t, v, f); } }
        }
    }
}

void k_draw_frame(double ms[6]) {   // ms: 0 the rules and 5 the gap since the last frame, from the caller; 1 to 4 are filled here
    double t0 = now_ms();
    int amp = K.shake * 8 / 14; if (amp > 5) amp = 5;
    vox = K.view_x + (amp ? (int)(K.tick * 7919u % (unsigned)(2 * amp + 1)) - amp : 0); voy = K.view_y + (amp ? (int)(K.tick * 104729u % (unsigned)(2 * amp + 1)) - amp : 0);
    vox = k_clamp(vox, -MARGIN, MARGIN); voy = k_clamp(voy, -MARGIN, MARGIN);
    grid_n = net_on ? 0 : K.grid; if (grid_n) { grid_ox = ((K.grid_x % grid_n) + grid_n) % grid_n; grid_oy = ((-K.grid_y % grid_n) + grid_n) % grid_n; }
    if (net_on) { net_frame(); net_lights(); }
    kit_game.lights(); k_fx_lights();
    double tw = now_ms();
    all(0);
    double t1 = now_ms();
    all(1);
    double t2 = now_ms();
    kick(2);                                                  // T is settled for the next frame while the sharp layer is drawn
    kit_game.sharp(); k_fx_sharp(ms);
    for (int c = nth - 1 < 0 ? 0 : nth - 1; c < 3; c++) settle(c);
    join();
    double t3 = now_ms();
    ms[1] = tw - t0; ms[2] = t1 - tw; ms[3] = t2 - t1; ms[4] = t3 - t2;
}
