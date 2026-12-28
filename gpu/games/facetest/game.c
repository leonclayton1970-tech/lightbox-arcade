// facetest: a timing test on the engine, not a game. Step one of Wirefell (26 Dec 2026): what do faces cost on the
// cabinet? The picture is Wirefell's: a winding valley drawn as a mesh, flown down, with wireframe solids in the air.
// Six stages of 600 frames, so each falls in one of the engine's ten-second log windows:
//   0 the lines alone, see-through, with the trail            3 solid colour, the land finer (about 4,900 faces)
//   1 the same with black faces that hide what is behind      4 solid colour, finer again (about 10,800 faces)
//   2 solid colour: land and solids as flat faces, no lines   5 solid colour with bright edges and the trail
// Run it with E_DEMO=1 E_FRAMES=3600. The log names each stage as it starts.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "eng.h"

#define FOCAL 512.0f
#define HOR 283.0f
#define TR 420
#define TC 160
#define NS 20
static float HT[4][TR][TC];
static const float CELLS[4] = { 1.4f, 0.9f, 0.6f, 1.6f }; static const int COLS[4] = { 28, 44, 66, 22 }, ROWS[4] = { 34, 52, 80, 26 };
typedef struct { const char *name; int lines, hide, solid, mesh, nsol; float trail; int bare, near_glow; } Stage;
// The second set (FT_SET=2), written after the first cabinet run: hiding with black faces ran late, so each stage
// here takes one cost away to see which matters.
static const Stage ST2[6] = {
    { "HIDE, AS IN THE FIRST SET", 1, 1, 0, 0, 8, 0.86f, 0, 0 },
    { "HIDE, FACES LEFT OUT OF THE GLOW", 1, 1, 0, 0, 8, 0.86f, 1, 0 },
    { "HIDE, GLOW ON THE NEAR HALF ONLY", 1, 1, 0, 0, 8, 0.86f, 0, 1 },
    { "HIDE, COARSER LAND", 1, 1, 0, 3, 8, 0.86f, 0, 0 },
    { "HIDE, NO TRAIL", 1, 1, 0, 0, 8, 0, 0, 0 },
    { "HIDE, COARSER, NEAR GLOW, BARE GLOW", 1, 1, 0, 3, 8, 0.86f, 1, 1 },
};
static const Stage ST1[6] = {
    { "LINES, SEE-THROUGH, TRAIL", 1, 0, 0, 0, 8, 0.86f },
    { "LINES, BLACK FACES HIDE, TRAIL", 1, 1, 0, 0, 8, 0.86f },
    { "SOLID COLOUR, LAND AS IT IS", 0, 1, 1, 0, 20, 0 },
    { "SOLID COLOUR, LAND FINER", 0, 1, 1, 1, 20, 0 },
    { "SOLID COLOUR, LAND FINEST", 0, 1, 1, 2, 20, 0 },
    { "SOLID COLOUR, BRIGHT EDGES, TRAIL", 1, 1, 1, 0, 8, 0.86f },
};
static const Stage *ST = ST1;
static float ico[12][3]; static u8 edge[30][2], tri[20][3]; static int stage = -1, nfaces; static float dist;
static struct { float xo, yo, a, b, sa, sb; u32 rgb; } sol[NS];

static float mid(float z) { return 5.0f * sinf(z * 0.021f) + 2.5f * sinf(z * 0.047f + 1.3f); }
static float height(float x, float z) {
    float d = fabsf(x - mid(z)), w = 4.4f + 1.1f * sinf(z * 0.013f), wall = d > w ? powf(d - w, 1.25f) * 0.75f : 0; if (wall > 9) wall = 9;
    return wall + 0.4f * sinf(x * 0.9f + z * 0.31f) * sinf(z * 0.23f - x * 0.4f) * (0.25f + (wall < 1 ? wall : 1));
}
static u32 shade(u32 rgb, float s) { if (s < 0) s = 0; if (s > 1) s = 1; int k = (int)(s * 256); return ((((rgb >> 16) & 255) * k >> 8) << 16) | ((((rgb >> 8) & 255) * k >> 8) << 8) | ((rgb & 255) * k >> 8); }

