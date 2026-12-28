// Hulldown (working title): a tank game seen from behind the tank. One mission so far.
// Everything here wears pictures from the image AI (art/prompts.txt,
// art/cut.py, art.h and art.bin; art is never drawn in code): the tank's faces, the ground (six kinds
// that melt into each other), a farmhouse and a barn, dry stone walls, and trees, rocks, haystacks and tank traps
// that stand upright and face the eye. The engine lays a picture on a leaning face in true perspective with
// e_skin3 and e_skin3v (engine/eng.c), added for this.
// One mission: Take the hill. You start at the
// north edge of the land; the point is a column of light on a hill south of the middle. Three of theirs hold it and
// three more set out for it, twenty seconds apart, once you stand on it; keep it for a minute. The left stick drives
// the hull, which gains speed as an engine gives it; the right stick turns the turret and lays the gun;
// button 1 fires, button 2 held looks through the gunner's sight. The rules of gun and plate are with the mission's
// code below. button 3 throws smoke, three a mission, and theirs cannot see through it. Shells, flashes and the point are
// lights; smoke, dust, fire and the blast of a tank going up are pictures from the image AI (sheet 5). The sound is the engine's hums and knocks (engine/snd.c); I cannot hear it. With E_DEMO=1 a computer hand
// plays, slow and unsure as a person would be, for tuning and timing: it wins about four missions in five.
// HD_FILM=1 gives the earlier film of the land. The sky is still flat bands made by the game.
// Nothing here is taken from any tank game: the tank is an invented one of no country and no year.
#include "eng.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "art.h"

#define FOCAL 760.0f
#define GN 96                  // the land: cells a side
#define OFS ((GN - 64) * GC * 0.5f)      // the land grew outward from 64 cells a side; this keeps its hills where they were round the farm
#define LIMIT 90.0f            // how far from the middle the tank may go, so the land's edge is never seen
#define GC 4.0f                // and the size of one
#define MID (GN * GC * 0.5f)
#define PX (MID - 6.0f)          // the point: the top of a hill south of the middle of the land
#define PZ (MID - 46.0f)
#define SEE 96.0f              // how far the land is drawn; it fades into the horizon's colour on the way there
#define TANK_FAR 34.0f         // beyond this a tank is drawn in its simple shape
#define WRECK_FAR 16.0f        // and a wreck beyond this: a full tank near the eye costs the chip about a millisecond (docs/CHIP.md)
#define FAR0 48.0f             // beyond this the land is drawn four cells as one, one ground melts into the next by colour alone, and things throw no shade

typedef struct { float o[3], r[3], u[3], f[3]; } Xf;            // a part's place: where its middle foot is and which ways are right, up and forward
typedef struct { float x, z, yaw, ty, el; u32 tint; int dead; } Tank;     // ty: where the turret points (world); el: how far the gun is raised; dead: a wreck
typedef void (*UVF)(const float *p, float *uv);

// the four sheets, taken in whole from art.bin when this is compiled
__asm__(".section .rodata\n.balign 16\nhd_art:\n.incbin \"art.bin\"\n.previous\n");
extern const u8 hd_art[] __attribute__((visibility("hidden")));
static int sh_tank, sh_ground, sh_build, sh_thing, sh_fx, sh_melt[ART_MELTS], cur_sheet; static float cur_clear = 1.0f;      // cur_sheet, cur_clear: the sheet the faces being made wear, and how much of them shows through the haze
#define NC ((GN + 1) * (GN + 1))
static float gh_[NC], glit[NC]; static u8 gkind[NC];             // at each corner of the land: its height, its light, and which ground it is
static struct { float x, y, z, sy, cy, sp, cp; } C;             // the eye
static const float SUN[3] = { -0.66f, 0.46f, 0.59f };           // low and to one side: dusk
static Tank me = { MID, MID, 0.4f, 0.4f, 0.03f, 0xc0dcf8 };
#define NFOE 7
static Tank foes[NFOE] = { { MID + 16.0f, MID + 40.0f, 3.6f, 0, 0.02f, 0xffa482 }, { MID - 52.0f, MID + 48.0f, 2.2f, 0, 0.02f, 0xffa482 }, { MID + 30.0f, MID + 52.0f, 4.4f, 0, 0.02f, 0xffa482 }, { MID + 2.0f, MID + 74.0f, 3.0f, 0, 0.02f, 0xffa482 },
                           { MID - 44.0f, MID - 30.0f, 0.9f, 0, 0.02f, 0xffa482 }, { MID + 22.0f, MID - 44.0f, 5.6f, 0, 0.02f, 0xffa482 }, { MID - 6.0f, MID - 36.0f, 0.3f, 0, 0.02f, 0xffa482 } }; static int nfoe = 6;      // the other side: seven, as a mission might have (HD_TANKS=n for fewer)
static struct { float v, turn, tr, cyaw, cd, ey; int quiet, edge, gas; } D;      // speed, how fast the hull and the turret are turning, the eye's way, distance and height, frames since a stick was touched, frames the edge notice shows, and the computer hand's place on its round
static float zoomk = 1.0f, hide_cd;          // the gunner's sight: how much closer it looks; and how far the eye is behind the tank, for leaving out a tree that would hide it
static int T, off; static float view[3]; static int view_on;       // off (HD_OFF, for timing): 1 no ground melting, 2 no shade, 4 no standing things, 8 no buildings or walls, 16 the sky left out, 32 ground in one size of picture, 64 no ground, 128 the ground drawn tiny (its corners still worked, almost no screen filled), 256 no tanks, 512 far tanks in the full shape, 1024 two grounds mixed by the chip, not from baked tiles, 2048 none of the mission's lights (point, shells, flashes, fires), 4096 no words or marks on the glass       // HD_VIEW=angle,distance,height: stand the eye there for a still

static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void cross3(const float *a, const float *b, float *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static inline void norm3(float *v) { float l = sqrtf(dot3(v, v)); if (l > 1e-9f) { v[0] /= l; v[1] /= l; v[2] /= l; } }
static u32 shade(u32 rgb, float s) { int r = (int)((float)((rgb >> 16) & 255) * s), g = (int)((float)((rgb >> 8) & 255) * s), b = (int)((float)(rgb & 255) * s);
    return (u32)((r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b)); }
static __attribute__((unused)) u32 mix(u32 a, u32 b, float t) { t = clampf(t, 0, 1); int r = (int)((float)((a >> 16) & 255) * (1 - t) + (float)((b >> 16) & 255) * t), g = (int)((float)((a >> 8) & 255) * (1 - t) + (float)((b >> 8) & 255) * t),
    bl = (int)((float)(a & 255) * (1 - t) + (float)(b & 255) * t); return (u32)(r << 16 | g << 8 | bl); }

// ---- the land: gentle hills on a grid of flat faces, each face lit once by the low sun
static float hfun(float x, float z) { float hill = 4.6f * expf(-((x - PX) * (x - PX) + (z - PZ) * (z - PZ)) / 578.0f); x -= OFS; z -= OFS; return hill + 3.2f * sinf(x * 0.045f + 1.0f) * cosf(z * 0.05f + 0.7f) + 1.6f * sinf(x * 0.07f + z * 0.05f + 2.0f) + 0.35f * sinf(x * 0.21f + 1.0f) * sinf(z * 0.17f); }
static inline float hv(int i, int j) { i = i < 0 ? 0 : i > GN ? GN : i; j = j < 0 ? 0 : j > GN ? GN : j; return gh_[j * (GN + 1) + i]; }
static float gh(float x, float z) {                              // the height of the ground at a place, on the same faces that are drawn
    float fx = clampf(x / GC, 0, (float)GN - 0.001f), fz = clampf(z / GC, 0, (float)GN - 0.001f); int i = (int)fx, j = (int)fz; float u = fx - (float)i, v = fz - (float)j;
    float a = hv(i, j), b = hv(i + 1, j), c = hv(i, j + 1), d = hv(i + 1, j + 1);
    return u + v < 1 ? a + u * (b - a) + v * (c - a) : d + (1 - u) * (c - d) + (1 - v) * (b - d);
}
// the farm stands on a levelled yard; the track the tank drives is one curve, with a spur to the yard's gate
#define YX0 (MID + 12.0f)
#define YX1 (MID + 42.0f)
#define YZ0 (MID - 6.0f)
#define YZ1 (MID + 20.0f)
static inline float track_x(float a) { return MID - 10.0f + 9.0f * sinf(a * 1.3f); }
static inline float track_z(float a) { return MID - 14.0f + a * 16.346f; }
static float seg_d(float x, float z, float ax, float az, float bx, float bz) { float dx = bx - ax, dz = bz - az, t = clampf(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz), 0, 1), ex = ax + dx * t - x, ez = az + dz * t - z; return sqrtf(ex * ex + ez * ez); }
static float track_d(float x, float z) { float best = seg_d(x, z, track_x(1.376f), MID + 8.5f, YX0, MID + 8.5f);
    if (x < MID - 23.0f || x > MID + 16.0f) return 99.0f;
    for (float a = -11.0f; a < 12.7f; a += 0.04f) { float d = seg_d(x, z, track_x(a), track_z(a), track_x(a + 0.04f), track_z(a + 0.04f)); if (d < best) best = d; } return best; }
static float hland(float x, float z) { float ox = x < YX0 ? YX0 - x : x > YX1 ? x - YX1 : 0, oz = z < YZ0 ? YZ0 - z : z > YZ1 ? z - YZ1 : 0, w = clampf(1.0f - sqrtf(ox * ox + oz * oz) / 18.0f, 0, 1); w = w * w * (3 - 2 * w);
    return hfun(x, z) * (1 - w) + hfun((YX0 + YX1) * 0.5f, (YZ0 + YZ1) * 0.5f) * w; }
static void land_make(void) {
    for (int j = 0; j <= GN; j++) for (int i = 0; i <= GN; i++) gh_[j * (GN + 1) + i] = hland((float)i * GC, (float)j * GC);
    for (int j = 0; j <= GN; j++) for (int i = 0; i <= GN; i++) { float x = (float)i * GC, z = (float)j * GC, h = hv(i, j), n[3] = { -(hv(i + 1, j) - hv(i - 1, j)) / (2 * GC), 1, -(hv(i, j + 1) - hv(i, j - 1)) / (2 * GC) }; norm3(n);
        float tx = x - OFS, tz = z - OFS, tone = 0.90f + 0.10f * sinf(tx * 0.13f + 0.6f) * sinf(tz * 0.11f + 2.1f) + 0.05f * sinf(tx * 0.37f + tz * 0.29f);                       // the land is patchy, so one picture repeated does not read as a pattern
        glit[j * (GN + 1) + i] = clampf((0.50f + 0.85f * fmaxf(0, dot3(n, SUN))) * tone, 0, 1);
        int k = G_MEADOW; float td = track_d(x, z);
        if (h > 1.5f && td > 9.0f) k = G_DRY;                    // grass is left beside the track, so bare earth never meets dry grass or scree: those pairs have no in-between tiles and would cost the chip two pictures a dot
        if (td < 2.7f) k = G_EARTH;
        if (h < -2.7f || seg_d(x, z, YX0 - 3.0f, MID + 8.5f, YX0 + 1.0f, MID + 8.5f) < 2.5f) k = G_MUD;
        if (x > YX0 + 0.5f && x < YX1 - 0.5f && z > YZ0 + 0.5f && z < YZ1 - 0.5f) k = G_COBBLES;
        if (h > 3.6f && td > 15.5f) k = G_SCREE;
        gkind[j * (GN + 1) + i] = (u8)k; }
}
static inline float clear_at(float x, float z) { float dx = x - C.x, dz = z - C.z, k = clampf((sqrtf(dx * dx + dz * dz) - SEE * 0.35f) / (SEE * 0.65f), 0, 1); return 1.0f - k * sqrtf(k); }   // how much of a thing there shows through the haze

// ---- the eye. The engine's eye looks straight along z, so the world is turned round it here.
static void eye_at(float x, float y, float z, float tx, float ty, float tz) {
    float dx = tx - x, dy = ty - y, dz = tz - z, yaw = atan2f(dx, dz), pitch = atan2f(dy, sqrtf(dx * dx + dz * dz));
    C.x = x; C.y = y; C.z = z; C.sy = sinf(yaw); C.cy = cosf(yaw); C.sp = sinf(pitch); C.cp = cosf(pitch);
}
static inline void to_eye(const float *w, float *e) { float dx = w[0] - C.x, dy = w[1] - C.y, dz = w[2] - C.z, xr = dx * C.cy - dz * C.sy, zr = dx * C.sy + dz * C.cy;
    e[0] = xr; e[1] = dy * C.cp - zr * C.sp; e[2] = zr * C.cp + dy * C.sp; }
static void flat_w(const float (*w)[3], int n, u32 rgb) { float e[6][3]; for (int i = 0; i < n; i++) to_eye(w[i], e[i]); e_face3((const float (*)[3])e, n, rgb); }

// ---- a face of a part. p: its corners in the part's own measure (x right, y up, z forward). `out` says roughly which
// way is outside, so the face is lit and left out when it faces away whichever way round its corners were given.
static inline void place(const Xf *m, const float *p, float *w) { for (int k = 0; k < 3; k++) w[k] = m->o[k] + m->r[k] * p[0] + m->u[k] * p[1] + m->f[k] * p[2]; }
static int facing(const Xf *m, const float (*p)[3], int n, const float *out, float (*w)[3], float *lit) {
    float a[3], b[3], g[3], ow[3]; for (int i = 0; i < n; i++) place(m, p[i], w[i]);
    for (int k = 0; k < 3; k++) { a[k] = w[1][k] - w[0][k]; b[k] = w[n - 1][k] - w[0][k]; ow[k] = m->r[k] * out[0] + m->u[k] * out[1] + m->f[k] * out[2]; }
    cross3(a, b, g); norm3(g); if (dot3(g, ow) < 0) { g[0] = -g[0]; g[1] = -g[1]; g[2] = -g[2]; }
    float v[3] = { w[0][0] - C.x, w[0][1] - C.y, w[0][2] - C.z }; if (dot3(g, v) >= 0) return 0;
    *lit = 0.50f + 0.50f * fmaxf(0, dot3(g, SUN)) + 0.16f * fmaxf(0, g[1]); return 1;
}
static void skin_uv(const Xf *m, const float (*p)[3], const float (*uv)[2], int n, const float *out, u32 tint) {
    float w[4][3], e[4][3], lit; if (!facing(m, p, n, out, w, &lit)) return;
    for (int i = 0; i < n; i++) to_eye(w[i], e[i]); e_skin3(cur_sheet, (const float (*)[3])e, uv, n, shade(tint, lit), cur_clear);
}
static void skin(const Xf *m, const float (*p)[3], int n, UVF f, const float *out, u32 tint) { float uv[4][2]; for (int i = 0; i < n; i++) f(p[i], uv[i]); skin_uv(m, p, (const float (*)[2])uv, n, out, tint); }
static void dark(const Xf *m, const float (*p)[3], int n, const float *out, u32 rgb) { float w[4][3], lit; if (!facing(m, p, n, out, w, &lit)) return; flat_w((const float (*)[3])w, n, shade(rgb, lit)); }

// ---- which dot of which view a place on the tank wears. Each view is laid on flat, the way it was drawn: the side
// view by how far along and how high, the view from above by how far along and how far across, and so on. The
// figures are read off the AI's sheet (art/cut/report.txt gives each view's place on it).
static void view_uv(int v, float fu, float fv, float *uv) { const float *r = art_view[v]; fu = clampf(fu, 0, 1); fv = clampf(fv, 0, 1);
    uv[0] = r[0] + 0.5f + fu * (r[2] - r[0] - 1.0f); uv[1] = r[1] + 0.5f + fv * (r[3] - r[1] - 1.0f); }
