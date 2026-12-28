// The engine: the libretro core and the drawing on the graphics chip. See eng.h for what a game sees.
// API: libretro.h; hardware rendering, https://docs.libretro.com/development/cores/opengl-cores/
// Test switches, all off unless set:
//   E_DEMO=1          ignore the sticks                      E_SEED=n    start from another shuffle
//   E_LOG=file        every ten seconds, where the time in a frame went (with none set: the game file's name + .log)
//   E_SHOT=frame:file[,frame:file]   save those frames as the chip drew them (PPM), read back from the chip
//   E_ELASTIC=1       turn the sound top-up on (off: see retro_run)
//   E_FRAMES=n        ask the frontend to close after n frames (for timing runs on the cabinet)
//   E_FINISH=1        wait for the chip at the end of each frame, so the drawing time includes its work
//   E_SIZE=800x600    draw the picture at this size for the run (RetroArch scales it to the screen)
//   E_TRACE=file      one line a frame: frame, ms since the last, ms in the core, lights, the chip's clock in MHz
//   E_TABLE=file      where the table of the five best is kept (default: the game file's name + .table)
//   E_WAV=file        the sound, raw 16-bit stereo at 44100   E_KEYS=frame:stick:bits[:frames],...  scripted presses
//   E_FAST=1          make each frame's lists but send only the frames E_SHOT asks for to the chip (long tuning runs on the PC)
// A frame on the chip:
//   1. every soft light, into a half-size picture (512 x 384);
//   2. that picture blurred across then down at quarter size (256 x 192), twice;
//   3. the screen: the soft light and its blur laid down in one pass, then the lines, the sparks and the words.
// Fragment shaders keep to what Mali-400 does well: texture coordinates come down from the vertex shader untouched
// and gl_FragColor is written once, whole (Mesa 25 has a blending fault otherwise; docs/CHIP.md).
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>
#include "libretro.h"
#include "gl.h"
#include "eng.h"
#include "font.h"

#define GL_DEF(ret, name, args) ret (*gl##name) args;
GL_LIST(GL_DEF)

#define MAXG 12000             // soft lights a frame
#define MAXS 16000             // sparks a frame
#define MAXL 6000              // lines a frame, each list
#define MAXT 1200              // letters a frame, each list
#define MAXL3 4000             // lines in the world a frame, each list
#define MAXF 12000             // faces a frame
#define MAXP 600               // pictures a frame, in the world and on the screen each
#define MAXSHEET 8
#define MAXSK 6000             // faces that wear a picture (triangles) a frame
#define NEARZ (E.nearz > 0 ? E.nearz : 0.4f)   // nothing nearer the eye than this is drawn; a game seen from far back sets E.nearz larger and gains depth to tell far things apart
#define AW 1024                // the picture of the letters
#define AH 512

Eng E;
static retro_environment_t env_cb; static retro_video_refresh_t video_cb; static retro_audio_sample_batch_t audio_cb;
static retro_input_poll_t poll_cb; static retro_input_state_t state_cb;
static struct retro_hw_render_callback hw;
static FILE *tlog, *wav, *trace; static int ready, failed, finish_each, end_at = -1, elastic = 0, fast; static unsigned run_no; static u32 seed = 1;
static struct { int at; char path[512]; } shots[8]; static int nshots;
static struct { unsigned at, len; int pad; u16 bits; } keys[64]; static int nkeys;

typedef struct { float x, y, size; u8 r, g, b, a; } PV;           // a light: 16 bytes
typedef struct { float x, y, u, v; u8 r, g, b, a; } QV;           // a corner of a line or a letter: 20 bytes
static PV gv[MAXG], sv[MAXS]; static int ng, ns;
static QV lg[MAXL * 4], ls[MAXL * 4], tg[MAXT * 4], ts[MAXT * 4]; static int nlg, nls, ntg, nts;
static struct { float u0, v0, u1, v1; } cell[3][128];             // where each letter sits in the picture of letters
typedef struct { float x, y, z; u16 u, v; u8 r, g, b, a; } Q3;    // a corner of a line in the world: 20 bytes
typedef struct { float x, y, z; u8 r, g, b, a; } F3;              // a corner of a face: 16 bytes
static Q3 lg3[MAXL3 * 4], ls3[MAXL3 * 4]; static F3 fv[MAXF * 3]; static int nlg3, nls3, nf, n3;
static float cam_x, cam_y, cam_z, cam_f = 512.0f, cam_h = SH / 2;
static struct { const u8 *px; int w, h, smooth, holes; GLuint tex; } sheet[MAXSHEET]; static int nsheet;      // holes: it has see-through dots
static struct { float z; int sheet; Q3 q[4]; } pw[MAXP]; static int npw;       // pictures in the world
static struct { int sheet; QV q[4]; } ps[MAXP]; static int nps;                // pictures on the screen
typedef struct { float x, y, z, w, u, v; u8 r, g, b, a, r2, g2, b2, mx; float u2, v2; } SK;     // a corner of a face that wears a picture: 40 bytes; w is how far it is from the eye; the picture is multiplied by r,g,b and r2,g2,b2 is added; a is how solid (laid-over faces only); u2, v2 and mx: a second place on the sheet and how much of it is mixed in (two-picture faces only)
#define MAXSKB 2400            // of them, those laid over what is already drawn (triangles) a frame
static SK skv[MAXSK * 3], skb[MAXSKB * 3], sks[MAXSK * 3]; static u8 sksheet[MAXSK], skbsheet[MAXSKB], skssheet[MAXSK]; static int nsk, nskb;      // sks: the solid ones put in order of sheet before they go to the chip

static GLuint p_point, p_quad, p_blur, p_mix, p_quad3, p_face, p_fade, p_pic3, p_cut3, p_pic2, p_skin, p_skin0, p_skin2, t_soft, t_hard, t_font, vbo, ibo, vbo_fs, fbo[4], ftex[4];
static GLint u_point_xf, u_point_scale, u_quad_xf, u_blur_step, u_mix_gain, u_mix_back, u_mix_a, u_mix_b, u_quad3_xf, u_face_xf, u_fade_gain, u_fade_bias, u_pic3_xf, u_cut3_xf, u_pic2_xf, u_skin_xf, u_skin0_xf, u_skin2_xf;
static const int fw[4] = { SW / 2, SW / 4, SW / 4, SW / 2 }, fh[4] = { SH / 2, SH / 4, SH / 4, SH / 2 };      // 0 the soft light, 1 and 2 its blur, 3 the soft light of the frame before (the trail)

static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
void e_note(const char *fmt, ...) { if (!tlog) return; va_list a; va_start(a, fmt); fprintf(tlog, "%u: ", E.tick); vfprintf(tlog, fmt, a); fputc('\n', tlog); fflush(tlog); va_end(a); }
u32 e_rnd(void) { seed = seed * 1664525u + 1013904223u; return seed >> 8; }

// ---- the lists
static inline void col(u8 *o, u32 rgb, float a) {
    if (a > 1.0f) a = 1.0f; if (a < 0) a = 0; int k = (int)(a * 256.0f);
    o[0] = (u8)(((rgb >> 16) & 255) * k >> 8); o[1] = (u8)(((rgb >> 8) & 255) * k >> 8); o[2] = (u8)((rgb & 255) * k >> 8); o[3] = 255;
}
void e_glow(float x, float y, float size, u32 rgb, float a) {
    if (ng >= MAXG || x < -size || x > SW + size || y < -size || y > SH + size) return;
    PV *p = &gv[ng++]; p->x = x; p->y = y; p->size = size > 200 ? 200 : size; col(&p->r, rgb, a);
}
void e_spark(float x, float y, float size, u32 rgb, float a) {
    if (ns >= MAXS || x < -size || x > SW + size || y < -size || y > SH + size) return;
    PV *p = &sv[ns++]; p->x = x; p->y = y; p->size = size > 100 ? 100 : size; col(&p->r, rgb, a);
}
void e_halo(float x, float y, float size, u32 rgb, float a) {    // a soft light laid straight on the screen, with no blur and no size limit: for a game that has turned the soft light's passes off
    float r = size * 0.5f; if (nls >= MAXL || x < -r || x > SW + r || y < -r || y > SH + r) return;
    QV *q = ls + 4 * nls++; q[0].x = x - r; q[0].y = y - r; q[0].u = 0; q[0].v = 0; q[1].x = x + r; q[1].y = y - r; q[1].u = 1; q[1].v = 0;
    q[2].x = x - r; q[2].y = y + r; q[2].u = 0; q[2].v = 1; q[3].x = x + r; q[3].y = y + r; q[3].u = 1; q[3].v = 1;
    for (int c = 0; c < 4; c++) col(&q[c].r, rgb, a);
}
static void quad_line(QV *q, float x0, float y0, float x1, float y1, float w, u32 rgb, float a) {
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy; if (l2 < 0.0001f) { dx = 1; dy = 0; l2 = 1; }
    float inv = 0.5f * w / __builtin_sqrtf(l2), nx = -dy * inv, ny = dx * inv;      // half the width to each side; square ends, so a chain of lines joins with no bright knots
    q[0].x = x0 + nx; q[0].y = y0 + ny; q[0].u = 0; q[0].v = 0.5f; q[1].x = x0 - nx; q[1].y = y0 - ny; q[1].u = 1; q[1].v = 0.5f;
    q[2].x = x1 + nx; q[2].y = y1 + ny; q[2].u = 0; q[2].v = 0.5f; q[3].x = x1 - nx; q[3].y = y1 - ny; q[3].u = 1; q[3].v = 0.5f;
    for (int c = 0; c < 4; c++) col(&q[c].r, rgb, a);
}
void e_line(float x0, float y0, float x1, float y1, float w, u32 rgb, float a, int glow) {
    float lo = x0 < x1 ? x0 : x1, hi = x0 < x1 ? x1 : x0, lo2 = y0 < y1 ? y0 : y1, hi2 = y0 < y1 ? y1 : y0;
    if (hi < -w || lo > SW + w || hi2 < -w || lo2 > SH + w) return;
    if (glow != 2 && nls < MAXL) quad_line(ls + 4 * nls++, x0, y0, x1, y1, w, rgb, a);
    if (glow && nlg < MAXL) quad_line(lg + 4 * nlg++, x0, y0, x1, y1, w * 2.5f + 6.0f, rgb, a);
}
static char keep_path[1040]; static int eng_two_sticks;
int e_keep_load(void *buf, int n) { if (!keep_path[0]) return 0; FILE *f = fopen(keep_path, "rb"); if (!f) return 0; int ok = fread(buf, 1, (size_t)n, f) == (size_t)n; fclose(f); return ok; }
void e_keep_save(const void *buf, int n) {                        // written whole to a new file and renamed, so a power cut leaves the old one
    if (!keep_path[0]) return; char tmp[1048]; snprintf(tmp, sizeof tmp, "%s.new", keep_path);
    FILE *f = fopen(tmp, "wb"); if (!f) return; int ok = fwrite(buf, 1, (size_t)n, f) == (size_t)n; ok &= fclose(f) == 0; if (ok) rename(tmp, keep_path); else remove(tmp);
}

