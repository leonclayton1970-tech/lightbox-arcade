// The engine: what a game sees. A game is one file that defines `const EngGame eng_game`.
// The engine is a libretro core that asks RetroArch for OpenGL ES 2.0 (hardware rendering,
// https://docs.libretro.com/development/cores/opengl-cores/) and draws every frame on the cabinet's graphics chip
// (Mali-400 under Mesa's Lima driver, https://docs.mesa3d.org/drivers/lima.html). The processor only makes lists:
// soft lights, sharp sparks, lines and words. The chip draws them, blurs the soft ones into a glow and puts the
// picture on the screen at the full 1024 x 768.
// What the chip can carry at 60 frames a second was measured on the cabinet on 25 Dec 2026
// (docs/CHIP.md): about 8,000 lights with the glow, and four full-screen layers' worth of fill.
#ifndef ENG_H
#define ENG_H
#include <stdint.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int16_t s16; typedef int32_t s32;

#define SW 1024
#define SH 768

// The cabinet's panel, one stick and six buttons a player (the same bits as the Lightbox kit).
enum { P_UP = 1, P_DOWN = 2, P_LEFT = 4, P_RIGHT = 8, P_B1 = 16, P_B2 = 32, P_B3 = 64, P_B4 = 128, P_B5 = 256, P_B6 = 512, P_START = 1024, P_COIN = 2048 };
#define P_ANY (P_B1 | P_B2 | P_B3 | P_B4 | P_B5 | P_B6)

typedef struct {
    unsigned tick;             // frames since the game was loaded
    u16 pad[2], was[2], hit[2];// held now, held last frame, newly pressed this frame
    int demo;                  // E_DEMO=1: the sticks are ignored
    int music;                 // 0 silences the tune
    int show_ms;               // the coin button shows the frame time
    float glow_near, glow_wide;// how strongly the soft light as drawn, and its blur, are laid on the screen
    u32 back;                  // the colour of nothing, 0xRRGGBB
    float trail;               // 0 none; otherwise how much of the last frame's soft light is kept (0.86 is a short afterglow)
    int solid;                 // faces (e_tri): 0 they only hide what is behind them, 1 they are drawn in their colour
    int bare_glow;             // 1: faces are left out of the soft light, so a hidden line's glow still shows faintly (cheaper)
    int no_glow;               // 1: no soft light at all (its four passes are skipped): a game of faces and pictures alone
    int pic_cut;               // pictures in the world: 1 their see-through parts are cut away (hard edge, they hide what is behind), 0 they are laid over, far ones first (soft edge)
    int faces_last;            // 1: flat faces go down after the solid pictured ones. For a game whose flat faces are mostly far off (a sky): the chip then fills only the part of them that shows. Sheets are drawn in the order they were made, so make the nearest things' sheet first
    float nearz;               // nothing nearer the eye than this is drawn (0: the usual 0.4); a game seen from far back sets it larger and gains depth to tell far things apart
} Eng;
extern Eng E;

typedef struct {
    const char *name;          // the core's name, as RetroArch and the menu know it
    const char *ext;           // the ending of the game file the menu starts it with
    void (*init)(void);        // once
    void (*frame)(void);       // the rules, one sixtieth of a second
    void (*draw)(void);        // make this frame's lists with the calls below
    int depth;                 // 1: the game draws in three dimensions (e_cam and the calls after it), so ask for a depth buffer
    int w, h;                  // the size the picture is drawn at, if smaller than SW x SH (0: full size). RetroArch scales it to the screen. The chip's cost is mostly the dots it fills, so a game that covers the whole screen with pictures can buy time this way
} EngGame;
extern const EngGame eng_game;

