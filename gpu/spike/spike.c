/* gpuspike: a timing test, not a game. A libretro core that asks the frontend for OpenGL ES 2.0 and draws the kinds
 * of frame a graphics-chip engine for the cabinet would draw, one stage after another, and writes down what each cost.
 *
 * It answers, on the cabinet's Mali-400 through Mesa's Lima driver:
 *   what the chip is and what it supports (renderer, extensions, limits, shader precision, which render targets work);
 *   how many soft additive lights it draws at 60 a second (as four-corner sprites and as point sprites);
 *   how many full-screen layers of light it can lay over each other (fill rate);
 *   what the whole picture costs: lights into a half-size target, a two-pass blur at quarter size, then the screen.
 *
 * Each stage runs STAGE_LEN frames. For each it logs the time the core spent in retro_run (processor time, including
 * the driver's own work), and the time from one retro_run to the next. Under RetroArch with vsync the second figure is
 * the truth: 16.67 ms means every frame was on time. Run headless (host.c) the SPIKE_FINISH=1 switch waits for the
 * chip each frame so the first figure includes its work.
 *
 * libretro's hardware rendering is described at https://docs.libretro.com/development/cores/opengl-cores/ and in
 * libretro.h (struct retro_hw_render_callback). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include "libretro.h"
#include "gl.h"

#define SW 1024
#define SH 768
#define STAGE_LEN 300          /* frames a stage */
#define STAGE_SKIP 60          /* frames at the start of a stage left out of the figures */
#define MAXQ 8192              /* most four-corner sprites in one stage */
#define MAXP 20000             /* most point sprites in one stage */

#define GL_DEF(ret, name, args) ret (*gl##name) args;
GL_LIST(GL_DEF)

static retro_environment_t env_cb; static retro_video_refresh_t video_cb; static retro_audio_sample_batch_t audio_cb;
static retro_input_poll_t poll_cb; static retro_input_state_t input_cb;
static struct retro_hw_render_callback hw;
static FILE *logf; static int ready, finish_each, frame_no, failed;
static char logpath[1024] = "gpuspike.log";

static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void say(const char *fmt, ...)
{
    va_list a; va_start(a, fmt); if (logf) { vfprintf(logf, fmt, a); fflush(logf); } va_end(a);
    va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a);
}

/* ---- shaders. Mali-400's pixel processor works in 16-bit floats, so everything in a fragment shader is mediump and
 * every texture coordinate is worked out in the vertex shader and handed down (no sums on coordinates per pixel). ---- */
static const char *VS_SPRITE =
    "attribute vec2 aPos; attribute vec2 aUV; attribute vec4 aCol; uniform vec4 uXf; varying vec2 vUV; varying vec4 vCol;\n"
    "void main(){ vUV=aUV; vCol=aCol; gl_Position=vec4(aPos*uXf.xy+uXf.zw,0.0,1.0); }\n";
static const char *FS_SPRITE =
    "precision mediump float; uniform sampler2D uTex; varying vec2 vUV; varying vec4 vCol;\n"
    "void main(){ gl_FragColor=vCol*texture2D(uTex,vUV).r; }\n";
static const char *VS_POINT =
    "attribute vec2 aPos; attribute vec4 aCol; uniform vec4 uXf; uniform float uSize; varying vec4 vCol;\n"
    "void main(){ vCol=aCol; gl_PointSize=uSize; gl_Position=vec4(aPos*uXf.xy+uXf.zw,0.0,1.0); }\n";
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
static const char *FS_COPY =
    "precision mediump float; uniform sampler2D uTex; uniform vec4 uGain; varying vec2 vUV;\n"
    "void main(){ gl_FragColor=texture2D(uTex,vUV)*uGain; }\n";

