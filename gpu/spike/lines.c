/* linespike: a timing test, not a game. It asks what a vector engine would cost on the cabinet: a picture made of
 * nothing but bright lines, as the old vector cabinets drew, with every shape turned and put into perspective on the
 * processor each frame.
 *
 * The picture: a ground grid running to the horizon and a sky full of wireframe solids (twenty-sided, 30 edges and 12
 * corners each), every one turning about two axes. A line is a thin four-cornered strip with a soft edge, added to
 * what is there (engine/eng.c draws its lines the same way).
 *
 * The stages, each STAGE_LEN frames:
 *   sharp          the lines alone, straight to the screen;
 *   glow list      as the engine does today: every line a second time, wide, into a half-size picture that is blurred;
 *   glow picture   the lines once into a full-size picture; the glow is that picture made small and blurred;
 *   trail in glow  the half-size glow keeps a dimmed copy of the frame before (the tube's afterglow, in the glow only);
 *   trail          the full-size picture keeps a dimmed copy of the frame before (afterglow on the lines themselves);
 *   dots           a bright point at every corner of every solid, where a real beam would dwell.
 *
 * For each stage it logs: lines drawn, their mean length on the screen, the processor time spent on the sums
 * (turning, perspective, building the strips), the whole time in retro_run (sums plus the driver's work), and the time
 * from one frame to the next. Under RetroArch with vsync the last is the truth: 16.67 ms means every frame on time.
 *
 * Switches: LINES_SET=2 (the second set of stages, see set2), LINES_LOG=file, LINES_FINISH=1 (wait for the chip each frame, PC only), LINES_SHOT=prefix (save the
 * frame 30 into chosen stages as the chip drew it, prefix-NN.ppm), LINES_STAY=1 (do not ask the frontend to close).
 *
 * libretro's hardware rendering: https://docs.libretro.com/development/cores/opengl-cores/ and libretro.h.
 * Mali-400 rules kept (docs/CHIP.md): coordinates come down from the vertex shader
 * untouched, gl_FragColor is written once and whole, every target is cleared before it is drawn into. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>
#include "libretro.h"
#include "gl.h"
#ifndef GL_TEXTURE1
#define GL_TEXTURE1 0x84C1
#endif

#define SW 1024
#define SH 768
#define STAGE_LEN 300          /* frames a stage */
#define STAGE_SKIP 60          /* frames at the start of a stage left out of the figures */
#define MAXL 16000             /* most lines in one list: four corners each, and a draw call's corners are numbered in 16 bits */
#define MAXSOL 540
#define MAXD (MAXSOL * 12)
#define FOCAL 614.0f           /* the lens: about 80 degrees across */

#define GL_DEF(ret, name, args) ret (*gl##name) args;
GL_LIST(GL_DEF)

static retro_environment_t env_cb; static retro_video_refresh_t video_cb; static retro_audio_sample_batch_t audio_cb;
static retro_input_poll_t poll_cb;
static struct retro_hw_render_callback hw;
static FILE *tlog; static int ready, finish_each, frame_no, failed;
static char logpath[1024] = "linespike.log"; static const char *shot_prefix;

static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
    va_list a; va_start(a, fmt); if (tlog) { vfprintf(tlog, fmt, a); fflush(tlog); } va_end(a);
    va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a);
}

/* ---- shaders ---- */
static const char *VS_QUAD =
    "attribute vec2 aPos; attribute vec2 aUV; attribute vec4 aCol; uniform vec4 uXf; varying vec2 vUV; varying vec4 vCol;\n"
    "void main(){ vUV=aUV; vCol=aCol; gl_Position=vec4(aPos*uXf.xy+uXf.zw,0.0,1.0); }\n";
static const char *FS_QUAD =
    "precision mediump float; uniform sampler2D uTex; varying vec2 vUV; varying vec4 vCol;\n"
    "void main(){ gl_FragColor=vCol*texture2D(uTex,vUV).r; }\n";
static const char *VS_POINT =
    "attribute vec2 aPos; attribute float aSize; attribute vec4 aCol; uniform vec4 uXf; uniform float uScale; varying vec4 vCol;\n"
    "void main(){ vCol=aCol; gl_PointSize=aSize*uScale; gl_Position=vec4(aPos*uXf.xy+uXf.zw,0.0,1.0); }\n";
static const char *FS_POINT =
    "precision mediump float; uniform sampler2D uTex; varying vec4 vCol;\n"
    "void main(){ gl_FragColor=vCol*texture2D(uTex,gl_PointCoord).r; }\n";