static float knots(float x, const float *k, int n) {            // straight lines between pairs of (measure on the tank, share of the view); the measures rise
    if (x <= k[0]) return k[1]; for (int i = 1; i < n; i++) if (x <= k[i * 2]) { float t = (x - k[i * 2 - 2]) / (k[i * 2] - k[i * 2 - 2]); return k[i * 2 - 1] + (k[i * 2 + 1] - k[i * 2 - 1]) * t; }
    return k[n * 2 - 1];
}
// the hull: 6.6 long, 3.3 wide; on the side view 112.1 dots are one unit and the ground is the view's bottom edge
#define HL 3.3f
#define HW 1.65f
static const float K_TOPU[] = { -3.3f, 0, 2.07f, 0.723f, 2.96f, 0.898f, 3.3f, 1 };                 // from above: deck, sloped front plate, nose
static const float K_ENDV[] = { 0, 1, 1.05f, 0.474f, 1.195f, 0.324f, 1.62f, 0.075f, 1.72f, 0 };    // from in front and behind: track, mudguard, plate, roof
static void uv_side(const float *p, float *uv) { view_uv(V_SIDE, (p[2] + HL) / (2 * HL), 1.0f - p[1] * 0.5869f, uv); }
static void uv_sidecut(const float *p, float *uv) { view_uv(V_SIDE_CUT, (p[2] + HL) / (2 * HL), 1.0f - p[1] * 0.5869f, uv); }
static void uv_top(const float *p, float *uv) { view_uv(V_TOP, knots(p[2], K_TOPU, 4), (p[0] + HW) / (2 * HW), uv); }
static void uv_front(const float *p, float *uv) { view_uv(V_FRONT, (HW - p[0]) / (2 * HW), knots(p[1], K_ENDV, 5), uv); }
static void uv_rear(const float *p, float *uv) { view_uv(V_REAR, (p[0] + HW) / (2 * HW), knots(p[1], K_ENDV, 5), uv); }
// the turret: 4.1 long with its box and mantlet, 2.51 wide, measured from the middle of its ring
#define TW 1.255f
static void uv_tside(const float *p, float *uv) { view_uv(V_TSIDE, (p[2] + 2.04f) / 4.1f, 1.0f - p[1] / 1.387f, uv); }
static void uv_ttop(const float *p, float *uv) { view_uv(V_TTOP, (p[2] + 2.04f) / 4.1f, (p[0] + TW) / (2 * TW), uv); }
static void uv_tfront(const float *p, float *uv) { view_uv(V_TFRONT, (TW - p[0]) / (2 * TW), 1.0f - p[1] / 1.335f, uv); }
static void uv_trear(const float *p, float *uv) { view_uv(V_TREAR, (p[0] + TW) / (2 * TW), 1.0f - p[1] / 1.335f, uv); }
static UVF by_way(float ox, float oz) { return fabsf(ox) >= fabsf(oz) ? uv_tside : oz > 0 ? uv_tfront : uv_trear; }

#define Q4(a0, a1, a2, b0, b1, b2, c0, c1, c2, d0, d1, d2) { { a0, a1, a2 }, { b0, b1, b2 }, { c0, c1, c2 }, { d0, d1, d2 } }
static void ring(const Xf *m, const float (*lo)[3], const float (*hi)[3], int n, u32 tint) {     // a band of faces between two rings of corners, and a lid on the upper one
    float cx = 0, cz = 0; for (int k = 0; k < n; k++) { cx += lo[k][0]; cz += lo[k][2]; } cx /= (float)n; cz /= (float)n;
    for (int i = 0; i < n; i++) { int j = (i + 1) % n;
        float o[3] = { (lo[i][0] + lo[j][0]) * 0.5f - cx, 0, (lo[i][2] + lo[j][2]) * 0.5f - cz }, ex = lo[j][0] - lo[i][0], ez = lo[j][2] - lo[i][2];
        float nx = ez, nz = -ex; if (nx * o[0] + nz * o[2] < 0) { nx = -nx; nz = -nz; }                // straight out from this side, not from the middle
        float q[4][3] = Q4(lo[i][0], lo[i][1], lo[i][2], lo[j][0], lo[j][1], lo[j][2], hi[j][0], hi[j][1], hi[j][2], hi[i][0], hi[i][1], hi[i][2]);
        float o2[3] = { nx, 0, nz }; skin(m, (const float (*)[3])q, 4, by_way(nx, nz), o2, tint); }
    static const float up[3] = { 0, 1, 0 };
    for (int i = 1; i + 1 < n; i++) { float t[3][3] = { { hi[0][0], hi[0][1], hi[0][2] }, { hi[i][0], hi[i][1], hi[i][2] }, { hi[i + 1][0], hi[i + 1][1], hi[i + 1][2] } }; skin(m, (const float (*)[3])t, 3, uv_ttop, up, tint); }
}
static void box(const Xf *m, float x0, float x1, float y0, float y1, float z0, float z1, u32 tint) {     // a box on the turret: its sides, front, back and lid wear the turret's views
    float lo[4][3] = { { x1, y0, z1 }, { x1, y0, z0 }, { x0, y0, z0 }, { x0, y0, z1 } }, hi[4][3] = { { x1, y1, z1 }, { x1, y1, z0 }, { x0, y1, z0 }, { x0, y1, z1 } };
    ring(m, (const float (*)[3])lo, (const float (*)[3])hi, 4, tint);
    static const float dn[3] = { 0, -1, 0 }; dark(m, (const float (*)[3])lo, 4, dn, 0x1c1e20);
}

static void tank_draw(const Tank *t) {
    static const float UP[3] = { 0, 1, 0 }, FW[3] = { 0, 0, 1 }, BK[3] = { 0, 0, -1 }, FU[3] = { 0, 1, 1 }, BU[3] = { 0, 1, -1 };
    float s = sinf(t->yaw), c = cosf(t->yaw); Xf h;
    // the hull sits on the ground under its four corners
    float hf = gh(t->x + s * HL, t->z + c * HL), hb = gh(t->x - s * HL, t->z - c * HL), hr = gh(t->x + c * HW, t->z - s * HW), hl = gh(t->x - c * HW, t->z + s * HW);
    h.f[0] = s * 2 * HL; h.f[1] = hf - hb; h.f[2] = c * 2 * HL; norm3(h.f); h.r[0] = c * 2 * HW; h.r[1] = hr - hl; h.r[2] = -s * 2 * HW; norm3(h.r);
    cross3(h.f, h.r, h.u); norm3(h.u); cross3(h.u, h.f, h.r); h.o[0] = t->x; h.o[1] = (hf + hb + hr + hl) * 0.25f; h.o[2] = t->z;
    u32 tint = t->dead ? 0x54463e : t->tint;                                       // a wreck is burnt dark
    cur_sheet = sh_tank; cur_clear = clear_at(t->x, t->z);
    if ((t->x - C.x) * (t->x - C.x) + (t->z - C.z) * (t->z - C.z) > (t->dead ? WRECK_FAR * WRECK_FAR : TANK_FAR * TANK_FAR) * zoomk * zoomk && !(off & 512)) {      // far off: the same tank in 17 faces, where the near one has about 80
        const float wt = 1.28f, yt = 1.62f, yf = 1.195f, zr = -2.84f, zt = 2.07f, zg = 2.96f;
        for (int k = -1; k <= 1; k += 2) { float sd = (float)k, out[3] = { sd, 0, 0 };
            float lo[4][3] = Q4(sd * HW, yf, -HL, sd * HW, yf, HL, sd * HW, 0, HL, sd * HW, 0, -HL); skin(&h, (const float (*)[3])lo, 4, uv_side, out, tint);
            float up[4][3] = Q4(sd * wt, yt, zr, sd * wt, yt, zt, sd * wt, yf, zg, sd * wt, yf, zr); skin(&h, (const float (*)[3])up, 4, uv_side, out, tint); }
        float fr[4][3] = Q4(-HW, yf, HL, HW, yf, HL, HW, 0, HL, -HW, 0, HL); skin(&h, (const float (*)[3])fr, 4, uv_front, FW, tint);
        float re[4][3] = Q4(-HW, yf, -HL, HW, yf, -HL, HW, 0, -HL, -HW, 0, -HL); skin(&h, (const float (*)[3])re, 4, uv_rear, BK, tint);
        float mg[4][3] = Q4(-HW, yf, -HL, HW, yf, -HL, HW, yf, HL, -HW, yf, HL); skin(&h, (const float (*)[3])mg, 4, uv_top, UP, tint);
        float dk[4][3] = Q4(-wt, yt, zr, wt, yt, zr, wt, yt, zt, -wt, yt, zt); skin(&h, (const float (*)[3])dk, 4, uv_top, UP, tint);
        float gl[4][3] = Q4(-wt, yt, zt, wt, yt, zt, wt, yf, zg, -wt, yf, zg); skin(&h, (const float (*)[3])gl, 4, uv_front, FU, tint);
        float bk[4][3] = Q4(-wt, yt, zr, wt, yt, zr, wt, yf, zr, -wt, yf, zr); skin(&h, (const float (*)[3])bk, 4, uv_rear, BK, tint);
        Xf tu, g; float rel = t->ty - t->yaw, cr = cosf(rel), sr = sinf(rel), ce = cosf(t->el), se = sinf(t->el);
        for (int k = 0; k < 3; k++) { tu.f[k] = h.f[k] * cr + h.r[k] * sr; tu.u[k] = h.u[k]; tu.o[k] = h.o[k] + h.f[k] * 0.17f + h.u[k] * yt; } cross3(tu.u, tu.f, tu.r);
        box(&tu, -1.0f, 1.0f, 0, 0.955f, -1.5f, 1.5f, tint);
        for (int k = 0; k < 3; k++) { g.f[k] = tu.f[k] * ce + tu.u[k] * se; g.r[k] = tu.r[k]; g.o[k] = tu.o[k] + tu.f[k] * 1.6f + tu.u[k] * 0.5f; } cross3(g.f, g.r, g.u);
        float uv[4][2]; view_uv(V_GUN, 0.096f, 0.2f, uv[0]); view_uv(V_GUN, 1.0f, 0.2f, uv[1]); view_uv(V_GUN, 1.0f, 0.8f, uv[2]); view_uv(V_GUN, 0.096f, 0.8f, uv[3]);
        float gh2[4][3] = Q4(-0.15f, 0, 0.4f, -0.15f, 0, 4.2f, 0.15f, 0, 4.2f, 0.15f, 0, 0.4f), gv[4][3] = Q4(0, -0.15f, 0.4f, 0, -0.15f, 4.2f, 0, 0.15f, 4.2f, 0, 0.15f, 0.4f);      // the gun as two flat strips crossed
        static const float RT[3] = { 1, 0, 0 }, LT[3] = { -1, 0, 0 }, DN[3] = { 0, -1, 0 };
        skin_uv(&g, (const float (*)[3])gh2, (const float (*)[2])uv, 4, UP, tint); skin_uv(&g, (const float (*)[3])gh2, (const float (*)[2])uv, 4, DN, tint);
        skin_uv(&g, (const float (*)[3])gv, (const float (*)[2])uv, 4, RT, tint); skin_uv(&g, (const float (*)[3])gv, (const float (*)[2])uv, 4, LT, tint);
        return; }
    const float wt = 1.28f, wb = 1.42f, yt = 1.62f, yf = 1.195f, yu = 1.05f, zr = -2.84f, zt = 2.07f, zg = 2.96f;
    {   // the plates above the tracks: roof, sloped front plate, back wall and two leaning sides
        float deck[4][3] = Q4(-wt, yt, zr, wt, yt, zr, wt, yt, zt, -wt, yt, zt); skin(&h, (const float (*)[3])deck, 4, uv_top, UP, tint);
        float glac[4][3] = Q4(-wt, yt, zt, wt, yt, zt, wb, yf, zg, -wb, yf, zg); skin(&h, (const float (*)[3])glac, 4, uv_front, FU, tint);
        float back[4][3] = Q4(-wt, yt, zr, wt, yt, zr, wb, yf, zr, -wb, yf, zr); skin(&h, (const float (*)[3])back, 4, uv_rear, BK, tint);
        float shelf[4][3] = Q4(-wb, yf, -3.06f, wb, yf, -3.06f, wb, yf, zr, -wb, yf, zr); skin(&h, (const float (*)[3])shelf, 4, uv_top, UP, tint);
        float nose[4][3] = Q4(-HW, yf, zg, HW, yf, zg, HW, 0.87f, 3.27f, -HW, 0.87f, 3.27f); skin(&h, (const float (*)[3])nose, 4, uv_front, FU, tint);
        float tail[4][3] = Q4(-HW, yf, -3.06f, HW, yf, -3.06f, HW, 0.87f, -HL, -HW, 0.87f, -HL); skin(&h, (const float (*)[3])tail, 4, uv_rear, BU, tint);
        float lowf[4][3] = Q4(-1.0f, yu, 3.1f, 1.0f, yu, 3.1f, 1.0f, 0.28f, 2.7f, -1.0f, 0.28f, 2.7f); skin(&h, (const float (*)[3])lowf, 4, uv_front, FW, tint);
        float lowb[4][3] = Q4(-1.0f, yu, -3.1f, 1.0f, yu, -3.1f, 1.0f, 0.28f, -2.8f, -1.0f, 0.28f, -2.8f); skin(&h, (const float (*)[3])lowb, 4, uv_rear, BK, tint);
    }
    static const float TR[7][2] = { { -2.48f, 0 }, { 2.38f, 0 }, { 3.14f, 0.455f }, { 2.96f, 0.95f }, { -2.88f, 1.0f }, { -3.15f, 0.59f }, { -2.97f, 0.28f } };   // a track's outline from the side: (along, up)
    for (int k = -1; k <= 1; k += 2) { float sd = (float)k, out[3] = { sd, 0, 0 }, xi = sd * 1.02f, xo = sd * HW;
        float side[4][3] = Q4(sd * wt, yt, zr, sd * wt, yt, zt, sd * wb, yf, zg, sd * wb, yf, zr); skin(&h, (const float (*)[3])side, 4, uv_side, out, tint);
        float mudt[4][3] = Q4(sd * wb, yf, -3.06f, sd * wb, yf, zg, xo, yf, zg, xo, yf, -3.06f); skin(&h, (const float (*)[3])mudt, 4, uv_top, UP, tint);       // the mudguard's top
        float muds[4][3] = Q4(xo, yf, -3.06f, xo, yf, zg, xo, yu, zg, xo, yu, -3.06f); skin(&h, (const float (*)[3])muds, 4, uv_side, out, tint);                 // and its edge
        float gear[4][3] = Q4(xo, yu, -HL, xo, yu, HL, xo, 0, HL, xo, 0, -HL); skin(&h, (const float (*)[3])gear, 4, uv_sidecut, out, tint);                      // wheels and track, with daylight between them
        float wall[4][3] = Q4(sd * 1.0f, yu, -3.0f, sd * 1.0f, yu, 3.0f, sd * 1.0f, 0.2f, 3.0f, sd * 1.0f, 0.2f, -3.0f); dark(&h, (const float (*)[3])wall, 4, out, 0x202224);   // the hull's side behind the wheels
        for (int e = 1; e < 7; e++) { if (e == 3) continue; const float *a = TR[e], *b = TR[(e + 1) % 7]; float o2[3] = { 0, -(b[0] - a[0]), b[1] - a[1] };     // the track's tread where it shows at each end
            float q[4][3] = Q4(xi, a[1], a[0], xo, a[1], a[0], xo, b[1], b[0], xi, b[1], b[0]); skin(&h, (const float (*)[3])q, 4, o2[2] > 0 ? uv_front : uv_rear, o2, tint); }
    }
    // the turret turns on its ring
    Xf tu; float rel = t->ty - t->yaw, cr = cosf(rel), sr = sinf(rel);
    for (int k = 0; k < 3; k++) { tu.f[k] = h.f[k] * cr + h.r[k] * sr; tu.u[k] = h.u[k]; tu.o[k] = h.o[k] + h.f[k] * 0.17f + h.u[k] * yt; } cross3(tu.u, tu.f, tu.r);
    {   const float a = 1.47f, b = TW, cz = 0.55f, cx = 0.5f, y0 = 0.0f, y1 = 0.955f;
        float lo[8][3] = { { b - cx, y0, a }, { b, y0, a - cz }, { b, y0, -a + cz }, { b - cx, y0, -a }, { -b + cx, y0, -a }, { -b, y0, -a + cz }, { -b, y0, a - cz }, { -b + cx, y0, a } }, hi[8][3];
        for (int i = 0; i < 8; i++) { hi[i][0] = lo[i][0] * 0.72f; hi[i][1] = y1; hi[i][2] = lo[i][2] > 0 ? lo[i][2] * 0.94f : lo[i][2] * 0.84f; }
        ring(&tu, (const float (*)[3])lo, (const float (*)[3])hi, 8, tint);
        float cl[8][3], ch[8][3]; for (int i = 0; i < 8; i++) { float an = ((float)i + 0.5f) * 0.7853982f; cl[i][0] = sinf(an) * 0.58f; cl[i][1] = y1; cl[i][2] = cosf(an) * 0.58f - 0.3f; ch[i][0] = cl[i][0]; ch[i][1] = 1.2f; ch[i][2] = cl[i][2]; }
        ring(&tu, (const float (*)[3])cl, (const float (*)[3])ch, 8, tint);                                   // the commander's cupola
        box(&tu, -0.66f, 0.66f, 0.24f, 0.80f, -2.04f, -1.25f, tint);                                         // the stowage box behind
        box(&tu, -0.60f, 0.60f, 0.08f, 0.92f, 1.25f, 2.0f, tint);                                            // the mantlet in front
    }
    // the gun: a six-sided barrel and a fatter muzzle brake, each side wearing the gun's side view
    Xf g; float ce = cosf(t->el), se = sinf(t->el);
    for (int k = 0; k < 3; k++) { g.f[k] = tu.f[k] * ce + tu.u[k] * se; g.r[k] = tu.r[k]; g.o[k] = tu.o[k] + tu.f[k] * 1.6f + tu.u[k] * 0.5f; } cross3(g.f, g.r, g.u);
    static const float SEG[2][6] = { { 0.4f, 3.3f, 0.13f, 0.096f, 0.779f, 0.25f }, { 3.3f, 4.2f, 0.20f, 0.779f, 1.0f, 0.11f } };   // from, to, how thick, and its share of the view along and across
    for (int sg = 0; sg < 2; sg++) { const float *S = SEG[sg];
        for (int i = 0; i < 6; i++) { float a0 = (float)i * 1.0471976f, a1 = a0 + 1.0471976f, x0 = sinf(a0) * S[2], y0 = cosf(a0) * S[2], x1 = sinf(a1) * S[2], y1 = cosf(a1) * S[2];
            float q[4][3] = Q4(x0, y0, S[0], x0, y0, S[1], x1, y1, S[1], x1, y1, S[0]), uv[4][2], out[3] = { x0 + x1, y0 + y1, 0 };
            view_uv(V_GUN, S[3], S[5], uv[0]); view_uv(V_GUN, S[4], S[5], uv[1]); view_uv(V_GUN, S[4], 1.0f - S[5], uv[2]); view_uv(V_GUN, S[3], 1.0f - S[5], uv[3]);
            skin_uv(&g, (const float (*)[3])q, (const float (*)[2])uv, 4, out, tint); }
        for (int i = 1; i < 5; i++) { float an[3] = { 0, (float)i * 1.0471976f, (float)(i + 1) * 1.0471976f }, q[3][3];                     // the open end, dark
            for (int k = 0; k < 3; k++) { q[k][0] = sinf(an[k]) * S[2]; q[k][1] = cosf(an[k]) * S[2]; q[k][2] = S[1]; } dark(&g, (const float (*)[3])q, 3, FW, 0x0c0c0e);
            for (int k = 0; k < 3; k++) q[k][2] = S[0]; dark(&g, (const float (*)[3])q, 3, BK, 0x2a2c2e); }
    }
}