static GLuint p_sprite, p_point, p_blur, p_copy, t_blob, vbo, ibo, vbo_fs;
static GLint u_sprite_xf, u_point_xf, u_point_size, u_blur_step, u_copy_gain;
static GLuint t_up[3]; static int up_w, up_h; static unsigned short *cpu_pic;
static GLuint fbo[3], ftex[3]; static int fw[3] = { SW / 2, SW / 4, SW / 4 }, fh[3] = { SH / 2, SH / 4, SH / 4 };
static int have_fbo;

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
    glBindAttribLocation(p, 0, "aPos"); glBindAttribLocation(p, 1, "aUV"); glBindAttribLocation(p, 2, "aCol");
    glLinkProgram(p); glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { glGetProgramInfoLog(p, sizeof msg, 0, msg); say("LINK FAILED (%s): %s\n", what, msg); failed = 1; }
    return p;
}

/* A render target: a texture with a framebuffer round it. Returns 1 if the chip accepts it. */
static int target(int k, GLenum fmt, GLenum type)
{
    glBindTexture(GL_TEXTURE_2D, ftex[k]);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)fmt, fw[k], fh[k], 0, fmt, type, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo[k]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ftex[k], 0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

static void precision(const char *name, GLenum sh, GLenum pr)
{
    GLint range[2] = { 0, 0 }, bits = 0; glGetShaderPrecisionFormat(sh, pr, range, &bits);
    say("  %-22s range 2^-%d to 2^%d, %d bits\n", name, range[0], range[1], bits);
}

static void context_reset(void)
{
#define GL_LOAD(ret, name, args) gl##name = (ret (*) args)hw.get_proc_address("gl" #name); if (!gl##name) { say("missing gl" #name "\n"); failed = 1; }
    GL_LIST(GL_LOAD)
    if (failed) return;
    GLint v[2] = { 0, 0 }; GLfloat f[2] = { 0, 0 };
    say("renderer  %s\nvendor    %s\nversion   %s\nshaders   %s\n", glGetString(GL_RENDERER), glGetString(GL_VENDOR), glGetString(GL_VERSION), glGetString(GL_SHADING_LANGUAGE_VERSION));
    say("extensions %s\n", glGetString(GL_EXTENSIONS));
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, v); say("largest texture %d\n", v[0]);
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, v); say("largest render buffer %d\n", v[0]);
    glGetIntegerv(GL_MAX_VARYING_VECTORS, v); say("varyings %d\n", v[0]);
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, v); say("texture units in a fragment shader %d\n", v[0]);
    glGetIntegerv(GL_MAX_FRAGMENT_UNIFORM_VECTORS, v); say("fragment uniforms %d\n", v[0]);
    glGetFloatv(GL_ALIASED_POINT_SIZE_RANGE, f); say("point sprite sizes %.0f to %.0f\n", f[0], f[1]);
    say("float precision:\n");
    precision("vertex highp", GL_VERTEX_SHADER, GL_HIGH_FLOAT); precision("vertex mediump", GL_VERTEX_SHADER, GL_MEDIUM_FLOAT);
    precision("fragment highp", GL_FRAGMENT_SHADER, GL_HIGH_FLOAT); precision("fragment mediump", GL_FRAGMENT_SHADER, GL_MEDIUM_FLOAT);

    p_sprite = program(VS_SPRITE, FS_SPRITE, "sprite"); p_point = program(VS_POINT, FS_POINT, "point");
    p_blur = program(VS_BLUR, FS_BLUR, "blur"); p_copy = program(VS_COPY, FS_COPY, "copy");
    u_sprite_xf = glGetUniformLocation(p_sprite, "uXf"); u_point_xf = glGetUniformLocation(p_point, "uXf");
    u_point_size = glGetUniformLocation(p_point, "uSize"); u_blur_step = glGetUniformLocation(p_blur, "uStep");
    u_copy_gain = glGetUniformLocation(p_copy, "uGain");

    /* the one picture every light is drawn from: a soft round spot, 64 across, brightness only */
    static unsigned char blob[64 * 64];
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
    static unsigned short idx[MAXQ * 6];
    for (int q = 0; q < MAXQ; q++) { unsigned short *i = idx + q * 6, b = (unsigned short)(q * 4); i[0] = b; i[1] = b + 1; i[2] = b + 2; i[3] = b + 2; i[4] = b + 1; i[5] = b + 3; }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof idx, idx, GL_STATIC_DRAW);
    static const float fs[] = { -1, -1, 0, 0,  1, -1, 1, 0,  -1, 1, 0, 1,  1, 1, 1, 1 };
    glBindBuffer(GL_ARRAY_BUFFER, vbo_fs); glBufferData(GL_ARRAY_BUFFER, sizeof fs, fs, GL_STATIC_DRAW);

    glGenFramebuffers(3, fbo); glGenTextures(3, ftex);
    int rgba = target(0, GL_RGBA, GL_UNSIGNED_BYTE), r565;
    say("render to an 8-8-8-8 texture: %s\n", rgba ? "yes" : "NO");
    r565 = target(1, GL_RGB, GL_UNSIGNED_SHORT_5_6_5);
    say("render to a 5-6-5 texture: %s\n", r565 ? "yes" : "NO");
    have_fbo = rgba || r565;
    for (int k = 0; k < 3 && have_fbo; k++) target(k, rgba ? GL_RGBA : GL_RGB, rgba ? GL_UNSIGNED_BYTE : GL_UNSIGNED_SHORT_5_6_5);
    say("gl error after setup: 0x%x\n\n", glGetError());
    say("%-46s %9s %9s %9s %6s %6s\n", "stage", "core ms", "worst", "frame ms", "late", "MHz");
    ready = 1;
}
static void context_destroy(void) { ready = 0; }

