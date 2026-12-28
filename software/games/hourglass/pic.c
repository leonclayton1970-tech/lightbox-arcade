// Hourglass: the picture of the dune. A cell is a 2 x 2 block of the kit's light texels, written straight into
// the light planes (k_plane). The ground is kept light: it lives in the kit's planes of light that stays, and only
// the cells that changed since the last frame are written again, so a still dune costs nothing to draw and a fall
// costs a few bytes a grain. A digger's lamp is added on top each frame, over the cells round it only.
#include "hg.h"

#define TX(x) (2 * (x) + 4)     // a cell's first texel (the planes have a margin of four texels)
static u8 *T[3], *ST[3];        // this frame's light, and the light that stays
static u8 dim[GH], lamp[31][31];
int pic_shade = 256;
static u16 gl[256]; static u32 gn;                               // water surfaces lately drawn, for the glints
static const u8 SANDC[4][3] = { { 22, 14, 6 }, { 27, 18, 7 }, { 18, 12, 6 }, { 31, 22, 10 } };

void pic_init(void) {
    k_static_begin(); for (int c = 0; c < 3; c++) ST[c] = k_plane(c);      // the kit hands out the planes that stay only between these two calls: keep hold of them
    k_static_end(); for (int c = 0; c < 3; c++) T[c] = k_plane(c);
    for (int y = 0; y < GH; y++) dim[y] = (u8)(255 - y * 105 / GH);        // the deep dune is darker
    for (int v = 0; v < 31; v++) for (int u = 0; u < 31; u++) { int d2 = (u - 15) * (u - 15) + (v - 15) * (v - 15), f = 232 - d2; lamp[v][u] = (u8)(f <= 0 ? 0 : f * f * 150 / (232 * 232)); }
}
// what a cell looks like: red, green and blue a byte each (96 is full), and how much of the wide glow it gives
static inline u32 look(int i, int y, int *wide) {
    u8 c = cell[i]; int r, g, b; *wide = 0;
    switch (KIND(c)) {
    case SAND: { const u8 *s = SANDC[SHADE(c)]; int f = dim[y] * pic_shade >> 8, t = tmr[i];
        if (cell[i - GW] == EMPTY) f = f * 9 >> 2;                           // a lit crust where sand meets air
        r = s[0] * f >> 8; g = s[1] * f >> 8; b = s[2] * f >> 8;
        if (!(t && cell[i + GW] == EMPTY)) { t = KIND(cell[i + GW]) == SAND && cell[i + 2 * GW] == EMPTY ? tmr[i + GW] * 2 / 3 : 0; }   // (the grain over a strained one shows it too, so the warning is a band and not a thread)
        if (t) { int e = 8 + (t >> 1); if (t > HOLD - WARN && (t & 4)) e += 50; r += e; g += e * 3 >> 2; b += e >> 1; *wide = e * 5; }   // a roof under strain shimmers, harder as it goes
        break; }
    case LOOSE: { const u8 *s = SANDC[SHADE(c)]; r = s[0] * 5 >> 1; g = s[1] * 5 >> 1; b = s[2] * 5 >> 1; *wide = 110; break; }
    case WATER: if (cell[i - GW] == EMPTY) { r = 16; g = 38; b = 66; *wide = 70; gl[gn++ & 255] = (u16)i; } else { r = 2; g = 8 + (dim[y] >> 6); b = 14 + (dim[y] >> 4); } break;
    case ROCK: { int h = (int)(((u32)i * 2654435761u) >> 30); if (cell[i - GW] != ROCK) { r = 21 + h; g = 22 + h; b = 25 + h; } else { r = 8 + h; g = 9 + h; b = 11 + h; }
        if (pic_shade < 256) { r = r * pic_shade >> 8; g = g * pic_shade >> 8; b = b * pic_shade >> 8; } break; }
    case PROP: r = 76; g = 72; b = 62; *wide = 90; break;
    default: return 0;
    }
    return (u32)r | (u32)g << 8 | (u32)b << 16;
}
static inline void draw(int i) {
    int x = i % GW, y = i / GW, w, o = TX(y) * TW + TX(x); u32 rgb = look(i, y, &w);
    for (int c = 0; c < 3; c++) { u32 v = rgb >> (8 * c) & 255; u16 p = (u16)(v | v << 8);
        memcpy(T[c] + o, &p, 2); memcpy(T[c] + o + TW, &p, 2); memcpy(ST[c] + o, &p, 2); memcpy(ST[c] + o + TW, &p, 2);
        if (w) k_plane_wide(TX(x), TX(y), c, (int)v * w >> 6); }
}
static int all_row = GH;
void pic_all(void) { all_row = 0; }                              // a new dune is drawn in from the top over a dozen frames, not in one late one
void pic_cells(void) {
    if (all_row < GH) { int y1 = all_row + 15 > GH ? GH : all_row + 15; for (int i = all_row * GW; i < y1 * GW; i++) draw(i); all_row = y1; }
    for (int k = 0; k < dn; k++) { int i = dl[k]; dflag[i] = 0; draw(i); if (i + GW < GW * GH) draw(i + GW); if (i >= GW && tmr[i]) draw(i - GW); }   // the cell below too: its crust or its surface may have changed; and the one above a strained grain
    dn = 0;
}
// A lamp. Sand, rock and water near it are lit in their own colours and the empty tunnel takes a little of the
// digger's; under water (wet) the light is short and blue.
void pic_lamp(int cx, int cy, int col, int wet, int strength) {
    int cr = k_col8(col, 0), cg = k_col8(col, 1), cb = k_col8(col, 2);
    for (int v = 0; v < 31; v++) { int y = cy + v - 15; if (y < 0 || y >= GH) continue;
        for (int u = 0; u < 31; u++) { int x = cx + u - 15, s = lamp[v][u] * strength >> 8; if (!s || x < 0 || x >= GW) continue;
            int i = y * GW + x, w, a[3]; u32 rgb = look(i, y, &w);
            if (wet) s = s * s >> 8;
            if (rgb) { a[0] = (int)(rgb & 255) * s >> 6; a[1] = (int)(rgb >> 8 & 255) * s >> 6; a[2] = (int)(rgb >> 16 & 255) * s >> 6; }
            else { a[0] = cr * s >> 11; a[1] = cg * s >> 11; a[2] = cb * s >> 11; }
            if (wet) { a[0] /= 3; a[1] = a[1] * 2 / 3; a[2] += s >> 4; }
            int o = TX(y) * TW + TX(x);
            for (int c = 0; c < 3; c++) { if (!a[c]) continue; u8 *p = T[c] + o; int q = p[0] + a[c]; if (q > 255) q = 255; p[0] = p[1] = p[TW] = p[TW + 1] = (u8)q; }
        } }
}
int pic_glint(int *x, int *y) {
    int i = gl[k_vrnd() & 255]; if (KIND(cell[i]) != WATER || cell[i - GW] != EMPTY || i < GW) return 0;
    *x = (i % GW) * 4 + 2; *y = (i / GW) * 4; return 1;
}