// ---- shade on the ground: black laid over it, part solid. Not art, only less light.
#define SHX 0.97f
#define SHZ (-0.87f)           // which way a shadow falls, and how long it is for each unit of height (the true dusk shadow would be half as long again)
static void shade_w(float (*w)[3], int n, const float *al) {
    static const u32 none[4] = { 0, 0, 0, 0 }; static const float one[4] = { 1, 1, 1, 1 }; float e[4][3], uv[4][2], a[4];
    for (int i = 0; i < n; i++) { float dx = w[i][0] - C.x, dz = w[i][2] - C.z; w[i][1] = gh(w[i][0], w[i][2]) + 0.05f + 0.003f * sqrtf(dx * dx + dz * dz); to_eye(w[i], e[i]);
        a[i] = al[i] * clear_at(w[i][0], w[i][2]); uv[i][0] = art_tile[0][4][0] + 8; uv[i][1] = art_tile[0][4][1] + 8; }
    e_skin3v(sh_ground, (const float (*)[3])e, (const float (*)[2])uv, n, none, one, a);
}
static void shade_box(const float (*c)[2], float h, float near_a, float far_a) {      // the shadow of a box whose foot has corners c (in order round it) and which is h high
    float sx = SHX * h, sz = SHZ * h, mx = (c[0][0] + c[1][0] + c[2][0] + c[3][0]) * 0.25f, mz = (c[0][1] + c[1][1] + c[2][1] + c[3][1]) * 0.25f;
    for (int i = 0; i < 4; i++) { const float *a = c[i], *b = c[(i + 1) % 4]; float nx = b[1] - a[1], nz = -(b[0] - a[0]); if (nx * ((a[0] + b[0]) * 0.5f - mx) + nz * ((a[1] + b[1]) * 0.5f - mz) < 0) { nx = -nx; nz = -nz; }
        if (nx * sx + nz * sz <= 0) continue;                                             // only the sides away from the sun throw shade outside the foot
        float len = sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1])); int n = (int)(len / 4.0f) + 1;
        for (int k = 0; k < n; k++) { float t0 = (float)k / (float)n, t1 = (float)(k + 1) / (float)n, x0 = a[0] + (b[0] - a[0]) * t0, z0 = a[1] + (b[1] - a[1]) * t0, x1 = a[0] + (b[0] - a[0]) * t1, z1 = a[1] + (b[1] - a[1]) * t1;
            float w[4][3] = Q4(x0, 0, z0, x1, 0, z1, x1 + sx, 0, z1 + sz, x0 + sx, 0, z0 + sz), al[4] = { near_a, near_a, far_a, far_a }; shade_w(w, 4, al); } }
}
static void shade_blob(float x, float z, float wide, float tall) {                    // the soft shadow of a thing that stands on the land
    float l = sqrtf(SHX * SHX + SHZ * SHZ), ux = SHX / l, uz = SHZ / l, a = tall * 0.5f * l * 0.5f + wide * 0.3f, b = wide * 0.36f, cx = x + ux * (a - wide * 0.25f), cz = z + uz * (a - wide * 0.25f);
    for (int i = 0; i < 6; i++) { float a0 = (float)i * 1.0471976f, a1 = a0 + 1.0471976f;
        float w[3][3] = { { cx, 0, cz }, { cx + ux * cosf(a0) * a - uz * sinf(a0) * b, 0, cz + uz * cosf(a0) * a + ux * sinf(a0) * b }, { cx + ux * cosf(a1) * a - uz * sinf(a1) * b, 0, cz + uz * cosf(a1) * a + ux * sinf(a1) * b } };
        static const float al[3] = { 0.62f, 0, 0 }; shade_w(w, 3, al); }
}
static void tank_shade(const Tank *t) { float s = sinf(t->yaw), c = cosf(t->yaw), f[4][2], al[4] = { 0.5f, 0.5f, 0.5f, 0.5f }, w[4][3];
    static const float q[4][2] = { { -1.7f, -3.3f }, { 1.7f, -3.3f }, { 1.7f, 3.3f }, { -1.7f, 3.3f } };
    for (int i = 0; i < 4; i++) { f[i][0] = t->x + c * q[i][0] + s * q[i][1]; f[i][1] = t->z - s * q[i][0] + c * q[i][1]; w[i][0] = f[i][0]; w[i][1] = 0; w[i][2] = f[i][1]; }
    shade_w(w, 4, al); shade_box((const float (*)[2])f, 1.9f, 0.5f, 0.3f);
}

// ---- a face given in the world (not in a part's own measure): lit by its lean, left out when it faces away
static void skin_w(const float (*w)[3], const float (*uv)[2], int n, const float *out, u32 tint) {
    float a[3], b[3], g[3], e[4][3]; for (int k = 0; k < 3; k++) { a[k] = w[1][k] - w[0][k]; b[k] = w[n - 1][k] - w[0][k]; }
    cross3(a, b, g); norm3(g); if (dot3(g, out) < 0) { g[0] = -g[0]; g[1] = -g[1]; g[2] = -g[2]; }
    float v[3] = { w[0][0] - C.x, w[0][1] - C.y, w[0][2] - C.z }; if (dot3(g, v) >= 0) return;
    float lit = 0.50f + 0.50f * fmaxf(0, dot3(g, SUN)) + 0.16f * fmaxf(0, g[1]);
    for (int i = 0; i < n; i++) to_eye(w[i], e[i]); e_skin3(cur_sheet, (const float (*)[3])e, uv, n, shade(tint, lit > 1 ? 1 : lit), cur_clear);
}
static void pic_uv(const float *r, float fu, float fv, float *uv) { uv[0] = r[0] + 0.5f + clampf(fu, 0, 1) * (r[2] - r[0] - 1.0f); uv[1] = r[1] + 0.5f + clampf(fv, 0, 1) * (r[3] - r[1] - 1.0f); }

// ---- buildings: a box with a pitched roof. The long walls, the end walls with their pointed tops and the roof's
// two slopes each wear one flat view. They stand on the levelled yard.
typedef struct { float x, z, yaw, L, D, H; int vl, ve; u32 rooft; } Bld;
static const Bld BLD[] = { { MID + 22.0f, MID + 13.0f, 0, 11.0f, 6.6f, 3.9f, B_HOUSE_LONG, B_HOUSE_END, 0xffffff },      // the farmhouse
                           { MID + 36.0f, MID + 2.5f, 1.5707963f, 12.0f, 7.6f, 4.4f, B_BARN_LONG, B_BARN_END, 0xa89c94 } };  // the barn, its roof the same tiles gone dark
#define NBLD ((int)(sizeof BLD / sizeof BLD[0]))
static void bld_draw(const Bld *b) {
    static const float UP[3] = { 0, 1, 0 }; float s = sinf(b->yaw), c = cosf(b->yaw), hl = b->L * 0.5f, hd = b->D * 0.5f, H = b->H; Xf m = { { b->x, gh(b->x, b->z) - 0.05f, b->z }, { c, 0, -s }, { 0, 1, 0 }, { s, 0, c } };
    const float *rl = art_build[b->vl], *re = art_build[b->ve], *rr = art_build[B_ROOF]; float gs = art_gable[b->ve], G = b->D * gs * (re[3] - re[1]) / (re[2] - re[0]), ov = 0.4f, ye = H - ov * G / hd;
    cur_sheet = sh_build; cur_clear = clear_at(b->x, b->z);
    for (int k = -1; k <= 1; k += 2) { float sd = (float)k, uv[4][2];
        float lw[4][3] = Q4(-hl, 0, sd * hd, hl, 0, sd * hd, hl, H, sd * hd, -hl, H, sd * hd), o1[3] = { 0, 0, sd };                               // a long wall
        pic_uv(rl, k > 0 ? 1 : 0, 1, uv[0]); pic_uv(rl, k > 0 ? 0 : 1, 1, uv[1]); pic_uv(rl, k > 0 ? 0 : 1, 0, uv[2]); pic_uv(rl, k > 0 ? 1 : 0, 0, uv[3]);
        skin_uv(&m, (const float (*)[3])lw, (const float (*)[2])uv, 4, o1, 0xffffff);
        float ew[4][3] = Q4(sd * hl, 0, -hd, sd * hl, 0, hd, sd * hl, H, hd, sd * hl, H, -hd), o2[3] = { sd, 0, 0 };                               // an end wall, then its pointed top
        pic_uv(re, k > 0 ? 0 : 1, 1, uv[0]); pic_uv(re, k > 0 ? 1 : 0, 1, uv[1]); pic_uv(re, k > 0 ? 1 : 0, gs, uv[2]); pic_uv(re, k > 0 ? 0 : 1, gs, uv[3]);
        skin_uv(&m, (const float (*)[3])ew, (const float (*)[2])uv, 4, o2, 0xffffff);
        float gw[3][3] = { { sd * hl, H, -hd }, { sd * hl, H, hd }, { sd * hl, H + G, 0 } };
        pic_uv(re, k > 0 ? 0 : 1, gs, uv[0]); pic_uv(re, k > 0 ? 1 : 0, gs, uv[1]); pic_uv(re, 0.5f, 0, uv[2]);
        skin_uv(&m, (const float (*)[3])gw, (const float (*)[2])uv, 3, o2, 0xffffff);
        float rf[4][3] = Q4(-hl - ov, ye, sd * (hd + ov), hl + ov, ye, sd * (hd + ov), hl + ov, H + G, 0, -hl - ov, H + G, 0), o3[3] = { 0, hd, sd * G };   // one slope of the roof, eaves a little past the walls
        pic_uv(rr, k > 0 ? 1 : 0, 1, uv[0]); pic_uv(rr, k > 0 ? 0 : 1, 1, uv[1]); pic_uv(rr, k > 0 ? 0 : 1, 0, uv[2]); pic_uv(rr, k > 0 ? 1 : 0, 0, uv[3]);
        skin_uv(&m, (const float (*)[3])rf, (const float (*)[2])uv, 4, o3, b->rooft); }
    (void)UP;
}
static void bld_shade(const Bld *b) { float s = sinf(b->yaw), c = cosf(b->yaw), hl = b->L * 0.5f, hd = b->D * 0.5f, f[4][2]; const float q[4][2] = { { -hl, -hd }, { hl, -hd }, { hl, hd }, { -hl, hd } };
    for (int i = 0; i < 4; i++) { f[i][0] = b->x + c * q[i][0] + s * q[i][1]; f[i][1] = b->z - s * q[i][0] + c * q[i][1]; } shade_box((const float (*)[2])f, b->H + 1.2f, 0.5f, 0.34f);
}

// ---- dry stone walls: lengths of about one picture, each standing on the ground at its two ends
static const float WALLS[][4] = { { 12, -6, 12, 3.5f }, { 12, 11.5f, 12, 20 }, { 12, 20, 42, 20 }, { 42, 20, 42, -6 }, { 42, -6, 12, -6 },      // round the yard, with a gate to the west
                                  { -40, -24, -27, 8 }, { -27, 8, -31, 40 }, { 14, -34, 44, -28 } };                                           // and along two fields
#define NWALL ((int)(sizeof WALLS / sizeof WALLS[0]))
#define WALLH 1.2f
#define WALLT 0.36f
static void walls_draw(void) {
    const float *r = art_build[B_WALL]; cur_sheet = sh_build;
    for (int s = 0; s < NWALL; s++) { float ax = MID + WALLS[s][0], az = MID + WALLS[s][1], bx = MID + WALLS[s][2], bz = MID + WALLS[s][3], dx = bx - ax, dz = bz - az, len = sqrtf(dx * dx + dz * dz); int n = (int)(len / 3.9f + 0.5f); if (n < 1) n = 1;
        float nx = dz / len * WALLT, nz = -dx / len * WALLT;
        for (int k = 0; k < n; k++) { float x0 = ax + dx * (float)k / (float)n, z0 = az + dz * (float)k / (float)n, x1 = ax + dx * (float)(k + 1) / (float)n, z1 = az + dz * (float)(k + 1) / (float)n;
            if (fabsf((x0 + x1) * 0.5f - C.x) > SEE || fabsf((z0 + z1) * 0.5f - C.z) > SEE) continue;
            float y0 = gh(x0, z0) - 0.1f, y1 = gh(x1, z1) - 0.1f, uv[4][2], u0 = (k & 1) ? 1.0f : 0.0f, u1 = 1.0f - u0; cur_clear = clear_at((x0 + x1) * 0.5f, (z0 + z1) * 0.5f);
            for (int sd = -1; sd <= 1; sd += 2) { float ox = nx * (float)sd, oz = nz * (float)sd, o[3] = { ox, 0, oz };
                float q[4][3] = Q4(x0 + ox, y0, z0 + oz, x1 + ox, y1, z1 + oz, x1 + ox, y1 + WALLH, z1 + oz, x0 + ox, y0 + WALLH, z0 + oz);
                pic_uv(r, u0, 1, uv[0]); pic_uv(r, u1, 1, uv[1]); pic_uv(r, u1, 0.04f, uv[2]); pic_uv(r, u0, 0.04f, uv[3]); skin_w((const float (*)[3])q, (const float (*)[2])uv, 4, o, 0xffffff); }
            {   float q[4][3] = Q4(x0 - nx, y0 + WALLH, z0 - nz, x1 - nx, y1 + WALLH, z1 - nz, x1 + nx, y1 + WALLH, z1 + nz, x0 + nx, y0 + WALLH, z0 + nz), o[3] = { 0, 1, 0 };      // its top course
                pic_uv(r, u0, 0.02f, uv[0]); pic_uv(r, u1, 0.02f, uv[1]); pic_uv(r, u1, 0.26f, uv[2]); pic_uv(r, u0, 0.26f, uv[3]); skin_w((const float (*)[3])q, (const float (*)[2])uv, 4, o, 0xfff6ea); }
            for (int e = 0; e < 2; e++) { if ((e == 0 && k != 0) || (e == 1 && k != n - 1)) continue; float x = e ? x1 : x0, z = e ? z1 : z0, y = e ? y1 : y0, o[3] = { e ? dx : -dx, 0, e ? dz : -dz };     // the end of a wall
                float q[4][3] = Q4(x - nx, y, z - nz, x + nx, y, z + nz, x + nx, y + WALLH, z + nz, x - nx, y + WALLH, z - nz);
                pic_uv(r, 0.40f, 1, uv[0]); pic_uv(r, 0.56f, 1, uv[1]); pic_uv(r, 0.56f, 0.04f, uv[2]); pic_uv(r, 0.40f, 0.04f, uv[3]); skin_w((const float (*)[3])q, (const float (*)[2])uv, 4, o, 0xffffff); } } }
}

