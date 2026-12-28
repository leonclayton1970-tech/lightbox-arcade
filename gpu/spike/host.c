/* host: runs gpuspike with no RetroArch and no screen, to check on the PC that it draws and to time it anywhere that
 * has EGL. It stands in for the frontend: makes an OpenGL ES 2.0 context on an off-screen surface, gives the core a
 * framebuffer of its own the way RetroArch does, runs a number of frames and can save one as a picture.
 *
 *   host core.so frames [frame-to-save out.ppm]
 *
 * The EGL names are written out here so nothing has to be installed to compile it (values from the Khronos EGL 1.5
 * header, https://registry.khronos.org/EGL/api/EGL/egl.h). It is a test tool: on the cabinet the real figures come from
 * running the core under RetroArch itself. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <dlfcn.h>
#include "libretro.h"
#include "gl.h"

typedef void *EGLDisplay, *EGLConfig, *EGLContext, *EGLSurface; typedef int EGLint; typedef unsigned EGLBoolean, EGLenum;
extern EGLDisplay eglGetDisplay(void *); extern EGLBoolean eglInitialize(EGLDisplay, EGLint *, EGLint *);
extern EGLBoolean eglBindAPI(EGLenum); extern EGLBoolean eglChooseConfig(EGLDisplay, const EGLint *, EGLConfig *, EGLint, EGLint *);
extern EGLContext eglCreateContext(EGLDisplay, EGLConfig, EGLContext, const EGLint *);
extern EGLSurface eglCreatePbufferSurface(EGLDisplay, EGLConfig, const EGLint *);
extern EGLBoolean eglMakeCurrent(EGLDisplay, EGLSurface, EGLSurface, EGLContext);
extern void (*eglGetProcAddress(const char *))(void); extern EGLint eglGetError(void);
#define EGL_OPENGL_ES_API 0x30A0
#define EGL_NONE 0x3038
#define EGL_SURFACE_TYPE 0x3033
#define EGL_PBUFFER_BIT 0x0001
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_OPENGL_ES2_BIT 0x0004
#define EGL_RED_SIZE 0x3024
#define EGL_GREEN_SIZE 0x3023
#define EGL_BLUE_SIZE 0x3022
#define EGL_WIDTH 0x3057
#define EGL_HEIGHT 0x3056
#define EGL_CONTEXT_CLIENT_VERSION 0x3098

#define GL_DEF(ret, name, args) ret (*gl##name) args;
GL_LIST(GL_DEF)

static struct retro_hw_render_callback *hw; static GLuint fb, fbtex; static int W = 1024, H = 768, got_frame;
static uintptr_t current_fb(void) { return fb; }
static retro_proc_address_t proc(const char *s) { return (retro_proc_address_t)eglGetProcAddress(s); }
static bool env(unsigned cmd, void *data)
{
    if (cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT) return true;
    if (cmd == RETRO_ENVIRONMENT_SET_HW_RENDER) { hw = data; hw->get_current_framebuffer = current_fb; hw->get_proc_address = proc; return hw->context_type == RETRO_HW_CONTEXT_OPENGLES2; }
    return false;
}
static void video(const void *d, unsigned w, unsigned h, size_t p) { (void)w; (void)h; (void)p; got_frame = d == RETRO_HW_FRAME_BUFFER_VALID; }
static size_t audio(const int16_t *d, size_t n) { (void)d; return n; }
static void poll(void) {}
static int16_t state(unsigned a, unsigned b, unsigned c, unsigned d) { (void)a; (void)b; (void)c; (void)d; return 0; }
static void die(const char *m) { fprintf(stderr, "host: %s (egl error 0x%x)\n", m, eglGetError()); exit(1); }

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "use: host core.so frames [frame out.ppm]\n"); return 2; }
    int frames = atoi(argv[2]), shot = argc > 4 ? atoi(argv[3]) : -1;
    EGLDisplay d = eglGetDisplay(0); EGLint n = 0; EGLConfig cfg;
    if (!d || !eglInitialize(d, 0, 0)) die("no EGL display (try EGL_PLATFORM=surfaceless)");
    const EGLint want[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
    eglBindAPI(EGL_OPENGL_ES_API);
    if (!eglChooseConfig(d, want, &cfg, 1, &n) || n < 1) die("no config");
    const EGLint cv[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE }, pb[] = { EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE };
    EGLContext c = eglCreateContext(d, cfg, 0, cv); EGLSurface s = eglCreatePbufferSurface(d, cfg, pb);
    if (!c || !s || !eglMakeCurrent(d, s, s, c)) die("no context");
#define GL_LOAD(ret, name, args) gl##name = (ret (*) args)eglGetProcAddress("gl" #name);
    GL_LIST(GL_LOAD)
    glGenTextures(1, &fbtex); glBindTexture(GL_TEXTURE_2D, fbtex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fbtex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) die("the host's own framebuffer is not complete");

    void *so = dlopen(argv[1], RTLD_NOW); if (!so) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    typedef void (*set_env_t)(retro_environment_t); typedef void (*set_video_t)(retro_video_refresh_t);
    typedef void (*set_audio_t)(retro_audio_sample_batch_t); typedef void (*set_poll_t)(retro_input_poll_t);
    typedef void (*set_state_t)(retro_input_state_t); typedef void (*plain_t)(void); typedef bool (*load_t)(const struct retro_game_info *);
#define SYM(type, name) type c_##name = (type)dlsym(so, "retro_" #name); if (!c_##name) { fprintf(stderr, "no retro_" #name "\n"); return 1; }
    SYM(set_env_t, set_environment) SYM(set_video_t, set_video_refresh) SYM(set_audio_t, set_audio_sample_batch)
    SYM(set_poll_t, set_input_poll) SYM(set_state_t, set_input_state) SYM(plain_t, init) SYM(plain_t, deinit)
    SYM(load_t, load_game) SYM(plain_t, run)
    c_set_environment(env); c_set_video_refresh(video); c_set_audio_sample_batch(audio);
    c_set_input_poll(poll); c_set_input_state(state); c_init();
    struct retro_game_info g = { "build/host.spike", 0, 0, 0 };
    if (!c_load_game(&g) || !hw) { fprintf(stderr, "host: the core would not load\n"); return 1; }
    if (hw->depth) { GLuint rb; glGenRenderbuffers(1, &rb); glBindRenderbuffer(GL_RENDERBUFFER, rb); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, W, H);
        glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) die("the host's framebuffer with depth is not complete"); }
    hw->context_reset();
    for (int f = 0; f < frames; f++) {
        c_run();
        if (f == shot) {
            unsigned char *px = malloc((size_t)W * H * 4); glBindFramebuffer(GL_FRAMEBUFFER, fb); glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
            FILE *o = fopen(argv[4], "wb"); fprintf(o, "P6\n%d %d\n255\n", W, H);
            for (int y = H - 1; y >= 0; y--) for (int x = 0; x < W; x++) fwrite(px + ((size_t)y * W + x) * 4, 1, 3, o);
            fclose(o); free(px); fprintf(stderr, "host: frame %d saved to %s (a frame was %s)\n", f, argv[4], got_frame ? "handed over" : "NOT handed over");
        }
    }
    c_deinit(); return 0;
}