// ---- the table: the five best scores, three letters each, kept between visits in a small file beside the game file
// (`<game file>.table`, or E_TABLE=file). The engine asks for the letters itself, over the game's own picture, and the
// game sees no stick or button until they are chosen. Nothing is taken or written in a demo.
#define TROWS 5
static struct { u32 magic; char last[4]; struct { char name[4]; int score; } row[TROWS]; } tb;
static char table_path[1040], tb_name[4]; static int tb_loaded, tb_on, tb_who, tb_at, tb_score, tb_rank, tb_idle, tb_rep, tb_new = -1, tb_t; static u16 tb_pad[2];
static void tb_load(void) {
    if (tb_loaded) return; tb_loaded = 1;
    FILE *f = table_path[0] ? fopen(table_path, "rb") : 0; int ok = f && fread(&tb, 1, sizeof tb, f) == sizeof tb; if (f) fclose(f);
    ok = ok && tb.magic == 0x45544231u && tb.last[3] == 0;
    for (int i = 0; ok && i < TROWS; i++) { if (tb.row[i].score < 0 || tb.row[i].name[3] || (i && tb.row[i].score > tb.row[i - 1].score)) ok = 0;
        for (int c = 0; c < 3; c++) { char ch = tb.row[i].name[c], l = tb.last[c]; if (!((ch >= 'A' && ch <= 'Z') || ch == '-' || (ch == 0 && !tb.row[i].score)) || l < 'A' || l > 'Z') ok = 0; } }
    if (!ok) { memset(&tb, 0, sizeof tb); tb.magic = 0x45544231u; memcpy(tb.last, "AAA", 4); }      // none yet, or a damaged one: begin afresh
}
static void tb_save(void) {
    if (!table_path[0] || E.demo) return; char tmp[1048]; snprintf(tmp, sizeof tmp, "%s.new", table_path);
    FILE *f = fopen(tmp, "wb"); if (!f) return; int ok = fwrite(&tb, 1, sizeof tb, f) == sizeof tb; ok &= fclose(f) == 0; if (ok) rename(tmp, table_path); else remove(tmp);
}
static int tb_rank_of(int score) { tb_load(); if (score <= 0) return -1; for (int i = 0; i < TROWS; i++) if (score > tb.row[i].score) return i; return -1; }
static void tb_put(int r, const char *name, int score) { for (int i = TROWS - 1; i > r; i--) tb.row[i] = tb.row[i - 1]; memcpy(tb.row[r].name, name, 3); tb.row[r].name[3] = 0; tb.row[r].score = score; }
void e_table_seed(int score) { tb_load(); if (!tb.row[0].score && score > 0 && !E.demo) { tb_put(0, "---", score); tb_save(); } }
int e_table_best(void) { tb_load(); return tb.row[0].score; }
int e_table_busy(void) { return tb_on; }
int e_table_take(int score, int who) {
    if (E.demo || tb_on) return 0; int r = tb_rank_of(score); if (r < 0) return 0;
    tb_on = 1; tb_who = who == 2 ? 2 : who & 1; tb_at = 0; tb_score = score; tb_rank = r; tb_idle = 0; tb_rep = 0; tb_t = 0; memcpy(tb_name, tb.last, 4); e_note("table: score %d takes place %d", score, r + 1); return 1;
}
static void tb_frame(void) {                                     // before the game's frame, while the letters are being chosen
    u16 pad = tb_who == 2 ? (u16)(E.pad[0] | E.pad[1]) : E.pad[tb_who], hit = tb_who == 2 ? (u16)(E.hit[0] | E.hit[1]) : E.hit[tb_who]; int done = 0; tb_t++; tb_idle = pad ? 0 : tb_idle + 1;
    int dir = ((pad & P_UP) != 0) - ((pad & P_DOWN) != 0);       // up is on through the letters, down is back
    if (dir) { if (tb_rep == 0 || (tb_rep > 18 && (tb_rep - 18) % 5 == 0)) { tb_name[tb_at] = (char)('A' + (tb_name[tb_at] - 'A' + dir + 26) % 26); e_snd(2, 1200, 1200, 30, 200, 128); } tb_rep++; } else tb_rep = 0;
    if (tb_t > 20) {                                             // not the press that ended the game
        if (hit & P_LEFT) { if (tb_at > 0) tb_at--; }
        else if (hit & (P_B1 | P_RIGHT)) { if (tb_at < 2) { tb_at++; e_snd(4, 660, 660, 60, 260, 128); } else if (hit & P_B1) done = 1; }
        if (hit & P_START) done = 1; }
    if (tb_idle > 1500) done = 1;                                // walked away: the letters as they stand
    if (done) { memcpy(tb.last, tb_name, 4); tb_put(tb_rank, tb_name, tb_score); tb_save(); tb_on = 0; tb_new = tb_rank; e_snd(4, 880, 1320, 220, 320, 128); e_note("table: %s %d in place %d", tb_name, tb_score, tb_rank + 1); }
    for (int k = 0; k < 2; k++) { tb_pad[k] = E.pad[k]; E.pad[k] = E.hit[k] = 0; }      // the game sees nothing meanwhile (retro_run puts the sticks back after its frame)
}
static void tb_draw(void) {                                      // after the game's own lists
    char b[64]; u32 gold = 0xffd060, bone = 0xf0e8d8; float y = 236;
    e_text_mid(1, 512, y, gold, 1.0f, 1, "A PLACE AMONG THE FIVE BEST");
    snprintf(b, sizeof b, "%s%d     PLACE %d", "SCORE ", tb_score, tb_rank + 1); e_text_mid(0, 512, y + 52, bone, 0.9f, 0, b);
    for (int i = 0; i < 3; i++) { char c[2] = { tb_name[i], 0 }; float cx = 512.0f + (float)(i - 1) * 124.0f; int on = i == tb_at;
        e_text_mid(2, cx, y + 104, on ? gold : bone, on ? 0.75f + 0.25f * sinf((float)tb_t * 0.2f) : 0.55f, on, c);
        if (on) e_line(cx - 46, y + 222, cx + 46, y + 222, 4, gold, 0.9f, 1); }
    e_text_mid(0, 512, y + 250, bone, 0.8f, 0, tb_at < 2 ? "STICK UP AND DOWN CHOOSES     BUTTON 1 TAKES THE LETTER" : "STICK UP AND DOWN CHOOSES     BUTTON 1 FINISHES");
    if (eng_two_sticks && tb_who < 2) e_text_mid(0, 512, y + 282, bone, 0.6f, 0, tb_who ? "PLAYER TWO" : "PLAYER ONE");
}
void e_table_draw(int size, float cx, float y, u32 rgb, float a) {
    tb_load(); if (!tb.row[0].score) return; size = e_clamp(size, 0, 1); float w = size ? 380.0f : 250.0f, pitch = size ? 44.0f : 27.0f; char b[24];
    e_text_mid(size, cx, y, rgb, a * 0.6f, 0, "THE FIVE BEST");
    for (int i = 0; i < TROWS && tb.row[i].score; i++) { float ry = y + pitch * (float)(i + 1) + 4, k = i == tb_new ? a * (0.8f + 0.2f * sinf((float)E.tick * 0.15f)) : a * (i ? 0.75f : 0.95f);
        snprintf(b, sizeof b, "%d", i + 1); e_text(size, cx - w * 0.5f, ry, rgb, k, 0, b); e_text(size, cx - w * 0.5f + (size ? 70.0f : 46.0f), ry, rgb, k, i == tb_new, tb.row[i].name);
        snprintf(b, sizeof b, "%d", tb.row[i].score); e_text(size, cx + w * 0.5f - (float)e_text_w(size, b), ry, rgb, k, 0, b); }
}
// ---- three dimensions
void e_cam(float x, float y, float z, float focal, float horizon) { cam_x = x; cam_y = y; cam_z = z; cam_f = focal; cam_h = horizon; }
int e_lines3(void) { return n3; }
int e_proj(float x, float y, float z, EP *p) {
    float dz = z - cam_z; if (dz < NEARZ) return 0;
    float k = cam_f / dz; p->x = SW / 2 + (x - cam_x) * k; p->y = cam_h - (y - cam_y) * k;
    p->zl = 1.0f - 2.0f * NEARZ / dz; p->zf = 1.0f - 2.0f * NEARZ / (dz * 1.02f + 0.04f);        // the chip's depth runs from -1 at the eye to 1 far away; a face sits a touch behind its edges
    return 1;
}
static void quad_line3(Q3 *q, const EP *a, const EP *b, float w, u32 rgb, float al) {
    float dx = b->x - a->x, dy = b->y - a->y, l2 = dx * dx + dy * dy; if (l2 < 0.0001f) { dx = 1; dy = 0; l2 = 1; }
    float inv = 0.5f * w / __builtin_sqrtf(l2), nx = -dy * inv, ny = dx * inv;
    q[0].x = a->x + nx; q[0].y = a->y + ny; q[0].z = a->zl; q[0].u = 0; q[1].x = a->x - nx; q[1].y = a->y - ny; q[1].z = a->zl; q[1].u = 65535;
    q[2].x = b->x + nx; q[2].y = b->y + ny; q[2].z = b->zl; q[2].u = 0; q[3].x = b->x - nx; q[3].y = b->y - ny; q[3].z = b->zl; q[3].u = 65535;
    col(&q[0].r, rgb, al); for (int c = 0; c < 4; c++) { q[c].v = 32768; if (c) memcpy(&q[c].r, &q[0].r, 4); }
}
void e_line_p(const EP *a, const EP *b, float w, u32 rgb, float al, int glow) {
    if ((a->x < -w && b->x < -w) || (a->x > SW + w && b->x > SW + w) || (a->y < -w && b->y < -w) || (a->y > SH + w && b->y > SH + w)) return;
    n3++;
    if (glow != 2 && nls3 < MAXL3) quad_line3(ls3 + 4 * nls3++, a, b, w, rgb, al);
    if (glow && nlg3 < MAXL3) quad_line3(lg3 + 4 * nlg3++, a, b, w * 2.5f + 6.0f, rgb, al);
}
void e_halo3(float x, float y, float z, float size, u32 rgb, float a) {      // a soft light at a place in the world, `size` across there, hidden by whatever stands nearer than it
    float dz = z - cam_z; if (dz < NEARZ || nls3 >= MAXL3) return;
    float k = cam_f / dz, r = size * 0.5f * k; if (r > 380) r = 380;
    float px = SW / 2 + (x - cam_x) * k, py = cam_h - (y - cam_y) * k; if (px < -r || px > SW + r || py < -r || py > SH + r) return;
    float dn = dz - size * 0.4f; if (dn < NEARZ * 1.05f) dn = NEARZ * 1.05f;      // brought towards the eye by most of its own radius, so the wall it hangs on does not cut it in half
    float zl = 1.0f - 2.0f * NEARZ / dn; Q3 *q = ls3 + 4 * nls3++;
    for (int c = 0; c < 4; c++) { q[c].x = px + ((c & 1) ? r : -r); q[c].y = py + ((c & 2) ? r : -r); q[c].z = zl; q[c].u = (c & 1) ? 65535 : 0; q[c].v = (c & 2) ? 65535 : 0; col(&q[c].r, rgb, a); }
}
void e_line3(float x0, float y0, float z0, float x1, float y1, float z1, float w, u32 rgb, float al, int glow) {
    float a = z0 - cam_z, b = z1 - cam_z, t; EP p, q;
    if (a < NEARZ && b < NEARZ) return;
    if (a < NEARZ) { t = (NEARZ - a) / (b - a); x0 += (x1 - x0) * t; y0 += (y1 - y0) * t; z0 = cam_z + NEARZ; }
    else if (b < NEARZ) { t = (NEARZ - b) / (a - b); x1 += (x0 - x1) * t; y1 += (y0 - y1) * t; z1 = cam_z + NEARZ; }
    if (e_proj(x0, y0, z0, &p) && e_proj(x1, y1, z1, &q)) e_line_p(&p, &q, w, rgb, al, glow);
}
void e_tri_p(const EP *a, const EP *b, const EP *c, u32 rgb) {
    if (nf >= MAXF) return;
    F3 *f = fv + 3 * nf++; const EP *v[3] = { a, b, c };
    for (int k = 0; k < 3; k++) { f[k].x = v[k]->x; f[k].y = v[k]->y; f[k].z = v[k]->zf; f[k].r = (u8)(rgb >> 16); f[k].g = (u8)(rgb >> 8); f[k].b = (u8)rgb; f[k].a = 255; }
}
int e_faces(void) { return nf; }
void e_face3(const float (*v)[3], int n, u32 rgb) {             // cut where it passes the eye (one plane), then a fan of triangles
    float c[8][3]; int m = 0; if (n < 3 || n > 6) return;
    for (int i = 0; i < n; i++) { const float *a = v[i], *b = v[(i + 1) % n]; float da = a[2] - cam_z - NEARZ, db = b[2] - cam_z - NEARZ;
        if (da >= 0) { c[m][0] = a[0]; c[m][1] = a[1]; c[m][2] = a[2]; m++; }
        if ((da >= 0) != (db >= 0)) { float t = da / (da - db); c[m][0] = a[0] + (b[0] - a[0]) * t; c[m][1] = a[1] + (b[1] - a[1]) * t; c[m][2] = cam_z + NEARZ; m++; } }
    if (m < 3) return;
    EP p[8]; for (int i = 0; i < m; i++) { float dz = c[i][2] - cam_z; if (dz < NEARZ) dz = NEARZ; float k = cam_f / dz;
        p[i].x = SW / 2 + (c[i][0] - cam_x) * k; p[i].y = cam_h - (c[i][1] - cam_y) * k; p[i].zl = p[i].zf = 1.0f - 2.0f * NEARZ / dz; }
    float lo = p[0].x, hi = p[0].x, lo2 = p[0].y, hi2 = p[0].y; for (int i = 1; i < m; i++) { if (p[i].x < lo) lo = p[i].x; if (p[i].x > hi) hi = p[i].x; if (p[i].y < lo2) lo2 = p[i].y; if (p[i].y > hi2) hi2 = p[i].y; }
    if (hi < 0 || lo > SW || hi2 < 0 || lo2 > SH) return;
    for (int i = 1; i + 1 < m; i++) e_tri_p(&p[0], &p[i], &p[i + 1], rgb);
}
// A face in the world that wears part of a sheet. The engine works out where each corner falls on the screen, so the
// chip would stretch the picture evenly across the screen and it would swim on a face that leans away. Each corner
// therefore also carries its distance from the eye (w), and the chip is handed the corner already multiplied by it:
// the chip divides it out again and, in doing so, lays the picture on in true perspective.
// https://registry.khronos.org/OpenGL/specs/es/2.0/es_full_spec_2.0.pdf (3.5.1, perspective-correct interpolation)
// `clear` is how much of the face shows through the haze: 1 all of it, 0 none, when it is the colour of nothing (E.back).
static inline void tint4(u8 *o, u32 rgb, float a);
static void skin_put(int sh, const float (*v)[3], const float (*uv)[2], const float (*uvb)[2], const float *mixw, int n, const u32 *tint, const float *clear, const float *solid) {
    float c[6][15]; int m = 0; if (n < 3 || n > 4 || sh < 0 || sh >= nsheet) return;
    float fog[3] = { (float)((E.back >> 16) & 255), (float)((E.back >> 8) & 255), (float)(E.back & 255) }, a[4][15];
    for (int i = 0; i < n; i++) { float cl = clear[i] < 0 ? 0 : clear[i] > 1 ? 1 : clear[i]; u32 t = tint[i];           // each corner: place, place on the sheet, what the picture is multiplied by, how solid, what is added, the second place and its share
        a[i][0] = v[i][0]; a[i][1] = v[i][1]; a[i][2] = v[i][2]; a[i][3] = uv[i][0]; a[i][4] = uv[i][1];
        a[i][5] = (float)((t >> 16) & 255) * cl; a[i][6] = (float)((t >> 8) & 255) * cl; a[i][7] = (float)(t & 255) * cl; a[i][8] = solid ? solid[i] * 255.0f : 255.0f;
        a[i][9] = fog[0] * (1 - cl); a[i][10] = fog[1] * (1 - cl); a[i][11] = fog[2] * (1 - cl);
        a[i][12] = uvb ? uvb[i][0] : 0; a[i][13] = uvb ? uvb[i][1] : 0; a[i][14] = uvb ? mixw[i] * 255.0f : 0; }
    for (int i = 0; i < n; i++) { int j = (i + 1) % n; float da = a[i][2] - cam_z - NEARZ, db = a[j][2] - cam_z - NEARZ;
        if (da >= 0) { memcpy(c[m], a[i], sizeof c[0]); m++; }
        if ((da >= 0) != (db >= 0)) { float t = da / (da - db); for (int k = 0; k < 15; k++) c[m][k] = a[i][k] + (a[j][k] - a[i][k]) * t; c[m][2] = cam_z + NEARZ; m++; } }
    if (m < 3) return;
    SK p[6]; float su = 1.0f / (float)sheet[sh].w, sv2 = 1.0f / (float)sheet[sh].h, lo = 1e9f, hi = -1e9f, lo2 = 1e9f, hi2 = -1e9f;
    for (int i = 0; i < m; i++) { float dz = c[i][2] - cam_z; if (dz < NEARZ) dz = NEARZ; float k = cam_f / dz;
        p[i].x = SW / 2 + (c[i][0] - cam_x) * k; p[i].y = cam_h - (c[i][1] - cam_y) * k; p[i].z = 1.0f - 2.0f * NEARZ / dz; p[i].w = dz;
        p[i].u = c[i][3] * su; p[i].v = c[i][4] * sv2; p[i].r = (u8)c[i][5]; p[i].g = (u8)c[i][6]; p[i].b = (u8)c[i][7]; p[i].a = (u8)(c[i][8] < 0 ? 0 : c[i][8] > 255 ? 255 : c[i][8]);
        p[i].r2 = (u8)c[i][9]; p[i].g2 = (u8)c[i][10]; p[i].b2 = (u8)c[i][11]; p[i].u2 = c[i][12] * su; p[i].v2 = c[i][13] * sv2; p[i].mx = (u8)(c[i][14] < 0 ? 0 : c[i][14] > 255 ? 255 : c[i][14]);
        if (p[i].x < lo) lo = p[i].x; if (p[i].x > hi) hi = p[i].x; if (p[i].y < lo2) lo2 = p[i].y; if (p[i].y > hi2) hi2 = p[i].y; }
    if (hi < 0 || lo > SW || hi2 < 0 || lo2 > SH) return;
    u8 tag = (u8)(sh | (uvb ? 0x80 : 0));
    if (solid) for (int i = 1; i + 1 < m && nskb < MAXSKB; i++) { SK *o = skb + 3 * nskb; o[0] = p[0]; o[1] = p[i]; o[2] = p[i + 1]; skbsheet[nskb++] = tag; }
    else for (int i = 1; i + 1 < m && nsk < MAXSK; i++) { SK *o = skv + 3 * nsk; o[0] = p[0]; o[1] = p[i]; o[2] = p[i + 1]; sksheet[nsk++] = tag; }
}
void e_skin3v(int sh, const float (*v)[3], const float (*uv)[2], int n, const u32 *tint, const float *clear, const float *solid) { skin_put(sh, v, uv, 0, 0, n, tint, clear, solid); }
void e_skin3m(int sh, const float (*v)[3], const float (*uv)[2], const float (*uvb)[2], const float *mixw, int n, const u32 *tint, const float *clear) { skin_put(sh, v, uv, uvb, mixw, n, tint, clear, 0); }
void e_skin3(int sh, const float (*v)[3], const float (*uv)[2], int n, u32 tint, float clear) { u32 t[4] = { tint, tint, tint, tint }; float c[4] = { clear, clear, clear, clear }; e_skin3v(sh, v, uv, n, t, c, 0); }
int e_skins(void) { return nsk + nskb; }
int e_sheet(const u8 *rgba, int w, int h, int smooth) { if (nsheet >= MAXSHEET) return -1; sheet[nsheet].px = rgba; sheet[nsheet].w = w; sheet[nsheet].h = h; sheet[nsheet].smooth = smooth; sheet[nsheet].tex = 0; return nsheet++; }
static inline void tint4(u8 *o, u32 rgb, float a) { if (a > 1) a = 1; if (a < 0) a = 0; o[0] = (u8)(rgb >> 16); o[1] = (u8)(rgb >> 8); o[2] = (u8)rgb; o[3] = (u8)(a * 255.0f); }
void e_pic3(int sh, float u0, float v0, float u1, float v1, float x, float y, float z, float w, float h, u32 tint, float a) {
    float dz = z - cam_z; if (npw >= MAXP || sh < 0 || sh >= nsheet || dz < NEARZ) return;
    float k = cam_f / dz, cx = SW / 2 + (x - cam_x) * k, y1 = cam_h - (y - cam_y) * k, hw2 = w * k * 0.5f, y0 = y1 - h * k, zz = 1.0f - 2.0f * NEARZ / dz;
    if (cx + hw2 < 0 || cx - hw2 > SW || y1 < 0 || y0 > SH) return;
    float su = 65535.0f / (float)sheet[sh].w, sv2 = 65535.0f / (float)sheet[sh].h; Q3 *q = pw[npw].q; pw[npw].z = dz; pw[npw].sheet = sh; npw++;
    q[0].x = cx - hw2; q[0].y = y0; q[0].u = (u16)(u0 * su); q[0].v = (u16)(v0 * sv2); q[1].x = cx + hw2; q[1].y = y0; q[1].u = (u16)(u1 * su); q[1].v = (u16)(v0 * sv2);
    q[2].x = cx - hw2; q[2].y = y1; q[2].u = (u16)(u0 * su); q[2].v = (u16)(v1 * sv2); q[3].x = cx + hw2; q[3].y = y1; q[3].u = (u16)(u1 * su); q[3].v = (u16)(v1 * sv2);
    for (int c = 0; c < 4; c++) { q[c].z = zz; tint4(&q[c].r, tint, a); }
}
void e_pic(int sh, float u0, float v0, float u1, float v1, float x, float y, float w, float h, u32 tint, float a) {
    if (nps >= MAXP || sh < 0 || sh >= nsheet) return;
    float su = 1.0f / (float)sheet[sh].w, sv2 = 1.0f / (float)sheet[sh].h; QV *q = ps[nps].q; ps[nps].sheet = sh; nps++;
    q[0].x = x; q[0].y = y; q[0].u = u0 * su; q[0].v = v0 * sv2; q[1].x = x + w; q[1].y = y; q[1].u = u1 * su; q[1].v = v0 * sv2;
    q[2].x = x; q[2].y = y + h; q[2].u = u0 * su; q[2].v = v1 * sv2; q[3].x = x + w; q[3].y = y + h; q[3].u = u1 * su; q[3].v = v1 * sv2;
    for (int c = 0; c < 4; c++) tint4(&q[c].r, tint, a);
}
static const Glyph *glyph(int size, char ch) {
    const Glyph *g = size == 0 ? GLYPH0 : size == 1 ? GLYPH1 : GLYPH2; int n = (int)(size == 0 ? sizeof GLYPH0 / sizeof *g : size == 1 ? sizeof GLYPH1 / sizeof *g : sizeof GLYPH2 / sizeof *g);
    for (int i = 0; i < n; i++) if (g[i].ch == (u8)ch) return &g[i];
    return 0;
}
int e_text_w(int size, const char *s) { int w = 0; for (; *s; s++) { const Glyph *g = glyph(size, *s); if (g) w += g->adv; } return w; }
void e_text(int size, float x, float y, u32 rgb, float a, int glow, const char *s) {
    size = e_clamp(size, 0, 2);
    for (; *s; s++) { const Glyph *g = glyph(size, *s); if (!g) continue;
        if (g->w && g->h) for (int pass = 0; pass < 2; pass++) {
            QV *q; if (pass == 0) { if (glow == 2 || nts >= MAXT) continue; q = ts + 4 * nts++; } else { if (!glow || ntg >= MAXT) continue; q = tg + 4 * ntg++; }
            float x0 = x + g->ox, y0 = y + g->oy, x1 = x0 + g->w, y1 = y0 + g->h; int c = (u8)*s & 127;
            q[0].x = x0; q[0].y = y0; q[0].u = cell[size][c].u0; q[0].v = cell[size][c].v0; q[1].x = x1; q[1].y = y0; q[1].u = cell[size][c].u1; q[1].v = cell[size][c].v0;
            q[2].x = x0; q[2].y = y1; q[2].u = cell[size][c].u0; q[2].v = cell[size][c].v1; q[3].x = x1; q[3].y = y1; q[3].u = cell[size][c].u1; q[3].v = cell[size][c].v1;
            for (int k = 0; k < 4; k++) col(&q[k].r, rgb, a);
        }
        x += g->adv; }
}
void e_text_mid(int size, float cx, float y, u32 rgb, float a, int glow, const char *s) { e_text(size, cx - e_text_w(size, s) * 0.5f, y, rgb, a, glow, s); }