static const char *VS_BLUR =       /* five taps read as nine by sampling between texels */
    "attribute vec2 aPos; attribute vec2 aUV; uniform vec2 uStep; varying vec2 v0; varying vec2 v1; varying vec2 v2; varying vec2 v3; varying vec2 v4;\n"
    "void main(){ v0=aUV; v1=aUV+uStep*1.3846; v2=aUV-uStep*1.3846; v3=aUV+uStep*3.2308; v4=aUV-uStep*3.2308; gl_Position=vec4(aPos,0.0,1.0); }\n";
static const char *FS_BLUR =
    "precision mediump float; uniform sampler2D uTex; varying vec2 v0; varying vec2 v1; varying vec2 v2; varying vec2 v3; varying vec2 v4;\n"
    "void main(){ gl_FragColor=texture2D(uTex,v0)*0.2270+(texture2D(uTex,v1)+texture2D(uTex,v2))*0.3162+(texture2D(uTex,v3)+texture2D(uTex,v4))*0.0703; }\n";
static const char *VS_COPY =
    "attribute vec2 aPos; attribute vec2 aUV; varying vec2 vUV; void main(){ vUV=aUV; gl_Position=vec4(aPos,0.0,1.0); }\n";
static const char *FS_FADE =       /* a copy made dimmer; the small amount taken off lets a trail reach black in 8-bit colour */
    "precision mediump float; uniform sampler2D uTex; uniform vec4 uGain; uniform vec4 uBias; varying vec2 vUV;\n"
    "void main(){ gl_FragColor=texture2D(uTex,vUV)*uGain-uBias; }\n";
static const char *FS_MIX =        /* two pictures laid down in one pass */
    "precision mediump float; uniform sampler2D uA; uniform sampler2D uB; uniform vec4 uGain; varying vec2 vUV;\n"
    "void main(){ gl_FragColor=texture2D(uA,vUV)*uGain.x+texture2D(uB,vUV)*uGain.y; }\n";

static GLuint p_quad, p_point, p_blur, p_fade, p_mix, t_blob, vbo, ibo, vbo_fs;
static GLint u_quad_xf, u_point_xf, u_point_scale, u_blur_step, u_fade_gain, u_fade_bias, u_mix_gain, u_mix_a, u_mix_b;
/* targets: 0 half size (glow), 1 and 2 quarter size (blur), 3 half size (the other glow, for its trail), 4 and 5 full size */
static GLuint fbo[6], ftex[6];
static const int fw[6] = { SW / 2, SW / 4, SW / 4, SW / 2, SW, SW }, fh[6] = { SH / 2, SH / 4, SH / 4, SH / 2, SH, SH };

static GLuint shader(GLenum kind, const char *src, const char *what)
{
    GLuint s = glCreateShader(kind); GLint ok = 0; char msg[1024] = "";
    glShaderSource(s, 1, &src, 0); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { glGetShaderInfoLog(s, sizeof msg, 0, msg); say("SHADER FAILED (%s): %s\n", what, msg); failed = 1; }
    return s;
}
static GLuint program(const char *vs, const char *fs, const char *what)
{
    GLuint p = glCreateProgram(); GLint ok = 0; char msg[1024] = "";
    glAttachShader(p, shader(GL_VERTEX_SHADER, vs, what)); glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs, what));
    glBindAttribLocation(p, 0, "aPos"); glBindAttribLocation(p, 1, "aUV"); glBindAttribLocation(p, 2, "aCol"); glBindAttribLocation(p, 3, "aSize");
    glLinkProgram(p); glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { glGetProgramInfoLog(p, sizeof msg, 0, msg); say("LINK FAILED (%s): %s\n", what, msg); failed = 1; }
    return p;
}

