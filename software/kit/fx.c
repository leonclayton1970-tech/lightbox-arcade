// The kit: numbers, and the effects every game shares (sparks, rings, the banner, the title screen).
#include "kit.h"

// ---- numbers
u32 k_rnd(void) { K.rng = K.rng * 1664525u + 1013904223u; return K.rng >> 8; }
int k_rr(int a, int b) { return b <= a ? a : a + (int)(k_rnd() % (u32)(b - a + 1)); }
u32 k_vrnd(void) { K.vrng = K.vrng * 1664525u + 1013904223u; return K.vrng >> 8; }
int k_vrr(int a, int b) { return b <= a ? a : a + (int)(k_vrnd() % (u32)(b - a + 1)); }
// Bhaskara's sine: within a sixth of a percent of the real one, and the same on every machine
int k_sin(int a) { a &= 1023; int s = 1; if (a >= 512) { a -= 512; s = -1; } int p = a * (512 - a); return s * (16384 * p / (327680 - p)); }
int k_cos(int a) { return k_sin(a + 256); }
int k_atan(int dy, int dx) {
    if (!dx && !dy) return 0;
    s64 ax = dx < 0 ? -(s64)dx : dx, ay = dy < 0 ? -(s64)dy : dy; int t, a;
    if (ax >= ay) { t = (int)(ay * 1024 / ax); a = (128 * t >> 10) + (45 * t * (1024 - t) >> 20); }
    else { t = (int)(ax * 1024 / ay); a = 256 - ((128 * t >> 10) + (45 * t * (1024 - t) >> 20)); }
    if (dx < 0) a = 512 - a;
    if (dy < 0) a = 1024 - a;
    return a & 1023;
}
int k_sqrt(s64 v) {
    if (v <= 0) return 0;
    u64 x = (u64)v, r = 0, b = (u64)1 << 62;
    while (b > x) b >>= 2;
    while (b) { if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return (int)r;
}

// ---- sparks and rings
#define NSPARK 640
#define NBOOM 12
typedef struct { s32 x, y, vx, vy; s16 life, grav; u8 col; } Spark;
typedef struct { int x, y, col, size, life; } Boom;
static Spark sp[NSPARK]; static Boom bm[NBOOM]; static int sp_next;
void k_spark(int x8, int y8, int vx8, int vy8, int life, int col, int grav) {
    Spark *s = &sp[sp_next]; sp_next = (sp_next + 1) % NSPARK;
    s->x = x8; s->y = y8; s->vx = vx8; s->vy = vy8; s->life = (s16)life; s->col = (u8)col; s->grav = (s16)grav;
}
void k_burst(int x, int y, int col, int n, int speed) {
    for (int i = 0; i < n; i++) { int a = k_vrr(0, 1023); int s = k_vrr(speed / 4, speed); int life = k_vrr(22, 55);
        k_spark(x * 256, y * 256, k_cos(a) * s >> 12, k_sin(a) * s >> 12, life, col, 0); }
}
#define BOOM_LIFE 40
void k_boom(int x, int y, int col, int size) {
    Boom *b = &bm[0]; for (int i = 0; i < NBOOM; i++) { if (bm[i].life <= 0) { b = &bm[i]; break; } if (bm[i].life < b->life) b = &bm[i]; }
    b->x = x; b->y = y; b->col = col; b->size = size; b->life = BOOM_LIFE;
}
void k_fx_scroll(int dx, int dy) {
    for (int i = 0; i < NSPARK; i++) { sp[i].x -= dx * 256; sp[i].y -= dy * 256; }
    for (int i = 0; i < NBOOM; i++) { bm[i].x -= dx; bm[i].y -= dy; }
}
void k_fx_clear(void) { memset(sp, 0, sizeof sp); memset(bm, 0, sizeof bm); K.shake = 0; }
void k_say(const char *msg, const char *sub, int frames, int col) {
    int i = 0; for (; msg && msg[i] && i < (int)sizeof K.msg - 1; i++) K.msg[i] = msg[i]; K.msg[i] = 0;
    i = 0; for (; sub && sub[i] && i < (int)sizeof K.sub - 1; i++) K.sub[i] = sub[i]; K.sub[i] = 0;
    K.msg_t = frames; K.msg_col = col;
}
void k_fx_init(u32 seed) { K.rng = seed * 2654435761u + 12345u; K.vrng = seed ^ 0x9e3779b9u; k_fx_clear(); }
void k_fx_frame(void) {
    if (K.shake > 0) K.shake--;
    if (K.msg_t > 0) K.msg_t--;
    for (int i = 0; i < NSPARK; i++) { Spark *s = &sp[i]; if (s->life <= 0) continue; s->life--; s->vy += s->grav; s->x += s->vx; s->y += s->vy; s->vx -= s->vx >> 6; s->vy -= s->vy >> 6; }
    for (int i = 0; i < NBOOM; i++) if (bm[i].life > 0) bm[i].life--;
}
void k_fx_lights(void) {
    for (int i = 0; i < NSPARK; i++) { Spark *s = &sp[i]; if (s->life > 0) k_emit(s->x >> 8, s->y >> 8, s->col, s->life > 30 ? 256 : s->life * 256 / 30); }
    for (int i = 0; i < NBOOM; i++) { Boom *b = &bm[i]; if (b->life <= 0) continue;
        int age = BOOM_LIFE - b->life, a = b->life * b->life * 256 / (BOOM_LIFE * BOOM_LIFE);
        if (age < 12) k_blob(b->x, b->y, C_BONE, (12 - age) * 80 * (b->size > 256 ? 256 : b->size) >> 8, 7);
        k_ring(b->x, b->y, (6 + age * 5) * b->size >> 8, b->col, a * 200 >> 8); }
}
void k_fx_sharp(double ms[6]) {
    char b[64], *e;
    for (int i = 0; i < NSPARK; i++) { Spark *s = &sp[i]; if (s->life <= 0) continue; int a = s->life > 30 ? 256 : s->life * 256 / 30, x = s->x >> 8, y = s->y >> 8;
        int r = k_col8(s->col, 0) * a >> 8, g = k_col8(s->col, 1) * a >> 8, bl = k_col8(s->col, 2) * a >> 8;
        k_px(x, y, r, g, bl); k_px(x + 1, y, r, g, bl); k_px(x, y + 1, r, g, bl); k_px(x + 1, y + 1, r, g, bl); }
    if (K.msg_t > 0) { int a = K.msg_t > 20 ? 255 : K.msg_t * 12; k_text_mid(1, 250, K.msg, K.msg_col, a); if (K.sub[0]) k_text_mid(0, 310, K.sub, C_BONE, a * 180 >> 8); }
    if (K.show_ms) { static double shown[6], sum[6]; static int n;
        for (int i = 0; i < 6; i++) sum[i] += ms[i]; if (++n == 30) { for (int i = 0; i < 6; i++) { shown[i] = sum[i] / 30; sum[i] = 0; } n = 0; }
        int tot = (int)((shown[0] + shown[1] + shown[2] + shown[3] + shown[4]) * 10 + 0.5);
        e = k_put(b, "FRAME "); e = k_num(e, tot / 10); *e++ = '.'; e = k_num(e, tot % 10); k_put(e, " MS OF 16.7"); k_text(0, 30, SH - 84, b, C_BONE, 230);
        if (shown[5] > 0) { int fps = (int)(10000.0 / shown[5] + 0.5); e = k_num(b, fps / 10); *e++ = '.'; e = k_num(e, fps % 10); k_put(e, " A SECOND"); k_text_right(0, SW - 30, SH - 84, b, C_BONE, 230); } }
}

// ---- the title screen
int k_menu_frame(const KMenu *m, int *sel) {
    int n = m->n + 1, hit = K.hit[0] | K.hit[1];
    if (hit & P_UP) { *sel = (*sel + n - 1) % n; k_snd(2, 0, 0, 30, 60, 128); }
    if (hit & P_DOWN) { *sel = (*sel + 1) % n; k_snd(2, 0, 0, 30, 60, 128); }
    if (hit & (P_ANY | P_START)) {
        k_snd(4, 660, 990, 160, 80, 128);
        if (*sel == m->n) { K.music ^= 1; k_save(); return -1; }
        return *sel;
    }
    return -1;
}
void k_menu_lights(const char *title) { k_glow_text(120, title, C_BONE, 250); }
void k_menu_sharp(const KMenu *m, int sel) {
    char b[32]; int n = m->n + 1, step = n <= 4 ? 56 : n == 5 ? 50 : 44, y0 = n <= 5 ? 310 : 296, hy = 584 - m->lift;
    if (hy < y0 + n * step + 10) hy = y0 + n * step + 10;          // a long list pushes the three lines of words down, never under it
    for (int i = 0; i < n; i++) {
        const char *s = i < m->n ? m->item[i] : (k_put(k_put(b, "MUSIC "), K.music ? "ON" : "OFF"), b);
        int y = y0 + i * step, on = i == sel, w = k_text_w(1, s);
        k_text_mid(1, y, s, on ? C_BONE : C_VIOLET, on ? 255 : 185);   // the rows not chosen still have to be read at a glance
        if (on) { int p = 6 + (int)((K.tick >> 3) & 3); k_dot((SW - w) / 2 - 20 - p + K.view_x, y + 24 + K.view_y, C_BONE, 256); k_dot((SW + w) / 2 + 20 + p + K.view_x, y + 24 + K.view_y, C_BONE, 256); }
    }
    k_text_mid(0, hy, sel < m->n ? m->hint[sel] : "THE MUSIC SWITCH", C_BONE, 170);
    if (m->line1) k_text_mid(0, hy + 40, m->line1, C_GREEN, 150);
    if (m->line2) k_text_mid(0, hy + 80, m->line2, C_VIOLET, 150);
}
int k_held_start(void) {
    static int held; held = ((K.pad[0] | K.pad[1]) & P_START) ? held + 1 : 0;
    return held == 90;
}