// ---- shaders
static const char *VS_POINT =
    "attribute vec2 aPos; attribute float aSize; attribute vec4 aCol; uniform vec4 uXf; uniform float uScale; varying vec4 vCol;\n"
    "void main(){ vCol=aCol; gl_PointSize=aSize*uScale; gl_Position=vec4(aPos*uXf.xy+uXf.zw,0.0,1.0); }\n";
static const char *FS_POINT =
    "precision mediump float; uniform sampler2D uTex; varying vec4 vCol;\n"
    "void main(){ gl_FragColor=vCol*texture2D(uTex,gl_PointCoord).r; }\n";
static const char *VS_QUAD =
    "attribute vec2 aPos; attribute vec2 aUV; attribute vec4 aCol; uniform vec4 uXf; varying vec2 vUV; varying vec4 vCol;\n"
    "void main(){ vUV=aUV; vCol=aCol; gl_Position=vec4(aPos*uXf.xy+uXf.zw,0.0,1.0); }\n";
static const char *FS_QUAD =
    "precision mediump float; uniform sampler2D uTex; varying vec2 vUV; varying vec4 vCol;\n"
    "void main(){ gl_FragColor=vCol*texture2D(uTex,vUV).r; }\n";
static const char *VS_BLUR =       // five reads that stand for nine, by reading between texels
    "attribute vec2 aPos; attribute vec2 aUV; uniform vec2 uStep; varying vec2 v0; varying vec2 v1; varying vec2 v2; varying vec2 v3; varying vec2 v4;\n"
    "void main(){ v0=aUV; v1=aUV+uStep*1.3846; v2=aUV-uStep*1.3846; v3=aUV+uStep*3.2308; v4=aUV-uStep*3.2308; gl_Position=vec4(aPos,0.0,1.0); }\n";