// ---- things that stand on the land: one upright picture each, turned to face the eye
typedef struct { float x, z, h; int v; } Thing;                   // where (from the middle of the land), how tall, which picture
static const Thing THINGS[] = {
    { 5, 23, 9.5f, T_OAK }, { 38, 15, 8.5f, T_OAK }, { -46, 30, 10.0f, T_OAK }, { 30, -40, 9.0f, T_OAK },
    { -34, -6, 11.0f, T_PINE }, { -38, 2, 12.0f, T_PINE }, { -31, 5, 10.0f, T_PINE }, { -42, -12, 11.5f, T_PINE }, { -37, 15, 10.5f, T_PINE }, { -46, 6, 12.0f, T_PINE },
    { -40, 60, 11.0f, T_PINE }, { -46, 67, 12.0f, T_PINE }, { -36, 72, 10.0f, T_PINE }, { 50, 34, 11.0f, T_PINE }, { 55, 28, 12.0f, T_PINE },
    { 2, 47, 8.0f, T_DEAD }, { -20, -34, 7.5f, T_DEAD },
    { 4, -21, 2.9f, T_HEDGE }, { 9, -22, 3.1f, T_HEDGE }, { 14, -22.5f, 2.9f, T_HEDGE }, { 19, -22.5f, 3.0f, T_HEDGE }, { 24, 26, 2.8f, T_HEDGE }, { 29, 26.5f, 3.0f, T_HEDGE },
    { -22, -4, 2.7f, T_BOULDER }, { 10, -32, 3.1f, T_BOULDER }, { -14, 62, 2.4f, T_BOULDER },
    { -17, 12, 1.5f, T_ROCKS }, { -5, -22, 1.4f, T_ROCKS }, { 24, -14, 1.6f, T_ROCKS }, { 8, 36, 1.3f, T_ROCKS },
    { 28, 1, 3.2f, T_HAY }, { 31, -2.5f, 3.0f, T_HAY }, { -23, 26, 3.3f, T_HAY }, { -28, 21, 3.1f, T_HAY },
    { -24, 68, 2.2f, T_TRAP }, { -20, 67.5f, 2.2f, T_TRAP }, { -16, 68, 2.2f, T_TRAP }, { -12, 67.5f, 2.2f, T_TRAP }, { -8, 68, 2.2f, T_TRAP }, { 7, 52, 2.2f, T_TRAP }, { 11, 51, 2.2f, T_TRAP } };
#define NNEAR ((int)(sizeof THINGS / sizeof THINGS[0]))
#define NMORE 40
static Thing MORE[NMORE];                                         // a scatter further out, placed when the land is made
#define NTHING (NNEAR + NMORE)
static inline const Thing *thing(int i) { return i < NNEAR ? THINGS + i : MORE + (i - NNEAR); }
static int film;                                                  // HD_FILM: the earlier film, not the drive
static int trace;                                                 // HD_TRACE: print where the computer hand is, for tuning its round
static void things_draw(int shades) {
    for (int i = 0; i < NTHING; i++) { const Thing *t = thing(i); const float *r = art_thing[t->v]; float x = MID + t->x, z = MID + t->z, dx = x - C.x, dz = z - C.z;
        if (dx * dx + dz * dz > SEE * SEE || dx * C.sy + dz * C.cy < -8.0f) continue;
        if (!film && !shades && t->h > 4.0f) { float fw = dx * C.sy + dz * C.cy, lat = dx * C.cy - dz * C.sy; if (fw < 6.0f || (fw < hide_cd + 1.5f && fabsf(lat) < t->h * 0.45f + 2.0f)) continue; }      // a tree at the eye, or one standing between the eye and the tank, is left out so the tank is never hidden
        float w = t->h * (r[2] - r[0]) / (r[3] - r[1]);
        if (shades) { if (dx * dx + dz * dz < FAR0 * FAR0) shade_blob(x, z, w, t->h); continue; }
        float y = gh(x, z) - 0.12f, hx = C.cy * w * 0.5f, hz = -C.sy * w * 0.5f, q[4][3] = Q4(x - hx, y, z - hz, x + hx, y, z + hz, x + hx, y + t->h, z + hz, x - hx, y + t->h, z - hz), e[4][3], uv[4][2];
        for (int k = 0; k < 4; k++) to_eye(q[k], e[k]);
        pic_uv(r, 0, 1, uv[0]); pic_uv(r, 1, 1, uv[1]); pic_uv(r, 1, 0, uv[2]); pic_uv(r, 0, 0, uv[3]);
        e_skin3(sh_thing, (const float (*)[3])e, (const float (*)[2])uv, 4, 0xf4e8d8, clear_at(x, z)); }
}

// ---- the sky in flat bands, and the land wearing its ground. Each cell of the land wears the ground of its lowest
// corner; where a corner is another ground, that ground is laid over, solid at its own corners and nothing at the
// others, so one melts into the next. Far cells wear a smaller copy of the picture (art/cut.py makes five sizes).
#define NSKY 9
static const u32 SKY[NSKY] = { 0, 0xd4905a, 0xc87a52, 0xb0665a, 0x8e5662, 0x6a4868, 0x4a3a64, 0x302e58, 0x1a2040 }; static const float SKYH[NSKY + 1] = { -30, 22, 48, 78, 114, 160, 220, 300, 420, 700 };
#define HAZE 0x86685e
#define WARM 0xfff0dc          // dusk light on the land
// each corner of the land is turned to the eye once a frame, however many cells share it. Where near land (single
// cells) meets far land (blocks of four), the near corner half way along the block's edge is put on that edge, so
// no gap opens between them.
static float ce[NC][3], ccl[NC], lum[G_COUNT]; static int cseen[NC], stamp;
static inline int far_block(int bi, int bj) { if (bi < 0 || bj < 0 || bi >= GN / 2 || bj >= GN / 2) return 0; float mx = ((float)bi * 2 + 1) * GC - C.x, mz = ((float)bj * 2 + 1) * GC - C.z; return mx * mx + mz * mz > FAR0 * FAR0; }
static void corner(int ix) { if (cseen[ix] == stamp) return; cseen[ix] = stamp;
    int i = ix % (GN + 1), j = ix / (GN + 1); float h = gh_[ix];
    if ((i & 1) && !(j & 1)) { if (far_block((i - 1) / 2, j / 2 - 1) || far_block((i - 1) / 2, j / 2)) h = (gh_[ix - 1] + gh_[ix + 1]) * 0.5f; }
    else if (!(i & 1) && (j & 1)) { if (far_block(i / 2 - 1, (j - 1) / 2) || far_block(i / 2, (j - 1) / 2)) h = (gh_[ix - (GN + 1)] + gh_[ix + (GN + 1)]) * 0.5f; }
    float w[3] = { (float)i * GC, h, (float)j * GC }; to_eye(w, ce[ix]); ccl[ix] = clear_at(w[0], w[2]);
}
static void world_draw(void) {
    for (int b = 0; b < ((off & 16) ? 0 : NSKY); b++) for (int k = 0; k < 16; k++) { float a0 = (float)k * 0.3926991f, a1 = a0 + 0.3926991f, R = 700.0f;
        float q[4][3] = Q4(C.x + sinf(a0) * R, SKYH[b], C.z + cosf(a0) * R, C.x + sinf(a1) * R, SKYH[b], C.z + cosf(a1) * R, C.x + sinf(a1) * R, SKYH[b + 1], C.z + cosf(a1) * R, C.x + sinf(a0) * R, SKYH[b + 1], C.z + cosf(a0) * R);
        flat_w((const float (*)[3])q, 4, b == 0 ? HAZE : SKY[b]); }
    stamp++;
    int bi0 = (int)(C.x / (2 * GC)), bj0 = (int)(C.z / (2 * GC)), rb = (int)(SEE / (2 * GC)) + 1;
    for (int bj = bj0 - rb; bj <= bj0 + rb; bj++) for (int bi = bi0 - rb; bi <= bi0 + rb; bi++) { if (bi < 0 || bj < 0 || bi >= GN / 2 || bj >= GN / 2) continue;      // the land in blocks of four cells
        float mx = ((float)bi * 2 + 1) * GC - C.x, mz = ((float)bj * 2 + 1) * GC - C.z, d = sqrtf(mx * mx + mz * mz), fw = mx * C.sy + mz * C.cy, lat = mx * C.cy - mz * C.sy;
        if (d > SEE + 2 * GC || fw < -GC * 3 || fabsf(lat) > fw * 0.72f + 10.0f || (off & 64)) continue;       // too far, behind the eye, or off to one side of what the eye takes in
        if (d > FAR0) {                                                                                       // far: the block as one piece, wearing the brightest of its grounds, the others by colour
            int ix[4] = { bj * 2 * (GN + 1) + bi * 2 + 2, (bj * 2 + 2) * (GN + 1) + bi * 2 + 2, (bj * 2 + 2) * (GN + 1) + bi * 2, bj * 2 * (GN + 1) + bi * 2 }, base = gkind[ix[0]]; float e[4][3], cl[4], uv[4][2]; u32 tn[4];
            for (int q = 1; q < 4; q++) if (lum[gkind[ix[q]]] > lum[base]) base = gkind[ix[q]];
            for (int q = 0; q < 4; q++) { corner(ix[q]); memcpy(e[q], ce[ix[q]], sizeof e[q]); cl[q] = ccl[ix[q]]; u32 a = art_tile_rgb[gkind[ix[q]]], b = art_tile_rgb[base]; float l = glit[ix[q]] * 255.0f;
                float r = fminf(1, (float)((a >> 16) & 255) / (float)((b >> 16) & 255)), g = fminf(1, (float)((a >> 8) & 255) / (float)((b >> 8) & 255)), bl = fminf(1, (float)(a & 255) / (float)(b & 255));
                tn[q] = (u32)(r * l) << 16 | (u32)(g * l * 0.94f) << 8 | (u32)(bl * l * 0.86f); if (off & 128) { e[q][0] *= 0.04f; e[q][1] *= 0.04f; } }
            const float *r = art_far[base]; uv[0][0] = r[2]; uv[0][1] = r[1]; uv[1][0] = r[2]; uv[1][1] = r[3]; uv[2][0] = r[0]; uv[2][1] = r[3]; uv[3][0] = r[0]; uv[3][1] = r[1];
            e_skin3v(sh_ground, (const float (*)[3])e, (const float (*)[2])uv, 4, tn, cl, 0); continue; }
        for (int c4 = 0; c4 < 4; c4++) { int i = bi * 2 + (c4 & 1), j = bj * 2 + (c4 >> 1);                    // near: each cell, with one ground laid over another where they meet
            int ix[4] = { j * (GN + 1) + i + 1, (j + 1) * (GN + 1) + i + 1, (j + 1) * (GN + 1) + i, j * (GN + 1) + i };   // corners in the order that splits the cell the way gh() does
            float cx = ((float)i + 0.5f) * GC - C.x, cz = ((float)j + 0.5f) * GC - C.z, cd = sqrtf(cx * cx + cz * cz), cf = cx * C.sy + cz * C.cy; if (cf < -GC * 2 || fabsf(cx * C.cy - cz * C.sy) > cf * 0.72f + 6.5f) continue;
            float e[4][3], cl[4], uv[4][2], so[4]; u32 tn[4]; int base = G_COUNT, top = 0;
            for (int q = 0; q < 4; q++) { corner(ix[q]); memcpy(e[q], ce[ix[q]], sizeof e[q]); cl[q] = ccl[ix[q]]; tn[q] = shade(WARM, glit[ix[q]]); if (gkind[ix[q]] < base) base = gkind[ix[q]]; if (gkind[ix[q]] > top) top = gkind[ix[q]]; if (off & 128) { e[q][0] *= 0.04f; e[q][1] *= 0.04f; } }
            float up = fmaxf(1.5f, C.y - gh_[ix[3]]), pw = GC * FOCAL / fmaxf(cd, 2.0f), ph = pw * fminf(1.0f, up / fmaxf(cd, 2.0f)), want = 1.8f * sqrtf(pw * ph); int st = 0; while (st < G_STEPS - 1 && (float)(256 >> st) > want) st++;   // the size of copy that suits how big the cell is on the screen
            if (off & 32) st = 2;
            int k2 = -1, done = 0; if (!(off & 1)) for (int q = 0; q < 4; q++) if (gkind[ix[q]] != base && (k2 < 0 || gkind[ix[q]] < k2)) k2 = gkind[ix[q]];      // the next ground up, if the cell has two
            {   const float *r = art_tile[base][st]; uv[0][0] = r[2]; uv[0][1] = r[1]; uv[1][0] = r[2]; uv[1][1] = r[3]; uv[2][0] = r[0]; uv[2][1] = r[3]; uv[3][0] = r[0]; uv[3][1] = r[1];
                if (k2 < 0) e_skin3v(sh_ground, (const float (*)[3])e, (const float (*)[2])uv, 4, tn, cl, 0);
                else if (art_pair[base][k2] >= 0 && !(off & 1024)) {                                                                          // two grounds whose meeting the cutter has baked: one picture, read once
                    int m = (gkind[ix[3]] >= k2 ? 1 : 0) | (gkind[ix[0]] >= k2 ? 2 : 0) | (gkind[ix[2]] >= k2 ? 4 : 0) | (gkind[ix[1]] >= k2 ? 8 : 0); const short *q = art_melt[art_pair[base][k2]][m][st <= 1 ? 0 : 1];
                    uv[0][0] = q[3]; uv[0][1] = q[2]; uv[1][0] = q[3]; uv[1][1] = q[4]; uv[2][0] = q[1]; uv[2][1] = q[4]; uv[3][0] = q[1]; uv[3][1] = q[2];
                    e_skin3v(sh_melt[q[0]], (const float (*)[3])e, (const float (*)[2])uv, 4, tn, cl, 0); done = k2; }
                else { const float *r2 = art_tile[k2][st]; float uvb[4][2] = { { r2[2], r2[1] }, { r2[2], r2[3] }, { r2[0], r2[3] }, { r2[0], r2[1] } };       // two grounds in one go: the second mixed in at its own corners
                    for (int q = 0; q < 4; q++) so[q] = gkind[ix[q]] >= k2 ? 1.0f : 0.0f;
                    e_skin3m(sh_ground, (const float (*)[3])e, (const float (*)[2])uv, (const float (*)[2])uvb, so, 4, tn, cl); done = k2; } }
            for (int k = done + 1; k2 >= 0 && k <= top; k++) { const float *r = art_tile[k][st]; int any = 0;                                             // a third ground in one cell is rare: it is laid over
                for (int q = 0; q < 4; q++) { so[q] = gkind[ix[q]] == k ? 1.0f : 0.0f; if (so[q] > 0) any = 1; } if (!any) continue;
                uv[0][0] = r[2]; uv[0][1] = r[1]; uv[1][0] = r[2]; uv[1][1] = r[3]; uv[2][0] = r[0]; uv[2][1] = r[3]; uv[3][0] = r[0]; uv[3][1] = r[1];
                e_skin3v(sh_ground, (const float (*)[3])e, (const float (*)[2])uv, 4, tn, cl, so); } } }
}