static void context_reset(void)
{
#define GL_LOAD(ret, name, args) gl##name = (ret (*) args)hw.get_proc_address("gl" #name); if (!gl##name) { say("missing gl" #name "\n"); failed = 1; }
    GL_LIST(GL_LOAD)
    if (failed) return;
    say("renderer  %s\nversion   %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
    p_quad = program(VS_QUAD, FS_QUAD, "quad"); p_point = program(VS_POINT, FS_POINT, "point"); p_blur = program(VS_BLUR, FS_BLUR, "blur");
    p_fade = program(VS_COPY, FS_FADE, "fade"); p_mix = program(VS_COPY, FS_MIX, "mix");
    u_quad_xf = glGetUniformLocation(p_quad, "uXf"); u_point_xf = glGetUniformLocation(p_point, "uXf"); u_point_scale = glGetUniformLocation(p_point, "uScale");
    u_blur_step = glGetUniformLocation(p_blur, "uStep"); u_fade_gain = glGetUniformLocation(p_fade, "uGain"); u_fade_bias = glGetUniformLocation(p_fade, "uBias");
    u_mix_gain = glGetUniformLocation(p_mix, "uGain"); u_mix_a = glGetUniformLocation(p_mix, "uA"); u_mix_b = glGetUniformLocation(p_mix, "uB");

    static unsigned char blob[64 * 64];        /* a soft round spot; its middle row is the beam's profile across a line */
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        float dx = (x - 31.5f) / 31.5f, dy = (y - 31.5f) / 31.5f, d = dx * dx + dy * dy, a = d >= 1 ? 0 : (1 - d) * (1 - d);
        blob[y * 64 + x] = (unsigned char)(a * 255);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glGenTextures(1, &t_blob); glBindTexture(GL_TEXTURE_2D, t_blob);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, 64, 64, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, blob);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenBuffers(1, &vbo); glGenBuffers(1, &ibo); glGenBuffers(1, &vbo_fs);
    static unsigned short idx[MAXL * 6];
    for (int q = 0; q < MAXL; q++) { unsigned short *i = idx + q * 6, b = (unsigned short)(q * 4); i[0] = b; i[1] = b + 1; i[2] = b + 2; i[3] = b + 2; i[4] = b + 1; i[5] = b + 3; }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof idx, idx, GL_STATIC_DRAW);
    static const float fs[] = { -1, -1, 0, 0,  1, -1, 1, 0,  -1, 1, 0, 1,  1, 1, 1, 1 };
    glBindBuffer(GL_ARRAY_BUFFER, vbo_fs); glBufferData(GL_ARRAY_BUFFER, sizeof fs, fs, GL_STATIC_DRAW);

    glGenFramebuffers(6, fbo); glGenTextures(6, ftex);
    for (int k = 0; k < 6; k++) {
        glBindTexture(GL_TEXTURE_2D, ftex[k]); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, fw[k], fh[k], 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo[k]); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ftex[k], 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { say("the chip refused render target %d (%d x %d)\n", k, fw[k], fh[k]); failed = 1; }
        glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    }
    say("gl error after setup: 0x%x\n\n", glGetError());
    say("%-44s %6s %6s %7s %8s %7s %9s %5s %4s\n", "stage", "lines", "px", "sums ms", "core ms", "worst", "frame ms", "late", "MHz");
    ready = !failed;
}
static void context_destroy(void) { ready = 0; }

/* ---- the scene: sums on the processor, as a game would do them ---- */
typedef struct { float x, y; unsigned short u, v; unsigned char r, g, b, a; } QV;      /* a corner of a line: 16 bytes */
typedef struct { float x, y, size; unsigned char r, g, b, a; } PV;                     /* a point: 16 bytes */
typedef struct { float x, y, z, vx, vy, a, b, sa, sb; unsigned char r, g, bl; } Solid;
static QV ls[MAXL * 4], lg[MAXL * 4]; static PV dots[MAXD]; static int nls, nlg, nd; static double len_sum;
static Solid sol[MAXSOL]; static float ico[12][3], glow_w = 12.25f, solid_size = 1.0f; static int blurs = 2; static unsigned char edge[30][2];
static unsigned rs = 12345;
static unsigned rnd(void) { rs = rs * 1664525u + 1013904223u; return rs >> 8; }
static float frnd(void) { return (float)(rnd() & 0xffff) / 65536.0f; }