static const char *FS_BLUR =
    "precision mediump float; uniform sampler2D uTex; varying vec2 v0; varying vec2 v1; varying vec2 v2; varying vec2 v3; varying vec2 v4;\n"
    "void main(){ gl_FragColor=texture2D(uTex,v0)*0.2270+(texture2D(uTex,v1)+texture2D(uTex,v2))*0.3162+(texture2D(uTex,v3)+texture2D(uTex,v4))*0.0703; }\n";
static const char *VS_MIX =
    "attribute vec2 aPos; attribute vec2 aUV; varying vec2 vUV; void main(){ vUV=aUV; gl_Position=vec4(aPos,0.0,1.0); }\n";
static const char *FS_MIX =        // the soft light as drawn, its blur and the colour of nothing, in one pass over the screen
    "precision mediump float; uniform sampler2D uA; uniform sampler2D uB; uniform vec4 uGain; uniform vec4 uBack; varying vec2 vUV;\n"
    "void main(){ gl_FragColor=texture2D(uA,vUV)*uGain.x+texture2D(uB,vUV)*uGain.y+uBack; }\n";

static const char *VS_QUAD3 =      // a line in the world: as VS_QUAD, with the depth the processor worked out
    "attribute vec3 aPos; attribute vec2 aUV; attribute vec4 aCol; uniform vec4 uXf; varying vec2 vUV; varying vec4 vCol;\n"
    "void main(){ vUV=aUV; vCol=aCol; gl_Position=vec4(aPos.xy*uXf.xy+uXf.zw,aPos.z,1.0); }\n";
