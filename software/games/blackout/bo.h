// Blackout: what its files share. game.c is the rules, pic.c the picture, song.c the tune as the rules count it,
// synth.c the band that plays it.
#ifndef BO_H
#define BO_H
#include "kit.h"

// ---- the band. The rules keep the clock (song.c): every sixteenth they decide what is struck and say so in
// events, each with its time; the band (synth.c, on the sound thread) plays them to the sample. Nothing comes back.
// Times are 4096 to a sixteenth, counted from the start of the frame's own sixteenth.
enum { EV_GTR = 1, EV_MUTE, EV_KICK, EV_SNARE, EV_HAT, EV_CRASH, EV_CHINA, EV_TOM, EV_LEAD, EV_LEAD_OFF, EV_HARM, EV_CLEAN, EV_STICK, EV_DIVE, EV_OFF, EV_SQUEAL };
typedef struct { u32 t; u8 type, a, b, c; } MEv;            // a: the note (as MIDI counts them) or which drum; b: how hard, or 1 for an open chord
typedef struct { u32 c0, c1; int n, gain; MEv ev[64]; } MFrame;
extern MFrame bo_mf;
void bo_synth(float *lr, int frames);

enum { SQ_SILENT, SQ_TITLE, SQ_COUNT, SQ_PLAY, SQ_CLEAR, SQ_OVER, SQ_JUKE };
enum { F_STEP = 1, F_GTR = 2, F_KICK = 4, F_SNARE = 8, F_CRASH = 16, F_BAR = 32, F_BEAT = 64, F_OPEN = 128, F_ROLL = 256 };
typedef struct {
    u32 frac; int bpm, bpm_to;                               // bpm: sixteen to a beat a minute
    int mode, mode_to, level, want, boss, want_boss, pos;    // pos: sixteenths since the phrase began
    int solo, solo_n, lead_on, hit;                          // hit: what was struck this frame (F_ flags), for the rules and the picture
} Seq;
extern Seq SQ;
void seq_reset(void); void seq_mode(int m); void seq_frame(void); void seq_solo(int steps); void seq_ev(int type, int a, int b);

// ---- the game
#define SHIP_Y 632
#define FLOOR_Y 664
#define COLS 10
#define ROWS 6
#define CX 64             // from one place in the formation to the next
#define CY 46
#define FX0 192
#define FY0 104
#define LAND_Y 588        // a marcher this low has landed
#define NSHOT 6
#define NBOMB 32
#define NDIVE 8
#define NBAR 4            // barricades: BW x BH cells of BCELL pixels
#define BW 12
#define BH 6
#define BCELL 8
#define BAR_Y 540
#define BSW 16            // the headliner: BSW x BSH cells of BSC pixels
#define BSH 8
#define BSC 15
#define NARC 6
#define NPOP 6
#define METER 1000
#define SOLO_STEPS 28

enum { ST_TITLE, ST_PLAY };
enum { M_ONE, M_TWO, M_COMP, M_JUKE };
enum { PH_INTRO, PH_LIVE, PH_DARK, PH_CLEAR, PH_OVER };
enum { T_NONE, T_GRUNT, T_BOMBER, T_ELITE, T_DIVER };
enum { PW_NONE, PW_TWIN, PW_PIERCE, PW_ARC, PW_SHIELD };

typedef struct { u8 type, hp, away, flash; } Slot;
typedef struct { int on, hits; s32 x, y; } Shot;             // places are pixels times 256
typedef struct { int on, kind, t; s32 x, y, vx, vy; } Bomb;  // kind 0 a bolt, 1 one that weaves, 2 one that was aimed
typedef struct { int on, state, r, c, t, drops; s32 x, y, vx, vy; } Diver;   // r < 0: the headliner's own, with no place to go back to
typedef struct {
    int in, alive, human, ai, lives, score, chain, chain_t, meter, solo, inv, dead_t, fire_t, held, pw, pw_t, shield, next_life, recoil;
    s32 x, vx; Shot shot[NSHOT];
    int ai_t, ai_tx; u16 ai_out;
} Ship;
typedef struct { int on, dying, t, total, cells, cores, heart, heart0, ph, phs, bt, beam_x, gun; s32 x, y, vx; u8 hp[BSH][BSW], kind[BSH][BSW], flash[BSH][BSW]; } Boss;
typedef struct { int t, x0, y0, x1, y1, col; } Arc;
typedef struct { int t, x, y, val, col; } Pop;
typedef struct {
    int state, mode, phase, t, sel, wave, tier;
    Slot s[ROWS][COLS]; int total, alive, dir, anim, reveal; s32 fx, fy, fmove, fdrop, fvel;
    Bomb bomb[NBOMB]; Diver dv[NDIVE]; Ship p[2]; Boss boss;
    u8 bar[NBAR][BH][BW];
    struct { int on, dir, hp; s32 x; } comet; int comet_in;
    struct { int on, kind; s32 x, y; } pick; int pick_n;
    Arc arc[NARC]; Pop pop[NPOP];
    int lum, flash, flash_wait, pulse, spot, freeze, ai_lazy, fire, bonus, big_t; char big[24];
    int juke;
} Game;
extern Game G;
typedef struct { s32 best, wave; } Save;
extern Save SV;
extern const char *const PWNAME[5];
extern const int PCOL[2]; extern const KMenu BO_MENU;
int slot_x(int c); int slot_y(int r); int bar_x(int i); int mult_of(const Ship *p); int frac_alive(void);
int boss_cx(int c); int boss_cy(int r); int inv_col(int type);

// ---- the picture's own things (pic.c): sparks, the fire along the floor
void part(int x8, int y8, int vx8, int vy8, int life, int col, int kind);   // kind 0 a spark, 1 an ember that falls, 2 a lamp knocked out of a marcher
void part_burst(int x, int y, int col, int n, int speed, int kind);
void part_frame(void); void part_clear(void);
void fire_add(int x, int amount);                           // heat put into the floor at a place
void glyph_burst(int type, int frame, int x, int y, int col, int up);       // a marcher flies apart into its lamps
void pic_init(void); void g_lights(void); void g_sharp(void);
#endif
