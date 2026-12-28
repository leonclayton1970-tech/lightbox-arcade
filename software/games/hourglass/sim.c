// Hourglass: the dune itself. Every grain of sand and every drop of water is a cell, and these are all the rules:
//   packed sand holds. Over nothing it is strained: it stands for about two seconds, then lets go, and what was
//     resting on it follows at once. At the open surface a cliff two cells high crumbles from the top.
//   loose sand falls, slides down a slope of one in one, sinks through water, and packs when it has lain still.
//   water falls, runs down a slope, then runs sideways the way it was going until it is stopped.
//   rock and props never move. Sand over water is held up by it.
// Only cells that can move are looked at: each row keeps 15 bits, one for each stretch of 16 cells with something
// awake in it, and a cell that changes wakes its neighbours for the next frame. Settled ground costs nothing.
// (The stretches are Noita's dirty rectangles cut down to what a row needs.) Rows are taken bottom to top, in a
// direction that alternates, and the only dice are the rules' own, so every machine works the same dune.
#include "hg.h"

u8 grid_[(GH + 2) * GW], tm_[(GH + 2) * GW], dflag[GW * GH];
u16 dl[GW * GH]; int dn; Sim S;
static u16 act_[GH + 2], nxt_[GH + 2];
#define act (act_ + 1)
#define nxt (nxt_ + 1)

static inline void dirty(int i) { if (!dflag[i]) { dflag[i] = 1; dl[dn++] = (u16)i; } }
static inline void wake(int x, int y) { u16 m = (u16)(1u << ((x - 1) >> 4) | 1u << ((x + 1) >> 4)); nxt[y - 1] |= m; nxt[y] |= m; nxt[y + 1] |= m; }
static inline void stir(int i) { if (KIND(cell[i]) == WATER) tmr[i] = 0; }      // water beside a change may run again
// the cell at i has been left empty. side: it was water running sideways, which stirs only the water above it
static inline void left(int i, int side) { stir(i - GW); if (!side) { stir(i - 1); stir(i + 1); } }
static inline void move(int a, int b, int x, int y, int bx, int by) {           // the grain at a goes to the empty cell b
    cell[b] = cell[a]; tmr[b] = 0; cell[a] = EMPTY; tmr[a] = 0; dirty(a); dirty(b); wake(x, y); wake(bx, by);
}
static inline void swap(int a, int b, int x, int y, int bx, int by) {           // sand at a sinks into the water at b
    u8 c = cell[a]; cell[a] = cell[b]; cell[b] = c; tmr[a] = 0; tmr[b] = 0; dirty(a); dirty(b); wake(x, y); wake(bx, by);
}

void sim_clear(void) {
    memset(grid_, 0, sizeof grid_); memset(tm_, 0, sizeof tm_); memset(act_, 0, sizeof act_); memset(nxt_, 0, sizeof nxt_); memset(&S, 0, sizeof S);
    for (int x = 0; x < GW; x++) { cell[(GH - 1) * GW + x] = ROCK; cell[GH * GW + x] = ROCK; }
    for (int y = -1; y <= GH; y++) { cell[y * GW] = ROCK; cell[y * GW + GW - 1] = ROCK; }
}
void sim_put(int x, int y, int c) { if (x > 0 && x < GW - 1 && y >= 0 && y < GH - 1) { cell[y * GW + x] = (u8)c; tmr[y * GW + x] = 0; } }
void sim_set(int x, int y, int c) {
    if (x <= 0 || x >= GW - 1 || y < 0 || y >= GH - 1) return;
    int i = y * GW + x; cell[i] = (u8)c; tmr[i] = 0; dirty(i); wake(x, y); if (c == EMPTY) left(i, 0);
}
void sim_strain(int x, int y, int t) {
    if (x <= 0 || x >= GW - 1 || y < 0 || y >= GH - 1) return;
    int i = y * GW + x; if (KIND(cell[i]) == SAND && tmr[i] < t) { tmr[i] = (u8)t; wake(x, y); }
}
void sim_wake_all(void) { for (int y = 0; y < GH; y++) nxt[y] = 0x7fff; }
u32 sim_sum(void) { u32 h = 2166136261u; for (int i = 0; i < GW * GH; i++) h = (h ^ cell[i] ^ (u32)tmr[i] << 8) * 16777619u; return h; }

static inline int open_to(u8 c) { return c == EMPTY || KIND(c) == WATER; }        // loose sand can go there