// Drawing. Places are screen pixels, x to the right, y down, (0,0) the top left corner. Colour is 0xRRGGBB and `a`
// is its strength from 0 to 1 or more; everything is light added to light, so overlapping things brighten.
void e_glow(float x, float y, float size, u32 rgb, float a);     // a soft light: it goes into the glow only (size up to 200 across)
void e_spark(float x, float y, float size, u32 rgb, float a);    // a sharp light on the screen (size up to 100 across)
void e_halo(float x, float y, float size, u32 rgb, float a);     // a soft light laid straight on the screen, any size, never blurred: for a game with E.no_glow set (the soft light's passes cost about 8 ms a frame on the cabinet, docs/CHIP.md)
void e_line(float x0, float y0, float x1, float y1, float w, u32 rgb, float a, int glow);   // glow: 0 sharp only, 1 sharp and glow, 2 glow only
void e_text(int size, float x, float y, u32 rgb, float a, int glow, const char *s);        // size 0 small, 1 middle, 2 large; x, y is the top left
int e_text_w(int size, const char *s);
void e_text_mid(int size, float cx, float y, u32 rgb, float a, int glow, const char *s);   // centred on cx

// Three dimensions (a game with depth = 1). The world is x to the right, y up, z away from the eye. The processor
// turns and places things; the engine puts points into perspective and the chip's depth buffer lets a face hide the
// lines behind it. What the cabinet holds was measured on 26 Dec 2026 (docs/CHIP.md): 2,000 to
// 3,000 glowing lines a frame with the trail on.
typedef struct { float x, y, zl, zf; } EP;                       // a point on the screen, with its depth as a line's end and as a face's corner
void e_cam(float x, float y, float z, float focal, float horizon);   // where the eye is; focal in pixels (512 is 90 degrees across); horizon: the screen row it looks at
int e_proj(float x, float y, float z, EP *p);                    // 0 if the point is behind the eye (nothing is written)
void e_line_p(const EP *a, const EP *b, float w, u32 rgb, float al, int glow);   // a line between two points already put on the screen
void e_tri_p(const EP *a, const EP *b, const EP *c, u32 rgb);    // a face between three; it sits a little behind its own edges
void e_line3(float x0, float y0, float z0, float x1, float y1, float z1, float w, u32 rgb, float a, int glow);   // a line in the world, cut at the eye
void e_halo3(float x, float y, float z, float size, u32 rgb, float a);   // a soft light at a place in the world, `size` across there; whatever stands nearer hides it (a game with E.no_glow)
int e_lines3(void);                                              // lines in the world drawn so far this frame
void e_face3(const float (*v)[3], int n, u32 rgb);               // a flat face of 3 to 6 corners in the world (corners in order round it), cut at the eye; needs E.solid for its colour
int e_faces(void);                                               // faces (triangles) so far this frame

// Pictures (engine/eng.c). A sheet is a picture of pictures, 4 bytes a dot (red, green, blue, and how solid), which the
// game hands over once in init() and keeps; the chip takes it when it is ready. Places on a sheet are in its dots.
int e_sheet(const u8 *rgba, int w, int h, int smooth);           // smooth 0: dots stay square when big. Returns the sheet's number, -1 if there is no room (8)
void e_pic3(int sheet, float u0, float v0, float u1, float v1, float x, float y, float z, float w, float h, u32 tint, float a);   // upright, facing the eye; x, y, z is the middle of its foot; w, h in the world
void e_skin3(int sheet, const float (*v)[3], const float (*uv)[2], int n, u32 tint, float clear);   // a flat face of 3 or 4 corners in the world wearing part of a sheet, in true perspective at any lean; uv is each corner's place on the sheet in dots; see-through dots are cut away; it hides and is hidden like a face; clear: 1 as it is, down to 0 lost in the haze (the colour E.back)
void e_skin3v(int sheet, const float (*v)[3], const float (*uv)[2], int n, const u32 *tint, const float *clear, const float *solid);   // the same with a tint and a clearness for each corner, so light and haze run smoothly across it; solid 0: as e_skin3; else how solid each corner is (0 to 1), and the face is laid over what is already drawn, after every other such face, hiding nothing (for one ground melting into another, or a shadow)
void e_skin3m(int sheet, const float (*v)[3], const float (*uv)[2], const float (*uvb)[2], const float *mixw, int n, const u32 *tint, const float *clear);   // a face wearing two parts of one sheet mixed in a single go: uvb is each corner's place in the second part and mixw how much of it shows there (0 to 1). For one ground melting into another; cheaper for the chip than laying the second over the first (docs/CHIP.md)
int e_skins(void);                                               // such faces (triangles) so far this frame
void e_pic(int sheet, float u0, float v0, float u1, float v1, float x, float y, float w, float h, u32 tint, float a);             // flat on the screen; x, y the top left