static const char *VS_FACE =
    "attribute vec3 aPos; attribute vec4 aCol; uniform vec4 uXf; varying vec4 vCol;\n"
    "void main(){ vCol=aCol; gl_Position=vec4(aPos.xy*uXf.xy+uXf.zw,aPos.z,1.0); }\n";
static const char *FS_FACE =
    "precision mediump float; varying vec4 vCol; void main(){ gl_FragColor=vCol; }\n";
static const char *VS_SKIN =       // a face that wears a picture: the corner is multiplied by its distance, which the chip divides out again
    "attribute vec4 aPos; attribute vec2 aUV; attribute vec4 aCol; attribute vec4 aAdd; uniform vec4 uXf; varying vec2 vUV; varying vec4 vCol; varying vec3 vAdd;\n"
    "void main(){ vUV=aUV; vCol=aCol; vAdd=aAdd.rgb; gl_Position=vec4((aPos.xy*uXf.xy+uXf.zw)*aPos.w,aPos.z*aPos.w,aPos.w); }\n";
static const char *FS_SKIN =       // the picture times the corner's colour plus the corner's haze; see-through dots thrown away
    "precision mediump float; uniform sampler2D uTex; varying vec2 vUV; varying vec4 vCol; varying vec3 vAdd;\n"
    "void main(){ vec4 t=texture2D(uTex,vUV); if(t.a<0.5) discard; gl_FragColor=vec4(t.rgb*vCol.rgb+vAdd,vCol.a); }\n";
static const char *VS_SKIN2 =      // a face that wears two pictures mixed: the second place on the sheet and its share ride with each corner
    "attribute vec4 aPos; attribute vec2 aUV; attribute vec4 aCol; attribute vec4 aAdd; attribute vec2 aUV2; uniform vec4 uXf; varying vec2 vUV; varying vec2 vUV2; varying vec4 vCol; varying vec4 vAdd;\n"
    "void main(){ vUV=aUV; vUV2=aUV2; vCol=aCol; vAdd=aAdd; gl_Position=vec4((aPos.xy*uXf.xy+uXf.zw)*aPos.w,aPos.z*aPos.w,aPos.w); }\n";
static const char *FS_SKIN2 =
    "precision mediump float; uniform sampler2D uTex; varying vec2 vUV; varying vec2 vUV2; varying vec4 vCol; varying vec4 vAdd;\n"
    "void main(){ gl_FragColor=vec4(mix(texture2D(uTex,vUV).rgb,texture2D(uTex,vUV2).rgb,vAdd.a)*vCol.rgb+vAdd.rgb,vCol.a); }\n";
static const char *FS_SKIN0 =      // the same for a sheet with no see-through dots: nothing to throw away, which is cheaper for the chip
    "precision mediump float; uniform sampler2D uTex; varying vec2 vUV; varying vec4 vCol; varying vec3 vAdd;\n"
    "void main(){ gl_FragColor=vec4(texture2D(uTex,vUV).rgb*vCol.rgb+vAdd,vCol.a); }\n";
static const char *FS_FADE =       // a dimmed copy; the little taken off lets a trail reach black in 8-bit colour
    "precision mediump float; uniform sampler2D uTex; uniform vec4 uGain; uniform vec4 uBias; varying vec2 vUV;\n"
    "void main(){ gl_FragColor=texture2D(uTex,vUV)*uGain-uBias; }\n";

static const char *FS_PIC =        // a picture in its own colours, tinted; how solid each dot is rides in the fourth number
    "precision mediump float; uniform sampler2D uTex; varying vec2 vUV; varying vec4 vCol;\n"
    "void main(){ gl_FragColor=texture2D(uTex,vUV)*vCol; }\n";
static const char *FS_CUT =        // the same with its see-through dots thrown away, so it can write depth and needs no order
    "precision mediump float; uniform sampler2D uTex; varying vec2 vUV; varying vec4 vCol;\n"
    "void main(){ vec4 t=texture2D(uTex,vUV); if(t.a<0.5) discard; gl_FragColor=t*vCol; }\n";

static GLuint shader(GLenum kind, const char *src, const char *what) {
    GLuint s = glCreateShader(kind); GLint ok = 0; char msg[1024] = "";
    glShaderSource(s, 1, &src, 0); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { glGetShaderInfoLog(s, sizeof msg, 0, msg); fprintf(stderr, "%s: shader failed (%s): %s\n", eng_game.name, what, msg); e_note("SHADER FAILED (%s): %s", what, msg); failed = 1; }
    return s;
}
static GLuint program(const char *vs, const char *fs, const char *what, const char *attr1) {
    GLuint p = glCreateProgram(); GLint ok = 0; char msg[1024] = "";
    glAttachShader(p, shader(GL_VERTEX_SHADER, vs, what)); glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs, what));
    glBindAttribLocation(p, 0, "aPos"); glBindAttribLocation(p, 1, attr1); glBindAttribLocation(p, 2, "aCol"); glBindAttribLocation(p, 3, "aAdd"); glBindAttribLocation(p, 4, "aUV2");
    glLinkProgram(p); glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { glGetProgramInfoLog(p, sizeof msg, 0, msg); fprintf(stderr, "%s: link failed (%s): %s\n", eng_game.name, what, msg); e_note("LINK FAILED (%s): %s", what, msg); failed = 1; }
    return p;
}
static GLuint lum_texture(const u8 *px, int w, int h) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, w, h, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

