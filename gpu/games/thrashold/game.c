// Thrashold (working title): a first-person game of flat-shaded halls. This file is step three of the shape page, ONE
// FLOOR: the husks stand until they see you, then walk at you and
// swing; one room holds a mould that pours out more until it is broken; a key, a locked door and the lift; a metal
// band made in the game (band.h) that plays harder the more of the dead are awake; and overdrive.
// The pictures come from the image AI (art is never drawn in code): art/prompts.txt, art/cut.py, art.h.
// Original work: halls on a grid seen from the eye, makers that must be broken, keys and doors are kinds of play,
// and nothing of any one game is used. The song is new.
//   Stick up/down walks, left/right turns. Button 1 fires; held, it fires on the band's eighth notes.
//   Button 2 held: the stick steps sideways. Button 3: overdrive, when its bar is full.
// Test switches: E_DEMO=1 the computer plays (TH_SKILL=0 a beginner's hand, 1 a steady one)   TH_GOD=1 no harm
//   TH_AT=x,z,yaw start somewhere else   TH_MAP=1 the floor's map in the log   TH_QUIET=1 no band   TH_NOOD=1 start with overdrive empty
//   TH_FLOOR=n start on that floor (1 to 5)   TH_PLAY=1 no title (a person's game without the first press)
//   TH_MISS=1, TH_PILOT=1 notes on the computer hand's misses and choices
//   TH_WHERE=1 where the walker is, his health and the nearest husk, every 20 frames   TH_SHOTS=1 the frame of each shot   TH_NOBAND=1 no band (a timing test)   TH_GLOW=1 the engine's soft light
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "eng.h"
#include "band.h"

#define MW 32
#define MH 20
#define CELL 2.0f
#define TALL 2.0f
#define FOCAL 512.0f
#define RAD 0.6f               // the walker's half width, in the world: wide enough that a wall beside him never comes inside the engine's near plane (0.4) at the screen's edge
#define FAR 13                 // cells seen
#define MAXVIS 700
#define MAXDOOR 24
#define MAXTHING 96
#define MAXTORCH 48
enum { C_OPEN, C_WALL, C_DOOR, C_LOCK };
enum { K_HUSK, K_MOULD, K_BELL, K_CINDER, K_FOUNDER, K_KEY, K_FOOD, K_SHELLS, K_FEW, K_BOLT };     // K_FEW: a few rivets a fallen husk leaves; K_BOLT: what a bellman rings at him
#define FOE(k) ((k) <= K_FOUNDER)                          // what a shot can strike
#define WALKS(k) ((k) == K_HUSK || ((k) >= K_BELL && (k) <= K_FOUNDER))
enum { S_STILL, S_WAKE, S_WALK, S_STRIKE, S_POUR };
#define HUSK_SPEED 0.034f      // against the walker's 0.1: slow, large and many
#define HUSK_REACH 1.7f
#define HUSK_HARM 9
#define OD_FULL 5              // put down this many and overdrive is ready
#define OD_TIME 480            // eight seconds
#define POUR_EVERY 420         // the mould: a new husk every seven seconds, while fewer than POUR_MOST of its own still walk
#define POUR_MOST 4
#define BPM 112
// The bellman stands off and rings a bolt that can be seen coming and stepped round. The cinder is small, low and quick,
// and bursts when it reaches him or is shot. The Founder, on the last floor, is large and armoured, works its own mould
// (its furnace door open is where a shot tells), and carries that floor's key.
#define BELL_NEAR 5.0f         // nearer than this a bellman draws back
#define BELL_FAR 9.5f          // farther and it comes on
#define BELL_EVERY 190         // frames between rings
#define BOLT_SPEED 0.08f       // against the walker's sidestep of 0.085
#define BOLT_HARM 11
#define CINDER_SPEED 0.066f
#define CINDER_FUSE 30         // frames it swells before it bursts
#define CINDER_HARM 13
#define BURST_R 2.0f
#define FOUNDER_HP 70
#define FOUNDER_SPEED 0.026f
#define FOUNDER_REACH 2.5f
#define FOUNDER_HARM 20
#define FOUNDER_POUR 560       // frames between pours
#include "art.h"
#include "floors.h"
#define HUSK_TALL 2.14f      // world height of a whole husk cell (the figure fills about three quarters of it, so it stands 1.6 high)
#define MOULD_TALL 1.81f
#define BIT_TALL 0.85f
#define TORCH_TALL 0.95f
#define BELL_TALL 1.95f
#define CINDER_TALL 0.8f
#define FOUNDER_TALL 2.0f
#define GUN_SIZE 290.0f      // the weapon cell on the screen
#define GUN_DROP 8.0f
#define GUN_MUZZLE 70.0f
typedef struct { int x, z, locked, along_x, timer; float open; } Door;
typedef struct { int kind, hp, hit, fall, on, tough; float x, z, vx, vz; int st, t, cd, poured, anim; } Thing;     // st: a husk's state, or 1 once the mould has been seen; cd: a husk's rest after a swing, the mould's pouring time
typedef struct { float x, z; int cx, cz; } Torch;
static u8 map[MH][MW], door_at[MH][MW], hue[MH][MW]; static float light[MH][MW];
static u16 seen[MH][MW], stamp; static struct { u8 x, z; } vis[MAXVIS]; static int nvis;
static Door door[MAXDOOR]; static int ndoor; static Thing th[MAXTHING]; static int nth; static Torch torch[MAXTORCH]; static int ntorch;
static struct {
    float x, z, yaw, walk, bob; int held, health, shells, key, cool, kick, flash, done, t, hintT, wordT, moved; char word[48];
    int dead, hurt, kills, od, odT, awake, was_awake, moulds, broke, no_mould, mould_t, pourT, god, endT, shots, hits, harmed, pour_on, top, bonus; u16 padwas;
    float hx, hy, hz; int hitT;                                   // where the last shot struck a wall
    int think, goal, skill, react; const void *aim; u16 stick; short path[MW * MH]; int npath;
} G;
static int LIFT_X = 28, LIFT_Z = 2, START_X = 3, START_Z = 3; static float START_YAW = 1.5708f;
static struct { int floor, score, kills, title, won, first; } R;   // the run: what carries from floor to floor (G is made afresh on each)
static u8 px_husk[ART_HUSK_W * ART_HUSK_H * 4], px_gun[ART_GUN_W * ART_GUN_H * 4], px_thing[ART_THING_W * ART_THING_H * 4]; static int sh_husk, sh_gun, sh_thing;
static u8 px_bell[ART_BELL_W * ART_BELL_H * 4], px_small[ART_SMALL_W * ART_SMALL_H * 4], px_founder[ART_FOUNDER_W * ART_FOUNDER_H * 4]; static int sh_bell, sh_small, sh_founder;     // the pictures, from the image AI by way of art/cut.py
static float sy, cy;
static u8 flowd[MH][MW];                                        // steps to the walker from each cell, for husks that cannot see him

// The engine's soft light (a half-size picture, four blurs and a pass over the whole screen) costs about 8 ms of every
// frame on the cabinet's chip, and these halls need the room. So the game turns it off and lays its lights straight
// on the screen as soft discs, a little larger to stand in for the blur. TH_GLOW=1 brings the engine's soft light back.
static int old_glow;
static void glow(float x, float y, float size, u32 rgb, float a) { if (old_glow) e_glow(x, y, size, rgb, a); else e_halo(x, y, size * 1.5f, rgb, a * 0.95f); }
static u32 shade(u32 rgb, float s) { if (s < 0) s = 0; if (s > 1) s = 1; int k = (int)(s * 256); return ((((rgb >> 16) & 255) * k >> 8) << 16) | ((((rgb >> 8) & 255) * k >> 8) << 8) | ((rgb & 255) * k >> 8); }
static u32 mixc(u32 a, u32 b, float t) { t = e_clampf(t, 0, 1); int k = (int)(t * 256), r = (int)((a >> 16) & 255), g = (int)((a >> 8) & 255), bl = (int)(a & 255);
    r += (((int)((b >> 16) & 255) - r) * k) >> 8; g += (((int)((b >> 8) & 255) - g) * k) >> 8; bl += (((int)(b & 255) - bl) * k) >> 8; return ((u32)r << 16) | ((u32)g << 8) | (u32)bl; }
static void say(const char *w, int t) { snprintf(G.word, sizeof G.word, "%s", w); G.wordT = t; }
static void add_door(int x, int z, int locked) { if (ndoor >= MAXDOOR) return; map[z][x] = locked ? C_LOCK : C_DOOR; door_at[z][x] = (u8)ndoor;
    door[ndoor] = (Door){ x, z, locked, map[z][x - 1] == C_WALL && map[z][x + 1] == C_WALL, 0, 0 }; ndoor++; }
static Thing *new_thing(int kind, float x, float z) {             // at a place in the world; when the list is full, the oldest heap gives up its place
    Thing *t = 0; if (nth < MAXTHING) t = &th[nth++]; else { for (int i = 0; i < nth && !t; i++) if (!th[i].on || (WALKS(th[i].kind) && th[i].kind != K_FOUNDER && th[i].fall >= 60)) t = &th[i]; if (!t) return 0; }
    *t = (Thing){ .kind = kind, .hp = kind == K_MOULD ? 12 : kind == K_BELL ? 4 : kind == K_CINDER ? 1 : kind == K_FOUNDER ? FOUNDER_HP : 3, .on = 1, .x = x, .z = z }; return t;
}
static void add_thing(int kind, float cx, float cz) { new_thing(kind, (cx + 0.5f) * CELL, (cz + 0.5f) * CELL); }
static int solid(int x, int z) { if (x < 0 || z < 0 || x >= MW || z >= MH) return 1; int c = map[z][x]; return c == C_WALL || (c >= C_DOOR && door[door_at[z][x]].open < 0.8f); }
static int blockedr(float x, float z, float r) { for (int k = 0; k < 4; k++) if (solid((int)floorf((x + ((k & 1) ? r : -r)) / CELL), (int)floorf((z + ((k & 2) ? r : -r)) / CELL))) return 1; return 0; }
static int blocked(float x, float z) { return blockedr(x, z, RAD); }
static int clear_line(float x0, float z0, float x1, float z1) {     // nothing solid between two places
    float dx = x1 - x0, dz = z1 - z0, d = hypotf(dx, dz); int n = (int)(d / 0.2f) + 1;
    for (int i = 1; i < n; i++) { float f = (float)i / (float)n; if (solid((int)floorf((x0 + dx * f) / CELL), (int)floorf((z0 + dz * f) / CELL))) return 0; }
    return 1;
}