// ---- driving. The tank is a circle to the things that stop it.
static inline float wrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
static int in_bld(float x, float z, float m) { for (int i = 0; i < NBLD; i++) { const Bld *b = BLD + i; float s = sinf(b->yaw), c = cosf(b->yaw), dx = x - b->x, dz = z - b->z;
        if (fabsf(dx * c - dz * s) < b->L * 0.5f + m && fabsf(dx * s + dz * c) < b->D * 0.5f + m) return 1; } return 0; }
static int blocked(float x, float z, float yaw, float *slow, int self) {       // would a hull, standing there and facing that way, be in something? Eight places round its edge are tried. self: -1 your tank, else which of theirs
    static const float HULL[8][2] = { { -1.6f, -3.1f }, { 1.6f, -3.1f }, { 1.6f, 3.1f }, { -1.6f, 3.1f }, { -1.6f, 0 }, { 1.6f, 0 }, { 0, -3.1f }, { 0, 3.1f } }; float s = sinf(yaw), c = cosf(yaw);
    if (fabsf(x - MID) > LIMIT || fabsf(z - MID) > LIMIT) return 1;
    if (self >= 0) { float dx = x - me.x, dz = z - me.z; if (dx * dx + dz * dz < 5.2f * 5.2f) return 1; }
    for (int i = 0; i < nfoe; i++) { float dx = x - foes[i].x, dz = z - foes[i].z; if (i != self && dx * dx + dz * dz < 5.2f * 5.2f) return 1; }
    for (int i = 0; i < NTHING; i++) { const Thing *t = thing(i); float dx = x - (MID + t->x), dz = z - (MID + t->z); if (t->v == T_HEDGE && dx * dx + dz * dz < 3.2f * 3.2f) *slow = 0.35f; }      // a hedge gives way, slowly
    for (int k = 0; k < 8; k++) { float px = x + c * HULL[k][0] + s * HULL[k][1], pz = z - s * HULL[k][0] + c * HULL[k][1];
        if (in_bld(px, pz, 0.35f)) return 1;
        for (int i = 0; i < NWALL; i++) if (seg_d(px, pz, MID + WALLS[i][0], MID + WALLS[i][1], MID + WALLS[i][2], MID + WALLS[i][3]) < 0.3f + WALLT) return 1;
        for (int i = 0; i < NTHING; i++) { const Thing *t = thing(i); float dx = px - (MID + t->x), dz = pz - (MID + t->z), d2 = dx * dx + dz * dz, r;
            if (d2 > 16.0f) continue;
            switch (t->v) { case T_HEDGE: continue; case T_OAK: r = 0.9f; break; case T_PINE: r = 0.7f; break; case T_DEAD: r = 0.6f; break; case T_BOULDER: r = t->h * 0.62f; break;
                case T_ROCKS: r = 1.3f; break; case T_HAY: r = 1.5f; break; default: r = 1.1f; }
            if (d2 < (r + 0.5f) * (r + 0.5f)) return 1; } }
    return 0;
}
// ================= the mission: Take the hill =================
// Reach the point on the hill and keep it for a minute while they come back for it. Three of theirs hold the hill;
// three more set out for it when you take it. The rules of gun and plate are the page's: one shell and three seconds
// to load the next, a shell that drops as it flies, and plate that depends on where it is struck. A front turns a
// shell unless the gun is within 40 and square to it (25 degrees); a side gives way unless the shell comes in too
// slanted (more than 50 degrees off square); a rear gives way; a hit low on a side takes the track and the tank
// stands where it is for a few seconds. The same holds for your tank: three shells through it and it is out.
#define SHELL_V 100.0f         // a shell's speed; slow enough that its drop shows over this land
#define GRAV 9.8f
#define LOAD_ME 180
#define LOAD_FOE 330
#define RING 10.0f             // how near the point counts as on it
#define HOLD_T 3600
enum { PH_GO, PH_HOLD, PH_WON, PH_LOST };
enum { R_HOLD, R_COME };
typedef struct { float off; int back, side, tryT; float lx, lz; } Nav;                       // finding a way round what stands between a tank and where it is going
typedef struct { int role, out, awake, known, see, high, lost, load, shots, tracked, wait, halt, move, burn; float ga, v, turn, ex, ey, sx, sz, mx, mz; Nav nav; } Foe;      // out: not on the land yet (it waits far off it)
static Foe F[NFOE];
static struct { int phase, t, hold, load, armour, smoke, tracked, fired, kills, taken, sayT, sight, shake, endT, on, endAt; char say[48]; u32 sayc; } M;
typedef struct { float p[3], v[3], ox, oz; int on, who, age; } Shell;                  // who: -1 yours, else which of theirs fired it
#define NSHELL 12
static Shell SHL[NSHELL];
typedef struct { float p[3], v[3], size; int t, life; u32 rgb; } Bit;                  // a flash (size > 0) or a flying spark: lights, not pictures
#define NBIT 72
static Bit BITS[NBIT];

static void say(const char *s, u32 rgb) { snprintf(M.say, sizeof M.say, "%s", s); M.sayT = 150; M.sayc = rgb; }
static void bit(const float *p, float vx, float vy, float vz, int life, u32 rgb, float size) {
    int best = 0; for (int i = 0; i < NBIT; i++) { if (BITS[i].t >= BITS[i].life) { best = i; break; } if (BITS[i].life - BITS[i].t < BITS[best].life - BITS[best].t) best = i; }
    Bit *b = BITS + best; memcpy(b->p, p, sizeof b->p); b->v[0] = vx; b->v[1] = vy; b->v[2] = vz; b->t = 0; b->life = life; b->rgb = rgb; b->size = size;
}
static void burst(const float *p, int n, u32 rgb, float flash, float kick) {
    if (flash > 0) bit(p, 0, 0, 0, 7, rgb, flash);
    for (int i = 0; i < n; i++) { float a = e_frand() * 6.2831853f, s = (0.3f + e_frand()) * kick; bit(p, sinf(a) * s, (0.5f + e_frand()) * kick, cosf(a) * s, 14 + (int)(e_rnd() % 16), rgb, 0); }
}
typedef struct { float x, y, z; int kind, t, life; } Fx;                              // smoke (0), dust where a shell lands (1) and a blast (2): pictures from the image AI (art/prompts.txt, sheet 5), stood upright facing the eye
#define NFX 28
static Fx FXS[NFX];
static void fx_add(int kind, float x, float y, float z, int life, int wait) {
    int best = 0; for (int i = 0; i < NFX; i++) { if (FXS[i].t >= FXS[i].life) { best = i; break; } if (FXS[i].life - FXS[i].t < FXS[best].life - FXS[best].t) best = i; }
    FXS[best] = (Fx){ x, y, z, kind, -wait, life };
}
static int smoke_between(float ax, float az, float bx, float bz) {                     // does grown smoke stand on the line between two places
    for (int i = 0; i < NFX; i++) { const Fx *f = FXS + i; if (f->kind == 0 && f->t >= 30 && f->t < f->life - 90 && seg_d(f->x, f->z, ax, az, bx, bz) < 3.6f) return 1; } return 0;
}
static int pan_of(float x, float z) { float fw = (x - C.x) * C.sy + (z - C.z) * C.cy, lat = (x - C.x) * C.cy - (z - C.z) * C.sy; return 128 + (int)(110.0f * lat / (sqrtf(fw * fw + lat * lat) + 1.0f)); }
static int loud_of(float x, float z, int g) { float d = sqrtf((x - me.x) * (x - me.x) + (z - me.z) * (z - me.z)); return (int)((float)g * clampf(1.15f - d / 110.0f, 0.18f, 1.0f)); }
// can one turret top see another over the land, past the buildings and not through smoke (trees and hedges do not hide a tank)
static int los(float ax, float ay, float az, float bx, float by, float bz) {
    float dx = bx - ax, dy = by - ay, dz = bz - az; int n = (int)(sqrtf(dx * dx + dz * dz) / 2.5f) + 1; if (smoke_between(ax, az, bx, bz)) return 0;
    for (int i = 1; i < n; i++) { float k = (float)i / (float)n, x = ax + dx * k, z = az + dz * k, y = ay + dy * k, g = gh(x, z); if (y < g + 0.2f) return 0; if (y < g + 4.0f && in_bld(x, z, 0)) return 0; }
    return 1;
}
static void gun_line(const Tank *t, float *p, float *d) {                              // the gun's mouth and the way it points
    float ce = cosf(t->el); d[0] = sinf(t->ty) * ce; d[1] = sinf(t->el); d[2] = cosf(t->ty) * ce;
    p[0] = t->x + d[0] * 5.9f; p[1] = gh(t->x, t->z) + 2.15f + d[1] * 5.9f; p[2] = t->z + d[2] * 5.9f;
}
static void fire(int who) {
    const Tank *t = who < 0 ? &me : foes + who; float p[3], d[3]; gun_line(t, p, d);
    for (int i = 0; i < NSHELL; i++) if (!SHL[i].on) { Shell *s = SHL + i; s->on = 1; s->who = who; s->age = 0; s->ox = p[0]; s->oz = p[2];
        for (int k = 0; k < 3; k++) { s->p[k] = p[k]; s->v[k] = d[k] * SHELL_V; } break; }
    bit(p, 0, 0, 0, 5, 0xffe2a0, 5.0f);
    if (who < 0) { M.load = LOAD_ME; M.fired++; M.shake = 6; e_snd(1, 74, 26, 520, 900, 128); e_snd(5, 520, 90, 380, 480, 128); }
    else { e_snd(1, 66, 28, 480, loud_of(t->x, t->z, 700), pan_of(t->x, t->z)); e_snd(5, 400, 80, 300, loud_of(t->x, t->z, 300), pan_of(t->x, t->z)); }
}
// where a shell that has just gone into a tank struck it: 0 it is not in it, 1 front, 2 side, 3 rear, 4 from above. cosn: how square it came to that plate; low: on the tracks
static int tank_struck(const Tank *t, const float *a, const float *b, const float *v, float *cosn, int *low) {
    float ly = b[1] - gh(t->x, t->z), dx = b[0] - t->x, dz = b[2] - t->z; if (ly < 0 || ly > 2.75f || dx * dx + dz * dz > 16.0f) return 0;
    for (int part = 0; part < 2; part++) { float yaw = part ? t->ty : t->yaw, s = sinf(yaw), c = cosf(yaw), hw = part ? 1.2f : HW, z0 = part ? -1.6f : -HL, z1 = part ? 1.9f : HL, y0 = part ? 1.6f : 0, y1 = part ? 2.75f : 1.6f;
        float lx = dx * c - dz * s, lz = dx * s + dz * c; if (fabsf(lx) > hw || lz < z0 || lz > z1 || ly < y0 || ly > y1) continue;
        float ax = (a[0] - t->x) * c - (a[2] - t->z) * s, az = (a[0] - t->x) * s + (a[2] - t->z) * c, vx = v[0] * c - v[2] * s, vz = v[0] * s + v[2] * c, vl = sqrtf(vx * vx + vz * vz) + 1e-6f; vx /= vl; vz /= vl;
        *low = !part && ly < 0.8f;
        if (az > z1) { *cosn = -vz; return 1; } if (az < z0) { *cosn = vz; return 3; } if (fabsf(ax) > hw) { *cosn = fabsf(vx); return 2; } *cosn = fabsf(v[1]) / sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); return 4; }      // from above: a shell skimming a deck glances
    return 0;
}
static void strike(Shell *sh, int who, int face, float cosn, int low) {                // who: -1 your tank, else which of theirs was struck
    Tank *t = who < 0 ? &me : foes + who; float rx = sh->p[0] - sh->ox, rz = sh->p[2] - sh->oz, range = sqrtf(rx * rx + rz * rz); static const char *PL[5] = { "", "FRONT", "SIDE", "REAR", "ROOF" };
    int pan = pan_of(t->x, t->z), mine = sh->who < 0; char w[48];
    if (t->dead) { burst(sh->p, 5, 0xffc880, 2.0f, 6.0f); return; }
    int through = (face == 4 && cosn >= 0.5f) || (face == 1 && range <= 40.0f && cosn >= 0.906f) || (face == 2 && cosn >= 0.643f) || (face == 3 && cosn >= 0.26f);
    if (who >= 0) { F[who].awake = 1; F[who].known = 1; }
    if (!through) { burst(sh->p, 12, 0xfff4d0, 3.0f, 16.0f); e_snd(3, 1500, 1100, 600, loud_of(t->x, t->z, 420), pan); e_snd(4, 2200, 1700, 160, loud_of(t->x, t->z, 260), pan);       // it rings and flies off
        if (mine) say(face == 1 && range > 40.0f ? "GLANCED OFF. TOO FAR FOR ITS FRONT" : "GLANCED OFF. TOO SLANTED", 0xfff0c0);
        else if (who < 0) { say("A SHELL GLANCED OFF YOU", 0xfff0c0); M.shake = 8; }
        e_note("glance: %s hit %s on the %s at %.0f, cos %.2f", mine ? "you" : "they", who < 0 ? "you" : "one of theirs", PL[face], range, cosn); return; }
    e_snd(1, 58, 22, 700, loud_of(t->x, t->z, 850), pan); e_snd(5, 300, 60, 600, loud_of(t->x, t->z, 520), pan);
    if (face == 2 && low) { burst(sh->p, 10, 0xffb060, 3.5f, 10.0f);                                                                  // the track
        if (who < 0) { M.tracked = 240; M.shake = 14; say("TRACK HIT. YOU CANNOT MOVE", 0xff9070); } else { F[who].tracked = 420; if (mine) say("TRACK HIT. IT CANNOT MOVE", 0xfff0c0); }
        e_note("track: %s", who < 0 ? "yours" : "theirs"); return; }
    burst(sh->p, 12, 0xff9a40, 7.0f, 14.0f); if (who >= 0 || M.armour <= 1) fx_add(2, t->x, gh(t->x, t->z) + 1.7f, t->z, 62, 0);      // a tank knocked out goes up
    if (who < 0) { M.armour--; M.taken++; M.shake = 20; snprintf(w, sizeof w, "HIT. THROUGH YOUR %s", PL[face]); say(w, 0xff8060); e_note("you are hit on the %s at %.0f by %d, armour %d", PL[face], range, sh->who, M.armour);
        if (M.armour <= 0) { me.dead = 1; M.phase = PH_LOST; M.endT = 0; M.endAt = M.t; M.sayT = 0; e_snd(1, 44, 18, 1200, 900, 128); e_note("LOST at %d: hold %d, kills %d, fired %d", M.t, M.hold, M.kills, M.fired); } }
    else { t->dead = 1; t->el = -0.08f; F[who].burn = 0; if (mine) { M.kills++; snprintf(w, sizeof w, "THROUGH THE %s", PL[face]); say(w, 0xfff0c0); }
        e_note("one of theirs (%d) is out: %s on the %s at %.0f", who, mine ? "yours" : "their own", PL[face], range); }
}
static void shells_run(void) {
    for (int i = 0; i < NSHELL; i++) { Shell *s = SHL + i; if (!s->on) continue; if (++s->age > 240) { s->on = 0; continue; }
        for (int sub = 0; sub < 3 && s->on; sub++) { const float dt = 1.0f / 180.0f; float a[3] = { s->p[0], s->p[1], s->p[2] }; s->v[1] -= GRAV * dt; for (int k = 0; k < 3; k++) s->p[k] += s->v[k] * dt;
            float x = s->p[0], y = s->p[1], z = s->p[2], g = gh(x, z), cosn; int low, face, hit = 0;
            if (fabsf(x - MID) > LIMIT + 60.0f || fabsf(z - MID) > LIMIT + 60.0f) { s->on = 0; break; }
            if (s->who >= 0 && (face = tank_struck(&me, a, s->p, s->v, &cosn, &low))) { strike(s, -1, face, cosn, low); s->on = 0; break; }
            for (int j = 0; j < nfoe && s->on; j++) if (j != s->who && (face = tank_struck(foes + j, a, s->p, s->v, &cosn, &low))) { strike(s, j, face, cosn, low); s->on = 0; }
            if (!s->on) break;
            if (y < g) hit = 1;                                                                                                        // the ground
            else if (y < g + 6.5f && in_bld(x, z, 0)) hit = 2;                                                                         // a building
            else if (y < g + WALLH) { for (int w = 0; w < NWALL && !hit; w++) if (seg_d(x, z, MID + WALLS[w][0], MID + WALLS[w][1], MID + WALLS[w][2], MID + WALLS[w][3]) < WALLT + 0.1f) hit = 2; }
            if (!hit && y < g + 12.0f) for (int q = 0; q < NTHING && !hit; q++) { const Thing *t = thing(q); float dx = x - (MID + t->x), dz = z - (MID + t->z), d2 = dx * dx + dz * dz, r, top; if (d2 > 9.0f) continue;
                switch (t->v) { case T_HEDGE: continue; case T_OAK: case T_PINE: case T_DEAD: r = 0.7f; top = t->h * 0.75f; break; case T_BOULDER: r = t->h * 0.6f; top = t->h * 0.85f; break;
                    case T_ROCKS: r = 1.2f; top = 1.0f; break; case T_HAY: r = 1.4f; top = t->h * 0.85f; break; default: r = 1.0f; top = 1.6f; }
                if (d2 < r * r && y < g + top) hit = 2; }
            if (!hit) continue;
            s->on = 0; burst(s->p, hit == 1 ? 3 : 9, hit == 1 ? 0xd8b080 : 0xffe0b0, 2.6f, 7.0f); if (hit == 1) fx_add(1, x, g, z, 36, 0); e_snd(1, 110, 44, 220, loud_of(x, z, 420), pan_of(x, z));
            if (s->who < 0) { float rx = x - s->ox, rz = z - s->oz, rng = sqrtf(rx * rx + rz * rz); if (rng < 1.0f) break; rx /= rng; rz /= rng;      // a word on where your shell fell, if one of theirs was along its line
                for (int j = 0; j < nfoe; j++) { if (foes[j].dead) continue; float ax = foes[j].x - s->ox, az = foes[j].z - s->oz, along = ax * rx + az * rz, lat = fabsf(ax * rz - az * rx);
                    if (lat < 5.0f && along > 0) { if (rng < along - 3.3f) say("SHORT", 0xe9e4d6); else if (rng > along + 3.3f) say("OVER", 0xe9e4d6); break; } } } } }
}
static void bits_run(void) { for (int i = 0; i < NFX; i++) if (FXS[i].t < FXS[i].life) FXS[i].t++;
    for (int i = 0; i < NBIT; i++) { Bit *b = BITS + i; if (b->t >= b->life) continue; b->t++; if (b->size > 0) continue; b->v[1] -= 22.0f / 60.0f; for (int k = 0; k < 3; k++) b->p[k] += b->v[k] / 60.0f; } }
