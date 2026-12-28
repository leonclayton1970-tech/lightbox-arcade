// Hourglass: what the parts of the game share. The dune is a grid of 4-pixel cells, 240 across and 180 down.
#ifndef HG_H
#define HG_H
#include "kit.h"

#define GW 240
#define GH 180
#define NSEG 15                 // a row is watched in 15 stretches of 16 cells
enum { EMPTY, SAND, LOOSE, WATER, ROCK, PROP };   // SAND is packed and holds; LOOSE is sand on the move
#define KIND(c) ((c) & 7)
#define SHADE(c) (((c) >> 3) & 3)                  // a grain keeps its own shade wherever it goes, so a fall shows as mixed strata
#define MK(kind, shade) ((u8)((kind) | (shade) << 3))
#define W_DIR 64                // water: which way it is running
#define W_STAMP 128             // water: the frame's parity when it last ran sideways, so it is not moved twice in a frame
#define HOLD 90                 // frames a roof of packed sand stands over nothing before it lets go
#define WARN 40                 // the last frames of that, when it sheds dust
#define REST 6                  // frames loose sand lies still before it packs
#define WREST 40                // sideways moves a drop of water makes before it lies still

extern u8 grid_[(GH + 2) * GW], tm_[(GH + 2) * GW];
#define cell (grid_ + GW)       // cell[y * GW + x]; one spare row above and one below
#define tmr (tm_ + GW)          // a count beside each cell: strain on packed sand, rest on loose sand and water
typedef struct { int moved, wmoved, let, let_x, let_y, ndust; u16 dust[24]; } Sim;   // this frame: sand moved, water moved, roof cells let go and where (sums), roof cells shedding dust
extern Sim S;
extern u16 dl[GW * GH]; extern int dn; extern u8 dflag[GW * GH];   // cells whose look changed since the picture last took them

void sim_clear(void);
void sim_put(int x, int y, int c);             // laying a stage out: no questions asked
void sim_set(int x, int y, int c);             // in play: the cell changes, and its neighbours are looked at again
void sim_strain(int x, int y, int t);          // packed sand at this cell is this far gone at least
void sim_wake_all(void);
void sim_frame(void);
u32 sim_sum(void);

// ---- the picture of the dune (pic.c)
void pic_init(void);
void pic_all(void);                            // every cell is drawn again
extern int pic_shade;                          // how bright the ground is drawn, of 256 (the title keeps it low so the words read)
void pic_cells(void);                          // the cells that changed
void pic_lamp(int cx, int cy, int col, int wet, int strength);   // a digger's lamp: the cells round it are lit
int pic_glint(int *x, int *y);                 // a place on a water surface, if one is to hand
#endif