static void build_floor(int n) {                                 // from its letters in floors.h (made and checked by floors.py)
    memset(map, C_WALL, sizeof map); memset(door_at, 0, sizeof door_at); memset(hue, 0, sizeof hue); ndoor = nth = ntorch = 0;
    const char *const *f = FLOOR[n];
    for (int z = 0; z < MH; z++) for (int x = 0; x < MW; x++) if (f[z][x] != '#') map[z][x] = C_OPEN;
    for (int z = 0; z < MH; z++) for (int x = 0; x < MW; x++) { char c = f[z][x];
        if (c == '+' || c == 'L') add_door(x, z, c == 'L');
        else if (c == 'h' || c == 'H') { Thing *t = new_thing(K_HUSK, ((float)x + 0.5f) * CELL, ((float)z + 0.5f) * CELL); if (t && c == 'H') { t->tough = 1; t->hp = 5; } }      // a tempered husk: harder and quicker
        else if (c == 'M') add_thing(K_MOULD, (float)x, (float)z); else if (c == 'k') add_thing(K_KEY, (float)x, (float)z);
        else if (c == 'b') add_thing(K_BELL, (float)x, (float)z); else if (c == 'c') add_thing(K_CINDER, (float)x, (float)z); else if (c == 'F') { add_thing(K_FOUNDER, (float)x, (float)z); th[nth - 1].poured = 150; }
        else if (c == 'f') add_thing(K_FOOD, (float)x, (float)z); else if (c == 'r') add_thing(K_SHELLS, (float)x, (float)z);
        else if (c == 'E') { LIFT_X = x; LIFT_Z = z; } else if (c == 'S') { START_X = x; START_Z = z; } }
    { static const int d[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } }; static const float yaw[4] = { 1.5708f, 0, -1.5708f, 3.14159f }; int best = -1;      // he starts facing the longest way open to him
        for (int k = 0; k < 4; k++) { int run = 0; for (int x = START_X + d[k][0], z = START_Z + d[k][1]; map[z][x] != C_WALL; x += d[k][0], z += d[k][1]) run++; if (run > best) { best = run; START_YAW = yaw[k]; } } }
    // each room its own tone: the open cells between doors are a room, and a door takes the tone of a room beside it
    { static short q[MW * MH]; static u8 done[MH][MW]; memset(done, 0, sizeof done); int room = 0;
        for (int z0 = 0; z0 < MH; z0++) for (int x0 = 0; x0 < MW; x0++) { if (map[z0][x0] != C_OPEN || done[z0][x0]) continue; int h = 0, t = 0; u8 tone = (u8)((room * 5 + room / 4) & 3); room++;
            done[z0][x0] = 1; q[t++] = (short)(z0 * MW + x0);
            while (h < t) { int c = q[h++], x = c % MW, z = c / MW; hue[z][x] = tone; static const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                for (int k = 0; k < 4; k++) { int nx = x + d[k][0], nz = z + d[k][1]; if (map[nz][nx] >= C_DOOR) hue[nz][nx] = tone; else if (map[nz][nx] == C_OPEN && !done[nz][nx]) { done[nz][nx] = 1; q[t++] = (short)(nz * MW + nx); } } } } }
    // torches on some walls, and the light each throws on the cells round it (worked out once: the halls are flat tones)
    for (int z = 1; z < MH - 1; z++) for (int x = 1; x < MW - 1; x++) { if (map[z][x] != C_OPEN || (x * 7 + z * 13) % 6 || ntorch >= MAXTORCH) continue;
        float tx = ((float)x + 0.5f) * CELL, tz = ((float)z + 0.5f) * CELL;
        if (map[z][x + 1] == C_WALL) tx += 0.92f; else if (map[z][x - 1] == C_WALL) tx -= 0.92f; else if (map[z + 1][x] == C_WALL) tz += 0.92f; else if (map[z - 1][x] == C_WALL) tz -= 0.92f; else continue;
        torch[ntorch++] = (Torch){ tx, tz, x, z }; }
    for (int z = 0; z < MH; z++) for (int x = 0; x < MW; x++) { float l = 0; for (int i = 0; i < ntorch; i++) { float d = hypotf((float)(x - torch[i].cx), (float)(z - torch[i].cz)); if (d < 4) { float v = 1 - d / 4; if (v > l) l = v; } } light[z][x] = l; }
}
static void start_floor(int health, int shells, int od) {
    int god = getenv("TH_GOD") != 0, skill = getenv("TH_SKILL") ? atoi(getenv("TH_SKILL")) : 1;
    build_floor(R.floor); memset(&G, 0, sizeof G); G.god = god; G.skill = skill;
    if (getenv("TH_MAP")) for (int z = 0; z < MH; z++) { char r[MW + 1]; for (int x = 0; x < MW; x++) r[x] = map[z][x] == C_WALL ? '#' : map[z][x] == C_OPEN ? '.' : 'D'; r[MW] = 0; e_note("%s", r); }
    G.x = ((float)START_X + 0.5f) * CELL; G.z = ((float)START_Z + 0.5f) * CELL; G.yaw = START_YAW; G.health = health; G.shells = shells; G.od = od;
    if (R.floor == 0) { G.hintT = 600; say("FIND THE KEY", 200); } else { G.hintT = 0; say(FLOOR_NAME[R.floor], 220); }
    if (R.first) { R.first = 0; const char *e = getenv("TH_AT"); float ax, az, ay; if (e && sscanf(e, "%f,%f,%f", &ax, &az, &ay) == 3) { G.x = ax * CELL; G.z = az * CELL; G.yaw = ay; } }      // for pictures: start somewhere else (cells, and the way faced)
    seq_reset(BPM); seq_mode(SQ_PLAY); th_mf.gain = getenv("TH_QUIET") ? 0 : 256;
    e_note("floor %d, %s: health %d, rivets %d, score %d", R.floor + 1, FLOOR_NAME[R.floor], health, shells, R.score);
}
static void new_run(void) {                                      // a new game: the first floor, full health, thirty rivets, overdrive ready so that button 3 does something the first time it is tried
    const char *e = getenv("TH_FLOOR"); memset(&R, 0, sizeof R); R.first = 1; R.floor = e ? e_clamp(atoi(e) - 1, 0, NFLOOR - 1) : 0;
    start_floor(100, 30, getenv("TH_NOOD") ? 0 : OD_FULL);
}
static void to_title(void) {                                     // the first floor, seen turning from where he starts, behind the name and the table
    if (E.demo) { new_run(); return; }
    memset(&R, 0, sizeof R); R.title = 1; start_floor(100, 30, 0); G.hintT = 0; G.wordT = 0;
}
static void unpack(u8 *out, int n, const u8 *pal, const u8 *runs, int len) {      // art.h holds each sheet as a palette and runs of (count, colour number, +128 where solid)
    int o = 0; for (int i = 0; i + 1 < len; i += 2) { int c = runs[i], v = runs[i + 1]; const u8 *q = pal + (v & 127) * 3;
        for (; c-- > 0 && o < n; o++) { out[o * 4] = q[0]; out[o * 4 + 1] = q[1]; out[o * 4 + 2] = q[2]; out[o * 4 + 3] = (v & 128) ? 255 : 0; } }
}
static void init(void) {
    E.solid = 1; E.trail = 0; E.back = 0x000000; E.music = 0; E.no_glow = 0; E.pic_cut = 1; E.glow_near = 0.8f; E.glow_wide = 1.3f;
    unpack(px_husk, ART_HUSK_W * ART_HUSK_H, art_husk_pal, art_husk_rle, (int)sizeof art_husk_rle); unpack(px_gun, ART_GUN_W * ART_GUN_H, art_gun_pal, art_gun_rle, (int)sizeof art_gun_rle);
    unpack(px_thing, ART_THING_W * ART_THING_H, art_thing_pal, art_thing_rle, (int)sizeof art_thing_rle);
    unpack(px_bell, ART_BELL_W * ART_BELL_H, art_bell_pal, art_bell_rle, (int)sizeof art_bell_rle); unpack(px_small, ART_SMALL_W * ART_SMALL_H, art_small_pal, art_small_rle, (int)sizeof art_small_rle);
    unpack(px_founder, ART_FOUNDER_W * ART_FOUNDER_H, art_founder_pal, art_founder_rle, (int)sizeof art_founder_rle);
    sh_husk = e_sheet(px_husk, ART_HUSK_W, ART_HUSK_H, 1); sh_gun = e_sheet(px_gun, ART_GUN_W, ART_GUN_H, 1); sh_thing = e_sheet(px_thing, ART_THING_W, ART_THING_H, 1);
    sh_bell = e_sheet(px_bell, ART_BELL_W, ART_BELL_H, 1); sh_small = e_sheet(px_small, ART_SMALL_W, ART_SMALL_H, 1); sh_founder = e_sheet(px_founder, ART_FOUNDER_W, ART_FOUNDER_H, 1);
    if (!getenv("TH_NOBAND")) e_snd_game = th_synth;                    // a timing test: without the band
    old_glow = getenv("TH_GLOW") != 0; E.no_glow = !old_glow;
    if (getenv("TH_PLAY")) new_run(); else to_title();
}

// ---- seeing: a fan of rays stepped through the grid until each strikes a wall or a shut door
static void look(void) {
    nvis = 0; if (++stamp == 0) { memset(seen, 0, sizeof seen); stamp = 1; }
    for (int r = 0; r < 256; r++) { float a = G.yaw + ((float)r / 255.0f - 0.5f) * 1.95f, dx = sinf(a), dz = cosf(a);
        int x = (int)(G.x / CELL), z = (int)(G.z / CELL), sx = dx > 0 ? 1 : -1, sz = dz > 0 ? 1 : -1;
        float gx = G.x / CELL, gz = G.z / CELL, tdx = dx != 0 ? fabsf(1.0f / dx) : 1e9f, tdz = dz != 0 ? fabsf(1.0f / dz) : 1e9f;
        float tx = (dx > 0 ? (float)(x + 1) - gx : gx - (float)x) * tdx, tz = (dz > 0 ? (float)(z + 1) - gz : gz - (float)z) * tdz;
        for (int n = 0; n < FAR * 2; n++) { if (x < 0 || z < 0 || x >= MW || z >= MH) break; int c = map[z][x];
            if (seen[z][x] != stamp) { seen[z][x] = stamp; if (c != C_WALL && nvis < MAXVIS) { vis[nvis].x = (u8)x; vis[nvis].z = (u8)z; nvis++; } }
            if (c == C_WALL || (c >= C_DOOR && door[door_at[z][x]].open < 0.05f && n > 0)) break;
            if (tx < tz) { if (tx > FAR) break; tx += tdx; x += sx; } else { if (tz > FAR) break; tz += tdz; z += sz; } } }
}
static float ahead(float a, float *wx, float *wz) {              // how far to the first wall or shut door along a line from the eye
    float dx = sinf(a), dz = cosf(a), t = 0; for (int i = 0; i < 400; i++) { t += 0.08f; float x = G.x + dx * t, z = G.z + dz * t; if (solid((int)floorf(x / CELL), (int)floorf(z / CELL))) { if (wx) { *wx = x - dx * 0.1f; *wz = z - dz * 0.1f; } return t; } }
    return t;
}

