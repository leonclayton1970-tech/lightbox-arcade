// counterflip_bench.c: what a flipper stroke does to the ball, measured on the game file itself. The ball is set on the resting upper flipper
// r pixels from the pivot, rolling toward the tip at 1, 4 or 7 pixels a frame, and the button goes down at once. A "!" marks a ball that
// was carried faster than it left. Build and run from the top folder:
//   gcc -O1 -w -I. -Ibuild -Ikit -DGAMEFILE='"games/counterflip/game.c"' -o build/cfbench tools/counterflip_bench.c kit/*.c -lpthread -lm && build/cfbench
//   build/cfbench 60 4     one shot from r 60 at roll 4, frame by frame
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include GAMEFILE
static void fresh(void) { table_start(1, ST_PLAY); G.mode = M_SOLO; G.phase = PH_LIVE; G.human[0] = 1; G.balls = 3; K.pad[0] = K.pad[1] = K.hit[0] = K.hit[1] = 0; }
static int shot(int r, double roll, double *sp, double *dir, int *touch, double *fast, int verbose) {
    fresh(); Ball *b = &G.b; memset(b, 0, sizeof *b); double c = 0.70710678, px = 140 - c * r + c * (RB + FR), py = 266 + c * r + c * (RB + FR);
    b->x = (s32)(px * PS); b->y = (s32)(py * PS); b->vx = (s32)(-c * roll * 256); b->vy = (s32)(c * roll * 256); b->live = 1; b->owner = -1; b->ax = b->x; b->ay = b->y;
    int last = -1; *touch = 0; *fast = 0;
    for (int t = 0; t < 120; t++) { s32 ox = b->x, oy = b->y; K.pad[0] = P_HIGH; b->idle_t = 500; table_frame();
        double d = hypot((b->x - ox) / (double)PS, (b->y - oy) / (double)PS); int on = b->idle_t == 1;
        if (verbose) printf("    t%2d ball %.1f,%.1f v %.2f,%.2f moved %.2f a %d %s\n", t, b->x / (double)PS, b->y / (double)PS, b->vx / 256.0, b->vy / 256.0, d, G.f[0].a, on ? "ON" : "");
        if (on) { (*touch)++; if (d > *fast) *fast = d; last = t; }
        if (!b->live || b->x / PS < GOAL) return 0;
        if (last >= 0 && t - last >= 2) { *sp = hypot(b->vx, b->vy) / 256.0; *dir = atan2((double)b->vy, (double)b->vx) * 180 / M_PI; return 1; } }
    return -1;
}
int main(int argc, char **argv) { k_fx_init(1);
    if (argc > 2) { double sp, dir, fast; int touch; shot(atoi(argv[1]), atof(argv[2]), &sp, &dir, &touch, &fast, 1); return 0; }
    printf("   r |    roll 1: speed dir frames-on |    roll 4 |    roll 7      (dir: 0 straight up the table, + across to the far rail, - to the near rail)\n");
    for (int r = 10; r <= 90; r += 8) { printf(" %3d |", r);
        for (int k = 0; k < 3; k++) { double sp, dir, fast; int touch, ok = shot(r, 1 + 3 * k, &sp, &dir, &touch, &fast, 0);
            if (ok == 1) printf("  %5.1f %6.1f %d%s |", sp, dir, touch, fast > sp + 1.0 ? "!" : " "); else printf("  %s |", ok ? "    nothing     " : "    lost        "); }
        printf("\n"); }
    return 0; }