// Sound (engine/snd.c). type: 1 thud 2 tick 3 bell 4 ping 5 crash 6 whoosh 7 zap; f, f2 in Hz; gain in thousandths; pan 0 left to 256 right.
typedef struct { int bpm; u8 root[4], minor[4]; u16 bass, pluck, kick, hat; u8 shape[8]; int pad, lead; } ETune;   // pad, lead: 256 is full
void e_snd(int type, int f, int f2, int ms, int gain, int pan);
void e_snd_after(int frames, int type, int f, int f2, int ms, int gain, int pan);
void e_snd_run(const int *f, int n, int gap, int ms, int gain);
void e_hum(int i, int f, int gain, int pan);                      // 0 and 1 triangle waves, 2 wind, 3 a soft saw
void e_music(const ETune *t);                                     // 0 for silence
void e_snd_mix(s16 *out, int frames);
extern void (*e_snd_game)(float *lr, int frames);

// The one-voice sound in the old arcade manner (engine/dac.c): no tune, one sound at a time, each made by a small
// routine that holds an 8-bit level for a number of ticks of a pretend 895 kHz clock. A sound is one EDac or a row of
// them played in turn. p[] by kind:
//   D_PAT      a short wave played through a list of pitches, then again, fainter and bent: wave 0..4, cycles a pitch,
//              slide a pass, passes, fade (the wave loses 1/2^n of itself a pass), loudness (0 = full); list = ticks a wave step
//   D_PULSE    high and low times that move separately: high, low (ticks), change of each a cycle (sixteenths of a tick),
//              cycles between changes, the high time that ends it, how many times over, shift of the start each time
//   D_HISS     all-or-nothing noise that fades: ticks a step, added a block, steps a block, loudness, lost a block
//   D_SLIDE    a rumble or roar sliding between random levels: ticks a stride, stride (sixteenths of a level),
//              strides between each shortening (0 never), 1 for distortion, strides in all, loudness
//   D_CRACKLE  random full flips with gaps that grow or shrink: gap (ticks), change a flip (sixteenths), the gap that ends it, loudness, most flips
//   D_REST     silence: milliseconds
enum { D_REST, D_PAT, D_PULSE, D_HISS, D_SLIDE, D_CRACKLE };
typedef struct { int kind, p[8]; const u8 *list; int n; } EDac;
void e_dac(const EDac *seq, int count, int rank, int tune, int loud);      // play it if its rank is at least that of the sound playing; tune 256 = as written, more = lower; loud up to 255
void e_dac_stop(void);
int e_dac_busy(void);                                             // the rank of the sound playing, 0 for none
void e_dac_back(int stride, int vol);                             // the rumble heard when nothing else plays (thrust); vol 0 for silence
void e_dac_mix(float *lr, int frames);                            // give this to e_snd_game to hear it

// Odds and ends
u32 e_rnd(void);                                                  // the engine's own shuffle (E_SEED starts it elsewhere)
static inline float e_frand(void) { return (float)(e_rnd() & 0xffffff) / 16777216.0f; }           // 0 to just under 1
static inline int e_clamp(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static inline float e_clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
int e_keep_load(void *buf, int n);                                // what the game keeps between visits (a small file beside the game file, or E_KEEP=file): 1 if n bytes were read
void e_keep_save(const void *buf, int n);

// The table: the five best scores with three letters each, kept between visits (a small file beside the game file).
// At a game's end call e_table_take(); if the score earns a place the engine asks that stick for three letters over
// the game's own picture, and until they are chosen the game sees no stick or button and e_table_busy() is 1 (hold
// the game-over clock meanwhile). Nothing is taken in a demo.
int e_table_take(int score, int who);                             // who: stick 0 or 1, or 2 for either. 1 if the score earned a place and the letters are being asked for
int e_table_busy(void);
int e_table_best(void);                                           // the top score, 0 if the table is empty
void e_table_seed(int score);                                     // a best score kept before there was a table goes in once, as "---"
void e_table_draw(int size, float cx, float y, u32 rgb, float a); // the table, centred on cx from y down: size 0 is 250 wide and 170 tall, size 1 is 380 wide and 270 tall; nothing if it is empty
void e_note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));       // a line in the log (E_LOG), for tuning
#endif