static void init(void) {
    const float p = 1.6180339f, n = 1.0f / sqrtf(1 + p * p); int k = 0, e = 0, t = 0;
    for (int s = 0; s < 4; s++) { float a = (s & 1) ? 1.0f : -1.0f, b = (s & 2) ? p : -p;
        ico[k][0] = 0; ico[k][1] = a; ico[k][2] = b; k++; ico[k][0] = a; ico[k][1] = b; ico[k][2] = 0; k++; ico[k][0] = b; ico[k][1] = 0; ico[k][2] = a; k++; }
    static u8 adj[12][12];
    for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) { float dx = ico[i][0] - ico[j][0], dy = ico[i][1] - ico[j][1], dz = ico[i][2] - ico[j][2];
        if (fabsf(dx * dx + dy * dy + dz * dz - 4.0f) < 0.01f && e < 30) { edge[e][0] = (u8)i; edge[e][1] = (u8)j; e++; adj[i][j] = adj[j][i] = 1; } }
    for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) for (int m = j + 1; m < 12; m++) if (adj[i][j] && adj[j][m] && adj[i][m] && t < 20) { tri[t][0] = (u8)i; tri[t][1] = (u8)j; tri[t][2] = (u8)m; t++; }
    for (int i = 0; i < 12; i++) for (int c = 0; c < 3; c++) ico[i][c] *= n;
    static const u32 pal[4] = { 0xff5d6c, 0xffb45e, 0xb890ff, 0x5dffc4 };
    for (int i = 0; i < NS; i++) { sol[i].xo = (e_frand() * 2 - 1) * 3.4f; sol[i].yo = 1.6f + e_frand() * 3.2f; sol[i].a = e_frand() * 6.28f; sol[i].b = e_frand() * 6.28f;
        sol[i].sa = (e_frand() - 0.5f) * 0.07f; sol[i].sb = (e_frand() - 0.5f) * 0.05f; sol[i].rgb = pal[i & 3]; }
    if (getenv("FT_SET") && atoi(getenv("FT_SET")) == 2) ST = ST2;
    for (int m = 0; m < 4; m++) for (int r = 0; r < TR; r++) for (int c = 0; c < TC; c++) HT[m][r][c] = height((float)(c - TC / 2) * CELLS[m], (float)r * CELLS[m]);
    E.glow_near = 0.6f; E.glow_wide = 1.3f;
}
static void frame(void) {
    int s = (int)((E.tick - 1) / 600); if (s > 5) s = 5;
    if (s != stage) { stage = s; dist = 5; E.trail = ST[s].trail; E.solid = ST[s].solid; E.bare_glow = ST[s].bare; E.back = ST[s].solid ? 0x020612 : 0x000000; e_note("stage %d: %s", s, ST[s].name); }
    dist += 0.42f;
    for (int i = 0; i < NS; i++) { sol[i].a += sol[i].sa; sol[i].b += sol[i].sb; }
}
static void draw(void) {
    static EP P[84][72]; const Stage *S = &ST[stage];
    int m = S->mesh, cols = COLS[m], rows = ROWS[m]; float cell = CELLS[m];
    float camz = dist - 5, camx = mid(dist) * 0.8f, camy = 2.7f;
    e_cam(camx, camy, camz, FOCAL, HOR);
    int jb = (int)floorf(camz / cell), ib = (int)lroundf(camx / cell), j0 = 1;
    while ((float)(jb + j0) * cell - camz < 1.0f) j0++;
    for (int j = j0; j <= rows; j++) for (int i = 0; i <= cols; i++) { int c = ib + i - cols / 2;
        e_proj((float)c * cell, HT[m][e_clamp(jb + j, 0, TR - 1)][e_clamp(c + TC / 2, 0, TC - 1)], (float)(jb + j) * cell, &P[j][i]); }
    nfaces = 0;
    for (int j = j0 + 1; j <= rows; j++) {
        float a = 1.18f - (float)j / (float)rows; if (a > 1) a = 1; a = a * sqrtf(a);
        const float *h0 = HT[m][e_clamp(jb + j - 1, 0, TR - 1)], *h1 = HT[m][e_clamp(jb + j, 0, TR - 1)];
        for (int i = 0; i < cols; i++) {
            if (S->lines) { int gl = !(S->near_glow && j > rows / 2); e_line_p(&P[j][i], &P[j][i + 1], 2.5f, 0x6fc3ff, a * 0.8f, gl); e_line_p(&P[j][i], &P[j - 1][i], 2.5f, 0x6fc3ff, a * 0.8f, gl); }
            if (S->hide) { u32 c0 = 0, c1 = 0;
                if (S->solid) { int c = e_clamp(ib + i - cols / 2 + TC / 2, 0, TC - 2); float sx = (h0[c + 1] - h0[c]) / cell, sz = (h1[c] - h0[c]) / cell;
                    c0 = shade(0x2c8a6a, (0.62f + 0.3f * sx - 0.25f * sz) * (0.35f + 0.65f * a)); c1 = shade(0x2c8a6a, (0.55f + 0.3f * sx - 0.25f * sz) * (0.35f + 0.65f * a)); }
                e_tri_p(&P[j][i], &P[j][i + 1], &P[j - 1][i], c0); e_tri_p(&P[j][i + 1], &P[j - 1][i + 1], &P[j - 1][i], c1); nfaces += 2; }
        }
        if (S->lines) e_line_p(&P[j][cols], &P[j - 1][cols], 2.5f, 0x6fc3ff, a * 0.8f, 1);
    }
    for (int i = 0; i < S->nsol; i++) {
        float z = camz + 11.0f + 30.0f * ((float)i + 0.5f) / (float)S->nsol, x = mid(z) + sol[i].xo, y = sol[i].yo;
        float ca = cosf(sol[i].a), sa = sinf(sol[i].a), cb = cosf(sol[i].b), sb = sinf(sol[i].b), w[12][3]; EP q[12];
        for (int v = 0; v < 12; v++) { float vx = ico[v][0], vy = ico[v][1], vz = ico[v][2], x1 = vx * ca + vz * sa, zz = vz * ca - vx * sa;
            w[v][0] = x + x1; w[v][1] = y + vy * cb - zz * sb; w[v][2] = z + vy * sb + zz * cb; e_proj(w[v][0], w[v][1], w[v][2], &q[v]); }
        if (S->lines) for (int e = 0; e < 30; e++) e_line_p(&q[edge[e][0]], &q[edge[e][1]], 2.5f, sol[i].rgb, 0.9f, 1);
        if (S->hide) for (int t = 0; t < 20; t++) { const float *A = w[tri[t][0]], *B = w[tri[t][1]], *C = w[tri[t][2]];
            float ux = B[0] - A[0], uy = B[1] - A[1], uz = B[2] - A[2], vx = C[0] - A[0], vy = C[1] - A[1], vz = C[2] - A[2];
            float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, cx = (A[0] + B[0] + C[0]) / 3 - x, cy = (A[1] + B[1] + C[1]) / 3 - y, cz = (A[2] + B[2] + C[2]) / 3 - z;
            if (nx * cx + ny * cy + nz * cz < 0) { nx = -nx; ny = -ny; nz = -nz; }                               // the normal points out of the solid
            if (nx * (A[0] - camx) + ny * (A[1] - camy) + nz * (A[2] - camz) > 0) continue;                       // a face turned away from the eye is not drawn
            float l = sqrtf(nx * nx + ny * ny + nz * nz); if (l < 1e-6f) continue;
            e_tri_p(&q[tri[t][0]], &q[tri[t][1]], &q[tri[t][2]], S->solid ? shade(sol[i].rgb, 0.3f + 0.7f * (0.35f * nx + 0.8f * ny - 0.45f * nz) / l) : 0); nfaces++; }
    }
    char b[96]; snprintf(b, sizeof b, "%s", S->name); e_text(1, 20, 16, 0xe9e4d6, 1, 0, b);
    snprintf(b, sizeof b, "%d LINES  %d FACES", e_lines3(), nfaces); e_text(0, 20, SH - 34, 0xe9e4d6, 1, 0, b);
    if (E.tick % 600 == 300) e_note("stage %d: %d lines, %d faces", stage, e_lines3(), nfaces);
}
const EngGame eng_game = { .name = "facetest", .ext = "faces", .init = init, .frame = frame, .draw = draw, .depth = 1 };