// ---- the computer at the stick (E_DEMO): to the key, then to the lift, shooting what stands in view
static int route(int gx, int gz) {
    static short from[MW * MH], q[MW * MH]; int h = 0, t = 0, sx = (int)(G.x / CELL), sz = (int)(G.z / CELL); for (int i = 0; i < MW * MH; i++) from[i] = -1;
    q[t++] = (short)(sz * MW + sx); from[sz * MW + sx] = (short)(sz * MW + sx);
    while (h < t) { int c = q[h++], x = c % MW, z = c / MW; if (x == gx && z == gz) break; static const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int k = 0; k < 4; k++) { int nx = x + d[k][0], nz = z + d[k][1], m = map[nz][nx]; if (m == C_WALL || (m == C_LOCK && !G.key) || from[nz * MW + nx] >= 0) continue; from[nz * MW + nx] = (short)c; q[t++] = (short)(nz * MW + nx); } }
    G.npath = 0; if (from[gz * MW + gx] < 0) return 0;
    for (int c = gz * MW + gx; c != sz * MW + sx; c = from[c]) G.path[G.npath++] = (short)c;
    return 1;
}
static int cell_of(float v) { return (int)(v / CELL); }
static u16 pilot(void) {
    // what to shoot: the nearest of the dead in plain view, a waking or walking one before a sleeping one or the mould
    const Thing *tg = 0; float best = 1e9f, near_d = 1e9f;
    for (int i = 0; i < nth; i++) { const Thing *t = &th[i]; if (!t->on || t->fall || !FOE(t->kind)) continue;
        float d = hypotf(t->x - G.x, t->z - G.z), dn = d - (t->kind == K_FOUNDER ? 1.1f : t->kind == K_CINDER ? 0.8f : 0);      // the Founder's hammer reaches farther, a cinder's burst wider
        if (WALKS(t->kind) && t->kind != K_BELL && t->st >= S_WAKE && dn < near_d && clear_line(G.x, G.z, t->x, t->z)) near_d = dn;
        if (d > 16 || seen[cell_of(t->z)][cell_of(t->x)] != stamp || !clear_line(G.x, G.z, t->x, t->z)) continue;
        float score = d + (WALKS(t->kind) && t->st >= S_WAKE ? 0 : 20) - (t->kind == K_CINDER ? 4 : 0); if (score < best) { best = score; tg = t; } }      // a cinder before the rest: it is best burst far off
    if (tg && tg->kind == K_FOUNDER && G.shells <= 0 && !G.odT) for (int i = 0; i < nth; i++) if (th[i].on && (th[i].kind == K_SHELLS || th[i].kind == K_FEW) && route(cell_of(th[i].x), cell_of(th[i].z))) { tg = 0; break; }      // nothing left to drive into the Founder: fetch rivets before closing with it
    if (tg != G.aim) { G.aim = tg; G.react = G.skill ? 6 : 26; }                       // a new thing to shoot is not answered at once
    if (G.react > 0) { G.react--; if (G.skill == 0) return G.stick = 0; }
    float tx, tz; int fight = tg != 0, ram = G.shells <= 0;
    if (fight) { tx = tg->x; tz = tg->z; }
    else {                                                                                   // where to walk: food when hurt, rivets when short, the key, the mould, the lift
        int gx = -1, gz = -1; float wx = 0, wz = 0, bestg = 1e9f;                             // the nearest of what is wanted
        for (int i = 0; i < nth; i++) { const Thing *t = &th[i]; if (!t->on) continue;
            if ((t->kind == K_FOOD && G.health < 55) || ((t->kind == K_SHELLS || t->kind == K_FEW) && G.shells < 16)) { float dd = hypotf(t->x - G.x, t->z - G.z) + (t->kind == K_FOOD ? 0 : 6);
                if (dd < bestg && route(cell_of(t->x), cell_of(t->z))) { bestg = dd; gx = cell_of(t->x); gz = cell_of(t->z); wx = t->x; wz = t->z; } } }
        if (gx < 0 && !G.key) for (int i = 0; i < nth; i++) if (th[i].on && th[i].kind == K_KEY) { gx = cell_of(th[i].x); gz = cell_of(th[i].z); wx = th[i].x; wz = th[i].z; }
        if (gx < 0 && !G.key) for (int i = 0; i < nth; i++) if (th[i].on && !th[i].fall && th[i].kind == K_FOUNDER) { gx = cell_of(th[i].x); gz = cell_of(th[i].z); }      // no key lying anywhere: the Founder has it
        if (gx < 0 && G.key && !G.no_mould && G.shells > 12) { float bm = 1e9f;                // then the nearest mould still standing, until one has taken too long
            for (int i = 0; i < nth; i++) { const Thing *t = &th[i]; float dd = hypotf(t->x - G.x, t->z - G.z); if (t->on && !t->fall && t->kind == K_MOULD && dd < bm && route(cell_of(t->x), cell_of(t->z))) { bm = dd; gx = cell_of(t->x); gz = cell_of(t->z); } }
            if (gx >= 0 && ++G.mould_t > 2400) G.no_mould = 1; }
        if (gx < 0) { gx = LIFT_X; gz = LIFT_Z; }
        if (!route(gx, gz)) return G.stick = 0;
        if (!G.npath) { if (wx == 0) return G.stick = 0; tx = wx; tz = wz; }                  // in its cell: walk onto the thing itself
        else { int c = G.path[G.npath - 1]; tx = ((float)(c % MW) + 0.5f) * CELL; tz = ((float)(c / MW) + 0.5f) * CELL; } }
    float d = atan2f(tx - G.x, tz - G.z) - G.yaw; while (d > 3.14159f) d -= 6.28318f; while (d < -3.14159f) d += 6.28318f;
    float dist = hypotf(tx - G.x, tz - G.z), tol = atanf((!fight ? 0.36f : tg->kind == K_MOULD ? 0.5f : tg->kind == K_FOUNDER ? 0.66f : tg->kind == K_BELL ? 0.3f : 0.36f) / (dist < 1 ? 1 : dist)), dead = fight && tol * 0.7f < 0.03f ? tol * 0.7f : 0.03f;
    u16 b = 0; if (d > dead) b |= P_RIGHT; else if (d < -dead) b |= P_LEFT;
    if (fight) {
        if (ram && dist > 1.9f) { if (fabsf(d) < 0.6f) b |= P_UP; }                          // no rivets: close with it and ram
        else if (fabsf(d) < tol) { if (ahead(G.yaw, 0, 0) < dist - 0.5f) b |= P_UP;          // the shot would strike a door post: step on
            else if (G.skill || (G.t / 16) & 1) b |= P_B1; }                                 // a beginner lets go of the button half the time
        if (G.skill && G.od >= OD_FULL && !G.odT && (G.awake >= 2 || tg->kind == K_MOULD || tg->kind == K_FOUNDER)) b |= P_B3; }
    else if (fabsf(d) < 0.6f) b |= P_UP;
    if (G.skill && !ram && near_d < 2.8f) { b &= (u16)~P_UP; b |= P_DOWN; }                          // a steady hand backs away from a raised fist
    if (G.skill) for (int i = 0; i < nth; i++) { const Thing *o = &th[i]; if (!o->on || o->kind != K_BOLT) continue;      // and steps out of the way of a bolt that is coming for him
        float rx = o->x - G.x, rz = o->z - G.z, along = -(rx * o->vx + rz * o->vz) / BOLT_SPEED; if (along < 0 || along > 4.5f) continue;      // how far it has still to come
        float px = rx + o->vx / BOLT_SPEED * along, pz = rz + o->vz / BOLT_SPEED * along; if (hypotf(px, pz) > 1.0f) continue;             // where its line passes him: wide enough already
        float fx = sinf(G.yaw), fz = cosf(G.yaw), side = px * fz - pz * fx > 0 ? -1.0f : 1.0f;                                       // step to the side its line is not on
        if (blocked(G.x + fz * 0.5f * side, G.z - fx * 0.5f * side)) side = -side;
        b &= (u16)~(P_LEFT | P_RIGHT | P_UP | P_DOWN); b |= P_B2 | (side > 0 ? P_RIGHT : P_LEFT); break; }
    if (getenv("TH_PILOT") && G.t % 60 == 0) e_note("pilot: me %.2f,%.2f yaw %.2f tg %d dist %.1f d %.2f b %d react %d npath %d", G.x / CELL, G.z / CELL, G.yaw, tg ? tg->kind : -1, hypotf(tx - G.x, tz - G.z), d, b, G.react, G.npath);
    return G.stick = b;
}