// which way to turn and whether to go to reach a place, round what stands between: five and ten ahead are felt for, straight on first, then to either side
static void nav_to(Nav *n, float x, float z, float yaw, float gx, float gz, int self, int tick, float *turn, float *go) {
    float want = atan2f(gx - x, gz - z), none = 1.0f; if (!n->side) n->side = 1;
    if (n->back > 0) { if (--n->back == 0) n->tryT = 0; *go = -1; *turn = n->back < 80 ? (float)n->side : 0; return; }                    // stuck: back off, swinging the tail round at the end
    if (n->tryT == 0) { n->lx = x; n->lz = z; } if (++n->tryT >= 150) { float ax = x - n->lx, az = z - n->lz; if (ax * ax + az * az < 2.0f) { n->back = 150; n->side = -n->side; } n->tryT = 0; }      // two and a half seconds of trying and it has not moved
    if (tick % 8 == 0) { static const float O[7] = { 0, 0.5f, -0.5f, 1.0f, -1.0f, 1.6f, -1.6f }; n->off = 9.0f;
        for (int k = 0; k < 7; k++) { float h = want + O[k] * (float)n->side; if (!blocked(x + sinf(h) * 5.0f, z + cosf(h) * 5.0f, h, &none, self) && !blocked(x + sinf(h) * 10.0f, z + cosf(h) * 10.0f, h, &none, self)) { n->off = O[k] * (float)n->side; break; } } }
    if (n->off > 8.0f) { *go = -1; *turn = (float)n->side; return; }
    float e = wrap(want + n->off - yaw); *turn = e > 0.08f ? 1.0f : e < -0.08f ? -1.0f : 0; *go = fabsf(e) < 0.9f ? 1.0f : 0;
}
static void foe_aim_new(Foe *f) {                                                       // its first shot at you falls short, its second goes over, its third is near, the rest are laid true
    if (f->shots == 0) { f->ey = -0.035f; f->ex = (e_frand() - 0.5f) * 0.03f; } else if (f->shots == 1) { f->ey = 0.032f; f->ex = (e_frand() - 0.5f) * 0.03f; }
    else if (f->shots == 2) { f->ey = (e_frand() - 0.5f) * 0.024f; f->ex = (e_frand() - 0.5f) * 0.024f; } else { f->ey = (e_frand() - 0.5f) * 0.010f; f->ex = (e_frand() - 0.5f) * 0.012f; }
}
static void foe_run(int i) {
    Tank *t = foes + i; Foe *f = F + i; const float dt = 1.0f / 60.0f; if (t->dead) { f->burn++; return; }
    if (f->out) { if (M.phase != PH_HOLD || M.hold < f->wait) return; f->out = 0; f->awake = 1; t->x = f->sx; t->z = f->sz; e_note("one of theirs (%d) sets out for the hill", i); }
    float dx = me.x - t->x, dz = me.z - t->z, d = sqrtf(dx * dx + dz * dz), bear = atan2f(dx, dz), none = 1.0f, wturn = 0, wgo = 0; int over = M.phase >= PH_WON;
    if ((M.t + i * 5) % 12 == 0) { f->see = d < 88.0f && !over && los(t->x, gh(t->x, t->z) + 2.6f, t->z, me.x, gh(me.x, me.z) + 2.4f, me.z);
        if (f->see) { f->known = 1; f->lost = 0; if (d < 80.0f) f->awake = 1; f->high = !los(t->x, gh(t->x, t->z) + 2.15f, t->z, me.x, gh(me.x, me.z) + 1.2f, me.z); } else if (++f->lost > 30 && f->shots) { f->shots = 0; foe_aim_new(f); } }
    // (high: your hull is behind a rise, so it lays on your turret)
    if (f->load > 0) f->load--; if (f->tracked > 0) f->tracked--;
    if (f->load == 1 && f->shots > 0 && (me.x - f->mx) * (me.x - f->mx) + (me.z - f->mz) * (me.z - f->mz) > 144.0f) { f->shots--; foe_aim_new(f); }      // you have moved since it fired: it has to find the range again
    if (f->role == R_HOLD) { if (f->awake && !over) { float e = wrap(bear - t->yaw); wturn = e > 0.06f ? 0.45f : e < -0.06f ? -0.45f : 0; } }      // it turns its front to you, slowly: you can get round it
    else if (f->awake && !over) { float gx = PX + sinf(f->ga) * 34.0f, gz = PZ + cosf(f->ga) * 34.0f, ex = gx - t->x, ez = gz - t->z;         // it makes for a place 34 from the point, near enough that it and you can go through each other's fronts, stands and fires, then goes on round the hill
        if (f->halt > 0) { if (--f->halt == 0) { f->ga += (float)(f->nav.side ? f->nav.side : 1) * 0.7f; f->move = 0; f->nav.tryT = 0; } }
        else if (ex * ex + ez * ez < 36.0f || (f->see && d < 70.0f && ++f->move > 420)) f->halt = 330;
        else nav_to(&f->nav, t->x, t->z, t->yaw, gx, gz, i, M.t + i * 3, &wturn, &wgo); }
    if (f->tracked > 0) { wturn = 0; wgo = 0; }
    f->turn += clampf(wturn * 0.6f - f->turn, -2.0f * dt, 2.0f * dt);
    { float sp = fabsf(f->v); if (wgo == 0) f->v -= clampf(f->v, -4.0f * dt, 4.0f * dt); else if (wgo * f->v < 0) { f->v += wgo * 6.0f * dt; if (wgo * f->v > 0) f->v = 0; }
      else { sp += (fminf(2.2f, 8.0f / fmaxf(sp, 0.1f)) - 0.5f) * dt; f->v = wgo * fminf(sp, wgo > 0 ? 6.5f : 3.0f); } }
    float dy = f->turn * dt; if (dy != 0 && !blocked(t->x, t->z, t->yaw + dy, &none, i)) { t->yaw = wrap(t->yaw + dy); t->ty += dy; }
    if (f->v != 0) { float mx = sinf(t->yaw) * f->v * dt, mz = cosf(t->yaw) * f->v * dt; if (blocked(t->x + mx, t->z + mz, t->yaw, &none, i)) f->v = 0; else { t->x += mx; t->z += mz; } }
    // the gun: it is laid on where you will be, a little behind if you are moving, and fired only from a stand
    int lay = f->see && f->awake && d < 78.0f && !over; float wty = t->yaw, wel = 0.02f;
    if (lay) { float tf = d / SHELL_V * 0.5f, ax = dx + sinf(me.yaw) * D.v * tf, az = dz + cosf(me.yaw) * D.v * tf, ad = sqrtf(ax * ax + az * az);
        wty = atan2f(ax, az) + f->ex; wel = atan2f(gh(me.x, me.z) + (f->high ? 2.2f : 1.3f) - (gh(t->x, t->z) + 2.15f), ad) + GRAV * ad / (2.0f * SHELL_V * SHELL_V) + f->ey; }
    float e = wrap(wty - t->ty); t->ty = wrap(t->ty + clampf(e, -0.6f * dt, 0.6f * dt)); t->el = clampf(t->el + clampf(wel - t->el, -0.2f * dt, 0.2f * dt), -0.24f, 0.30f);
    int clear = 1; for (int j = 0; j < nfoe && lay; j++) if (j != i && !foes[j].dead) { float ax = foes[j].x - t->x, az = foes[j].z - t->z, along = (ax * dx + az * dz) / (d + 0.01f); if (along > 0 && along < d && fabsf(ax * dz - az * dx) / (d + 0.01f) < 4.0f) clear = 0; }      // it holds its fire while one of its own is in the way
    if (lay && clear && f->load == 0 && fabsf(e) < 0.006f && fabsf(wel - t->el) < 0.003f && fabsf(f->v) < 1.0f) { fire(i); f->shots++; f->load = LOAD_FOE + (int)(e_rnd() % 90); f->mx = me.x; f->mz = me.z; foe_aim_new(f); }
}
static void mission_reset(void) {
    static const struct { float x, z, yaw; int role, wait; float ga; } S[6] = { { 0, -26, 0.0f, R_HOLD, 0, 0 }, { 18, -46, 0.5f, R_HOLD, 0, 0 }, { -30, -44, -0.4f, R_HOLD, 0, 0 },
        { -78, -84, 0.8f, R_COME, 0, -2.2f }, { 70, -84, -0.7f, R_COME, 1200, 2.3f }, { 86, -36, -1.6f, R_COME, 2400, 1.4f } };
    memset(&M, 0, sizeof M); memset(F, 0, sizeof F); memset(SHL, 0, sizeof SHL); memset(BITS, 0, sizeof BITS); memset(FXS, 0, sizeof FXS);
    me.x = MID - 12.0f; me.z = MID + 84.0f; me.yaw = me.ty = 3.14159265f; me.el = 0.03f; me.dead = 0; M.armour = 3; M.smoke = 3;
    for (int i = 0; i < NFOE && i < 6; i++) { Tank *t = foes + i; t->x = MID + S[i].x; t->z = MID + S[i].z; t->yaw = t->ty = S[i].yaw; t->el = 0.02f; t->dead = 0; t->tint = 0xffa482;
        F[i].role = S[i].role; F[i].wait = S[i].wait; F[i].ga = S[i].ga; F[i].nav.side = (i & 1) ? 1 : -1; F[i].load = 120; foe_aim_new(F + i);
        if (S[i].role == R_COME) { F[i].out = 1; F[i].sx = t->x; F[i].sz = t->z; t->x = t->z = -4000.0f; } }
    if (getenv("HD_HILL")) { me.x = PX + 2.0f; me.z = PZ + 3.0f; me.yaw = me.ty = 2.0f; for (int i = 0; i < 3; i++) foes[i].dead = 1; }      // HD_HILL: start on the hill with its three holders already wrecks, for timing the hold
    memset(&D, 0, sizeof D); D.cyaw = me.ty; D.cd = 15.0f; D.ey = gh(me.x, me.z) + 6.2f;
    e_note("mission starts");
}
static void mission(void) {
    M.t++; if (M.load > 0 && --M.load == 0 && !me.dead) e_snd(2, 420, 300, 70, 300, 128);
    if (M.tracked > 0) M.tracked--; if (M.sayT > 0) M.sayT--; if (M.shake > 0) M.shake--;
    float px = me.x - PX, pz = me.z - PZ; M.on = px * px + pz * pz < RING * RING;
    if (M.phase == PH_GO && M.on) { static const int up[3] = { 392, 494, 587 }; M.phase = PH_HOLD; say("ON THE HILL. HOLD IT FOR A MINUTE", 0x9cffb0); e_snd_run(up, 3, 7, 260, 320); e_note("on the hill at %d: armour %d, kills %d, fired %d", M.t, M.armour, M.kills, M.fired); }
    if (M.phase == PH_HOLD) { if (M.on) M.hold++; if (M.hold >= HOLD_T) { static const int up[5] = { 392, 494, 587, 784, 988 }; M.phase = PH_WON; M.endT = 0; M.endAt = M.t; M.sayT = 0; e_snd_run(up, 5, 8, 420, 360);
            e_note("WON at %d: armour %d, kills %d, fired %d", M.t, M.armour, M.kills, M.fired); } }
    if (M.phase >= PH_WON) M.endT++;
    for (int i = 0; i < nfoe; i++) foe_run(i);
    shells_run(); bits_run();
    int live = !me.dead && M.phase < PH_WON; float sp = fabsf(D.v) / 9.0f;                                                             // the engine rises and falls with the left stick; the tracks are heard by how fast they turn
    e_hum(3, 52 + (int)(sp * 46.0f) + (D.gas ? 10 : 0), live ? 110 + (D.gas ? 80 : 0) + (int)(sp * 50.0f) : 0, 128);
    e_hum(2, 240 + (int)(sp * 900.0f), live ? (int)(sp * 170.0f) : 0, 128);
    e_hum(1, 150, live && fabsf(D.tr) > 0.2f ? 40 : 0, 128);
}
// the computer hand, for tuning: it drives for the point; when it sees one of theirs it lays the gun on it as a person would (a little out at first, better with each shot);
// it fires from a stand when the shell would go through, and closes on a tank whose front is to it until it is within 37
static void pilot(u16 *L, u16 *R) {
    static int tgt = -2, aligned, react, stale, shun = -1, shunT; static float bias, aimh; static Nav nav; if (aimh == 0) { const char *e = getenv("HD_AIMH"); aimh = e ? (float)atof(e) : 1.2f; }      // HD_AIMH: how high on a hull it lays, to try the track rule
    *L = 0; *R = 0; if (me.dead || M.phase >= PH_WON) { if (M.endT > 300 && (M.endT & 1)) *L = P_B1; tgt = -2; return; }
    if (M.t % 1200 == 700 && getenv("HD_SMOKE")) *R |= P_B3;                                                                                       // HD_SMOKE: it throws smoke now and then, to try it
    if (shunT > 0 && --shunT == 0) shun = -1;
    int best = -1; float bd = 1e9f; for (int i = 0; i < nfoe; i++) if (!foes[i].dead && F[i].see) { float ax = foes[i].x - me.x, az = foes[i].z - me.z, d2 = ax * ax + az * az; if (d2 < bd) { bd = d2; best = i; } }
    float turn = 0, go = 0, pdx = PX - me.x, pdz = PZ - me.z, pd = sqrtf(pdx * pdx + pdz * pdz), gx = PX, gz = PZ; int move = 0;
    if (best != tgt) { tgt = best; react = 50; bias = (e_frand() - 0.5f) * 0.05f; aligned = 0; stale = 0; } if (react > 0) react--;
    if (best >= 0 && M.phase == PH_GO && fabsf(D.v) < 0.5f && ++stale > 420) { shun = best; shunT = 240; stale = 0; }                    // seven seconds in front of a tank and nothing has come of it: it moves in on it for four
    if (best >= 0) { const Tank *t = foes + best; float dx = t->x - me.x, dz = t->z - me.z, d = sqrtf(bd), bear = atan2f(dx, dz);
        int can = cosf(wrap(atan2f(-dx, -dz) - t->yaw)) < 0.64f || d < 39.5f;
        if (M.phase == PH_GO && (!can || (best == shun && d > 14.0f))) { move = 1; gx = t->x; gz = t->z; }
        else if (M.phase == PH_HOLD && !M.on) move = 1;
        else { float e = wrap(bear - me.yaw); turn = e > 0.12f ? 1.0f : e < -0.12f ? -1.0f : 0; if (D.v > 1.5f) go = -1.0f; }               // stand, front to it
        if (react == 0) { float e = wrap(bear - me.ty), wel = atan2f(gh(t->x, t->z) + (los(me.x, gh(me.x, me.z) + 2.15f, me.z, t->x, gh(t->x, t->z) + 1.1f, t->z) ? aimh : 2.2f) - (gh(me.x, me.z) + 2.15f), d) + GRAV * d / (2.0f * SHELL_V * SHELL_V) + bias;
            if (e > 0.008f) *R |= P_RIGHT; else if (e < -0.008f) *R |= P_LEFT; if (me.el < wel - 0.004f) *R |= P_UP; else if (me.el > wel + 0.004f) *R |= P_DOWN;
            if (fabsf(e) < 0.014f && fabsf(me.el - wel) < 0.007f) aligned++; else aligned = 0;
            if (can && aligned > 25 && M.load == 0 && fabsf(D.v) < 2.0f) { *L |= P_B1; bias *= 0.5f; aligned = 0; } } }
    else { move = pd > 4.0f; if (M.phase == PH_HOLD && M.on) move = 0; float e = wrap(me.yaw - me.ty); if (e > 0.05f) *R |= P_RIGHT; else if (e < -0.05f) *R |= P_LEFT; }
    if (!move) nav.tryT = 0;
    if (move) { nav_to(&nav, me.x, me.z, me.yaw, gx, gz, -1, M.t, &turn, &go); if (gx == PX && pd < 16.0f && D.v > 3.0f + pd * 0.3f) go = 0; }
    if (turn > 0) *L |= P_RIGHT; else if (turn < 0) *L |= P_LEFT; if (go > 0) *L |= P_UP; else if (go < 0) *L |= P_DOWN;
    if (trace && E.tick % 120 == 0) fprintf(stderr, "t %u at %.1f %.1f yaw %.2f v %.1f phase %d hold %d armour %d tgt %d  ty %.3f el %.3f load %d aligned %d fired %d nav off %.1f back %d move %d\n", E.tick, me.x - MID, me.z - MID, me.yaw, D.v, M.phase, M.hold, M.armour, best, me.ty, me.el, M.load, aligned, M.fired, nav.off, nav.back, move);
}
// ---- what the mission adds to the picture: the point, shells, flashes and fires (all lights), and the words and marks on the glass
static void line_w(const float *a, const float *b, float w, u32 rgb, float al) { float ea[3], eb[3]; to_eye(a, ea); to_eye(b, eb); e_line3(ea[0], ea[1], ea[2], eb[0], eb[1], eb[2], w, rgb, al, 0); }
static void halo_w(const float *p, float size, u32 rgb, float al) { float e[3]; to_eye(p, e); if (e[2] > 1.0f) e_halo3(e[0], e[1], e[2], size, rgb, al); }
static void fx_pic(int frame, float x, float y, float z, float k, int mid) {             // one picture of the effects sheet, upright and facing the eye; k: land units to a dot of the sheet; mid: y is its middle, not its foot
    const float *r = art_fx[frame]; float w = (r[2] - r[0]) * k, h = (r[3] - r[1]) * k, dx = x - C.x, dz = z - C.z; if (dx * dx + dz * dz > SEE * SEE || dx * C.sy + dz * C.cy < 1.0f) return;
    if (mid) y -= h * 0.5f; float hx = C.cy * w * 0.5f, hz = -C.sy * w * 0.5f, q[4][3] = Q4(x - hx, y, z - hz, x + hx, y, z + hz, x + hx, y + h, z + hz, x - hx, y + h, z - hz), e[4][3], uv[4][2];
    for (int i = 0; i < 4; i++) to_eye(q[i], e[i]);
    pic_uv(r, 0, 1, uv[0]); pic_uv(r, 1, 1, uv[1]); pic_uv(r, 1, 0, uv[2]); pic_uv(r, 0, 0, uv[3]); e_skin3(sh_fx, (const float (*)[3])e, (const float (*)[2])uv, 4, 0xffffff, clear_at(x, z));
}
static void mission_draw(void) {
    int ord[NFX], no = 0; float od[NFX];                                              // nearest first, so the chip can skip the dots of a cloud that stand behind another
    for (int i = 0; i < NFX; i++) { const Fx *f = FXS + i; if (f->t < 0 || f->t >= f->life) continue; float d = (f->x - C.x) * (f->x - C.x) + (f->z - C.z) * (f->z - C.z); int k = no++;
        while (k > 0 && od[k - 1] > d) { od[k] = od[k - 1]; ord[k] = ord[k - 1]; k--; } od[k] = d; ord[k] = i; }
    for (int j = 0; j < no; j++) { const Fx *f = FXS + ord[j]; if (f->kind == 0 && od[j] < 9.0f) continue;                   // a cloud the eye is inside is left out: it would be one blurred shape over the whole glass, and a whole screen of work for the chip
        if (f->kind == 0) fx_pic(f->t < 18 ? X_SMOKE0 : f->t < 42 ? X_SMOKE1 : f->t < f->life - 110 ? X_SMOKE2 : X_SMOKE3, f->x, gh(f->x, f->z) + 3.4f + (float)f->t * 0.0015f, f->z, 0.036f, 1);
        else if (f->kind == 1) fx_pic(X_DUST0 + e_clamp(f->t / 9, 0, 3), f->x, f->y - 0.1f, f->z, 0.022f, 0);
        else fx_pic(X_BLAST0 + e_clamp(f->t / 8, 0, 3), f->x, f->y, f->z, 0.034f, 1); }
    float pg = gh(PX, PZ), al = M.phase == PH_HOLD ? 0.9f : 0.6f;                                                                       // the point: a column of light and a ring on the ground
    for (int k = 0; k < 4; k++) { float ox = (k & 1) ? 0.5f : -0.5f, oz = (k & 2) ? 0.5f : -0.5f, a[3] = { PX + ox, pg, PZ + oz }, b[3] = { PX + ox, pg + 46.0f, PZ + oz }; line_w(a, b, 3.0f, 0x9cffb0, al); }
    for (int k = 0; k < 20; k++) { float a0 = (float)k * 0.31415927f, a1 = a0 + 0.31415927f, a[3] = { PX + sinf(a0) * RING, 0, PZ + cosf(a0) * RING }, b[3] = { PX + sinf(a1) * RING, 0, PZ + cosf(a1) * RING };
        a[1] = gh(a[0], a[2]) + 0.35f; b[1] = gh(b[0], b[2]) + 0.35f; line_w(a, b, 2.0f, 0x9cffb0, al * (M.on ? 1.0f : 0.6f)); }
    for (int i = 0; i < NSHELL; i++) { const Shell *s = SHL + i; if (!s->on) continue; float b[3] = { s->p[0] - s->v[0] * 0.05f, s->p[1] - s->v[1] * 0.05f, s->p[2] - s->v[2] * 0.05f }; u32 c = s->who < 0 ? 0xffe9a8 : 0xff7a50;
        line_w(s->p, b, 3.0f, c, 0.95f); halo_w(s->p, 1.1f, c, 0.8f); }
    for (int i = 0; i < NBIT; i++) { const Bit *b = BITS + i; if (b->t >= b->life) continue; float k = (float)b->t / (float)b->life;
        if (b->size > 0) { if (zoomk > 1.0f && (b->p[0] - C.x) * (b->p[0] - C.x) + (b->p[2] - C.z) * (b->p[2] - C.z) < 100.0f) continue; halo_w(b->p, b->size * (0.7f + 0.5f * k), b->rgb, 1.0f - k); } else     /* through the sight your own gun flash would white out the glass, so a flash at the eye is left out */ { float q[3] = { b->p[0] - b->v[0] * 0.035f, b->p[1] - b->v[1] * 0.035f, b->p[2] - b->v[2] * 0.035f }; line_w(b->p, q, 2.0f, b->rgb, 1.0f - k); } }
    for (int i = -1; i < nfoe; i++) { const Tank *t = i < 0 ? &me : foes + i; if (!t->dead) continue; int n = i < 0 ? M.t : F[i].burn;                // a wreck burns
        float fl = 0.75f + 0.25f * sinf((float)n * 0.61f) * sinf((float)n * 0.23f + (float)i), p[3] = { t->x, gh(t->x, t->z) + 2.2f, t->z }; halo_w(p, 3.2f * fl, 0xff8a28, 0.45f); fx_pic(X_FIRE0 + (n / 7) % 4, t->x, p[1] - 1.0f, t->z, 0.021f, 0); }
}
static void hud(void) {
    char b[80]; float cx = SW / 2, y = 56, eyaw = atan2f(C.sy, C.cy), pdx = PX - me.x, pdz = PZ - me.z, pd = sqrtf(pdx * pdx + pdz * pdz);
    e_line(cx - 300, y, cx + 300, y, 2, 0xe9e4d6, 0.35f, 0); e_line(cx, y - 9, cx, y + 9, 2, 0xe9e4d6, 0.6f, 0);                        // the strip: which way the point lies, and theirs that have been seen
    for (int i = 0; i < nfoe; i++) if (F[i].known && !foes[i].dead && !F[i].out) { float x = cx + clampf(wrap(atan2f(foes[i].x - me.x, foes[i].z - me.z) - eyaw) / 1.4f, -1, 1) * 300.0f; e_line(x, y - 8, x, y + 8, 5, 0xff6a4a, 0.95f, 0); }
    { float x = cx + clampf(wrap(atan2f(pdx, pdz) - eyaw) / 1.4f, -1, 1) * 300.0f; e_line(x, y - 13, x, y + 13, 5, 0x9cffb0, 0.95f, 0); snprintf(b, sizeof b, "%d", (int)pd); e_text_mid(0, x, y + 18, 0x9cffb0, 0.9f, 0, b); }
    if (M.load > 0) { e_text(0, 24, SH - 98, 0xe9e4d6, 0.7f, 0, "LOADING"); e_line(130, SH - 89, 130 + 150.0f * (1.0f - (float)M.load / LOAD_ME), SH - 89, 10, 0xffe6a0, 0.8f, 0); } else e_text(0, 24, SH - 98, 0xffe6a0, 0.95f, 0, "SHELL READY");
    e_text(0, 24, SH - 70, 0xe9e4d6, 0.7f, 0, "ARMOUR"); for (int k = 0; k < 3; k++) e_line(130 + (float)k * 26, SH - 61, 148 + (float)k * 26, SH - 61, 12, k < M.armour ? 0x9cffb0 : 0x5a4a48, k < M.armour ? 0.9f : 0.6f, 0);
    e_text(0, 24, SH - 42, 0xe9e4d6, 0.7f, 0, "SMOKE"); for (int k = 0; k < 3; k++) e_line(130 + (float)k * 26, SH - 33, 148 + (float)k * 26, SH - 33, 12, k < M.smoke ? 0xd8d8d0 : 0x5a4a48, k < M.smoke ? 0.9f : 0.6f, 0);
    if (M.tracked > 0) { snprintf(b, sizeof b, "TRACK HIT  %d", M.tracked / 60 + 1); e_text_mid(0, cx, SH - 190, 0xff9070, 0.95f, 0, b); }
    if (M.phase == PH_HOLD) { int left = (HOLD_T - M.hold + 59) / 60; snprintf(b, sizeof b, "HOLD  %d:%02d", left / 60, left % 60); e_text(1, SW - 24 - e_text_w(1, b), SH - 76, 0x9cffb0, 0.95f, 0, b);
        if (!M.on) e_text_mid(0, cx, 118, 0xffc890, 0.95f, 0, "GET BACK ON THE HILL"); }
    if (M.sayT > 0) e_text_mid(1, cx, 150, M.sayc, fminf(1.0f, (float)M.sayT / 30.0f), 0, M.say);
    if (M.phase < PH_WON && M.t < 480 && M.sayT == 0) { e_text_mid(2, cx, 190, 0xe9e4d6, 0.95f, 0, "TAKE THE HILL"); e_text_mid(0, cx, 330, 0xe9e4d6, 0.9f, 0, "REACH THE COLUMN OF LIGHT AND HOLD IT FOR A MINUTE"); }
    if (M.t < 480 || (M.phase == PH_GO && D.quiet > 600)) { e_text_mid(0, cx, SH - 150, 0xe9e4d6, 0.8f, 0, "LEFT STICK DRIVES     RIGHT STICK LAYS THE GUN"); e_text_mid(0, cx, SH - 126, 0xe9e4d6, 0.8f, 0, "BUTTON 1 FIRES     BUTTON 2 THE SIGHT     BUTTON 3 SMOKE"); }
    if (M.phase >= PH_WON) { int s = M.endAt / 60; e_text_mid(2, cx, 190, M.phase == PH_WON ? 0x9cffb0 : 0xff8060, 0.95f, 0, M.phase == PH_WON ? "THE HILL IS YOURS" : "KNOCKED OUT");
        snprintf(b, sizeof b, "TIME %d:%02d     TANKS %d     SHELLS %d     HITS TAKEN %d", s / 60, s % 60, M.kills, M.fired, M.taken); e_text_mid(0, cx, 330, 0xe9e4d6, 0.9f, 0, b);
        if (M.endT > 90) e_text_mid(0, cx, 372, 0xe9e4d6, 0.6f + 0.3f * sinf((float)M.endT * 0.1f), 0, "BUTTON 1 TO GO AGAIN"); }
    if (D.edge > 0) e_text_mid(0, cx, 96, 0xffc890, 0.9f, 0, "THE EDGE OF THE LAND");
    if (M.sight && !me.dead && M.phase < PH_WON) { float f = FOCAL * zoomk, my = SH / 2;                                                 // the gunner's glass: the gun's line, and where a shell falls at 20, 40, 60 and 80
        e_line(cx - 40, my, cx - 8, my, 2, 0xffe6a0, 0.9f, 0); e_line(cx + 8, my, cx + 40, my, 2, 0xffe6a0, 0.9f, 0); e_line(cx, my - 30, cx, my - 8, 2, 0xffe6a0, 0.9f, 0);
        for (int r = 20; r <= 80; r += 20) { float yy = my + f * GRAV * (float)r / (2.0f * SHELL_V * SHELL_V), hw = r == 40 || r == 80 ? 16.0f : 10.0f; e_line(cx - hw, yy, cx + hw, yy, 2, 0xffe6a0, 0.85f, 0); if (r == 40 || r == 80) { snprintf(b, sizeof b, "%d", r); e_text(0, cx + 26, yy - 9, 0xffe6a0, 0.8f, 0, b); } } }
}
static void drive(void) {
    const float dt = 1.0f / 60.0f; u16 L, R; if (E.demo) pilot(&L, &R); else { L = E.pad[0]; R = E.pad[1]; }
    u16 both = L | R; static u16 was; u16 press = both & ~was; was = both;
    if (both & (P_UP | P_DOWN | P_LEFT | P_RIGHT)) D.quiet = 0; else D.quiet++; if (D.edge > 0) D.edge--;
    if (me.dead || M.phase >= PH_WON) { if ((press & (P_B1 | P_START)) && M.endT > 90) { mission_reset(); return; } L = R = 0; both = press = 0; }
    M.sight = (both & P_B2) != 0 || (E.demo && getenv("HD_SIGHT") && (M.t / 240) % 2 == 1);        // HD_SIGHT: the computer hand looks through the sight every other four seconds, for stills
    if ((press & P_B1) && M.load == 0) fire(-1);
    if ((press & P_B3) && M.smoke > 0) { M.smoke--; e_snd(6, 320, 110, 600, 420, 128); e_note("smoke");                                           // five puffs thrown 12 ahead of the turret, in an arc
        for (int i = 0; i < 5; i++) { float a = me.ty + (float)(i - 2) * 0.32f; fx_add(0, me.x + sinf(a) * 12.0f, 0, me.z + cosf(a) * 12.0f, 780, i * 5); } }
    if (M.tracked > 0) { L &= ~(P_UP | P_DOWN | P_LEFT | P_RIGHT); D.v *= 0.9f; }                                                            // a track is off: it stands where it is
    D.gas = (L & (P_UP | P_DOWN)) != 0;
    float wt = (((L & P_RIGHT) ? 1.0f : 0.0f) - ((L & P_LEFT) ? 1.0f : 0.0f)) * 0.8f; D.turn += clampf(wt - D.turn, -4.0f * dt, 4.0f * dt);       // the hull: it turns on the spot or on the move
    // the hull's speed, as an engine gives it: a hard shove from rest that falls away as the speed rises (the engine's power is fixed, so its push is power over speed),
    // less the drag of the tracks. Nought to the top speed of 9 a second (32 km/h at a metre a unit) takes 6.9 s; an M1 is listed at 7 s to 20 mph (globalsecurity.org m1-specs).
    // Stick let go: it rolls to a stop on its tracks in about two and a half seconds. Stick pulled the other way: the brakes, a second and a half from top speed.
    { float w = (L & P_UP) ? 1.0f : (L & P_DOWN) ? -1.0f : 0.0f, sp = fabsf(D.v);
      if (w == 0) D.v -= clampf(D.v, -3.5f * dt, 3.5f * dt);
      else if (w * D.v < 0) { D.v += w * 6.0f * dt; if (w * D.v > 0) D.v = 0; }
      else { sp += (fminf(2.6f, 10.0f / fmaxf(sp, 0.1f)) - 0.5f) * dt; D.v = w * fminf(sp, w > 0 ? 9.0f : 4.5f); } }
    float dy = D.turn * dt, none = 1.0f; if (dy != 0 && blocked(me.x, me.z, me.yaw + dy, &none, -1) && !blocked(me.x, me.z, me.yaw, &none, -1)) { dy = 0; D.turn = 0; }      // it cannot swing its hull into a wall
    me.yaw = wrap(me.yaw + dy); me.ty += dy;                                                                              // the turret is carried round with the hull
    float s = sinf(me.yaw), c = cosf(me.yaw), slope = (gh(me.x + s * 2.0f, me.z + c * 2.0f) - gh(me.x - s * 2.0f, me.z - c * 2.0f)) / 4.0f;
    float k = clampf(1.0f - 1.6f * slope * (D.v >= 0 ? 1.0f : -1.0f), 0.55f, 1.15f), mx = s * D.v * k * dt, mz = c * D.v * k * dt, slow = 1.0f;   // slower up a hill, a little quicker down
    if (fabsf(me.x + mx - MID) > LIMIT || fabsf(me.z + mz - MID) > LIMIT) D.edge = 90;
    if (blocked(me.x + mx, me.z + mz, me.yaw, &slow, -1) && !blocked(me.x, me.z, me.yaw, &none, -1)) { float sl2 = 1.0f; D.v *= 0.92f;                                                                    // stopped: it slides along what stopped it if it can
        if (!blocked(me.x + mx, me.z, me.yaw, &sl2, -1)) mz = 0; else if (!blocked(me.x, me.z + mz, me.yaw, &sl2, -1)) mx = 0; else { mx = mz = 0; D.v *= 0.5f; } slow = sl2; }
    me.x += mx * slow; me.z += mz * slow;
    float wr = (((R & P_RIGHT) ? 1.0f : 0.0f) - ((R & P_LEFT) ? 1.0f : 0.0f)) * 0.85f; D.tr += clampf(wr - D.tr, -5.0f * dt, 5.0f * dt); me.ty = wrap(me.ty + D.tr * dt);
    me.el = clampf(me.el + (((R & P_UP) ? 1.0f : 0.0f) - ((R & P_DOWN) ? 1.0f : 0.0f)) * 0.22f * dt, -0.24f, 0.30f);
    D.cyaw = wrap(D.cyaw + wrap(me.ty - D.cyaw) * 0.10f);                                                                                         // the eye follows the gun, a little behind it
    float want = 15.0f; while (want > 5.0f && in_bld(me.x - sinf(D.cyaw) * want, me.z - cosf(D.cyaw) * want, 1.4f)) want -= 1.0f;                 // and comes in close sooner than stand inside a building
    D.cd += (want - D.cd) * 0.15f;
    float ex = me.x - sinf(D.cyaw) * D.cd, ez = me.z - cosf(D.cyaw) * D.cd, ey = fmaxf(gh(ex, ez) + 1.6f, gh(me.x, me.z) + 2.0f + D.cd * 0.28f); D.ey += (ey - D.ey) * 0.2f;
}
static void more_make(void) {                                       // trees and rocks further out, so the land does not go bare where the first table stops
    static const u8 kinds[8] = { T_PINE, T_PINE, T_OAK, T_PINE, T_BOULDER, T_ROCKS, T_DEAD, T_OAK }; unsigned r = 12345; int n = 0;
    for (int tries = 0; n < NMORE && tries < 4000; tries++) { r = r * 1664525u + 1013904223u; float x = (float)((r >> 8) % 3000) * 0.1f - 150.0f; r = r * 1664525u + 1013904223u; float z = (float)((r >> 8) % 3000) * 0.1f - 150.0f;
        r = r * 1664525u + 1013904223u; int v = kinds[(r >> 12) & 7]; float u = (float)((r >> 20) & 255) / 255.0f;
        if (fabsf(x) < 62.0f && z > -52.0f && z < 80.0f) continue;                                                // the first table's ground
        if (track_d(MID + x, MID + z) < 7.0f) continue; int ok = 1;
        for (int i = 0; i < n; i++) if ((MORE[i].x - x) * (MORE[i].x - x) + (MORE[i].z - z) * (MORE[i].z - z) < 100.0f) ok = 0;
        for (int i = 0; i < NFOE; i++) if ((foes[i].x - MID - x) * (foes[i].x - MID - x) + (foes[i].z - MID - z) * (foes[i].z - MID - z) < 100.0f) ok = 0;
        if (!ok) continue;
        MORE[n].x = x; MORE[n].z = z; MORE[n].v = v; MORE[n].h = v == T_PINE ? 10.0f + 2.5f * u : v == T_OAK ? 8.5f + 1.5f * u : v == T_DEAD ? 7.0f + 1.5f * u : v == T_BOULDER ? 2.4f + 0.9f * u : 1.3f + 0.4f * u; n++; }
    for (; n < NMORE; n++) { MORE[n].x = 400.0f; MORE[n].z = 400.0f; MORE[n].h = 1.0f; MORE[n].v = T_ROCKS; }
}
static void init(void) {
    E.solid = 1; E.trail = 0; E.back = HAZE; E.music = 0; E.no_glow = 1; E.pic_cut = 1; E.nearz = 1.0f; E.faces_last = 1;
    // the engine draws sheet by sheet in this order, and the chip skips a dot that something nearer has already filled: so what stands in front comes first, the ground after, the sky (flat faces) last
    sh_tank = e_sheet(hd_art + ART_TANK_AT, ART_TANK_W, ART_TANK_H, 1); sh_fx = e_sheet(hd_art + ART_FX_AT, ART_FX_W, ART_FX_H, 1); sh_build = e_sheet(hd_art + ART_BUILD_AT, ART_BUILD_W, ART_BUILD_H, 1);
    sh_thing = e_sheet(hd_art + ART_THING_AT, ART_THING_W, ART_THING_H, 1); sh_ground = e_sheet(hd_art + ART_GROUND_AT, ART_GROUND_W, ART_GROUND_H, 1);
    sh_melt[0] = e_sheet(hd_art + ART_MELT0_AT, ART_MELT0_W, ART_MELT0_H, 1); if (ART_MELTS > 1) sh_melt[1] = e_sheet(hd_art + ART_MELT1_AT, ART_MELT1_W, ART_MELT1_H, 1);
    land_make(); more_make(); film = getenv("HD_FILM") != 0; trace = getenv("HD_TRACE") != 0; if (!film) mission_reset(); else { D.cyaw = me.ty; D.cd = 15.0f; D.ey = gh(me.x, me.z) + 6.2f; }
    for (int k = 0; k < G_COUNT; k++) lum[k] = (float)((art_tile_rgb[k] >> 16) & 255) * 0.3f + (float)((art_tile_rgb[k] >> 8) & 255) * 0.6f + (float)(art_tile_rgb[k] & 255) * 0.1f;
    const char *o = getenv("HD_OFF"); if (o) off = atoi(o);
    if ((o = getenv("HD_TANKS"))) { nfoe = atoi(o) - 1; if (nfoe < 0) nfoe = 0; if (nfoe > 6) nfoe = 6; }
    if (getenv("HD_PAIRS")) { int n[G_COUNT][G_COUNT] = { { 0 } }, three = 0;                    // which grounds meet in a cell, for art/cut.py's list of in-between tiles
        for (int j = 0; j < GN; j++) for (int i = 0; i < GN; i++) { int k[4] = { gkind[j * (GN + 1) + i], gkind[j * (GN + 1) + i + 1], gkind[(j + 1) * (GN + 1) + i], gkind[(j + 1) * (GN + 1) + i + 1] }, lo = G_COUNT, mid = G_COUNT, hi = 0;
            for (int q = 0; q < 4; q++) { if (k[q] < lo) lo = k[q]; if (k[q] > hi) hi = k[q]; } for (int q = 0; q < 4; q++) if (k[q] != lo && k[q] < mid) mid = k[q];
            if (mid < G_COUNT) { n[lo][mid]++; if (hi != mid) three++; } }
        for (int a = 0; a < G_COUNT; a++) for (int b = 0; b < G_COUNT; b++) if (n[a][b]) fprintf(stderr, "pair %d %d: %d cells\n", a, b, n[a][b]); fprintf(stderr, "cells with three grounds: %d\n", three); }
    if (getenv("HD_MAP")) { float none = 1.0f; int sn = nfoe; nfoe = 0;                              // the land from above, a letter each four units: its height (a low to z high), # where a tank cannot stand
        for (float z = LIMIT; z >= -LIMIT; z -= 4.0f) { char row[64]; int n = 0; for (float x = -LIMIT; x <= LIMIT; x += 4.0f) { int b = blocked(MID + x, MID + z, 0, &none, -1) || blocked(MID + x, MID + z, 1.57f, &none, -1);
            float h = gh(MID + x, MID + z); row[n++] = b ? '#' : (char)('a' + e_clamp((int)((h + 6.0f) * 2.0f), 0, 25)); } row[n] = 0; fprintf(stderr, "%4.0f %s\n", z, row); } nfoe = sn; D.edge = 0; }
    const char *e = getenv("HD_VIEW"); if (e && sscanf(e, "%f,%f,%f", &view[0], &view[1], &view[2]) == 3) view_on = 1;
}
static void frame(void) {
    T = (int)(E.tick % 2160);
    if (!film) { drive(); mission(); return; }
    if (T < 1440) { me.x = MID; me.z = MID; me.yaw = 0.4f; me.ty = 0.4f + 0.9f * sinf((float)T * 0.0131f); me.el = 0.05f + 0.07f * sinf((float)T * 0.02f); }
    else { float a = (float)(T - 1440) * 0.0052f;                                                    // up the track, a long gentle S
        me.x = track_x(a); me.z = track_z(a); me.yaw = atan2f(9.0f * 1.3f * cosf(a * 1.3f), 16.346f);
        me.ty = atan2f(foes[0].x - me.x, foes[0].z - me.z) + 0.25f * sinf((float)T * 0.01f); me.el = 0.04f; }
    for (int i = 0; i < NFOE; i++) foes[i].ty = atan2f(me.x - foes[i].x, me.z - foes[i].z) + 0.2f * sinf((float)T * 0.007f + (float)i);      // their guns follow you
}
static void draw(void) {
    float by = gh(me.x, me.z), focal = FOCAL; int glass = !film && !view_on && M.sight && !me.dead && M.phase < PH_WON; zoomk = 1.0f; hide_cd = D.cd;
    if (glass) { float p[3], d[3]; gun_line(&me, p, d); for (int k = 0; k < 3; k++) p[k] -= d[k] * 3.5f;                                   // the gunner's sight: the eye is on the gun and looks along it, closer in
        eye_at(p[0], p[1], p[2], p[0] + d[0] * 50.0f, p[1] + d[1] * 50.0f, p[2] + d[2] * 50.0f); zoomk = 2.2f; focal = FOCAL * zoomk; hide_cd = -10.0f; }
    else if (!film && !view_on) { float gx = sinf(D.cyaw), gz = cosf(D.cyaw), sh = M.shake > 0 ? (e_frand() - 0.5f) * 0.03f * (float)M.shake : 0;
        eye_at(me.x - gx * D.cd, D.ey + sh, me.z - gz * D.cd, me.x + gx * 22.0f, by + 1.0f + me.el * 26.0f, me.z + gz * 22.0f); }
    else if (view_on) eye_at(me.x + sinf(view[0]) * view[1], by + view[2], me.z + cosf(view[0]) * view[1], me.x, by + 1.2f, me.z);
    else if (T < 720) { float a = (float)T * 0.0087266f + 2.6f; eye_at(me.x + sinf(a) * 13.5f, by + 5.4f, me.z + cosf(a) * 13.5f, me.x, by + 1.3f, me.z); }
    else if (T < 1440) { float a = (float)(T - 720) * 0.0087266f + 2.6f; eye_at(me.x + sinf(a) * 8.6f, by + 2.5f, me.z + cosf(a) * 8.6f, me.x, by + 1.3f, me.z); }
    else { float ex = me.x - sinf(me.ty) * 15.0f, ez = me.z - cosf(me.ty) * 15.0f, ey = fmaxf(gh(ex, ez) + 1.6f, by + 6.2f); eye_at(ex, ey, ez, me.x + sinf(me.ty) * 22.0f, by + 1.0f, me.z + cosf(me.ty) * 22.0f); }
    e_cam(0, 0, 0, focal, SH / 2);
    world_draw();                                                                   // the ground and what melts over it come first, so shade lies on top of both
    if (!(off & 2)) { for (int i = 0; i < NBLD; i++) bld_shade(BLD + i); things_draw(1); tank_shade(&me);
        for (int i = 0; i < nfoe; i++) if ((foes[i].x - C.x) * (foes[i].x - C.x) + (foes[i].z - C.z) * (foes[i].z - C.z) < FAR0 * FAR0) tank_shade(foes + i); }
    if (!(off & 8)) { for (int i = 0; i < NBLD; i++) bld_draw(BLD + i); walls_draw(); }
    if (!(off & 4)) things_draw(0);
    if (!(off & 256)) { if (!glass) tank_draw(&me); for (int i = 0; i < nfoe; i++) { float dx = foes[i].x - C.x, dz = foes[i].z - C.z; if (dx * dx + dz * dz < (SEE + 8) * (SEE + 8) && dx * C.sy + dz * C.cy > -6.0f) tank_draw(foes + i); } }
    if (!film && !(off & 2048)) mission_draw();
    if (!film && !glass && !me.dead) {                                              // a mark where the gun points: where its line meets the land, or 90 off
        float gx = sinf(me.ty) * cosf(me.el), gy = sinf(me.el), gz = cosf(me.ty) * cosf(me.el), p[3] = { me.x, by + 2.3f, me.z }, e[3]; float d = 4.0f;
        for (; d < 90.0f; d += 1.5f) { p[0] = me.x + gx * d; p[1] = by + 2.3f + gy * d; p[2] = me.z + gz * d; if (p[1] < gh(p[0], p[2]) + 0.2f) break; }
        to_eye(p, e); if (e[2] > 2.0f) { float k = 0.9f, r = 0.022f * e[2]; e[0] *= k; e[1] *= k; e[2] *= k; r *= k;
            for (int q = 0; q < 4; q++) { float ax = q == 0 ? 1.0f : q == 1 ? -1.0f : 0, ay = q == 2 ? 1.0f : q == 3 ? -1.0f : 0; e_line3(e[0] + ax * r * 0.4f, e[1] + ay * r * 0.4f, e[2], e[0] + ax * r, e[1] + ay * r, e[2], 2.0f, 0xffe6a0, 0.95f, 0); } }
    }
    if (!film && !(off & 4096)) hud();
    e_text(0, 20, 18, 0xe9e4d6, 0.8f, 0, film ? "HULLDOWN   LAND LOOK TEST" : "HULLDOWN   TAKE THE HILL");
    if (E.show_ms) { static char b[48]; snprintf(b, sizeof b, "%d SKIN FACES  %d FLAT", e_skins(), e_faces()); e_text(0, 20, 44, 0x80ffc0, 1, 0, b); }
}
const EngGame eng_game = { .name = "Hulldown", .ext = "hull", .init = init, .frame = frame, .draw = draw, .depth = 1, .w = 800, .h = 600 };      // drawn at 800 x 600 and scaled up: the chip's cost is the dots it fills (docs/CHIP.md)