/* ---- the moving lights: whole-number places, bounced off the edges, so the processor's share is realistic ---- */
typedef struct { int x, y, vx, vy; unsigned char r, g, b; } Mote;
static Mote mote[MAXP]; static unsigned rs = 12345;
static unsigned rnd(void) { rs = rs * 1664525u + 1013904223u; return rs >> 8; }
static void motes_start(void)
{
    static const unsigned char pal[6][3] = { { 150, 90, 255 }, { 70, 230, 120 }, { 255, 180, 60 }, { 255, 70, 70 }, { 235, 225, 200 }, { 80, 160, 255 } };
    for (int k = 0; k < MAXP; k++) {
        Mote *m = &mote[k]; unsigned c; m->x = (int)(rnd() % (SW * 256)); m->y = (int)(rnd() % (SH * 256));
        m->vx = (int)(rnd() % 1024) - 512; m->vy = (int)(rnd() % 1024) - 512; c = rnd() % 6;
        m->r = pal[c][0]; m->g = pal[c][1]; m->b = pal[c][2];
    }
}
static void motes_move(int n)
{
    for (int k = 0; k < n; k++) { Mote *m = &mote[k]; m->x += m->vx; m->y += m->vy;
        if (m->x < 0 || m->x >= SW * 256) { m->vx = -m->vx; m->x += m->vx; } if (m->y < 0 || m->y >= SH * 256) { m->vy = -m->vy; m->y += m->vy; } }
}

typedef struct { float x, y; unsigned short u, v; unsigned char r, g, b, a; } QV;      /* 16 bytes a corner */
typedef struct { float x, y; unsigned char r, g, b, a; } PV;                           /* 12 bytes a point */
static QV qv[MAXQ * 4]; static PV pv[MAXP];

static void xf(GLint u, int w, int h) { glUniform4f(u, 2.0f / (float)w, 2.0f / (float)h, -1.0f, -1.0f); (void)h; }