static void scene_start(void)
{
    const float p = 1.6180339f, n = 1.0f / sqrtf(1 + p * p); int k = 0, e = 0;
    for (int s = 0; s < 4; s++) { float a = (s & 1) ? 1.0f : -1.0f, b = (s & 2) ? p : -p;
        ico[k][0] = 0; ico[k][1] = a; ico[k][2] = b; k++; ico[k][0] = a; ico[k][1] = b; ico[k][2] = 0; k++; ico[k][0] = b; ico[k][1] = 0; ico[k][2] = a; k++; }
    for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) {
        float dx = ico[i][0] - ico[j][0], dy = ico[i][1] - ico[j][1], dz = ico[i][2] - ico[j][2];
        if (fabsf(dx * dx + dy * dy + dz * dz - 4.0f) < 0.01f && e < 30) { edge[e][0] = (unsigned char)i; edge[e][1] = (unsigned char)j; e++; } }
    for (int i = 0; i < 12; i++) for (int c = 0; c < 3; c++) ico[i][c] *= n;            /* corners one unit from the middle */
    static const unsigned char pal[6][3] = { { 60, 190, 90 }, { 55, 145, 200 }, { 200, 140, 50 }, { 200, 65, 65 }, { 170, 170, 190 }, { 150, 80, 200 } };
    for (int i = 0; i < MAXSOL; i++) { Solid *s = &sol[i]; unsigned c = rnd() % 6;
        s->z = 3.0f + 27.0f * frnd(); s->x = (frnd() * 2 - 1) * 0.72f * s->z; s->y = (frnd() * 2 - 1) * 0.5f * s->z;
        s->vx = (frnd() - 0.5f) * 0.06f; s->vy = (frnd() - 0.5f) * 0.04f; s->a = frnd() * 6.28f; s->b = frnd() * 6.28f;
        s->sa = (frnd() - 0.5f) * 0.08f; s->sb = (frnd() - 0.5f) * 0.06f; s->r = pal[c][0]; s->g = pal[c][1]; s->bl = pal[c][2]; }
}
static inline float quad_line(QV *q, float x0, float y0, float x1, float y1, float w, unsigned char r, unsigned char g, unsigned char b)
{
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy; if (l2 < 0.0001f) { dx = 1; dy = 0; l2 = 1; }
    float l = __builtin_sqrtf(l2), inv = 0.5f * w / l, nx = -dy * inv, ny = dx * inv;
    q[0].x = x0 + nx; q[0].y = y0 + ny; q[0].u = 0;     q[1].x = x0 - nx; q[1].y = y0 - ny; q[1].u = 65535;
    q[2].x = x1 + nx; q[2].y = y1 + ny; q[2].u = 0;     q[3].x = x1 - nx; q[3].y = y1 - ny; q[3].u = 65535;
    for (int c = 0; c < 4; c++) { q[c].v = 32768; q[c].r = r; q[c].g = g; q[c].b = b; q[c].a = 255; }
    return l;
}
static inline void line(float x0, float y0, float x1, float y1, unsigned char r, unsigned char g, unsigned char b, int glow)
{
    if ((x0 < -8 && x1 < -8) || (x0 > SW + 8 && x1 > SW + 8) || (y0 < -8 && y1 < -8) || (y0 > SH + 8 && y1 > SH + 8) || nls >= MAXL) return;
    float l = quad_line(ls + 4 * nls++, x0, y0, x1, y1, 2.5f, r, g, b);
    if (glow) quad_line(lg + 4 * nlg++, x0, y0, x1, y1, glow_w, (unsigned char)(r * 3 / 5), (unsigned char)(g * 3 / 5), (unsigned char)(b * 3 / 5));
    len_sum += l > 1280 ? 1280 : l;
}
static void scene(int n, int glow, int want_dots)
{
    nls = nlg = nd = 0; len_sum = 0;
    int ns = n < 40 ? 0 : (n - 40) / 30; if (ns > MAXSOL) ns = MAXSOL;
    int ng = n - ns * 30, na = ng / 2, nb = ng - na;
    const float gy = 2.2f, z0 = 2.5f, z1 = 40.0f;
    for (int k = 0; k < na; k++) {             /* the grid's lines running away from the eye */
        float x = ((float)k - (float)(na - 1) * 0.5f) * 3.0f;
        line(SW / 2 + FOCAL * x / z0, SH / 2 + FOCAL * gy / z0, SW / 2 + FOCAL * x / z1, SH / 2 + FOCAL * gy / z1, 30, 90, 170, glow);
    }
    for (int k = 0; k < nb; k++) {             /* and the ones across, coming towards it */
        float t = (float)k / (float)nb - (float)frame_no * 0.004f; t -= floorf(t);
        float z = z0 + t * (z1 - z0), y = SH / 2 + FOCAL * gy / z, c = 1.0f - t * 0.8f;
        line(SW / 2 - FOCAL * 45.0f / z, y, SW / 2 + FOCAL * 45.0f / z, y, (unsigned char)(30 * c), (unsigned char)(90 * c), (unsigned char)(170 * c), glow);
    }
    for (int i = 0; i < ns; i++) {
        Solid *s = &sol[i]; float px[12], py[12];
        s->x += s->vx; s->y += s->vy; s->a += s->sa; s->b += s->sb;
        if (s->x < -0.72f * s->z || s->x > 0.72f * s->z) { s->vx = -s->vx; s->x += s->vx; }
        if (s->y < -0.5f * s->z || s->y > 0.5f * s->z) { s->vy = -s->vy; s->y += s->vy; }
        float ca = cosf(s->a), sa = sinf(s->a), cb = cosf(s->b), sb = sinf(s->b);
        for (int v = 0; v < 12; v++) {
            float x = ico[v][0] * solid_size, y = ico[v][1] * solid_size, z = ico[v][2] * solid_size;
            float x1 = x * ca + z * sa, zz = z * ca - x * sa, y1 = y * cb - zz * sb, z2 = y * sb + zz * cb, iz = FOCAL / (s->z + z2);
            px[v] = SW / 2 + (s->x + x1) * iz; py[v] = SH / 2 + (s->y + y1) * iz;
        }
        float f = 1.15f - s->z / 32.0f; if (f > 1) f = 1; if (f < 0.25f) f = 0.25f;
        unsigned char r = (unsigned char)(s->r * f), g = (unsigned char)(s->g * f), b = (unsigned char)(s->bl * f);
        for (int e = 0; e < 30; e++) line(px[edge[e][0]], py[edge[e][0]], px[edge[e][1]], py[edge[e][1]], r, g, b, glow);
        if (want_dots) for (int v = 0; v < 12 && nd < MAXD; v++) { PV *p = &dots[nd++]; p->x = px[v]; p->y = py[v]; p->size = 4.0f + 24.0f / s->z; p->r = r; p->g = g; p->b = b; p->a = 255; }
    }
}