// ---- the dead
static void flow(void) {                                         // steps to the walker from every cell he can be reached from, through doors that are not locked
    static short q[MW * MH]; int h = 0, t = 0; memset(flowd, 255, sizeof flowd); int sx = cell_of(G.x), sz = cell_of(G.z); flowd[sz][sx] = 0; q[t++] = (short)(sz * MW + sx);
    while (h < t) { int c = q[h++], x = c % MW, z = c / MW; if (flowd[z][x] >= 60) continue; static const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int k = 0; k < 4; k++) { int nx = x + d[k][0], nz = z + d[k][1], m = map[nz][nx]; if (m == C_WALL || flowd[nz][nx] != 255 || (m >= C_DOOR && door[door_at[nz][nx]].locked)) continue;
            flowd[nz][nx] = (u8)(flowd[z][x] + 1); q[t++] = (short)(nz * MW + nx); } }
}
static void wake(Thing *t, int wait) {                            // one that wakes wakes those standing near it, a moment later
    if (t->st != S_STILL) return; t->st = S_WAKE; t->t = wait; e_snd(3, 196, 98, 500, 260, 128);
    for (int i = 0; i < nth; i++) { Thing *o = &th[i]; if (o->on && !o->fall && WALKS(o->kind) && o->st == S_STILL && hypotf(o->x - t->x, o->z - t->z) < 8 && clear_line(o->x, o->z, t->x, t->z)) wake(o, wait + 20); }
}
static void harm(int n) {
    if (G.god || G.dead || G.done) return;
    G.health -= n; G.harmed++; G.hurt = 16; e_snd(1, 90, 40, 240, 700, 128); e_snd(5, 300, 120, 160, 300, 128);
    if (G.health <= 0) { G.health = 0; G.dead = 1; seq_mode(SQ_FELL); say("YOU FELL", 400); e_note("fell at frame %d, floor %d, kills %d, key %d, shots %d hits %d, score %d", G.t, R.floor + 1, G.kills, G.key, G.shots, G.hits, R.score); e_table_take(R.score, 0); }
}
static int body(float x, float z);
static void husk(Thing *t, int i) {
    float dx = G.x - t->x, dz = G.z - t->z, d = hypotf(dx, dz);
    if (d < 0.85f) {                                             // shoulder to shoulder it gives way, and where a wall holds it he does: nothing that walks can pin the walker
        float ux = d > 0.01f ? -dx / d : sinf(G.yaw), uz = d > 0.01f ? -dz / d : cosf(G.yaw), p = 0.85f - d, x0 = t->x, z0 = t->z; if (p > 0.06f) p = 0.06f;
        if (!blockedr(t->x + ux * p, t->z, 0.45f)) t->x += ux * p; if (!blockedr(t->x, t->z + uz * p, 0.45f)) t->z += uz * p;
        if (t->x == x0 && t->z == z0) { if (!blocked(G.x - ux * p, G.z) && !body(G.x - ux * p, G.z)) G.x -= ux * p; if (!blocked(G.x, G.z - uz * p) && !body(G.x, G.z - uz * p)) G.z -= uz * p; }
        dx = G.x - t->x; dz = G.z - t->z; d = hypotf(dx, dz); }
    int sees = d < 14 && clear_line(t->x, t->z, G.x, G.z);
    if (t->cd > 0) t->cd--;
    if (t->st == S_STILL) { if ((G.t + i) % 6 == 0 && sees) wake(t, 28); return; }
    if (t->st == S_WAKE) { if (--t->t <= 0) t->st = S_WALK; return; }
    if (t->hit > 0) { if (t->st == S_STRIKE && t->t < 14) { t->st = S_WALK; t->cd = 14; } if (t->st == S_WALK) return; }     // a shot stops it where it stands, and breaks a swing not yet thrown
    if (t->st == S_STRIKE) { t->t++; if (t->t == 14 && d < HUSK_REACH + 0.45f && sees) harm(HUSK_HARM); if (t->t >= 36) { t->st = S_WALK; t->cd = 30; } return; }
    if (d < HUSK_REACH && sees && !t->cd) { t->st = S_STRIKE; t->t = 0; e_snd(6, 240, 120, 180, 240, 128); return; }
    float tx = G.x, tz = G.z;
    if (!sees) { int cx = cell_of(t->x), cz = cell_of(t->z), bestd = flowd[cz][cx]; static const int dd[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }; int nx = cx, nz = cz;
        for (int k = 0; k < 4; k++) { int x = cx + dd[k][0], z = cz + dd[k][1]; if (flowd[z][x] < bestd) { bestd = flowd[z][x]; nx = x; nz = z; } }
        if (nx == cx && nz == cz && flowd[cz][cx] == 255) return;                                                     // no way to him from here
        tx = ((float)nx + 0.5f) * CELL; tz = ((float)nz + 0.5f) * CELL; }
    float ax = tx - t->x, az = tz - t->z, l = hypotf(ax, az);
    if (l > 0.05f && (!sees || d > 1.25f)) { float v = t->tough ? HUSK_SPEED * 1.25f : HUSK_SPEED; ax *= v / l; az *= v / l;
        for (int j = 0; j < nth; j++) { const Thing *o = &th[j]; if (o == t || !o->on || o->fall || o->kind > K_MOULD) continue; float ox = t->x - o->x, oz = t->z - o->z, od = hypotf(ox, oz);      // they do not walk through each other
            if (od < 1.0f && od > 0.01f) { ax += ox / od * 0.02f; az += oz / od * 0.02f; } }
        if (!blockedr(t->x + ax, t->z, 0.45f)) t->x += ax; if (!blockedr(t->x, t->z + az, 0.45f)) t->z += az; t->anim++; }
}
// What the new ones share with the husk: asleep until it sees him, a moment to wake; the way to him when he is out of sight; a step that slides along walls
static int stir(Thing *t, int i, int sees) { if (t->cd > 0) t->cd--;
    if (t->st == S_STILL) { if ((G.t + i) % 6 == 0 && sees) wake(t, 28); return 1; }
    if (t->st == S_WAKE) { if (--t->t <= 0) t->st = S_WALK; return 1; }
    return 0; }