static void draw_quads(int n, int size, int dim)
{
    float h = size * 0.5f; unsigned char s = (unsigned char)dim;
    for (int k = 0; k < n; k++) { Mote *m = &mote[k]; QV *q = qv + k * 4; float x = m->x / 256.0f, y = m->y / 256.0f;
        for (int c = 0; c < 4; c++) { q[c].x = x + ((c & 1) ? h : -h); q[c].y = y + ((c & 2) ? h : -h); q[c].u = (c & 1) ? 65535 : 0; q[c].v = (c & 2) ? 65535 : 0;
            q[c].r = (unsigned char)(m->r * s / 255); q[c].g = (unsigned char)(m->g * s / 255); q[c].b = (unsigned char)(m->b * s / 255); q[c].a = 255; } }
    glUseProgram(p_sprite); xf(u_sprite_xf, SW, SH);
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * 4 * sizeof(QV)), qv, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(QV), (void *)0); glVertexAttribPointer(1, 2, GL_UNSIGNED_SHORT, 1, sizeof(QV), (void *)8);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(QV), (void *)12);
    glBindTexture(GL_TEXTURE_2D, t_blob); glDrawElements(GL_TRIANGLES, n * 6, GL_UNSIGNED_SHORT, 0);
}
static void draw_points(int n, int size, int dim)
{
    unsigned char s = (unsigned char)dim;
    for (int k = 0; k < n; k++) { Mote *m = &mote[k]; PV *p = pv + k; p->x = m->x / 256.0f; p->y = m->y / 256.0f;
        p->r = (unsigned char)(m->r * s / 255); p->g = (unsigned char)(m->g * s / 255); p->b = (unsigned char)(m->b * s / 255); p->a = 255; }
    glUseProgram(p_point); xf(u_point_xf, SW, SH); glUniform1f(u_point_size, (float)size);
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(PV)), pv, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glDisableVertexAttribArray(1); glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(PV), (void *)0); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(PV), (void *)8);
    glBindTexture(GL_TEXTURE_2D, t_blob); glDrawArrays(GL_POINTS, 0, n);
}
static void full_screen(GLuint prog, GLuint tex)
{
    glUseProgram(prog); glBindBuffer(GL_ARRAY_BUFFER, vbo_fs);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glDisableVertexAttribArray(2);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, (void *)0); glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, (void *)8);
    glBindTexture(GL_TEXTURE_2D, tex); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

/* The software route as it is now: a picture drawn by the processor, 960 x 720 in 16-bit colour, copied to a texture
 * and stretched over the screen. RetroArch keeps a square power-of-two texture and updates part of it; Lima re-tiles
 * such an upload on the processor each frame and only stops for a texture that is overwritten whole
 * (lima_should_convert_linear in Mesa's lima_resource.c). The three stages show what each way costs. */
static void upload(int tw, int th, int turn, GLuint screen)
{
    if (!cpu_pic) { cpu_pic = malloc(960 * 720 * 2); for (int k = 0; k < 960 * 720; k++) cpu_pic[k] = (unsigned short)((k * 7) ^ (k >> 9)); }
    if (up_w != tw || up_h != th) {
        if (!t_up[0]) glGenTextures(3, t_up);
        for (int k = 0; k < 3; k++) { glBindTexture(GL_TEXTURE_2D, t_up[k]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, tw, th, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, 0);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }
        up_w = tw; up_h = th;
    }
    for (int k = 0; k < 960; k++) cpu_pic[(frame_no % 720) * 960 + k] ^= 0xffff;      /* something changes each frame */
    GLuint t = t_up[turn ? frame_no % turn : 0];
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2); glBindTexture(GL_TEXTURE_2D, t);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 960, 720, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, cpu_pic);
    glBindFramebuffer(GL_FRAMEBUFFER, screen); glViewport(0, 0, SW, SH); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_BLEND); glUseProgram(p_copy); glUniform4f(u_copy_gain, 1, 1, 1, 1); full_screen(p_copy, t);
}