/* ---- drawing ---- */
static void xf(GLint u) { glUniform4f(u, 2.0f / SW, -2.0f / SH, -1.0f, 1.0f); }        /* screen pixels, y down */
static void quads(const QV *v, int n)
{
    if (!n) return;
    glUseProgram(p_quad); xf(u_quad_xf);
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)n * 4 * sizeof(QV)), v, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2); glDisableVertexAttribArray(3);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(QV), (void *)0); glVertexAttribPointer(1, 2, GL_UNSIGNED_SHORT, 1, sizeof(QV), (void *)8);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(QV), (void *)12);
    glBindTexture(GL_TEXTURE_2D, t_blob); glDrawElements(GL_TRIANGLES, n * 6, GL_UNSIGNED_SHORT, 0);
}
static void points(const PV *v, int n, float scale)
{
    if (!n) return;
    glUseProgram(p_point); xf(u_point_xf); glUniform1f(u_point_scale, scale);
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)n * sizeof(PV)), v, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glDisableVertexAttribArray(1); glEnableVertexAttribArray(2); glEnableVertexAttribArray(3);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(PV), (void *)0); glVertexAttribPointer(3, 1, GL_FLOAT, 0, sizeof(PV), (void *)8);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(PV), (void *)12);
    glBindTexture(GL_TEXTURE_2D, t_blob); glDrawArrays(GL_POINTS, 0, n);
}
static void whole(GLuint prog)
{
    glUseProgram(prog); glBindBuffer(GL_ARRAY_BUFFER, vbo_fs);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glDisableVertexAttribArray(2); glDisableVertexAttribArray(3);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, (void *)0); glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, (void *)8);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
static void into(int k) { glBindFramebuffer(GL_FRAMEBUFFER, fbo[k]); glViewport(0, 0, fw[k], fh[k]); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); }
static void fade(GLuint tex, float gain, float bias)      /* a dimmed copy of a picture, laid down with no adding */
{
    glDisable(GL_BLEND); glUseProgram(p_fade); glUniform4f(u_fade_gain, gain, gain, gain, 1); glUniform4f(u_fade_bias, bias, bias, bias, 0);
    glBindTexture(GL_TEXTURE_2D, tex); whole(p_fade);
}
static void blur(GLuint src)                               /* across then down at quarter size, twice, as the engine does */
{
    glDisable(GL_BLEND);
    for (int pass = 0; pass < blurs; pass++) {
        into(1); glUseProgram(p_blur); glUniform2f(u_blur_step, 1.0f / (float)fw[1], 0); glBindTexture(GL_TEXTURE_2D, src); whole(p_blur);
        into(2); glUseProgram(p_blur); glUniform2f(u_blur_step, 0, 1.0f / (float)fh[2]); glBindTexture(GL_TEXTURE_2D, ftex[1]); whole(p_blur);
        src = ftex[2];
    }
}
static void present(GLuint screen, GLuint a, float ga, float gb)      /* the screen: picture a and the blur, one pass */
{
    glBindFramebuffer(GL_FRAMEBUFFER, screen); glViewport(0, 0, SW, SH); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_BLEND); glUseProgram(p_mix); glUniform1i(u_mix_a, 0); glUniform1i(u_mix_b, 1); glUniform4f(u_mix_gain, ga, gb, 0, 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, ftex[2]); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, a);
    whole(p_mix);
}
static void adding(void) { glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); glBlendFunc(GL_ONE, GL_ONE); }
/* Over a trail the new lines take the brighter of old and new (GL_EXT_blend_minmax): a line that stands still keeps
 * its own brightness and only what has moved away fades, as on a tube. Adding would pile a still line up to white. */
static void brighter(void) { glEnable(GL_BLEND); glBlendEquation(GL_MAX); glBlendFunc(GL_ONE, GL_ONE); }

