// kittest: not a game. One screen that uses every part of the kit Pendula does not, to look at and to time.
// K_MODE=0 the springy floor and kept light; 1 the slow phosphor; 2 a plane filled wholesale.
#include "kit.h"
static int mode;
static void g_init(void) { K.grid = 48; }
static void g_demo(int m, int arg) { (void)arg; mode = m;
    if (m == 0) { k_net_on(48); k_static_begin(); for (int x = 40; x < 920; x += 4) { k_cell(x, 40, C_BONE, 90); k_cell(x, 680, C_BONE, 90); } for (int y = 40; y < 680; y += 4) { k_cell(40, y, C_BONE, 90); k_cell(916, y, C_BONE, 90); }
        for (int y = 300; y < 420; y += 4) k_hrow(440, 520, y, C_RED, 60, 128); k_static_end(); }
    if (m == 1) { K.persist = 236; K.grid = 0; K.smear = 0; K.base[0] = 10; K.base[1] = 60; K.base[2] = 30; }
    if (m == 2) { K.grid = 0; }
}
static void g_frame(void) {
    if (mode == 0 && K.tick % 50 == 1) { int x = k_rr(100, 860); int y = k_rr(100, 620); k_net_push(x, y, 2600, 170); k_boom(x, y, k_rr(0, 5), 256); k_burst(x, y, k_rr(0, 5), 40, 1500); K.shake = 8; k_snd(5, 170, 40, 500, 200, x * 256 / SW); }
    if (K.tick == 30) k_say("THE KIT", "EVERY PART, ONE SCREEN", 400, C_BONE);
}
static void g_lights(void) {
    if (mode == 0) { for (int c = 0; c < C_NCOL; c++) { k_blob(140 + c * 130, 560, c, 400, 6); k_ring(140 + c * 130, 560, 40, c, 200); k_line(140 + c * 130, 600, 200 + c * 130, 640, c, 200); k_rope(100 + c * 130, 480, 180 + c * 130, 500, c, 160); } k_glow_text(140, "KIT 0123", C_GREEN, 220); }
    if (mode == 1) { int a = (int)K.tick * 9; k_line(480, 360, 480 + (k_cos(a) * 320 >> 12), 360 + (k_sin(a) * 320 >> 12), C_GREEN, 300); k_ring(480, 360, 320, C_GREEN, 40); if (K.tick % 40 == 0) k_blob(k_vrr(200, 760), k_vrr(100, 620), C_GREEN, 700, 3); }
    if (mode == 2) { for (int c = 0; c < 3; c++) { u8 *p = k_plane(c); for (int y = 100; y < 300; y++) for (int x = 60; x < 420; x++) { int v = (k_sin(x * 9 + (int)K.tick * 4 + c * 300) + k_sin(y * 13 - (int)K.tick * 3) + 8192) * 60 >> 14; p[y * TW + x] = (u8)v; if ((x & 1) && (y & 1)) k_plane_wide(x, y, c, v); } } }
}
static void g_sharp(void) {
    char b[40]; k_num(k_put(b, "TICK "), (int)K.tick); k_text(0, 30, 22, b, C_BONE, 230); k_text_right(0, SW - 30, 22, "RIGHT", C_AMBER, 230); k_text_mid(1, 60, "MIDDLE 40", C_BLUE, 230);
    for (int c = 0; c < C_NCOL; c++) { k_dot(140 + c * 130, 420, c, 256); k_flare(140 + c * 130, 380, c, 256); k_seg(100 + c * 130, 440, 180 + c * 130, 450, c, 255); k_core(100 + c * 130, 460, 180 + c * 130, 470, c, 255); k_circle(140 + c * 130, 380, 16, c, 200); k_pip(110 + c * 130, 340, c, 1); k_pip(140 + c * 130, 340, c, 0); }
    k_text_mid(0, 690, "0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ .:,'-!?+/", C_BONE, 200);
}
static u32 g_sum(void) { return K.rng; }
const KitGame kit_game = { "Kittest", "game", g_init, g_frame, g_lights, g_sharp, g_sum, g_demo, 0, 0 };