static int way(const Thing *t, float *tx, float *tz) {
    int cx = cell_of(t->x), cz = cell_of(t->z), bestd = flowd[cz][cx], nx = cx, nz = cz; static const int dd[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (int k = 0; k < 4; k++) { int x = cx + dd[k][0], z = cz + dd[k][1]; if (flowd[z][x] < bestd) { bestd = flowd[z][x]; nx = x; nz = z; } }
    if (nx == cx && nz == cz && flowd[cz][cx] == 255) return 0;
    *tx = ((float)nx + 0.5f) * CELL; *tz = ((float)nz + 0.5f) * CELL; return 1; }
static void go(Thing *t, float tx, float tz, float v, float r) {
    float ax = tx - t->x, az = tz - t->z, l = hypotf(ax, az); if (l < 0.05f) return; ax *= v / l; az *= v / l;
    for (int j = 0; j < nth; j++) { const Thing *o = &th[j]; if (o == t || !o->on || o->fall || !FOE(o->kind)) continue; float ox = t->x - o->x, oz = t->z - o->z, od = hypotf(ox, oz), keep = o->kind == K_FOUNDER || t->kind == K_FOUNDER ? 1.5f : 1.0f;
        if (od < keep && od > 0.01f) { ax += ox / od * 0.02f; az += oz / od * 0.02f; } }
    if (!blockedr(t->x + ax, t->z, r)) t->x += ax; if (!blockedr(t->x, t->z + az, r)) t->z += az; t->anim++; }
static void part(Thing *t, float reach, float r) {               // too close to him: it gives way, and where a wall holds it he does (as the husk)
    float dx = G.x - t->x, dz = G.z - t->z, d = hypotf(dx, dz); if (d >= reach) return;
    float ux = d > 0.01f ? -dx / d : sinf(G.yaw), uz = d > 0.01f ? -dz / d : cosf(G.yaw), p = reach - d, x0 = t->x, z0 = t->z; if (p > 0.06f) p = 0.06f;
    if (!blockedr(t->x + ux * p, t->z, r)) t->x += ux * p; if (!blockedr(t->x, t->z + uz * p, r)) t->z += uz * p;
    if (t->x == x0 && t->z == z0) { if (!blocked(G.x - ux * p, G.z) && !body(G.x - ux * p, G.z)) G.x -= ux * p; if (!blocked(G.x, G.z - uz * p) && !body(G.x, G.z - uz * p)) G.z -= uz * p; } }
static void put_down(Thing *t);
static void bell(Thing *t, int i) {
    part(t, 0.85f, 0.4f); float dx = G.x - t->x, dz = G.z - t->z, d = hypotf(dx, dz); int sees = d < 16 && clear_line(t->x, t->z, G.x, G.z);
    if (stir(t, i, sees)) return;
    if (t->hit > 0) { if (t->st == S_STRIKE && t->t < 14) { t->st = S_WALK; t->cd = 50; } if (t->st == S_WALK) return; }      // a shot breaks a ring not yet struck
    if (t->st == S_STRIKE) { t->t++;
        if (t->t == 14 && d > 0.1f) { Thing *b = new_thing(K_BOLT, t->x + dx / d * 0.7f, t->z + dz / d * 0.7f); if (b) { b->vx = dx / d * BOLT_SPEED; b->vz = dz / d * BOLT_SPEED; } e_snd(3, 784, 770, 900, 360, 128); e_snd(3, 1176, 1160, 500, 160, 128); }
        if (t->t >= 44) { t->st = S_WALK; t->cd = BELL_EVERY; } return; }
    if (sees && !t->cd && d < 15) { t->st = S_STRIKE; t->t = 0; return; }
    float tx, tz;
    if (!sees) { if (way(t, &tx, &tz)) go(t, tx, tz, 0.03f, 0.4f); }
    else if (d < BELL_NEAR) go(t, t->x - dx, t->z - dz, 0.024f, 0.4f);      // it keeps its distance
    else if (d > BELL_FAR) go(t, G.x, G.z, 0.03f, 0.4f);
}
static void bolt(Thing *t) {
    t->x += t->vx; t->z += t->vz; t->t++;
    if (hypotf(G.x - t->x, G.z - t->z) < 0.62f && !G.dead && !G.done) { t->on = 0; harm(BOLT_HARM); e_snd(3, 392, 380, 500, 300, 128); return; }
    if (t->t > 260 || solid((int)floorf(t->x / CELL), (int)floorf(t->z / CELL))) { t->on = 0; G.hx = t->x - t->vx * 2; G.hz = t->z - t->vz * 2; G.hy = 1.0f; G.hitT = 10; e_snd(3, 520, 500, 200, 120, 128); }
}
static void burst(Thing *t) {                                    // a cinder goes: it harms him and whatever else stands near
    float d = hypotf(G.x - t->x, G.z - t->z); e_snd(1, 130, 30, 420, 700, 128); e_snd(5, 700, 120, 380, 420, 128);
    if (d < BURST_R && clear_line(t->x, t->z, G.x, G.z)) harm(d < 1.3f ? CINDER_HARM : CINDER_HARM / 2);
    for (int j = 0; j < nth; j++) { Thing *o = &th[j]; if (o == t || !o->on || o->fall || !FOE(o->kind) || hypotf(o->x - t->x, o->z - t->z) > 1.9f) continue;
        o->hit = 8; o->hp -= 2; if (WALKS(o->kind) && o->st == S_STILL) wake(o, 1); if (o->hp <= 0) put_down(o); }
}
static void cinder(Thing *t, int i) {
    float dx = G.x - t->x, dz = G.z - t->z, d = hypotf(dx, dz); int sees = d < 14 && clear_line(t->x, t->z, G.x, G.z);
    if (stir(t, i, sees)) return;
    if (t->st == S_STRIKE) { if (++t->t >= CINDER_FUSE) { t->fall = 1; burst(t); } return; }      // swollen: it bursts where it stands, so a quick step back gets clear
    if (d < 1.4f && sees) { t->st = S_STRIKE; t->t = 0; e_snd(5, 1400, 2600, 420, 220, 128); return; }
    float tx = G.x, tz = G.z;
    if (!sees) { if (!way(t, &tx, &tz)) return; }
    else if (d > 3) { float w = sinf((float)G.t * 0.09f + (float)i * 2.1f) * 1.1f; tx += dz / d * w; tz -= dx / d * w; }      // it comes on weaving
    go(t, tx, tz, CINDER_SPEED, 0.35f);
}
static void founder(Thing *t, int i) {
    part(t, 1.35f, 0.7f); float dx = G.x - t->x, dz = G.z - t->z, d = hypotf(dx, dz); int sees = d < 22 && clear_line(t->x, t->z, G.x, G.z);
    if (t->st == S_STILL && sees) say("THE FOUNDER HOLDS THE KEY", 220);
    if (stir(t, i, sees)) return;
    if (t->st == S_STRIKE) { t->t++; if (t->t == 24) { e_snd(1, 80, 24, 520, 800, 128); if (d < FOUNDER_REACH + 0.5f && sees) harm(FOUNDER_HARM); } if (t->t >= 54) { t->st = S_WALK; t->cd = 36; } return; }
    if (t->st == S_POUR) { t->t++;                                   // the furnace door open: it pours one of its own, and this is where a shot tells
        if (t->t == 44 && d > 0.1f) { float px = t->x + dx / d * 1.5f, pz = t->z + dz / d * 1.5f;
            if (!blockedr(px, pz, 0.45f) && hypotf(px - G.x, pz - G.z) >= 1.6f) { Thing *n = new_thing(K_HUSK, px, pz); if (n) { n->poured = 1; n->st = S_WAKE; n->t = 40; e_snd(6, 120, 60, 500, 420, 128); } } }
        if (t->t >= 100) { t->st = S_WALK; t->poured = FOUNDER_POUR; } return; }
    if (d < FOUNDER_REACH && sees && !t->cd) { t->st = S_STRIKE; t->t = 0; e_snd(6, 200, 90, 300, 300, 128); return; }
    if (t->poured > 0) t->poured--;
    if (!t->poured && sees && d > 3.2f) { int mine = 0; for (int j = 0; j < nth; j++) if (th[j].on && !th[j].fall && th[j].kind == K_HUSK && th[j].poured) mine++;
        if (mine < 3) { t->st = S_POUR; t->t = 0; e_snd(6, 90, 180, 700, 420, 128); if (G.wordT == 0) say("ITS FURNACE IS OPEN", 100); return; } t->poured = 120; }
    float tx = G.x, tz = G.z; if (!sees && !way(t, &tx, &tz)) return;
    if (!sees || d > 1.6f) { go(t, tx, tz, FOUNDER_SPEED, 0.7f); if (t->anim % 28 == 0) e_snd(1, 62, 40, 130, d < 12 ? 320 : 120, 128); }      // its tread
}
static void mould(Thing *t) {
    if (t->cd > 0) t->cd--;
    if (!t->st) { if (hypotf(G.x - t->x, G.z - t->z) < 18 && clear_line(t->x, t->z, G.x, G.z)) { t->st = 1; G.pourT = 100; say("BREAK THE MOULD", 150); } return; }
    if (--G.pourT > 0) return; G.pourT = POUR_EVERY;
    int mine = 0; for (int i = 0; i < nth; i++) if (th[i].on && !th[i].fall && th[i].kind == K_HUSK && th[i].poured) mine++; if (mine >= POUR_MOST) return;
    float a0 = atan2f(G.x - t->x, G.z - t->z), px = 0, pz = 0; int ok = 0;                                   // it pours towards whoever is coming, but never onto him or behind him:
    static const float turn[7] = { 0, 0.9f, -0.9f, 1.6f, -1.6f, 2.4f, -2.4f };                                    // the first clear place round it that is two strides from him, or it waits
    for (int k = 0; k < 7 && !ok; k++) { px = t->x + sinf(a0 + turn[k]) * 1.6f; pz = t->z + cosf(a0 + turn[k]) * 1.6f; ok = !blockedr(px, pz, 0.45f) && hypotf(px - G.x, pz - G.z) >= 2.0f;
        for (int j = 0; j < nth && ok; j++) if (th[j].on && !th[j].fall && th[j].kind == K_HUSK && hypotf(th[j].x - px, th[j].z - pz) < 0.9f) ok = 0; }
    if (!ok) { G.pourT = 30; return; }
    Thing *n = new_thing(K_HUSK, px, pz); if (!n) return; n->poured = 1; n->st = S_WAKE; n->t = 40; t->cd = 50; e_snd(6, 120, 60, 500, 420, 128); e_snd(3, 147, 74, 600, 240, 128);
}

// ---- one sixtieth of a second
static void put_down(Thing *t) {                                 // one of the dead, or a mould, has had enough
    t->fall = 1; e_snd(5, 400, 80, 420, 420, 128);
    if (t->kind == K_MOULD) { G.broke++; R.score += 500; if (!G.odT) G.od = OD_FULL; say(G.moulds > 1 ? "A MOULD IS BROKEN" : "THE MOULD IS BROKEN", 180); e_snd(1, 70, 30, 600, 700, 128); e_note("mould broken at frame %d", G.t); return; }
    G.kills++; R.kills++; R.score += t->kind == K_FOUNDER ? 2000 : t->kind == K_BELL ? 250 : t->kind == K_CINDER ? 150 : t->tough ? 200 : 100;
    if (!G.odT && G.od < OD_FULL && ++G.od == OD_FULL) say("OVERDRIVE READY   BUTTON 3", 150);
    float dx = G.x - t->x, dz = G.z - t->z, l = hypotf(dx, dz);
    if (t->kind == K_CINDER) burst(t);
    else if (t->kind == K_FOUNDER) { float kx = t->x, kz = t->z; if (l > 0.1f && !blocked(t->x + dx / l * 1.3f, t->z + dz / l * 1.3f)) { kx += dx / l * 1.3f; kz += dz / l * 1.3f; }      // it carried the key
        new_thing(K_KEY, kx, kz); say("THE FOUNDER FALLS", 240); seq_hush(16); e_snd(1, 60, 20, 900, 800, 128); e_note("the Founder fell at frame %d, health %d, rivets %d", G.t, G.health, G.shells); }
    else if (l > 0.1f) new_thing(K_FEW, t->x + dx / l * 0.6f, t->z + dz / l * 0.6f);
}
static int body(float x, float z) {                              // would the walker be inside a mould (and not already getting clear of it). Husks do not stop him: they are shouldered aside, see husk()
    for (int i = 0; i < nth; i++) { const Thing *t = &th[i]; if (!t->on || t->fall || t->kind != K_MOULD) continue; float r = 1.1f, d = hypotf(t->x - x, t->z - z);
        if (d < r && d < hypotf(t->x - G.x, t->z - G.z)) return 1; }
    return 0;
}
static void frame(void) {
    if (E.demo && G.t % 600 == 0) e_note("at %d: cell %d,%d health %d rivets %d key %d kills %d awake %d level %d shots %d hits %d struck %d", G.t, cell_of(G.x), cell_of(G.z), G.health, G.shells, G.key, G.kills, G.awake, SQ.level, G.shots, G.hits, G.harmed);
    if (map[cell_of(G.z)][cell_of(G.x)] == C_WALL && G.t % 60 == 0) e_note("IN A WALL at %.2f %.2f", G.x, G.z);
    if (G.t % 30 == 0 && !G.dead && !G.done) { int free = 0; for (int k = 0; k < 8; k++) { float x = G.x + sinf((float)k * 0.7854f) * 0.1f, z = G.z + cosf((float)k * 0.7854f) * 0.1f; if (!blocked(x, z) && !body(x, z)) free++; }
        if (!free) e_note("PINNED at %.2f %.2f", G.x, G.z); }
    seq_frame();
    G.t++; if (G.cool > 0) G.cool--; if (G.kick > 0) G.kick--; if (G.flash > 0) G.flash--; if (G.hitT > 0) G.hitT--; if (G.wordT > 0) G.wordT--; if (G.hintT > 0) G.hintT--; if (G.hurt > 0) G.hurt--;
    if (R.title) { G.yaw += 0.004f; if (G.yaw > 3.14159f) G.yaw -= 6.28318f; SQ.want = 0;      // the title: the first floor turning, the band prowling, until a button
        if ((E.hit[0] | E.hit[1]) & (P_ANY | P_START)) { new_run(); e_snd(4, 440, 880, 200, 380, 128); } return; }
    if (G.done) { if (e_table_busy()) return; G.done++;                                            // the clock waits while letters are chosen for the table
        if (R.won) { if (G.done > 720 || (G.done > 150 && (E.hit[0] & P_ANY))) to_title(); }
        else if (G.done > (E.demo ? 150 : 480) || (G.done > 90 && (E.hit[0] & P_ANY))) { R.floor++; start_floor(e_clamp(G.health + 30, 0, 100), G.shells < 20 ? 20 : G.shells, G.odT ? 0 : G.od); }      // the lift: a breath on the way down
        return; }
    if (G.dead) { if (e_table_busy()) return; if (++G.dead > 420 || (G.dead > 120 && (E.hit[0] & P_ANY))) to_title(); return; }
    u16 pad = E.demo ? pilot() : E.pad[0], press = (u16)(pad & ~G.padwas); G.padwas = pad;
    int lr = ((pad & P_RIGHT) != 0) - ((pad & P_LEFT) != 0), fb = ((pad & P_UP) != 0) - ((pad & P_DOWN) != 0);
    float fx = sinf(G.yaw), fz = cosf(G.yaw), mx = 0, mz = 0;
    if (pad & P_B2) { mx += fz * 0.085f * (float)lr; mz += -fx * 0.085f * (float)lr; G.held = 0; }                 // held, the stick steps sideways
    else if (lr) { float v = 0.02f + (float)G.held++ * 0.003f; if (v > 0.05f) v = 0.05f; G.yaw += v * (float)lr; } else G.held = 0;      // a turn starts slow, for aiming, and quickens
    mx += fx * 0.1f * (float)fb; mz += fz * 0.1f * (float)fb; if (fb < 0) { mx *= 0.7f; mz *= 0.7f; }
    if (mx != 0 || mz != 0) { G.moved = 1; if (!blocked(G.x + mx, G.z) && !body(G.x + mx, G.z)) G.x += mx; if (!blocked(G.x, G.z + mz) && !body(G.x, G.z + mz)) G.z += mz; G.walk += 0.19f; }      // each way on its own, so a wall is slid along
    G.bob += ((mx != 0 || mz != 0 ? sinf(G.walk) : 0) - G.bob) * 0.3f;
    if (G.yaw > 3.14159f) G.yaw -= 6.28318f; if (G.yaw < -3.14159f) G.yaw += 6.28318f;

    for (int i = 0; i < ndoor; i++) { Door *d = &door[i]; float cxw = ((float)d->x + 0.5f) * CELL, czw = ((float)d->z + 0.5f) * CELL, dist = hypotf(cxw - G.x, czw - G.z); int near = 0;      // doors open to whoever comes near, a locked one only to the key
        if (dist < 2.6f) { if (d->locked && !G.key) { if (G.wordT == 0) say("LOCKED   FIND THE KEY", 90); } else { near = 1; if (d->locked) d->locked = 0; } }
        if (!d->locked) for (int j = 0; j < nth && !near; j++) { const Thing *t = &th[j]; if (t->on && !t->fall && WALKS(t->kind) && t->st >= S_WALK && hypotf(cxw - t->x, czw - t->z) < 2.4f) near = 2; }
        if (near) { if (d->open == 0 && d->timer == 0) e_snd(6, 180, 90, 320, near == 1 ? 380 : 200, 128); d->timer = 150; }
        if (d->timer > 0) { d->timer--; if (d->open < 1) d->open += 0.04f; if (d->open > 1) d->open = 1; }
        else if (d->open > 0 && dist > 2.2f) { d->open -= 0.04f; if (d->open < 0) d->open = 0; } }
    if (G.t % 10 == 1) flow();
    G.awake = 0; G.pour_on = 0; G.moulds = 0;
    for (int i = 0; i < nth; i++) { Thing *t = &th[i]; if (!t->on) continue; if (t->hit > 0) t->hit--;
        if (t->fall) { if (t->fall < 60) t->fall++; continue; }                                                       // what falls stays where it fell
        if (t->kind == K_HUSK) { husk(t, i); if (t->st >= S_WAKE) G.awake++; continue; }
        if (t->kind == K_MOULD) { mould(t); G.pour_on |= t->st; G.moulds++; continue; }
        if (t->kind == K_BELL) { bell(t, i); if (t->st >= S_WAKE) G.awake++; continue; }
        if (t->kind == K_CINDER) { cinder(t, i); if (t->st >= S_WAKE && !t->fall) G.awake++; continue; }
        if (t->kind == K_FOUNDER) { founder(t, i); if (t->st >= S_WAKE) G.awake += 2; continue; }      // the Founder counts for two with the band
        if (t->kind == K_BOLT) { bolt(t); continue; }
        if (hypotf(t->x - G.x, t->z - G.z) > 1.0f) continue;
        if (t->kind == K_KEY) { G.key = 1; say("THE KEY", 150); e_snd(3, 880, 1320, 500, 420, 128); e_note("key taken at frame %d", G.t); }
        else if (t->kind == K_FOOD) { if (G.health >= 100) continue; G.health = e_clamp(G.health + 25, 0, 100); say("FOOD", 80); e_snd(4, 520, 780, 200, 380, 128); }
        else { G.shells += t->kind == K_FEW ? 4 : 15; say("RIVETS", 80); e_snd(2, 300, 300, 80, 420, 128); }
        t->on = 0; }
    // the band follows the fight: one more part for each of the dead awake; the last one down stops it for a moment
    { int n = G.awake + (G.pour_on && G.awake ? 1 : 0); SQ.want = n > 4 ? 4 : n; if (SQ.want > G.top) G.top = SQ.want; }      // the mould at work counts as one more
    if (G.was_awake && !G.awake && !G.odT) seq_hush(8);
    G.was_awake = G.awake;
    if (G.odT > 0 && --G.odT == 0) say("OVERDRIVE SPENT", 70);
    if ((press & P_B3) && G.od >= OD_FULL && !G.odT) { G.od = 0; G.odT = OD_TIME; seq_solo(OD_TIME * BPM / 900); say("OVERDRIVE", 90); e_snd(7, 300, 1800, 500, 420, 128); }
    else if ((press & P_B3) && !G.odT) { char w[48]; int n = OD_FULL - G.od; snprintf(w, sizeof w, n == 1 ? "OVERDRIVE NEEDS 1 MORE HUSK" : "OVERDRIVE NEEDS %d MORE HUSKS", n); say(w, 80); e_snd(2, 200, 160, 70, 320, 128); }      // a button that does nothing until it is earned says so when pressed

    // the weapon: a press fires at once; held, it fires on the band's eighth notes. The nearest of the dead on the line, or the wall behind.
    int beat = (SQ.mode == SQ_PLAY && th_mf.gain) ? (SQ.hit & (G.odT ? F_STEP : F_EIGHTH)) != 0 : (G.t & (G.odT ? 7 : 15)) == 0;      // in overdrive it fires on every sixteenth
    int dry = G.shells <= 0 && !G.odT;                                                                                       // no rivets: the driver's ram still strikes, at arm's length and half as often
    if (!G.cool && ((press & P_B1) || ((pad & P_B1) && beat))) {
        G.kick = 7; G.shots++;
        if (getenv("TH_SHOTS")) e_note("shot at %d level %d awake %d od %d", G.t, SQ.level, G.awake, G.odT);
        if (dry) { G.cool = 27; e_snd(1, 110, 50, 120, 480, 128); } else { G.cool = G.odT ? 6 : 13; G.flash = 3; if (!G.odT) G.shells--; e_snd(1, 150, 45, 140, 560, 128); e_snd(5, 900, 300, 120, 260, 128); }
        float wall = ahead(G.yaw, &G.hx, &G.hz); Thing *hit = 0; float best = dry && wall > 2.3f ? 2.3f : wall;
        for (int i = 0; i < nth; i++) { Thing *t = &th[i]; if (!t->on || t->fall || !FOE(t->kind)) continue; float dx = t->x - G.x, dz = t->z - G.z, vx = dx * fz - dz * fx, vz = dx * fx + dz * fz;
            if (vz > 0.1f && vz < best && fabsf(vx) < (t->kind == K_MOULD ? 0.6f : t->kind == K_FOUNDER ? 0.8f : t->kind == K_CINDER ? 0.48f : t->kind == K_BELL ? 0.36f : 0.42f)) { best = vz; hit = t; } }
        if (hit) { int open = hit->kind == K_FOUNDER && hit->st == S_POUR && hit->t > 16;      // the Founder's plate turns most of a shot; its open furnace does not
            G.hits++; hit->hit = 8; hit->hp -= hit->kind == K_FOUNDER ? (open ? 4 : 1) : G.odT ? 2 : 1;      // and overdrive strikes it no harder, only faster
            if (WALKS(hit->kind) && hit->st == S_STILL) wake(hit, 1);
            if (hit->hp > 0) e_snd(2, open ? 1100 : 700, open ? 700 : 500, open ? 90 : 50, 360, 128);
            else put_down(hit); }
        else if (!dry) { G.hitT = 10; G.hy = 0.75f + 0.5f * e_frand(); }
        if (!hit && E.demo && G.aim && getenv("TH_MISS")) { const Thing *q = G.aim; float dx = q->x - G.x, dz = q->z - G.z; e_note("miss: kind %d dist %.2f vx %.2f wall %.2f me %.2f,%.2f yaw %.3f it %.2f,%.2f wallcell %d,%d map %d open %.2f clear %d", q->kind, hypotf(dx, dz), dx * fz - dz * fx, wall, G.x / CELL, G.z / CELL, G.yaw, q->x / CELL, q->z / CELL, cell_of(G.hx + fx * 0.15f), cell_of(G.hz + fz * 0.15f), map[cell_of(G.hz + fz * 0.15f)][cell_of(G.hx + fx * 0.15f)], door[door_at[cell_of(G.hz + fz * 0.15f)][cell_of(G.hx + fx * 0.15f)]].open, clear_line(G.x, G.z, q->x, q->z)); }
    }
    if (cell_of(G.x) == LIFT_X && cell_of(G.z) == LIFT_Z) { G.done = 1; G.endT = G.t; seq_mode(SQ_DOWN); e_snd(3, 440, 220, 900, 420, 128);
        int quick = 1500 - G.t / 6; G.bonus = 1000 * (R.floor + 1) + (quick > 0 ? quick : 0); R.score += G.bonus; R.won = R.floor == NFLOOR - 1;      // for the floor, and for being quick about it
        e_note("lift reached at frame %d, floor %d, rivets %d, health %d, kills %d, moulds broken %d left %d, shots %d hits %d struck %d, band reached %d, score %d", G.t, R.floor + 1, G.shells, G.health, G.kills, G.broke, G.moulds, G.shots, G.hits, G.harmed, G.top, R.score);
        if (R.won) e_table_take(R.score, 0); }
}

// ---- the picture
static void quad(float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2, float x3, float y3, float z3, u32 rgb) {
    float w[4][3] = { { x0, y0, z0 }, { x1, y1, z1 }, { x2, y2, z2 }, { x3, y3, z3 } }, v[4][3];
    for (int k = 0; k < 4; k++) { float dx = w[k][0] - G.x, dz = w[k][2] - G.z; v[k][0] = dx * cy - dz * sy; v[k][1] = w[k][1]; v[k][2] = dx * sy + dz * cy; }
    e_face3((const float (*)[3])v, 4, rgb);
}
static float lit(int x, int z, float dist) {                     // how bright a cell is: the lamp you carry, a torch near it, the weapon's flash
    float s = 1.05f - dist / ((float)FAR * CELL * 0.8f), l = light[z][x] * 0.95f; if (l > s) s = l; return e_clampf(s + (G.flash ? 0.3f : 0), 0.07f, 1.15f);
}
static u32 tone(int x, int z) { static const u32 T[4] = { 0x6c7a8c, 0x8a7a66, 0x74806e, 0x80708a }; return mixc(T[hue[z][x] & 3], 0xffa860, light[z][x] * 0.3f); }
static void cell(int x, int z) {
    float x0 = (float)x * CELL, z0 = (float)z * CELL, x1 = x0 + CELL, z1 = z0 + CELL, s = lit(x, z, hypotf(x0 + 1 - G.x, z0 + 1 - G.z)); u32 t = tone(x, z);
    quad(x0, 0, z0, x1, 0, z0, x1, 0, z1, x0, 0, z1, shade(t, s * (((x + z) & 1) ? 0.44f : 0.37f)));
    quad(x0, TALL, z0, x1, TALL, z0, x1, TALL, z1, x0, TALL, z1, shade(t, s * 0.25f));
    if (map[z][x + 1] == C_WALL && G.x < x1) quad(x1, 0, z0, x1, 0, z1, x1, TALL, z1, x1, TALL, z0, shade(t, s * 0.78f));
    if (map[z][x - 1] == C_WALL && G.x > x0) quad(x0, 0, z0, x0, 0, z1, x0, TALL, z1, x0, TALL, z0, shade(t, s * 0.66f));
    if (map[z + 1][x] == C_WALL && G.z < z1) quad(x0, 0, z1, x1, 0, z1, x1, TALL, z1, x0, TALL, z1, shade(t, s));
    if (map[z - 1][x] == C_WALL && G.z > z0) quad(x0, 0, z0, x1, 0, z0, x1, TALL, z0, x0, TALL, z0, shade(t, s * 0.9f));
    if (map[z][x] >= C_DOOR) { const Door *d = &door[door_at[z][x]]; float o = d->open * CELL * 0.96f; u32 c = shade(d->locked ? 0xb04838 : 0xb08848, s * 0.95f), c2 = shade(d->locked ? 0xb04838 : 0xb08848, s * 0.6f);      // a slab across the middle that slides into the wall
        if (d->along_x) { float zm = z0 + CELL / 2; quad(x0 + o, 0, zm, x1 + o, 0, zm, x1 + o, TALL, zm, x0 + o, TALL, zm, c); quad(x0 + o, 0.9f, zm - 0.02f, x1 + o, 0.9f, zm - 0.02f, x1 + o, 1.1f, zm - 0.02f, x0 + o, 1.1f, zm - 0.02f, c2); quad(x0 + o, 0.9f, zm + 0.02f, x1 + o, 0.9f, zm + 0.02f, x1 + o, 1.1f, zm + 0.02f, x0 + o, 1.1f, zm + 0.02f, c2); }
        else { float xm = x0 + CELL / 2; quad(xm, 0, z0 + o, xm, 0, z1 + o, xm, TALL, z1 + o, xm, TALL, z0 + o, c); quad(xm - 0.02f, 0.9f, z0 + o, xm - 0.02f, 0.9f, z1 + o, xm - 0.02f, 1.1f, z1 + o, xm - 0.02f, 1.1f, z0 + o, c2); quad(xm + 0.02f, 0.9f, z0 + o, xm + 0.02f, 0.9f, z1 + o, xm + 0.02f, 1.1f, z1 + o, xm + 0.02f, 1.1f, z0 + o, c2); } }
    if (x == LIFT_X && z == LIFT_Z) quad(x0 + 0.3f, 0.02f, z0 + 0.3f, x1 - 0.3f, 0.02f, z0 + 0.3f, x1 - 0.3f, 0.02f, z1 - 0.3f, x0 + 0.3f, 0.02f, z1 - 0.3f, shade(0xffb45e, 0.5f + 0.3f * sinf((float)G.t * 0.1f)));     // the lift's plate
}
static void pic3(int sheet, const float *r, float vx, float y, float vz, float tall, u32 tint) {      // a cut cell standing in the world, `tall` units high for the whole cell
    e_pic3(sheet, r[0], r[1], r[2], r[3], vx, y, vz, tall * (r[2] - r[0]) / (r[3] - r[1]), tall, tint, 1);
}
static void draw(void) {
    sy = sinf(G.yaw); cy = cosf(G.yaw); e_cam(0, 1.0f + 0.035f * G.bob, 0, FOCAL, SH / 2);
    look();
    static u16 order[MAXVIS]; static u8 key[MAXVIS]; int cnt[64] = { 0 }, at[64], cx = (int)(G.x / CELL), cz = (int)(G.z / CELL);      // nearest first, so the chip can refuse what is hidden
    for (int i = 0; i < nvis; i++) { int d = abs(vis[i].x - cx) + abs(vis[i].z - cz); if (d > 63) d = 63; key[i] = (u8)d; cnt[d]++; }
    at[0] = 0; for (int d = 1; d < 64; d++) at[d] = at[d - 1] + cnt[d - 1];
    for (int i = 0; i < nvis; i++) order[at[key[i]]++] = (u16)i;
    for (int i = 0; i < nvis; i++) cell(vis[order[i]].x, vis[order[i]].z);
    for (int i = 0; i < nth; i++) { const Thing *t = &th[i]; if (!t->on) continue; int tx = (int)(t->x / CELL), tz = (int)(t->z / CELL); if (seen[tz][tx] != stamp) continue;
        float dx = t->x - G.x, dz = t->z - G.z, vx = dx * cy - dz * sy, vz = dx * sy + dz * cy; if (vz < 0.4f) continue;
        float s = lit(tx, tz, vz); u32 tint = t->hit ? 0xffffff : shade(t->tough && !t->fall ? 0xffa878 : 0xffffff, s);      // a tempered husk still holds the mould's heat
        if (t->kind == K_HUSK) { static const float F[12][4] = { { A_HUSK_0 }, { A_HUSK_1 }, { A_HUSK_2 }, { A_HUSK_3 }, { A_HUSK_4 }, { A_HUSK_5 }, { A_HUSK_6 }, { A_HUSK_7 }, { A_HUSK_8 }, { A_HUSK_9 }, { A_HUSK_10 }, { A_HUSK_11 } };
            int f = t->fall ? (t->fall < 10 ? 8 : t->fall < 20 ? 9 : t->fall < 46 ? 10 : 11) : t->hit ? 7 : t->st == S_STRIKE ? (t->t < 14 ? 4 : t->t < 24 ? 5 : 6) : t->st == S_WALK ? (t->anim / 9) & 3 : 1;
            pic3(sh_husk, F[f], vx, 0, vz, HUSK_TALL, tint); }
        else if (t->kind == K_MOULD) { static const float F[3][4] = { { A_MOULD_0 }, { A_MOULD_1 }, { A_MOULD_2 } }; pic3(sh_thing, F[t->fall ? 2 : t->hit || t->cd ? 1 : 0], vx, 0, vz, MOULD_TALL, tint); }
        else if (t->kind == K_BELL) { static const float F[12][4] = { { A_BELL_0 }, { A_BELL_1 }, { A_BELL_2 }, { A_BELL_3 }, { A_BELL_4 }, { A_BELL_5 }, { A_BELL_6 }, { A_BELL_7 }, { A_BELL_8 }, { A_BELL_9 }, { A_BELL_10 }, { A_BELL_11 } };
            int f = t->fall ? (t->fall < 10 ? 8 : t->fall < 22 ? 9 : t->fall < 46 ? 10 : 11) : t->hit ? 7 : t->st == S_STRIKE ? (t->t < 14 ? 4 : t->t < 28 ? 5 : 6) : t->st == S_WALK ? (t->anim / 12) & 3 : 1;
            pic3(sh_bell, F[f], vx, 0, vz, BELL_TALL, tint);
            if (!t->fall && t->st == S_STRIKE && t->t >= 14 && t->t < 30) e_halo3(vx, BELL_TALL * 0.8f, vz - 0.05f, 1.6f, 0xffa040, 1.0f - (float)(t->t - 14) / 16); }      // the bell, struck
        else if (t->kind == K_CINDER) { static const float F[7][4] = { { A_CINDER_0 }, { A_CINDER_1 }, { A_CINDER_2 }, { A_CINDER_3 }, { A_CINDER_4 }, { A_BURST }, { A_ASH } };
            if (t->fall && t->fall < 14) { float k = (float)t->fall / 14; pic3(sh_small, F[5], vx, -0.25f, vz - 0.05f, 1.3f + 0.9f * k, 0xffffff); e_halo3(vx, 0.6f, vz - 0.1f, 3.4f, 0xff9040, 1 - k); }
            else if (t->fall) pic3(sh_small, F[6], vx, 0, vz, 0.4f, tint);
            else if (t->st == S_STRIKE) { float k = (float)t->t / CINDER_FUSE; pic3(sh_small, F[4], vx, 0, vz, 0.9f * (1 + 0.2f * k), (t->t & 4) ? 0xffffff : 0xffc890); e_halo3(vx, 0.45f, vz - 0.05f, 1.2f + k, 0xff8030, 0.5f + 0.5f * k); }
            else pic3(sh_small, F[t->st == S_WALK ? (t->anim / 5) & 3 : 1], vx, 0, vz, CINDER_TALL, t->hit ? 0xffffff : mixc(tint, 0xffffff, 0.35f)); }      // its own heat shows it in the dark
        else if (t->kind == K_FOUNDER) { static const float F[8][4] = { { A_FOUNDER_0 }, { A_FOUNDER_1 }, { A_FOUNDER_2 }, { A_FOUNDER_3 }, { A_FOUNDER_4 }, { A_FOUNDER_5 }, { A_FOUNDER_6 }, { A_FOUNDER_7 } };
            int f = t->fall ? (t->fall < 34 ? 6 : 7) : t->st == S_STRIKE ? (t->t < 24 ? 2 : t->t < 40 ? 3 : 0) : t->st == S_POUR ? (t->t > 16 && t->t < 90 ? 4 : 0) : t->hit > 3 ? 5 : t->st == S_WALK ? (t->anim / 14) & 1 : 0;
            pic3(sh_founder, F[f], vx, 0, vz, FOUNDER_TALL, tint);
            if (f == 4) e_halo3(vx - 0.12f, FOUNDER_TALL * 0.56f, vz - 0.05f, 1.5f, 0xffb040, 0.7f + 0.2f * sinf((float)G.t * 0.3f)); }      // the furnace, open
        else if (t->kind == K_BOLT) { static const float B[4] = { A_BOLT }; float sz = 0.72f + 0.06f * sinf((float)t->t * 0.5f); pic3(sh_small, B, vx, 1.0f - sz / 2, vz, sz, 0xffffff); e_halo3(vx, 1.0f, vz, 1.5f, 0xffa040, 0.75f); }
        else { static const float F[4][4] = { { A_KEY }, { A_FOOD }, { A_RIVETS }, { A_RIVETS } }; int k = t->kind - K_KEY; float up = t->kind == K_KEY ? 0.35f + 0.08f * sinf((float)G.t * 0.08f) : 0;
            pic3(sh_thing, F[k], vx, up, vz, t->kind == K_FEW ? BIT_TALL * 0.65f : BIT_TALL, t->kind == K_KEY ? 0xffffff : tint); } }
    // Torches: a soft light and a hot point, both placed in the world so that walls, door posts and the dead hide them
    // (laid flat on the screen they showed through
    // whatever stood in front, and came and went with the cell they hang in). Drawn when their cell or one beside it is seen.
    for (int i = 0; i < ntorch; i++) { const Torch *t = &torch[i];
        if (seen[t->cz][t->cx] != stamp && seen[t->cz][t->cx + 1] != stamp && seen[t->cz][t->cx - 1] != stamp && seen[t->cz + 1][t->cx] != stamp && seen[t->cz - 1][t->cx] != stamp) continue;
        float dx = t->x - G.x, dz = t->z - G.z, vx = dx * cy - dz * sy, vz = dx * sy + dz * cy; if (vz < 0.4f) continue;
        static const float F[2][4] = { { A_TORCH_0 }, { A_TORCH_1 } }; pic3(sh_thing, F[((G.t >> 3) + i) & 1], vx, 1.45f - TORCH_TALL * 0.62f, vz, TORCH_TALL, 0xffffff);
        float fl = 0.88f + 0.12f * sinf((float)G.t * 0.13f + (float)i * 1.7f);
        if (old_glow) { EP p; if (e_proj(vx, 1.45f, vz, &p)) { float k = FOCAL / vz; e_glow(p.x, p.y, e_clampf(1.5f * k, 6, 200), 0xff8a38, fl * 0.9f); e_spark(p.x, p.y, e_clampf(0.26f * k, 3, 60), 0xffd890, 1); } }
        else { e_halo3(vx, 1.45f, vz, 2.3f, 0xff8a38, fl * 0.8f); e_halo3(vx, 1.45f, vz, 0.42f, 0xffd890, 1); } }
    if (G.hitT > 0) { float dx = G.hx - G.x, dz = G.hz - G.z, vx = dx * cy - dz * sy, vz = dx * sy + dz * cy, a = (float)G.hitT / 10;      // where a shot struck the wall
        if (vz > 0.4f) { e_halo3(vx, G.hy, vz, 0.9f, 0xff9040, a); e_halo3(vx, G.hy, vz, 0.3f, 0xffe0a0, a); } }
    if (R.title) {                                                // the title: the name, the five best, how to play
        e_text_mid(2, SW / 2, 70, 0xffb45e, 1, 1, "THRASHOLD");
        e_text_mid(0, SW / 2, 196, 0xe9e4d6, 0.8f, 0, "FIVE FLOORS DOWN   FIND THE KEY ON EACH   BREAK THE MOULDS   TAKE THE LIFT");
        e_table_draw(1, SW / 2, 250, 0xe9e4d6, 0.9f);
        if ((G.t / 40) % 2) e_text_mid(1, SW / 2, 600, 0xe9e4d6, 0.9f, 0, "PRESS A BUTTON");
        e_text_mid(0, SW / 2, 660, 0xe9e4d6, 0.7f, 0, "STICK WALKS AND TURNS   1 FIRES   HOLD 2 TO SIDESTEP   3 OVERDRIVE");
        return; }
    // the weapon in the hands and its flash
    static const float GF[6][4] = { { A_GUN_0 }, { A_GUN_1 }, { A_GUN_2 }, { A_GUN_3 }, { A_GUN_4 }, { A_GUN_5 } }; const float *g = GF[(G.kick >= 4 ? 1 : G.kick >= 1 ? 2 : 0) + (G.odT ? 3 : 0)];     // it runs hot in overdrive
    float gx = SW / 2 - GUN_SIZE / 2 + 10.0f * sinf(G.walk * 0.5f) * (G.bob != 0), gy = SH - GUN_SIZE + GUN_DROP + 9.0f * fabsf(G.bob) + (float)G.kick * 2.0f;
    if (G.flash) { glow(SW / 2, gy + GUN_MUZZLE, 200, 0xffb060, 1); e_spark(SW / 2, gy + GUN_MUZZLE, 100, 0xfff0c0, 1); }
    e_pic(sh_gun, g[0], g[1], g[2], g[3], gx, gy, GUN_SIZE, GUN_SIZE, G.flash ? 0xffffff : shade(0xffffff, 0.86f), 1);
    if (getenv("TH_WHERE") && G.t % 20 == 0) { float nd = 99; for (int i = 0; i < nth; i++) if (th[i].on && !th[i].fall && th[i].kind == K_HUSK) { float d = hypotf(th[i].x - G.x, th[i].z - G.z); if (d < nd) nd = d; }
        e_note("where %d: at %.2f,%.2f yaw %.2f health %d nearest husk %.2f", G.t, G.x, G.z, G.yaw, G.health, nd); }
    if (!G.dead) { e_line(SW / 2 - 9, SH / 2, SW / 2 - 3, SH / 2, 2, 0xe9e4d6, 0.7f, 0); e_line(SW / 2 + 3, SH / 2, SW / 2 + 9, SH / 2, 2, 0xe9e4d6, 0.7f, 0); }      // a small mark where the weapon points
    if (G.hurt) { float a = (float)G.hurt / 16; for (int k = 0; k < 4; k++) { glow(40, 120 + (float)k * 180, 200, 0xff2030, a); glow(SW - 40, 120 + (float)k * 180, 200, 0xff2030, a); } }       // struck: red at the edges
    if (G.odT) { float a = 0.35f + ((SQ.hit & F_BEAT) ? 0.4f : 0); for (int k = 0; k < 5; k++) { glow(100 + (float)k * 206, 20, 200, 0xa060ff, a); } }                             // overdrive: violet overhead, on the beat
    char b[64]; snprintf(b, sizeof b, "HEALTH %d", G.health); e_text(1, 24, SH - 50, 0xff5d6c, 1, 0, b);
    snprintf(b, sizeof b, "RIVETS %d", G.shells); e_text(1, SW - 24.0f - (float)e_text_w(1, b), SH - 50, 0xffb45e, 1, 0, b);
    if (G.key) { static const float K[4] = { A_KEY }; e_pic(sh_thing, K[0], K[1], K[2], K[3], SW / 2 - 27, 6, 54, 72, 0xffffff, 1); }
    // the overdrive bar, above the health: it fills with each of the dead put down, and runs down while it is spent
    { float f = G.odT ? (float)G.odT / OD_TIME : (float)G.od / OD_FULL, x0 = 26, x1 = 226, y = SH - 68; int full = !G.odT && G.od >= OD_FULL;
        e_line(x0, y, x1, y, 8, 0x403060, 0.8f, 0); if (f > 0) e_line(x0, y, x0 + (x1 - x0) * f, y, 8, 0xa060ff, full && (G.t & 16) ? 0.6f : 1, full || G.odT ? 1 : 0);
        e_text(0, 26, SH - 100, 0xc8a0ff, full ? ((G.t & 16) ? 0.5f : 1) : G.odT ? 1 : 0.45f, 0, full ? "OVERDRIVE READY   BUTTON 3" : "OVERDRIVE"); }
    // the band: five bars, lit up to how hard it is playing
    for (int k = 0; k < 5; k++) { float x = SW - 100 + (float)k * 16, h = 10 + (float)k * 6, on = SQ.mode == SQ_PLAY && !SQ.rest && k <= SQ.level; float kick = on && k == SQ.level && (SQ.hit & F_GTR) ? 5 : 0;
        e_line(x, 52, x, 52 - h - kick, 9, on ? (SQ.solo > 0 ? 0xa060ff : 0xffb45e) : 0x3a3020, on ? 1 : 0.8f, 0); }
    snprintf(b, sizeof b, "FLOOR %d   %s", R.floor + 1, FLOOR_NAME[R.floor]); e_text(0, 24, 16, 0x80ffc0, 0.6f, 0, b);
    snprintf(b, sizeof b, "SCORE %d", R.score); e_text(0, 24, 42, 0xe9e4d6, 0.7f, 0, b);
    if (e_table_busy()) return;                                   // the engine is asking for letters: nothing of ours under them
    if (G.hintT > 0 && !G.done && !G.dead) e_text_mid(0, SW / 2, 214, 0xe9e4d6, e_clampf((float)G.hintT / 40, 0, 0.9f), 0, "STICK WALKS AND TURNS   1 FIRES   HOLD 2 TO SIDESTEP   3 OVERDRIVE");
    if (G.done) { e_text_mid(2, SW / 2, 130, 0xffb45e, 1, 1, R.won ? "THE KEEP IS QUIET" : "FLOOR CLEARED");
        snprintf(b, sizeof b, "THE DEAD PUT DOWN  %d", R.won ? R.kills : G.kills); e_text_mid(1, SW / 2, 270, 0xe9e4d6, 0.9f, 0, b);
        if (G.moulds) snprintf(b, sizeof b, G.moulds == 1 ? "ONE MOULD STILL POURS" : "%d MOULDS STILL POUR", G.moulds); else snprintf(b, sizeof b, G.broke == 1 ? "THE MOULD IS BROKEN" : "EVERY MOULD IS BROKEN");
        e_text_mid(1, SW / 2, 318, G.moulds ? 0x8a8478 : 0xffb45e, 0.9f, 0, b);
        snprintf(b, sizeof b, "TIME  %d:%02d     FOR THE FLOOR  %d", G.endT / 3600, G.endT / 60 % 60, G.bonus); e_text_mid(1, SW / 2, 366, 0xe9e4d6, 0.9f, 0, b);
        snprintf(b, sizeof b, "SCORE  %d", R.score); e_text_mid(1, SW / 2, 414, 0xffb45e, 1, 0, b);
        if (!R.won && G.done > 90 && (G.t / 30) % 2) e_text_mid(0, SW / 2, 470, 0xe9e4d6, 0.8f, 0, "THE LIFT GOES DOWN   BUTTON 1 TO GO NOW"); }
    else if (G.dead) { e_text_mid(2, SW / 2, 180, 0xff5d6c, 1, 1, "YOU FELL"); snprintf(b, sizeof b, "ON FLOOR %d     THE DEAD PUT DOWN  %d", R.floor + 1, R.kills); e_text_mid(1, SW / 2, 310, 0xe9e4d6, 0.9f, 0, b);
        snprintf(b, sizeof b, "SCORE  %d", R.score); e_text_mid(1, SW / 2, 358, 0xffb45e, 1, 0, b); }
    else if (G.wordT > 0) e_text_mid(e_text_w(2, G.word) > SW - 60 ? 1 : 2, SW / 2, 90, 0xe9e4d6, e_clampf((float)G.wordT / 40, 0, 1), 1, G.word);
}
const EngGame eng_game = { .name = "Thrashold", .ext = "thrash", .init = init, .frame = frame, .draw = draw, .depth = 1 };