enum { SHARP, GLOW_LIST, GLOW_PIC, TRAIL_GLOW, TRAIL_PIC, PIC_PLAIN, TRAIL_PLAIN };
/* blurs, glow width and solid size: 0 means the usual (two blurs, 12.25 across, size 1) */
typedef struct { const char *name; int mode, n, dots, shot, blurs; float gw, size; } Stage;
static const Stage set1[] = {
    { "nothing but a clear", SHARP, 0, 0, 0 },
    { "1,000 lines, sharp only", SHARP, 1000, 0, 0 },
    { "2,000 lines, sharp only", SHARP, 2000, 0, 0 },
    { "4,000 lines, sharp only", SHARP, 4000, 0, 0 },
    { "8,000 lines, sharp only", SHARP, 8000, 0, 0 },
    { "16,000 lines, sharp only", SHARP, 16000, 0, 0 },
    { "2,000 lines, glow from a second list", GLOW_LIST, 2000, 0, 0 },
    { "4,000 lines, glow from a second list", GLOW_LIST, 4000, 0, 0 },
    { "8,000 lines, glow from a second list", GLOW_LIST, 8000, 0, 0 },
    { "2,000 lines, glow from the picture", GLOW_PIC, 2000, 0, 0 },
    { "4,000 lines, glow from the picture", GLOW_PIC, 4000, 0, 1 },
    { "8,000 lines, glow from the picture", GLOW_PIC, 8000, 0, 0 },
    { "16,000 lines, glow from the picture", GLOW_PIC, 16000, 0, 0 },
    { "4,000 lines, glow list, trail in the glow", TRAIL_GLOW, 4000, 0, 0 },
    { "8,000 lines, glow list, trail in the glow", TRAIL_GLOW, 8000, 0, 0 },
    { "2,000 lines, trail on the picture", TRAIL_PIC, 2000, 0, 1 },
    { "4,000 lines, trail on the picture", TRAIL_PIC, 4000, 0, 0 },
    { "8,000 lines, trail on the picture", TRAIL_PIC, 8000, 0, 0 },
    { "16,000 lines, trail on the picture", TRAIL_PIC, 16000, 0, 0 },
    { "4,000 lines, trail, dots at the corners", TRAIL_PIC, 4000, 1, 1 },
    { "8,000 lines, trail, dots at the corners", TRAIL_PIC, 8000, 1, 0 },
};
/* The second set (LINES_SET=2), written after the first run on the cabinet, 26 Dec 2026: plain lines held at 8,000 but
 * the glow and trail stages ran late early. These stages take the frame apart to find which part costs. */
static const Stage set2[] = {
    { "nothing but a clear", SHARP, 0, 0, 0, 0, 0, 0 },
    { "no lines, the glow's passes alone", GLOW_LIST, 0, 0, 0, 0, 0, 0 },
    { "3,000 lines, glow list", GLOW_LIST, 3000, 0, 0, 0, 0, 0 },
    { "4,000 lines, glow list, one blur", GLOW_LIST, 4000, 0, 0, 1, 0, 0 },
    { "4,000 lines, glow list, glow half as wide", GLOW_LIST, 4000, 0, 0, 0, 6.0f, 0 },
    { "4,000 lines half as long, glow list", GLOW_LIST, 4000, 0, 0, 0, 0, 0.5f },
    { "2,000 lines, glow list, trail in the glow", TRAIL_GLOW, 2000, 0, 0, 0, 0, 0 },
    { "3,000 lines, glow list, trail in the glow", TRAIL_GLOW, 3000, 0, 0, 0, 0, 0 },
    { "no lines, full-size picture copied to screen", PIC_PLAIN, 0, 0, 0, 0, 0, 0 },
    { "no lines, full-size picture and its glow", GLOW_PIC, 0, 0, 0, 0, 0, 0 },
    { "2,000 lines, full-size picture, no glow", PIC_PLAIN, 2000, 0, 0, 0, 0, 0 },
    { "2,000 lines, trail on the picture, no glow", TRAIL_PLAIN, 2000, 0, 0, 0, 0, 0 },
    { "12,000 lines, sharp only", SHARP, 12000, 0, 0, 0, 0, 0 },
    { "4,000 lines, glow list (as in the first set)", GLOW_LIST, 4000, 0, 0, 0, 0, 0 },
};
static const Stage *stages = set1; static int NSTAGE = (int)(sizeof set1 / sizeof set1[0]);

