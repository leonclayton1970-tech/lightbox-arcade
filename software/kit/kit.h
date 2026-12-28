// The kit: what every game in this folder is built on. It is Wardlight's light engine, sound and cabinet glue with
// the game taken out. A game supplies one KitGame (below) and draws only by writing light.
//   Whole numbers only in the rules and the picture, so the PC and the cabinet play and draw the same frame.
//   All places are screen pixels, 0..959 across and 0..719 down, unless a name says otherwise.
#ifndef KIT_H
#define KIT_H
#include <stdint.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64; typedef uint64_t u64;

#define SW 960            // the picture RetroArch shows
#define SH 720
#define MARGIN 8          // spare pixels drawn all round, so the picture can shake and scroll without showing an edge
#define FW (SW + 2 * MARGIN)
#define FH (SH + 2 * MARGIN)
#define TW (FW / 2)       // light is written on a grid of 2-pixel texels
#define TH (FH / 2)

enum { C_VIOLET, C_GREEN, C_AMBER, C_BONE, C_BLUE, C_RED, C_NCOL };
// the panel as the core sees it: bottom row left to right is B1 B2 B3, top row is B4 B5 B6
enum { P_UP = 1, P_DOWN = 2, P_LEFT = 4, P_RIGHT = 8, P_B1 = 16, P_B2 = 32, P_B3 = 64, P_B4 = 128, P_B5 = 256, P_B6 = 512, P_START = 1024, P_COIN = 2048 };
#define P_ANY (P_B1 | P_B2 | P_B3 | P_B4 | P_B5 | P_B6)
#define P_LOW (P_B1 | P_B2 | P_B3)
#define P_HIGH (P_B4 | P_B5 | P_B6)
#define P_COL1 (P_B1 | P_B4)
#define P_COL2 (P_B2 | P_B5)
#define P_COL3 (P_B3 | P_B6)

typedef struct {
    const char *name;          // the core's name, as RetroArch and the menu know it
    const char *ext;           // the ending of the game file the menu starts it with
    void (*init)(void);        // once, after the kit is ready and the save (if any) is loaded
    void (*frame)(void);       // the rules, one sixtieth of a second
    void (*lights)(void);      // write this frame's soft light
    void (*sharp)(void);       // then the sharp details and the words, on top
    u32 (*sum)(void);          // a checksum of the rules' state, for comparing two machines
    void (*demo)(int mode, int arg);   // K_MODE=n K_ARG=n: start in that mode with the computer on every stick
    void *save; int save_size; // a block kept beside the game file; zero size for none
} KitGame;
extern const KitGame kit_game;

typedef struct {
    u32 tick, rng, vrng;       // rng belongs to the rules; vrng to things that are only looked at
    u16 pad[2], was[2], hit[2];// held now, held last frame, newly pressed
    int demo, fuzz;            // K_DEMO: the computer plays and nothing is saved
    int shake;                 // set it to shake the picture; the kit runs it down
    int view_x, view_y;        // fine scroll of the whole picture, -3..3 pixels
    // the floor
    u16 base[3];               // its colour with no light on it, of 4096
    int grid, grid_x, grid_y;  // floor lines every so many pixels (0 for none) and where they start
    int smear;                 // how much light runs down the floor as a reflection (2 as Wardlight, 0 none)
    int persist;               // 0: light is cleared each frame. 1..250: that much of 256 stays, as on a slow phosphor
    int use_static;            // light written between k_static_begin and k_static_end is kept until the next begin
    int beat;                  // 0..256: how far the floor lines are lit, for a pulse on the beat
    int show_ms, music;
    // the banner in the middle of the screen
    int msg_t, msg_col; char msg[48], sub[64];
} Kit;
extern Kit K;