static void context_reset(void) {
#define GL_LOAD(ret, name, args) gl##name = (ret (*) args)hw.get_proc_address("gl" #name); if (!gl##name) { fprintf(stderr, "missing gl" #name "\n"); failed = 1; }
    GL_LIST(GL_LOAD)
    if (failed) return;
    e_note("chip: %s, %s", (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION));
    p_point = program(VS_POINT, FS_POINT, "point", "aSize"); p_quad = program(VS_QUAD, FS_QUAD, "quad", "aUV");
    p_blur = program(VS_BLUR, FS_BLUR, "blur", "aUV"); p_mix = program(VS_MIX, FS_MIX, "mix", "aUV");
    u_point_xf = glGetUniformLocation(p_point, "uXf"); u_point_scale = glGetUniformLocation(p_point, "uScale");
    u_quad_xf = glGetUniformLocation(p_quad, "uXf"); u_blur_step = glGetUniformLocation(p_blur, "uStep");
    u_mix_gain = glGetUniformLocation(p_mix, "uGain"); u_mix_back = glGetUniformLocation(p_mix, "uBack");
    u_mix_a = glGetUniformLocation(p_mix, "uA"); u_mix_b = glGetUniformLocation(p_mix, "uB");
    p_quad3 = program(VS_QUAD3, FS_QUAD, "quad3", "aUV"); p_face = program(VS_FACE, FS_FACE, "face", "aUV"); p_fade = program(VS_MIX, FS_FADE, "fade", "aUV");
    u_quad3_xf = glGetUniformLocation(p_quad3, "uXf"); u_face_xf = glGetUniformLocation(p_face, "uXf");
    u_fade_gain = glGetUniformLocation(p_fade, "uGain"); u_fade_bias = glGetUniformLocation(p_fade, "uBias");
    if (nsheet) { p_pic3 = program(VS_QUAD3, FS_PIC, "pic3", "aUV"); p_cut3 = program(VS_QUAD3, FS_CUT, "cut3", "aUV"); p_pic2 = program(VS_QUAD, FS_PIC, "pic2", "aUV");
        u_pic3_xf = glGetUniformLocation(p_pic3, "uXf"); u_cut3_xf = glGetUniformLocation(p_cut3, "uXf"); u_pic2_xf = glGetUniformLocation(p_pic2, "uXf");
        p_skin = program(VS_SKIN, FS_SKIN, "skin", "aUV"); u_skin_xf = glGetUniformLocation(p_skin, "uXf");
        p_skin0 = program(VS_SKIN, FS_SKIN0, "skin0", "aUV"); u_skin0_xf = glGetUniformLocation(p_skin0, "uXf");
        p_skin2 = program(VS_SKIN2, FS_SKIN2, "skin2", "aUV"); u_skin2_xf = glGetUniformLocation(p_skin2, "uXf"); }
    for (int k = 0; k < nsheet; k++) { int f = sheet[k].smooth ? GL_LINEAR : GL_NEAREST;
        glGenTextures(1, &sheet[k].tex); glBindTexture(GL_TEXTURE_2D, sheet[k].tex); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        sheet[k].holes = 0; for (int i = 0, n = sheet[k].w * sheet[k].h; i < n; i++) if (sheet[k].px[i * 4 + 3] < 128) { sheet[k].holes = 1; break; }
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, sheet[k].w, sheet[k].h, 0, GL_RGBA, GL_UNSIGNED_BYTE, sheet[k].px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
        // No smaller copies for far away (mipmaps): tried on the cabinet on 26 Dec 2026, made by the chip and made here, and both drew the
        // sheet smeared and its cut-out parts missing under Lima (docs/CHIP.md). Without them it draws right.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }

    // two round spots every light is drawn from, 64 across, brightness only: a soft one and one with a hot heart
    static u8 soft[64 * 64], hard[64 * 64];
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        float dx = (x - 31.5f) / 31.5f, dy = (y - 31.5f) / 31.5f, d = dx * dx + dy * dy, a = d >= 1 ? 0 : (1 - d) * (1 - d), h = d >= 1 ? 0 : (1 - d);
        h = h * h * h * 0.6f + (d < 0.16f ? 0.4f * (1 - d / 0.16f) : 0); if (h > 1) h = 1;
        soft[y * 64 + x] = (u8)(a * 255); hard[y * 64 + x] = (u8)(h * 255);
    }
    t_soft = lum_texture(soft, 64, 64); t_hard = lum_texture(hard, 64, 64);

    // the letters: three sizes of the one typeface (Megrim, SIL Open Font Licence, as the Lightbox kit uses), laid out in rows
    static u8 atlas[AW * AH]; memset(atlas, 0, sizeof atlas); int px = 1, py = 1, row = 0;
    for (int size = 0; size < 3; size++) {
        const Glyph *g = size == 0 ? GLYPH0 : size == 1 ? GLYPH1 : GLYPH2; const u8 *pix = size == 0 ? FONT0 : size == 1 ? FONT1 : FONT2;
        int n = (int)(size == 0 ? sizeof GLYPH0 / sizeof *g : size == 1 ? sizeof GLYPH1 / sizeof *g : sizeof GLYPH2 / sizeof *g);
        for (int i = 0; i < n; i++) { if (!g[i].w || !g[i].h) continue;
            if (px + g[i].w + 1 > AW) { px = 1; py += row + 1; row = 0; }
            if (py + g[i].h + 1 > AH) { fprintf(stderr, "%s: the letters do not fit their picture\n", eng_game.name); failed = 1; break; }
            for (int v = 0; v < g[i].h; v++) memcpy(atlas + (py + v) * AW + px, pix + g[i].off + v * g[i].w, g[i].w);
            int c = g[i].ch & 127; cell[size][c].u0 = (float)px / AW; cell[size][c].v0 = (float)py / AH; cell[size][c].u1 = (float)(px + g[i].w) / AW; cell[size][c].v1 = (float)(py + g[i].h) / AH;
            px += g[i].w + 1; if (g[i].h > row) row = g[i].h; }
    }
    t_font = lum_texture(atlas, AW, AH);

    glGenBuffers(1, &vbo); glGenBuffers(1, &ibo); glGenBuffers(1, &vbo_fs);
    static u16 idx[MAXL * 6];
    for (int q = 0; q < MAXL; q++) { u16 *i = idx + q * 6, b = (u16)(q * 4); i[0] = b; i[1] = b + 1; i[2] = b + 2; i[3] = b + 2; i[4] = b + 1; i[5] = b + 3; }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof idx, idx, GL_STATIC_DRAW);
    static const float fs[] = { -1, -1, 0, 0,  1, -1, 1, 0,  -1, 1, 0, 1,  1, 1, 1, 1 };
    glBindBuffer(GL_ARRAY_BUFFER, vbo_fs); glBufferData(GL_ARRAY_BUFFER, sizeof fs, fs, GL_STATIC_DRAW);

    GLuint zb = 0;
    if (eng_game.depth) { glGenRenderbuffers(1, &zb); glBindRenderbuffer(GL_RENDERBUFFER, zb); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, fw[0], fh[0]); }
    glGenFramebuffers(4, fbo); glGenTextures(4, ftex);
    for (int k = 0; k < 4; k++) {
        glBindTexture(GL_TEXTURE_2D, ftex[k]); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, fw[k], fh[k], 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo[k]); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ftex[k], 0);
        if (zb && (k == 0 || k == 3)) glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, zb);      // the two soft-light pictures share one depth buffer
        glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "%s: the chip refused a render target\n", eng_game.name); failed = 1; }
    }
    e_note("set up, gl error 0x%x%s", glGetError(), failed ? ", FAILED" : "");
    ready = !failed;
}
static void context_destroy(void) { ready = 0; }

// ---- drawing the lists
static int RW = SW, RH = SH;      // the size the picture is really drawn at (EngGame.w and .h, or E_SIZE=800x600 for a test); everything is still asked for in SW x SH measure and RetroArch scales the result to the screen
static void xf(GLint u) { glUniform4f(u, 2.0f / SW, -2.0f / SH, -1.0f, 1.0f); }          // screen pixels, y down, to the chip's own square
static void points(const PV *v, int n, GLuint tex, float scale) {
    if (!n) return;
    glUseProgram(p_point); xf(u_point_xf); glUniform1f(u_point_scale, scale);
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)n * sizeof(PV)), v, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(PV), (void *)0); glVertexAttribPointer(1, 1, GL_FLOAT, 0, sizeof(PV), (void *)8);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(PV), (void *)12);
    glBindTexture(GL_TEXTURE_2D, tex); glDrawArrays(GL_POINTS, 0, n);
}
static void quads(const QV *v, int n, GLuint tex) {
    if (!n) return;
    glUseProgram(p_quad); xf(u_quad_xf);
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)n * 4 * sizeof(QV)), v, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(QV), (void *)0); glVertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(QV), (void *)8);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(QV), (void *)16);
    glBindTexture(GL_TEXTURE_2D, tex); glDrawElements(GL_TRIANGLES, n * 6, GL_UNSIGNED_SHORT, 0);
}
static void quads3(const Q3 *v, int n) {
    if (!n) return;
    glUseProgram(p_quad3); xf(u_quad3_xf);
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)n * 4 * sizeof(Q3)), v, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(Q3), (void *)0); glVertexAttribPointer(1, 2, GL_UNSIGNED_SHORT, 1, sizeof(Q3), (void *)12);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(Q3), (void *)16);
    glBindTexture(GL_TEXTURE_2D, t_soft); glDrawElements(GL_TRIANGLES, n * 6, GL_UNSIGNED_SHORT, 0);
}
static void faces(int colour) {                                  // colour 0: they write depth only, so they hide without covering the glow
    if (!nf) return;
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(1); glDisable(GL_BLEND);
    if (!colour) glColorMask(0, 0, 0, 0);
    glUseProgram(p_face); xf(u_face_xf);
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)nf * 3 * sizeof(F3)), fv, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glDisableVertexAttribArray(1); glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(F3), (void *)0); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(F3), (void *)12);
    glDrawArrays(GL_TRIANGLES, 0, nf * 3);
    glColorMask(1, 1, 1, 1); glDepthMask(0);
}
static void pics3(void) {                                        // pictures in the world, behind and in front of the faces by depth
    if (!npw) return;
    static u8 order[MAXP * 2]; static Q3 buf[MAXP * 4]; u16 *o = (u16 *)(void *)order;
    for (int i = 0; i < npw; i++) { int j = i; float z = pw[i].z;                 // cut: near ones first, so far ones are refused early; laid over: far ones first
        while (j > 0 && (E.pic_cut ? pw[o[j - 1]].z > z : pw[o[j - 1]].z < z)) { o[j] = o[j - 1]; j--; } o[j] = (u16)i; }
    for (int i = 0; i < npw; i++) memcpy(buf + 4 * i, pw[o[i]].q, sizeof pw[0].q);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    if (E.pic_cut) { glDepthMask(1); glDisable(GL_BLEND); glUseProgram(p_cut3); xf(u_cut3_xf); }
    else { glDepthMask(0); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glUseProgram(p_pic3); xf(u_pic3_xf); }
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)npw * 4 * sizeof(Q3)), buf, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(Q3), (void *)0); glVertexAttribPointer(1, 2, GL_UNSIGNED_SHORT, 1, sizeof(Q3), (void *)12);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(Q3), (void *)16);
    for (int i = 0; i < npw; ) { int j = i, sh = pw[o[i]].sheet; while (j < npw && pw[o[j]].sheet == sh) j++;
        glBindTexture(GL_TEXTURE_2D, sheet[sh].tex); glDrawElements(GL_TRIANGLES, (j - i) * 6, GL_UNSIGNED_SHORT, (void *)(size_t)(i * 6 * sizeof(u16))); i = j; }
    glDepthMask(0); glDisable(GL_DEPTH_TEST);
}
static void skin_run(const SK *v, const u8 *sh, int n) {
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)n * 3 * sizeof(SK)), v, GL_STREAM_DRAW);
    glVertexAttribPointer(0, 4, GL_FLOAT, 0, sizeof(SK), (void *)0); glVertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(SK), (void *)16);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(SK), (void *)24); glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, sizeof(SK), (void *)28); glVertexAttribPointer(4, 2, GL_FLOAT, 0, sizeof(SK), (void *)32);
    for (int i = 0; i < n; ) { int j = i, tag = sh[i], k = tag & 0x7f; while (j < n && sh[j] == tag) j++;
        if (tag & 0x80) { glEnableVertexAttribArray(4); glUseProgram(p_skin2); xf(u_skin2_xf); } else { glDisableVertexAttribArray(4); if (sheet[k].holes) { glUseProgram(p_skin); xf(u_skin_xf); } else { glUseProgram(p_skin0); xf(u_skin0_xf); } }
        glBindTexture(GL_TEXTURE_2D, sheet[k].tex); glDrawArrays(GL_TRIANGLES, i * 3, (j - i) * 3); i = j; }
    glDisableVertexAttribArray(4);
}
static void skins(int part) {                                    // faces that wear a picture: they hide and are hidden like any face; then those laid over them, in the order asked for. part: 1 the solid ones, 2 those laid over, 3 both
    if (!(part & 1 ? nsk : 0) && !(part & 2 ? nskb : 0)) return;
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(1); glDisable(GL_BLEND); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2); glEnableVertexAttribArray(3);
    if (nsk && (part & 1)) {                                     // solid faces need no order, so they go a sheet at a time: each change of sheet or program is a separate job for the chip, and a land that wears several sheets cell by cell would make hundreds
        int at[256] = { 0 }, sum = 0; for (int i = 0; i < nsk; i++) at[sksheet[i]]++;
        for (int k = 0; k < 256; k++) { int c = at[k]; at[k] = sum; sum += c; }
        for (int i = 0; i < nsk; i++) { int d = at[sksheet[i]]++; memcpy(sks + 3 * d, skv + 3 * i, 3 * sizeof(SK)); skssheet[d] = sksheet[i]; }
        skin_run(sks, skssheet, nsk); }
    if (nskb && (part & 2)) { glDepthMask(0); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); skin_run(skb, skbsheet, nskb); glDisable(GL_BLEND); }
    glDisableVertexAttribArray(3); glDepthMask(0); glDisable(GL_DEPTH_TEST);
}
static void pics2(void) {                                        // pictures flat on the screen, in the order they were asked for
    if (!nps) return;
    static QV buf[MAXP * 4]; for (int i = 0; i < nps; i++) memcpy(buf + 4 * i, ps[i].q, sizeof ps[0].q);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glUseProgram(p_pic2); xf(u_pic2_xf);
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)nps * 4 * sizeof(QV)), buf, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(QV), (void *)0); glVertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(QV), (void *)8);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(QV), (void *)16);
    for (int i = 0; i < nps; ) { int j = i, sh = ps[i].sheet; while (j < nps && ps[j].sheet == sh) j++;
        glBindTexture(GL_TEXTURE_2D, sheet[sh].tex); glDrawElements(GL_TRIANGLES, (j - i) * 6, GL_UNSIGNED_SHORT, (void *)(size_t)(i * 6 * sizeof(u16))); i = j; }
    glBlendFunc(GL_ONE, GL_ONE);
}
static void whole(GLuint prog) {
    glUseProgram(prog); glBindBuffer(GL_ARRAY_BUFFER, vbo_fs);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glDisableVertexAttribArray(2);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, (void *)0); glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, (void *)8);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