static void draw(const Stage *s, GLuint screen)
{
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_DITHER);
    glActiveTexture(GL_TEXTURE0);
    if (s->mode == SHARP) {
        glBindFramebuffer(GL_FRAMEBUFFER, screen); glViewport(0, 0, SW, SH); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
        adding(); quads(ls, nls); points(dots, nd, 1.0f);
    } else if (s->mode == GLOW_LIST || s->mode == TRAIL_GLOW) {
        int cur = 0;
        if (s->mode == TRAIL_GLOW) { cur = (frame_no & 1) ? 3 : 0; into(cur); fade(ftex[cur ? 0 : 3], 0.86f, 0.006f); brighter(); } else { into(0); adding(); }
        quads(lg, nlg); points(dots, nd, 1.5f);
        blur(ftex[cur]); present(screen, ftex[cur], 0.7f, 1.3f);
        adding(); quads(ls, nls); points(dots, nd, 1.0f);
    } else {
        int cur = 4;
        if (s->mode == TRAIL_PIC || s->mode == TRAIL_PLAIN) { cur = 4 + (frame_no & 1); into(cur); fade(ftex[cur == 4 ? 5 : 4], 0.80f, 0.008f); brighter(); } else { into(4); adding(); }
        quads(ls, nls); points(dots, nd, 1.0f);
        if (s->mode == PIC_PLAIN || s->mode == TRAIL_PLAIN) {  /* the picture straight to the screen */
            glBindFramebuffer(GL_FRAMEBUFFER, screen); glViewport(0, 0, SW, SH); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); fade(ftex[cur], 1.0f, 0.0f);
        } else {
            into(0); fade(ftex[cur], 1.0f, 0.0f);          /* the picture made small: the start of its own glow */
            blur(ftex[0]); present(screen, ftex[cur], 1.0f, 1.2f);
        }
    }
    glDisable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); glUseProgram(0); glBindBuffer(GL_ARRAY_BUFFER, 0); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, 0);
    glDisableVertexAttribArray(0); glDisableVertexAttribArray(1); glDisableVertexAttribArray(2); glDisableVertexAttribArray(3);
}
static void save_shot(int st, GLuint screen)               /* the frame as the chip drew it, read back (slow: outside the figures) */
{
    char path[1100]; snprintf(path, sizeof path, "%s-%02d.ppm", shot_prefix, st);
    unsigned char *px = malloc((size_t)SW * SH * 4); FILE *o = fopen(path, "wb"); if (!px || !o) { free(px); if (o) fclose(o); return; }
    glBindFramebuffer(GL_FRAMEBUFFER, screen); glReadPixels(0, 0, SW, SH, GL_RGBA, GL_UNSIGNED_BYTE, px);
    fprintf(o, "P6\n%d %d\n255\n", SW, SH);
    for (int y = SH - 1; y >= 0; y--) for (int x = 0; x < SW; x++) fwrite(px + ((size_t)y * SW + x) * 4, 1, 3, o);
    fclose(o); free(px);
}

/* ---- figures for the stage in hand ---- */
static double t_prev, sum_core, max_core, sum_iv, sum_sums, sum_len; static long sum_lines; static int n_fig, n_late;
static long chip_clock(void)
{
    static const char *p[] = { "/sys/class/devfreq/1c40000.gpu/cur_freq", "/sys/devices/platform/soc/1c40000.gpu/devfreq/1c40000.gpu/cur_freq" };
    for (int k = 0; k < 2; k++) { FILE *f = fopen(p[k], "r"); long v = 0; if (f) { if (fscanf(f, "%ld", &v) != 1) v = 0; fclose(f); if (v) return v / 1000000; } }
    return 0;
}
static void stage_end(const Stage *s)
{
    if (!n_fig) return;
    say("%-44s %6ld %6.0f %7.2f %8.2f %7.2f %9.2f %5d %4ld\n", s->name, sum_lines / n_fig, sum_lines ? sum_len / (double)sum_lines : 0.0,
        sum_sums / n_fig, sum_core / n_fig, max_core, sum_iv / n_fig, n_late, chip_clock());
    sum_core = max_core = sum_iv = sum_sums = sum_len = 0; sum_lines = 0; n_fig = n_late = 0;
}