// ---- numbers (kit/fx.c)
u32 k_rnd(void); int k_rr(int a, int b);          // the rules' dice: a..b inclusive
u32 k_vrnd(void); int k_vrr(int a, int b);        // dice for what is only looked at
int k_sin(int a); int k_cos(int a);               // a: 1024 to a turn, 0 is +x and 256 is +y (down); result -4096..4096
int k_atan(int dy, int dx);                       // the direction of (dx, dy), 1024 to a turn
int k_sqrt(s64 v);
static inline int k_abs(int v) { return v < 0 ? -v : v; }
static inline int k_clamp(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

// ---- soft light, written in lights() (kit/draw.c). a: 256 is a colour at full strength, more is allowed.
void k_emit(int x, int y, int col, int a);                    // one texel
void k_blob(int x, int y, int col, int a, int rad);           // a round light; rad in texels (1..12)
void k_cell(int x, int y, int col, int a);                    // a soft 4-pixel square, the cheapest thing to lay in rows
void k_line(int x0, int y0, int x1, int y1, int col, int a);  // a thin soft line
void k_rope(int x0, int y0, int x1, int y1, int col, int a);  // a thicker, brighter one
void k_ring(int x, int y, int rad, int col, int a);           // rad in pixels
void k_hrow(int x0, int x1, int y, int col, int a, int wide); // a slab: one row of cells; wide is its share of the wide glow (256 as a cell)
void k_glow_text(int y, const char *s, int col, int a);       // the big letters, made of light, centred
void k_glow_text_at(int x, int y, const char *s, int col, int a);
void k_static_begin(void); void k_static_end(void);           // light written between these stays (K.use_static is set)
u8 *k_plane(int c);                                           // the tight light itself: TW x TH bytes a colour, 96 is full. For games that fill it wholesale.
void k_plane_wide(int tx, int ty, int c, int v);              // and its share of the wide glow, for the same games (v: 384 is a full 4-pixel texel)
int k_col8(int col, int c);                                   // a colour's red, green or blue, 0..255

// ---- sharp things, drawn in sharp() on the finished picture
void k_px(int x, int y, int r, int g, int b);                 // added to what is there, 0..255 each
void k_dot(int x, int y, int col, int a);                     // a small hot point
void k_flare(int x, int y, int col, int a);                   // the 21-pixel white-hot head a rider has
void k_seg(int x0, int y0, int x1, int y1, int col, int a);   // a one-pixel line
void k_core(int x0, int y0, int x1, int y1, int col, int a);  // the white-hot line with soft sides, for the middle of a k_rope
void k_circle(int x, int y, int rad, int col, int a);
void k_pip(int x, int y, int col, int on);                    // a small diamond, full or outline
// words: size 0 is 26 pixels, 1 is 40. They stay still when the picture shakes.
int k_text_w(int size, const char *s);
void k_text(int size, int x, int y, const char *s, int col, int a);
void k_text_mid(int size, int y, const char *s, int col, int a);
void k_text_right(int size, int x, int y, const char *s, int col, int a);
char *k_num(char *p, int v); char *k_put(char *p, const char *s);   // build a line without printf: both return the end
char *k_time(char *p, int frames);                             // m:ss

// ---- effects every game shares (kit/fx.c). Places are 24.8 pixels where a name ends in 8.
void k_spark(int x8, int y8, int vx8, int vy8, int life, int col, int grav);   // grav: pixels/256 a frame a frame
void k_burst(int x, int y, int col, int n, int speed);        // n sparks thrown out from a point
void k_boom(int x, int y, int col, int size);                 // a ring of light that opens and fades
void k_fx_scroll(int dx, int dy);                             // the camera moved: carry the sparks and rings with the world
void k_fx_clear(void);
void k_say(const char *msg, const char *sub, int frames, int col);
// the floor that gives under a blow: a net of points on springs, drawn as faint lines (K.grid is ignored while it is on)
void k_net_on(int spacing); void k_net_off(void); void k_net_push(int x, int y, int force, int radius);
// a title screen: the name in light, a list to choose from, the computer playing behind
typedef struct { int n; const char *item[5]; const char *hint[5]; const char *line1, *line2; int lift; } KMenu;   // lift: raise the three lines of words by so many pixels. Every row says how many play: "1 PLAYER ...", "2 PLAYERS ..."
int k_menu_frame(const KMenu *m, int *sel);                   // returns the item chosen this frame, or -1. The music switch is added last by the kit.
void k_menu_lights(const char *title); void k_menu_sharp(const KMenu *m, int sel);
int k_held_start(void);                                       // Start held for a second and a half: leave the game
void k_save(void);                                            // write kit_game.save beside the game file
void k_note(const char *fmt, ...);                            // K_NOTE=1: a line on the error stream, for tuning a game from a headless run

// ---- sound (kit/snd.c): made here from sines, saws and noise
// types: 1 thud 2 tick 3 bell 4 ping 5 crash 6 whoosh 7 zap. pan 0 left .. 256 right. gain: 256 is loud.
void k_snd(int type, int f, int f2, int ms, int gain, int pan);
void k_snd_after(int frames, int type, int f, int f2, int ms, int gain, int pan);
void k_snd_run(const int *hz, int n, int gap, int ms, int gain);   // a run of bells
void k_hum(int i, int hz, int gain, int pan);                 // two voices that sound for as long as they are given a gain
// music: a step sequencer. A tune is a tempo, four bars of chords, and which sixteenths each part sounds on.
typedef struct { int bpm; u8 root[4], minor[4]; u16 bass, pluck, kick, hat; u8 shape[8]; int pad, lead; } KTune;   // pad, lead: 256 is full
void k_music(const KTune *t);                                 // 0 for silence. The same tune again changes nothing.
int k_beat_pos(void);                                         // where the tune is: sixteenths since it began (for rules that keep time)
void k_snd_mix(s16 *out, int frames);
extern void (*k_snd_game)(float *lr, int frames);             // a game's own sound, added to the mix: left, right pairs of floats to add to (Blackout's band)

// ---- the kit's own (kit/draw.c, kit/fx.c)
extern u16 k_fb[FW * FH];
void k_draw_start(void); void k_draw_stop(void); const u16 *k_draw_view(void);
void k_draw_frame(double ms[6]);
extern void (*k_draw_side_job)(void);
void k_fx_init(u32 seed); void k_fx_frame(void); void k_fx_lights(void); void k_fx_sharp(double ms[6]);
#endif