static void draw_frame(GLuint screen) {
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_DITHER);
    glActiveTexture(GL_TEXTURE0);
    // 1. the soft light, half size. With a trail it is drawn over a dimmed copy of the last frame's, and takes the
    //    brighter of old and new (GL_EXT_blend_minmax), so a still line keeps its brightness and only what moved fades.
    int d3 = eng_game.depth, cur = 0, zbit = d3 ? GL_DEPTH_BUFFER_BIT : 0;
    if (E.trail > 0) cur = (run_no & 1) ? 3 : 0;
    if (!E.no_glow) {
    if (d3) { glDepthMask(1); glClearDepthf(1.0f); }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo[cur]); glViewport(0, 0, fw[cur], fh[cur]); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | zbit);
    if (E.trail > 0) { glDisable(GL_BLEND); glUseProgram(p_fade); glUniform4f(u_fade_gain, E.trail, E.trail, E.trail, 1); glUniform4f(u_fade_bias, 0.006f, 0.006f, 0.006f, 0);
        glBindTexture(GL_TEXTURE_2D, ftex[cur ? 0 : 3]); whole(p_fade); }
    if (d3 && !E.bare_glow) faces(0);
    glEnable(GL_BLEND); glBlendEquation(E.trail > 0 ? GL_MAX : GL_FUNC_ADD); glBlendFunc(GL_ONE, GL_ONE);
    if (d3 && E.bare_glow) glDisable(GL_DEPTH_TEST);
    quads3(lg3, nlg3); if (d3) glDisable(GL_DEPTH_TEST);
    points(gv, ng, t_soft, 0.5f); quads(lg, nlg, t_soft); quads(tg, ntg, t_font);
    glBlendEquation(GL_FUNC_ADD);
    // 2. its blur, quarter size, twice
    glDisable(GL_BLEND); GLuint src = ftex[cur];
    for (int pass = 0; pass < 2; pass++) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo[1]); glViewport(0, 0, fw[1], fh[1]); glClear(GL_COLOR_BUFFER_BIT); glUseProgram(p_blur); glUniform2f(u_blur_step, 1.0f / (float)fw[1], 0); glBindTexture(GL_TEXTURE_2D, src); whole(p_blur);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo[2]); glViewport(0, 0, fw[2], fh[2]); glClear(GL_COLOR_BUFFER_BIT); glUseProgram(p_blur); glUniform2f(u_blur_step, 0, 1.0f / (float)fh[2]); glBindTexture(GL_TEXTURE_2D, ftex[1]); whole(p_blur);
        src = ftex[2];
    }
    }
    // 3. the screen. Faces in their colour go down first and the soft light is added over them; faces that only hide
    //    are laid after the soft light as depth alone, so they never cover a glow.
    if (d3) glDepthMask(1);                                         // or the clear leaves the last frame's depth in place
    glBindFramebuffer(GL_FRAMEBUFFER, screen); glViewport(0, 0, RW, RH); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | zbit);
    int over = d3 && E.solid && nf;
    if (E.no_glow) { glClearColor(((E.back >> 16) & 255) / 255.0f, ((E.back >> 8) & 255) / 255.0f, (E.back & 255) / 255.0f, 1.0f); glClear(GL_COLOR_BUFFER_BIT); }
    if (over) { if (E.faces_last) { skins(1); faces(1); skins(2); } else { faces(1); skins(3); } pics3(); glDisable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); }
    if (!E.no_glow) {
    glUseProgram(p_mix); glUniform1i(u_mix_a, 0); glUniform1i(u_mix_b, 1); glUniform4f(u_mix_gain, E.glow_near, E.glow_wide, 0, 0);
    glUniform4f(u_mix_back, ((E.back >> 16) & 255) / 255.0f, ((E.back >> 8) & 255) / 255.0f, (E.back & 255) / 255.0f, 1.0f);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, ftex[2]); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, ftex[cur]);
    whole(p_mix);
    }
    if (d3 && !over) { faces(0); skins(3); pics3(); }
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
    if (d3) { glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(0); quads3(ls3, nls3); glDisable(GL_DEPTH_TEST); glDepthMask(1); }
    pics2(); quads(ls, nls, t_soft); points(sv, ns, t_hard, 1.0f); quads(ts, nts, t_font);
    // leave the chip as the frontend expects to find it
    glDisable(GL_BLEND); glUseProgram(0); glBindBuffer(GL_ARRAY_BUFFER, 0); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, 0);
    glDisableVertexAttribArray(0); glDisableVertexAttribArray(1); glDisableVertexAttribArray(2);
}
static void save_shot(const char *path) {                        // the frame as the chip drew it, read back (slow: tests only)
    u8 *px = malloc((size_t)RW * RH * 4); if (!px) return;
    glReadPixels(0, 0, RW, RH, GL_RGBA, GL_UNSIGNED_BYTE, px);
    FILE *o = fopen(path, "wb"); if (o) { fprintf(o, "P6\n%d %d\n255\n", RW, RH);
        for (int y = RH - 1; y >= 0; y--) for (int x = 0; x < RW; x++) fwrite(px + ((size_t)y * RW + x) * 4, 1, 3, o);
        fclose(o); }
    free(px);
}