void retro_run(void)
{
    static short silence[735 * 2];
    double t0 = now_ms();
    poll_cb();
    if (!ready || failed) { video_cb(0, SW, SH, 0); audio_cb(silence, 735); if (failed && frame_no++ > 30) env_cb(RETRO_ENVIRONMENT_SHUTDOWN, 0); return; }
    int st = frame_no / STAGE_LEN, in = frame_no % STAGE_LEN, last = st >= NSTAGE;
    const Stage *s = &stages[last ? NSTAGE - 1 : st];
    GLuint screen = (GLuint)hw.get_current_framebuffer();
    blurs = s->blurs ? s->blurs : 2; glow_w = s->gw > 0 ? s->gw : 12.25f; solid_size = s->size > 0 ? s->size : 1.0f;
    scene(s->n, s->mode == GLOW_LIST || s->mode == TRAIL_GLOW, s->dots);
    double t1 = now_ms();
    draw(s, screen);
    if (finish_each) glFinish();
    double t2 = now_ms();
    if (!last && in >= STAGE_SKIP) { double c = t2 - t0, iv = t0 - t_prev; sum_core += c; if (c > max_core) max_core = c; sum_iv += iv; if (iv > 18.5) n_late++;
        sum_sums += t1 - t0; sum_lines += nls; sum_len += len_sum; n_fig++; }
    if (!last && in == 30 && shot_prefix && s->shot) save_shot(st, screen);
    if (!last && in == STAGE_LEN - 1) { stage_end(s);
        if (st == NSTAGE - 1) { say("\nlines: drawn a frame. px: mean length on the screen. sums ms: the processor turning, projecting and building the strips.\n"
            "core ms: sums plus the driver's work. frame ms: one frame to the next, 16.67 is on time. late: frames over 18.5 ms of %d.\ngl error at the end: 0x%x\n", STAGE_LEN - STAGE_SKIP, glGetError());
            if (!getenv("LINES_STAY")) env_cb(RETRO_ENVIRONMENT_SHUTDOWN, 0); } }
    t_prev = t0; frame_no++;
    video_cb(RETRO_HW_FRAME_BUFFER_VALID, SW, SH, 0);
    audio_cb(silence, 735);
}

/* ---- libretro's fixed part ---- */
unsigned retro_api_version(void) { return RETRO_API_VERSION; }
void retro_set_environment(retro_environment_t cb) { env_cb = cb; }
void retro_set_video_refresh(retro_video_refresh_t cb) { video_cb = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb) { (void)cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_cb = cb; }
void retro_set_input_poll(retro_input_poll_t cb) { poll_cb = cb; }
void retro_set_input_state(retro_input_state_t cb) { (void)cb; }
void retro_init(void) { scene_start(); }
void retro_deinit(void) { if (tlog) fclose(tlog); tlog = 0; }
void retro_get_system_info(struct retro_system_info *i) { memset(i, 0, sizeof *i); i->library_name = "linespike"; i->library_version = "1"; i->valid_extensions = "lines"; i->need_fullpath = true; }
void retro_get_system_av_info(struct retro_system_av_info *i)
{
    memset(i, 0, sizeof *i); i->geometry.base_width = i->geometry.max_width = SW; i->geometry.base_height = i->geometry.max_height = SH;
    i->geometry.aspect_ratio = 4.0f / 3.0f; i->timing.fps = 60.0; i->timing.sample_rate = 44100.0;
}
void retro_set_controller_port_device(unsigned p, unsigned d) { (void)p; (void)d; }
void retro_reset(void) { frame_no = 0; }
bool retro_load_game(const struct retro_game_info *g)
{
    enum retro_pixel_format f = RETRO_PIXEL_FORMAT_XRGB8888; env_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &f);
    const char *e = getenv("LINES_LOG");
    if (e) snprintf(logpath, sizeof logpath, "%s", e); else if (g && g->path) snprintf(logpath, sizeof logpath, "%s.log", g->path);
    tlog = fopen(logpath, "w"); finish_each = getenv("LINES_FINISH") != 0; shot_prefix = getenv("LINES_SHOT");
    e = getenv("LINES_SET"); if (e && atoi(e) == 2) { stages = set2; NSTAGE = (int)(sizeof set2 / sizeof set2[0]); }
    say("linespike: %d x %d, %d frames a stage, the first %d of each left out%s\n", SW, SH, STAGE_LEN, STAGE_SKIP, finish_each ? ", waiting for the chip each frame" : "");
    memset(&hw, 0, sizeof hw); hw.context_type = RETRO_HW_CONTEXT_OPENGLES2; hw.context_reset = context_reset; hw.context_destroy = context_destroy;
    hw.bottom_left_origin = true; hw.depth = false; hw.stencil = false;
    if (!env_cb(RETRO_ENVIRONMENT_SET_HW_RENDER, &hw)) { say("the frontend refused OpenGL ES 2.0 hardware rendering\n"); return false; }
    return true;
}
bool retro_load_game_special(unsigned t, const struct retro_game_info *i, size_t n) { (void)t; (void)i; (void)n; return false; }
void retro_unload_game(void) {}
unsigned retro_get_region(void) { return RETRO_REGION_NTSC; }
size_t retro_serialize_size(void) { return 0; }
bool retro_serialize(void *d, size_t n) { (void)d; (void)n; return false; }
bool retro_unserialize(const void *d, size_t n) { (void)d; (void)n; return false; }
void *retro_get_memory_data(unsigned id) { (void)id; return 0; }
size_t retro_get_memory_size(unsigned id) { (void)id; return 0; }
void retro_cheat_reset(void) {}
void retro_cheat_set(unsigned i, bool e, const char *c) { (void)i; (void)e; (void)c; }