void sim_frame(void) {
    memcpy(act_, nxt_, sizeof act_); memset(nxt_, 0, sizeof nxt_); S.moved = S.wmoved = S.let = S.let_x = S.let_y = S.ndust = 0;
    u8 par = (u8)((K.tick & 1) ? W_STAMP : 0);
    for (int y = GH - 2; y >= 0; y--) {
        u16 m = act[y]; if (!m) continue;
        int rev = (int)((K.tick + (u32)y) & 1);
        for (int q = 0; q < NSEG; q++) {
            int sg = rev ? NSEG - 1 - q : q; if (!(m >> sg & 1)) continue;
            u16 keep = (u16)(1u << sg);
            for (int k = 0; k < 16; k++) {
                int x = sg * 16 + (rev ? 15 - k : k), i = y * GW + x; u8 c = cell[i];
                if (c == EMPTY || KIND(c) >= ROCK) continue;
                u8 b = cell[i + GW];
                switch (KIND(c)) {
                case SAND: {
                    int t = tmr[i];
                    if (b == EMPTY) {                                 // a roof over nothing
                        if (t == 0) t = 1 + (int)(k_rnd() % 25u);     // no two grains quite alike
                        if (++t >= HOLD) {
                            cell[i] = (u8)(c + (LOOSE - SAND)); tmr[i] = 0; dirty(i); wake(x, y); S.let++; S.let_x += x; S.let_y += y;
                            if (KIND(cell[i - GW]) == SAND) { int up = HOLD - (int)(k_rnd() & 1u); if (tmr[i - GW] < up) tmr[i - GW] = (u8)up; }   // and what stood on it
                        } else { tmr[i] = (u8)t; nxt[y] |= keep; if ((t & 3) == 0) dirty(i); if (t > HOLD - WARN && (t & 7) == 0 && S.ndust < 24) S.dust[S.ndust++] = (u16)i; }
                    } else if (KIND(b) == LOOSE) { if (t) nxt[y] |= keep; }                // what is under it is on the move: wait and see
                    else if (cell[i - GW] == EMPTY && ((cell[i - 1] == EMPTY && cell[i + GW - 1] == EMPTY) || (cell[i + 1] == EMPTY && cell[i + GW + 1] == EMPTY))) {
                        t += 6;                                       // the top of a cliff under the open sky
                        if (t >= HOLD) { cell[i] = (u8)(c + (LOOSE - SAND)); tmr[i] = 0; dirty(i); wake(x, y); }
                        else { tmr[i] = (u8)t; nxt[y] |= keep; }
                    } else if (t) { tmr[i] = 0; dirty(i); }
                    break; }
                case LOOSE:
                    if (b == EMPTY) { move(i, i + GW, x, y, x, y + 1); left(i, 0); S.moved++; }
                    else if (KIND(b) == WATER) { if ((K.tick ^ (u32)x) & 1) { swap(i, i + GW, x, y, x, y + 1); S.moved++; } else nxt[y] |= keep; }
                    else {
                        int s = (k_rnd() & 1u) ? 1 : -1;
                        if (!(open_to(cell[i + GW + s]) && open_to(cell[i + s]))) s = -s;
                        if (open_to(cell[i + GW + s]) && open_to(cell[i + s])) {
                            if (cell[i + GW + s] == EMPTY) { move(i, i + GW + s, x, y, x + s, y + 1); left(i, 0); } else swap(i, i + GW + s, x, y, x + s, y + 1);
                            S.moved++;
                        } else if (++tmr[i] >= REST) { cell[i] = (u8)(c - (LOOSE - SAND)); tmr[i] = 0; dirty(i); wake(x, y); }
                        else nxt[y] |= keep;
                    }
                    break;
                case WATER: {
                    if (b == EMPTY) { cell[i] = (u8)(c & ~W_STAMP); move(i, i + GW, x, y, x, y + 1); left(i, 0); S.wmoved++; break; }
                    if ((c & W_STAMP) == par && tmr[i]) { nxt[y] |= keep; break; }          // it has run this frame already
                    int s = (c & W_DIR) ? 1 : -1;
                    if (!(cell[i + GW + s] == EMPTY && cell[i + s] == EMPTY)) s = -s;
                    if (cell[i + GW + s] == EMPTY && cell[i + s] == EMPTY) {
                        cell[i] = (u8)((c & ~(W_DIR | W_STAMP)) | (s > 0 ? W_DIR : 0)); move(i, i + GW + s, x, y, x + s, y + 1); left(i, 0); S.wmoved++; break;
                    }
                    if (tmr[i] >= WREST) break;                       // it has run far enough on the level: still, until something stirs it
                    s = (c & W_DIR) ? 1 : -1; if (cell[i + s] != EMPTY) s = -s;
                    if (cell[i + s] == EMPTY) {
                        int t = tmr[i] + 1; cell[i] = (u8)((c & ~(W_DIR | W_STAMP)) | (s > 0 ? W_DIR : 0) | par);
                        move(i, i + s, x, y, x + s, y); tmr[i + s] = (u8)t; left(i, 1); S.wmoved++;
                    }
                    break; }
                }
            }
        }
    }
}