typedef struct { const char *name; int kind, n, size, extra; } Stage;
enum { CLEAR, QUADS, POINTS, FILL, PIPE, UPLOAD };
static const Stage stages[] = {
    { "nothing but a clear", CLEAR, 0, 0, 0 },
    { "1,000 sprites 48 across", QUADS, 1000, 48, 0 },
    { "4,000 sprites 24 across", QUADS, 4000, 24, 0 },
    { "8,000 sprites 12 across", QUADS, 8000, 12, 0 },
    { "4,000 point sprites 24 across", POINTS, 4000, 24, 0 },
    { "8,000 point sprites 12 across", POINTS, 8000, 12, 0 },
    { "20,000 point sprites 6 across", POINTS, 20000, 6, 0 },
    { "2 full-screen layers of light", FILL, 2, 0, 0 },
    { "4 full-screen layers of light", FILL, 4, 0, 0 },
    { "8 full-screen layers of light", FILL, 8, 0, 0 },
    { "today: 960x720 5-6-5 into a 1024 square", UPLOAD, 1024, 1024, 0 },
    { "today: 960x720 5-6-5 into its own size", UPLOAD, 960, 720, 0 },
    { "the same, three textures in turn", UPLOAD, 960, 720, 3 },
    { "whole picture, 3,000 lights, one blur", PIPE, 3000, 16, 1 },
    { "whole picture, 8,000 lights, one blur", PIPE, 8000, 10, 1 },
    { "whole picture, 8,000 lights, two blurs", PIPE, 8000, 10, 2 },
    { "whole picture, 20,000 lights, two blurs", PIPE, 20000, 6, 2 },
};
#define NSTAGE ((int)(sizeof stages / sizeof stages[0]))

static void draw(const Stage *s, GLuint screen)
{
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_DITHER);
    glActiveTexture(GL_TEXTURE0);
    if (s->kind == UPLOAD) { upload(s->n, s->size, s->extra, screen); return; }
    if (s->kind == PIPE && have_fbo) {
        motes_move(s->n);
        /* 1. every light, soft, into the half-size target */
        glBindFramebuffer(GL_FRAMEBUFFER, fbo[0]); glViewport(0, 0, fw[0], fh[0]); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); draw_points(s->n, s->size, 120);
        /* 2. blurred across then down at quarter size, once or twice */
        glDisable(GL_BLEND); GLuint src = ftex[0];
        for (int pass = 0; pass < s->extra; pass++) {
            glBindFramebuffer(GL_FRAMEBUFFER, fbo[1]); glViewport(0, 0, fw[1], fh[1]); glUseProgram(p_blur); glUniform2f(u_blur_step, 1.0f / (float)fw[1], 0); full_screen(p_blur, src);
            glBindFramebuffer(GL_FRAMEBUFFER, fbo[2]); glViewport(0, 0, fw[2], fh[2]); glUseProgram(p_blur); glUniform2f(u_blur_step, 0, 1.0f / (float)fh[2]); full_screen(p_blur, ftex[1]);
            src = ftex[2];
        }
        /* 3. the screen: the lights as drawn, the glow over them, then the sharp hearts at full size */
        glBindFramebuffer(GL_FRAMEBUFFER, screen); glViewport(0, 0, SW, SH); glClearColor(0.01f, 0.01f, 0.03f, 1); glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
        glUseProgram(p_copy); glUniform4f(u_copy_gain, 0.6f, 0.6f, 0.6f, 1); full_screen(p_copy, ftex[0]);
        glUseProgram(p_copy); glUniform4f(u_copy_gain, 1.6f, 1.6f, 1.6f, 1); full_screen(p_copy, ftex[2]);
        draw_points(s->n, s->size / 3 > 2 ? s->size / 3 : 2, 255);
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, screen); glViewport(0, 0, SW, SH); glClearColor(0.01f, 0.01f, 0.03f, 1); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
    if (s->kind == QUADS) { motes_move(s->n); draw_quads(s->n, s->size, 200); }
    if (s->kind == POINTS) { motes_move(s->n); draw_points(s->n, s->size, 200); }
    if (s->kind == FILL) { glUseProgram(p_copy); glUniform4f(u_copy_gain, 0.12f, 0.12f, 0.12f, 1); for (int k = 0; k < s->n; k++) full_screen(p_copy, t_blob); }
}