// ---- libretro
void retro_init(void) {}
void retro_deinit(void) { if (trace) { fclose(trace); trace = 0; } if (tlog) { fclose(tlog); tlog = 0; } if (wav) { fclose(wav); wav = 0; } }
unsigned retro_api_version(void) { return RETRO_API_VERSION; }
void retro_set_environment(retro_environment_t cb) { env_cb = cb; }
void retro_set_video_refresh(retro_video_refresh_t cb) { video_cb = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb) { (void)cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_cb = cb; }
void retro_set_input_poll(retro_input_poll_t cb) { poll_cb = cb; }
void retro_set_input_state(retro_input_state_t cb) { state_cb = cb; }
void retro_get_system_info(struct retro_system_info *i) { memset(i, 0, sizeof *i); i->library_name = eng_game.name; i->library_version = "0.1"; i->valid_extensions = eng_game.ext; i->need_fullpath = true; }
void retro_get_system_av_info(struct retro_system_av_info *i) {
    memset(i, 0, sizeof *i); i->geometry.base_width = RW; i->geometry.base_height = RH; i->geometry.max_width = SW; i->geometry.max_height = SH;
    i->geometry.aspect_ratio = 4.0f / 3.0f; i->timing.fps = 60.0; i->timing.sample_rate = 44100.0;
}
void retro_set_controller_port_device(unsigned p, unsigned d) { (void)p; (void)d; }
void retro_reset(void) {}
bool retro_load_game(const struct retro_game_info *g) {
    enum retro_pixel_format f = RETRO_PIXEL_FORMAT_XRGB8888; env_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &f);
    const char *e;
    memset(&E, 0, sizeof E); E.music = 1; E.glow_near = 0.7f; E.glow_wide = 1.5f; E.back = 0x010208;
    E.demo = getenv("E_DEMO") != 0; finish_each = getenv("E_FINISH") != 0;
    if ((e = getenv("E_KEEP"))) snprintf(keep_path, sizeof keep_path, "%s", e); else if (g && g->path) snprintf(keep_path, sizeof keep_path, "%s.keep", g->path); else keep_path[0] = 0;
    if ((e = getenv("E_TABLE"))) snprintf(table_path, sizeof table_path, "%s", e); else if (g && g->path) snprintf(table_path, sizeof table_path, "%s.table", g->path); else table_path[0] = 0;
    tb_loaded = 0; tb_on = 0; tb_new = -1;
    if ((e = getenv("E_LOG"))) tlog = fopen(e, "a");
    else if (g && g->path) { static char lp[1024]; snprintf(lp, sizeof lp, "%s.log", g->path); tlog = fopen(lp, "a"); }
    if ((e = getenv("E_WAV"))) wav = fopen(e, "wb");
    if ((e = getenv("E_TRACE"))) trace = fopen(e, "w");
    if ((e = getenv("E_SEED"))) seed = (u32)atoi(e);
    if ((e = getenv("E_FRAMES"))) end_at = atoi(e);
    { int w = eng_game.w, h = eng_game.h; if ((e = getenv("E_SIZE"))) sscanf(e, "%dx%d", &w, &h); if (w >= 320 && w <= SW && h >= 240 && h <= SH) { RW = w; RH = h; } }
    if ((e = getenv("E_ELASTIC"))) elastic = atoi(e);
    fast = getenv("E_FAST") != 0;
    nshots = 0;
    if ((e = getenv("E_SHOT"))) for (const char *p = e; *p && nshots < 8; ) { int at = atoi(p); const char *c = strchr(p, ':'); if (!c) break;
        const char *end = strchr(c, ','); size_t n = end ? (size_t)(end - c - 1) : strlen(c + 1); if (n >= sizeof shots[0].path) n = sizeof shots[0].path - 1;
        shots[nshots].at = at; memcpy(shots[nshots].path, c + 1, n); shots[nshots].path[n] = 0; nshots++; if (!end) break; p = end + 1; }
    nkeys = 0;
    if ((e = getenv("E_KEYS"))) for (const char *p = e; *p && nkeys < 64; ) { unsigned at = 0, len = 4; int pad = 0, bits = 0;
        if (sscanf(p, "%u:%d:%d:%u", &at, &pad, &bits, &len) >= 3) { keys[nkeys].at = at; keys[nkeys].len = len; keys[nkeys].pad = pad & 1; keys[nkeys].bits = (u16)bits; nkeys++; }
        p = strchr(p, ','); if (!p) break; p++; }
    memset(&hw, 0, sizeof hw); hw.context_type = RETRO_HW_CONTEXT_OPENGLES2; hw.context_reset = context_reset; hw.context_destroy = context_destroy;
    hw.bottom_left_origin = true; hw.depth = eng_game.depth != 0; hw.stencil = false;
    if (!env_cb(RETRO_ENVIRONMENT_SET_HW_RENDER, &hw)) { fprintf(stderr, "%s: the frontend refused OpenGL ES 2.0 hardware rendering\n", eng_game.name); return false; }
    run_no = 0; nsheet = 0; eng_game.init();
    return true;
}
bool retro_load_game_special(unsigned t, const struct retro_game_info *g, size_t n) { (void)t; (void)g; (void)n; return false; }
void retro_unload_game(void) {}
static u16 read_pad(unsigned port) {
    static const struct { unsigned id; u16 bit; } m[] = {
        { RETRO_DEVICE_ID_JOYPAD_UP, P_UP }, { RETRO_DEVICE_ID_JOYPAD_DOWN, P_DOWN }, { RETRO_DEVICE_ID_JOYPAD_LEFT, P_LEFT }, { RETRO_DEVICE_ID_JOYPAD_RIGHT, P_RIGHT },
        { RETRO_DEVICE_ID_JOYPAD_B, P_B1 }, { RETRO_DEVICE_ID_JOYPAD_A, P_B2 }, { RETRO_DEVICE_ID_JOYPAD_R, P_B3 },      // the cabinet's panel: the bottom row, left to right
        { RETRO_DEVICE_ID_JOYPAD_Y, P_B4 }, { RETRO_DEVICE_ID_JOYPAD_X, P_B5 }, { RETRO_DEVICE_ID_JOYPAD_L, P_B6 },      // and the top row
        { RETRO_DEVICE_ID_JOYPAD_START, P_START }, { RETRO_DEVICE_ID_JOYPAD_SELECT, P_COIN } };
    u16 v = 0;
    for (unsigned i = 0; i < sizeof m / sizeof m[0]; i++) if (state_cb(port, RETRO_DEVICE_JOYPAD, 0, m[i].id)) v |= m[i].bit;
    return v;
}
// The sound of a frame is 735 samples. The Lightbox kit's top-up (a late frame is given that much more sound,
// software/docs/KIT.md, Speed) is here but OFF unless E_ELASTIC=1: measured on the cabinet on 25 Dec 2026 it
// fed on itself at the start of this engine's games. After the hitch of starting, the extra sound filled RetroArch's
// buffer, RetroArch waited for room, that wait made the next frame late, and the late frame asked for more: 78 to 133
// late frames in the first seconds with it on, 0 to 4 with it off (docs/CHIP.md). This engine's
// frames are on time, so there is nothing to top up.
#define SND_MAX 1470
void retro_run(void) {
    static s16 audio[SND_MAX * 2]; static double prev, debt, acc[3], iv_acc, iv_mx, worst; static int n, late, cnt[3];
    u16 pads[2] = { 0, 0 };
    double t0 = now_ms(), iv = prev > 0 ? t0 - prev : 0; prev = t0;
    if (poll_cb) poll_cb();
    if (!E.demo && state_cb) { pads[0] = read_pad(0); pads[1] = read_pad(1); }
    for (int i = 0; i < nkeys; i++) if (run_no >= keys[i].at && run_no < keys[i].at + keys[i].len) pads[keys[i].pad] |= keys[i].bits;
    run_no++; E.tick++;
    for (int k = 0; k < 2; k++) { E.was[k] = E.pad[k]; E.pad[k] = pads[k]; E.hit[k] = (u16)(E.pad[k] & ~E.was[k]); }
    if (E.hit[0] & P_COIN) E.show_ms ^= 1;
    if (E.pad[1]) eng_two_sticks = 1;
    int entering = tb_on; if (entering) tb_frame();
    eng_game.frame();
    if (entering) for (int k = 0; k < 2; k++) E.pad[k] = tb_pad[k];
    double t1 = now_ms();
    int snd_n = 735;
    if (elastic && iv > 0 && iv < 100.0) { debt = debt * 0.98 + iv * 44.1 - 735.0; if (debt < -220.0) debt = -220.0;
        if (debt > 66.0) { int ex = (int)debt; if (ex > SND_MAX - 735) ex = SND_MAX - 735; snd_n = 735 + ex; debt -= ex; } }
    e_snd_mix(audio, snd_n);
    double t2 = now_ms();
    if (ready) {
        ng = ns = nlg = nls = ntg = nts = nlg3 = nls3 = nf = n3 = npw = nps = nsk = nskb = 0;
        eng_game.draw(); if (tb_on) tb_draw();
        if (E.show_ms) { static char b[64]; static double shown; if (n % 30 == 0) shown = worst; snprintf(b, sizeof b, "%d LIGHTS  %d.%d MS", ng + ns, (int)shown, (int)(shown * 10) % 10); e_text(0, 12, SH - 30, 0x80ffc0, 1, 0, b); }
        int due = !fast; for (int i = 0; i < nshots; i++) if ((int)run_no == shots[i].at) due = 1;
        if (due) draw_frame((GLuint)hw.get_current_framebuffer());
        for (int i = 0; i < nshots; i++) if ((int)run_no == shots[i].at) { glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)hw.get_current_framebuffer()); save_shot(shots[i].path); }
        if (finish_each) glFinish();
    }
    double t3 = now_ms();
    if (trace) { static long mhz; if (run_no % 15 == 1) { FILE *f = fopen("/sys/class/devfreq/1c40000.gpu/cur_freq", "r"); if (f) { if (fscanf(f, "%ld", &mhz) != 1) mhz = 0; fclose(f); } }
        fprintf(trace, "%u %.2f %.2f %d %d %d %ld\n", run_no, iv, t3 - t0, ng, ns, nls + nlg, mhz / 1000000); }
    if (tlog) {
        acc[0] += t1 - t0; acc[1] += t2 - t1; acc[2] += t3 - t2; if (t3 - t0 > worst) worst = t3 - t0; iv_acc += iv; if (iv > iv_mx) iv_mx = iv; if (iv > 20.0) late++;
        if (ng > cnt[0]) cnt[0] = ng; if (ns > cnt[1]) cnt[1] = ns; if (nls + nlg + nls3 + nlg3 > cnt[2]) cnt[2] = nls + nlg + nls3 + nlg3;
        if (++n == 600) {
            fprintf(tlog, "frames %u: %.2f ms a frame (longest %.2f): rules %.2f, sound %.2f, drawing %.2f; frames every %.2f ms (longest gap %.2f, %d of 600 later than 20 ms); most in a frame: %d soft lights, %d sparks, %d lines\n",
                    run_no, (acc[0] + acc[1] + acc[2]) / n, worst, acc[0] / n, acc[1] / n, acc[2] / n, iv_acc / n, iv_mx, late, cnt[0], cnt[1], cnt[2]);
            fflush(tlog); acc[0] = acc[1] = acc[2] = iv_acc = iv_mx = worst = 0; late = n = 0; cnt[0] = cnt[1] = cnt[2] = 0;
        }
    }
    if (ready) video_cb(RETRO_HW_FRAME_BUFFER_VALID, RW, RH, 0); else video_cb(0, RW, RH, 0);
    if (wav) fwrite(audio, 4, (size_t)snd_n, wav);
    if (audio_cb) audio_cb(audio, (size_t)snd_n);
    if (end_at > 0 && (int)run_no == end_at) env_cb(RETRO_ENVIRONMENT_SHUTDOWN, 0);
}
unsigned retro_get_region(void) { return RETRO_REGION_NTSC; }
size_t retro_serialize_size(void) { return 0; }
bool retro_serialize(void *d, size_t n) { (void)d; (void)n; return false; }
bool retro_unserialize(const void *d, size_t n) { (void)d; (void)n; return false; }
void retro_cheat_reset(void) {}
void retro_cheat_set(unsigned i, bool e, const char *c) { (void)i; (void)e; (void)c; }
void *retro_get_memory_data(unsigned id) { (void)id; return 0; }
size_t retro_get_memory_size(unsigned id) { (void)id; return 0; }