/* ---- figures for the stage in hand ---- */
static double t_prev, sum_core, max_core, sum_iv; static int n_fig, n_late;
static long chip_clock(void)       /* the graphics chip's clock in MHz as the kernel reports it, 0 when it cannot be read */
{
    static const char *p[] = { "/sys/class/devfreq/1c40000.gpu/cur_freq", "/sys/devices/platform/soc/1c40000.gpu/devfreq/1c40000.gpu/cur_freq" };
    for (int k = 0; k < 2; k++) { FILE *f = fopen(p[k], "r"); long v = 0; if (f) { if (fscanf(f, "%ld", &v) != 1) v = 0; fclose(f); if (v) return v / 1000000; } }
    return 0;
}
static void stage_end(const Stage *s)
{
    if (!n_fig) return;
    say("%-46s %9.2f %9.2f %9.2f %6d %6ld\n", s->name, sum_core / n_fig, max_core, sum_iv / n_fig, n_late, chip_clock());
    sum_core = max_core = sum_iv = 0; n_fig = n_late = 0;
}

void retro_run(void)
{
    static short silence[735 * 2];
    double t0 = now_ms();
    poll_cb();
    if (!ready || failed) { video_cb(0, SW, SH, 0); audio_cb(silence, 735); return; }
    int st = frame_no / STAGE_LEN, in = frame_no % STAGE_LEN, last = st >= NSTAGE;
    const Stage *s = &stages[last ? NSTAGE - 1 : st];
    draw(s, (GLuint)hw.get_current_framebuffer());
    glUseProgram(0); glBindBuffer(GL_ARRAY_BUFFER, 0); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0); glBindTexture(GL_TEXTURE_2D, 0);
    if (finish_each) glFinish();
    double t1 = now_ms();
    if (!last && in >= STAGE_SKIP) { double c = t1 - t0, iv = t0 - t_prev; sum_core += c; if (c > max_core) max_core = c; sum_iv += iv; if (iv > 18.5) n_late++; n_fig++; }
    if (!last && in == STAGE_LEN - 1) { stage_end(s); if (st == NSTAGE - 1) say("\nframe ms is the time from one frame to the next: 16.67 means on time. late counts frames over 18.5 ms.\ngl error at the end: 0x%x\n", glGetError());
        if (st == NSTAGE - 1 && !getenv("SPIKE_STAY")) env_cb(RETRO_ENVIRONMENT_SHUTDOWN, 0); }      /* after the last stage only: ask the frontend to close, so the menu comes back by itself */
    t_prev = t0; frame_no++;
    video_cb(RETRO_HW_FRAME_BUFFER_VALID, SW, SH, 0);
    audio_cb(silence, 735);
    (void)input_cb;
}

/* ---- libretro's fixed part ---- */
unsigned retro_api_version(void) { return RETRO_API_VERSION; }
void retro_set_environment(retro_environment_t cb) { env_cb = cb; }
void retro_set_video_refresh(retro_video_refresh_t cb) { video_cb = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb) { (void)cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_cb = cb; }
void retro_set_input_poll(retro_input_poll_t cb) { poll_cb = cb; }
void retro_set_input_state(retro_input_state_t cb) { input_cb = cb; }
void retro_init(void) { motes_start(); }
void retro_deinit(void) { if (logf) fclose(logf); logf = 0; }
void retro_get_system_info(struct retro_system_info *i) { memset(i, 0, sizeof *i); i->library_name = "gpuspike"; i->library_version = "1"; i->valid_extensions = "spike"; i->need_fullpath = true; }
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
    const char *e = getenv("SPIKE_LOG");
    if (e) snprintf(logpath, sizeof logpath, "%s", e); else if (g && g->path) snprintf(logpath, sizeof logpath, "%s.log", g->path);
    logf = fopen(logpath, "w"); finish_each = getenv("SPIKE_FINISH") != 0;
    say("gpuspike: %d x %d, %d frames a stage, the first %d of each left out%s\n", SW, SH, STAGE_LEN, STAGE_SKIP, finish_each ? ", waiting for the chip each frame" : "");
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
