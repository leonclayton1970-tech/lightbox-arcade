// The kit: the libretro core. RetroArch gives it the screen, the sound and the two sticks; the game is kit_game.
// API: libretro.h (https://github.com/libretro/RetroArch/blob/master/libretro-common/include/libretro.h)
// Test switches, all off unless set:
//   K_DEMO=1          ignore the sticks and keep no save                  K_SEED=n   start from another shuffle
//   K_MODE=n K_ARG=n  start in that mode with the computer on every stick (what n means is the game's own)
//   K_FUZZ=1          random sticks and buttons, to shake out faults
//   K_TRACE=file      one line a frame with a checksum of the game        K_SHOT=frame:file   save that frame (PPM)
//   K_LOG=file        every ten seconds, where the time in a frame went (with none set: the game file's name + .log)
//   K_THREADS=n       threads to draw with (1 to 4)                       K_WAV=file   the sound, raw 16-bit stereo at 44100
//   K_NOTE=1          the game's own tuning notes on the error stream
//   K_KEYS=list       scripted presses, as a person would make them: frame:stick:bits[:frames], comma between
//                     (stick 0 or 1, bits as the P_ values added up, held 4 frames unless said). Keeps no save.
#include "libretro.h"
#include "kit.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
Kit K; char k_save_path[1024];
static retro_video_refresh_t video_cb; static retro_environment_t env_cb; static retro_audio_sample_batch_t audio_cb;
static retro_input_poll_t poll_cb; static retro_input_state_t state_cb;
static FILE *tlog, *trace, *wav; static u32 fz = 4242; static u16 fpad[2]; static int shot_at = -1, started; static const char *shot_path; static unsigned run_no;
static struct { unsigned at, len; int pad; u16 bits; } keys[64]; static int nkeys;
// The sound of a frame is 735 samples, a sixtieth of a second. When a frame comes late the sound card has played more
// than that, and a game that goes on handing over 735 a frame leaves it short: on the cabinet that was heard as drops
// and pauses (docs/KIT.md, Speed). With "elastic" in the game file (or K_ELASTIC=1) the kit keeps count of how far the
// sound has fallen behind the clock and makes that much more for the next frame, so a late frame slows the game by a
// hair and leaves no gap. A frame on time is 735 as before, and so is every frame of a test run with no screen.
#define SND_MAX 1470
static s16 audio[SND_MAX * 2]; static double snd_ms; static int snd_n = 735, elastic, topups, topup_n; static double debt, fake_iv;
static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
static void mix_job(void) { double t = now_ms(); k_snd_mix(audio, snd_n); snd_ms = now_ms() - t; }

static int notes;
void k_note(const char *fmt, ...) { if (!notes) return; va_list ap; va_start(ap, fmt); fprintf(stderr, "%u: ", K.tick); vfprintf(stderr, fmt, ap); fputc('\n', stderr); va_end(ap); }
void k_save(void) {
    if (!k_save_path[0] || K.demo || K.fuzz || nkeys) return;
    FILE *f = fopen(k_save_path, "wb"); if (!f) return;
    int v[2] = { K.music, kit_game.save_size };
    fwrite("KITSV1", 1, 6, f); fwrite(v, sizeof v, 1, f); if (kit_game.save_size) fwrite(kit_game.save, 1, (size_t)kit_game.save_size, f); fclose(f);
}
static void save_load(void) {
    FILE *f = fopen(k_save_path, "rb"); if (!f) return;
    char magic[6]; int v[2];
    if (fread(magic, 1, 6, f) == 6 && !memcmp(magic, "KITSV1", 6) && fread(v, sizeof v, 1, f) == 1 && v[1] == kit_game.save_size) {
        static u8 tmp[1 << 18];
        if (v[1] <= (int)sizeof tmp && (v[1] == 0 || fread(tmp, 1, (size_t)v[1], f) == (size_t)v[1])) { K.music = v[0] != 0; if (v[1]) memcpy(kit_game.save, tmp, (size_t)v[1]); }
    }
    fclose(f);
}

void retro_init(void) {}
void retro_deinit(void) { if (trace) { fclose(trace); trace = 0; } if (tlog) { fclose(tlog); tlog = 0; } }
unsigned retro_api_version(void) { return RETRO_API_VERSION; }
void retro_set_environment(retro_environment_t cb) { env_cb = cb; bool yes = true; cb(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME, &yes); }
void retro_set_video_refresh(retro_video_refresh_t cb) { video_cb = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb) { (void)cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_cb = cb; }
void retro_set_input_poll(retro_input_poll_t cb) { poll_cb = cb; }
void retro_set_input_state(retro_input_state_t cb) { state_cb = cb; }
void retro_get_system_info(struct retro_system_info *i) {
    memset(i, 0, sizeof *i); i->library_name = kit_game.name; i->library_version = "1.0"; i->valid_extensions = kit_game.ext; i->need_fullpath = true;
}
void retro_get_system_av_info(struct retro_system_av_info *i) {
    memset(i, 0, sizeof *i);
    i->geometry.base_width = i->geometry.max_width = SW; i->geometry.base_height = i->geometry.max_height = SH;
    i->geometry.aspect_ratio = 4.0f / 3.0f; i->timing.fps = 60.0; i->timing.sample_rate = 44100.0;
}
void retro_set_controller_port_device(unsigned p, unsigned d) { (void)p; (void)d; }
void retro_reset(void) {}
bool retro_load_game(const struct retro_game_info *g) {
    enum retro_pixel_format f = RETRO_PIXEL_FORMAT_RGB565;
    if (!env_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &f)) { fprintf(stderr, "%s: the frontend cannot show 16-bit 5-6-5\n", kit_game.name); return false; }
    const char *e;
    memset(&K, 0, sizeof K); K.music = 1; K.smear = 2; K.grid = 48; K.base[0] = 56; K.base[1] = 132; K.base[2] = 196;
    notes = getenv("K_NOTE") != 0; K.demo = getenv("K_DEMO") != 0; K.fuzz = getenv("K_FUZZ") != 0;
    if ((e = getenv("K_LOG"))) tlog = fopen(e, "a");
    else if (g && g->path) { static char lp[1024]; snprintf(lp, sizeof lp, "%s.log", g->path); tlog = fopen(lp, "a"); }
    if ((e = getenv("K_TRACE"))) trace = fopen(e, "w");
    if ((e = getenv("K_WAV"))) wav = fopen(e, "wb");               // the sound as raw 16-bit stereo, to check its level
    if ((e = getenv("K_SHOT"))) { shot_at = atoi(e); shot_path = strchr(e, ':'); if (shot_path) shot_path++; else shot_at = -1; }
    nkeys = 0;
    if ((e = getenv("K_KEYS"))) for (const char *p = e; *p && nkeys < 64; ) { unsigned at = 0, len = 4; int pad = 0, bits = 0;
        int got = sscanf(p, "%u:%d:%d:%u", &at, &pad, &bits, &len); if (got >= 3) { keys[nkeys].at = at; keys[nkeys].len = len; keys[nkeys].pad = pad & 1; keys[nkeys].bits = (u16)bits; nkeys++; }
        p = strchr(p, ','); if (!p) break; p++; }
    k_save_path[0] = 0; elastic = 0; debt = 0; fake_iv = 0; snd_n = 735;
    if (g && g->path) { FILE *f = fopen(g->path, "r"); if (f) { char b[256]; size_t n = fread(b, 1, sizeof b - 1, f); b[n] = 0; fclose(f); if (strstr(b, "elastic")) elastic = 1; } }
    if ((e = getenv("K_ELASTIC"))) elastic = atoi(e) != 0;
    if ((e = getenv("K_IV"))) fake_iv = atof(e);                  // a test: pretend every frame came this many ms after the last
    if (g && g->path) { snprintf(k_save_path, sizeof k_save_path, "%s.save", g->path); if (!K.demo && !K.fuzz && !nkeys) save_load(); }
    k_fx_init((e = getenv("K_SEED")) ? (u32)atoi(e) : 1u);
    k_draw_side_job = mix_job; k_draw_start();
    kit_game.init();
    if ((e = getenv("K_MODE")) && kit_game.demo) { const char *a = getenv("K_ARG"); kit_game.demo(atoi(e), a ? atoi(a) : 0); }
    started = 1; run_no = 0;
    return true;
}
bool retro_load_game_special(unsigned t, const struct retro_game_info *g, size_t n) { (void)t; (void)g; (void)n; return false; }
void retro_unload_game(void) { if (started) { k_draw_stop(); started = 0; } }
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
void retro_run(void) {
    static double acc[6], tot, worst, last, prev, iv_acc, iv_mx, ms[6]; static int n, late;
    u16 pads[2] = { 0, 0 };
    if (poll_cb) poll_cb();
    if (!K.demo && state_cb) { pads[0] = read_pad(0); pads[1] = read_pad(1); }
    if (K.fuzz && run_no % 7 == 0) { fz = fz * 1664525u + 1013904223u; fpad[0] = (fz >> 8) & 0x7ff; fz = fz * 1664525u + 1013904223u; fpad[1] = (fz >> 8) & 0x7ff; }
    if (K.fuzz) { pads[0] = fpad[0]; pads[1] = fpad[1]; }
    for (int i = 0; i < nkeys; i++) if (run_no >= keys[i].at && run_no < keys[i].at + keys[i].len) pads[keys[i].pad] |= keys[i].bits;
    run_no++;
    double t0 = now_ms();
    K.tick++;
    for (int k = 0; k < 2; k++) { K.was[k] = K.pad[k]; K.pad[k] = pads[k]; K.hit[k] = (u16)(K.pad[k] & ~K.was[k]); }
    if (K.hit[0] & P_COIN) K.show_ms ^= 1;                    // the coin button shows the frame time
    kit_game.frame();
    k_fx_frame();
    ms[0] = now_ms() - t0; ms[5] = prev > 0 ? t0 - prev : 0; prev = t0;
    snd_n = 735;
    if (elastic) { double iv = fake_iv > 0 ? fake_iv : ms[5];
        if (iv > 0 && iv < 100.0) {                              // a pause (the player's menu, a load) is not made up
            debt = debt * 0.98 + iv * 44.1 - 735.0; if (debt < -220.0) debt = -220.0;     // samples the clock is ahead of us; small drift leaks away
            if (debt > 66.0) { int ex = (int)debt; if (ex > SND_MAX - 735) ex = SND_MAX - 735; snd_n = 735 + ex; debt -= ex; topups++; topup_n += ex; } } }
    k_draw_frame(ms);
    const u16 *view = k_draw_view();
    if (trace) { fprintf(trace, "%u %08x\n", run_no, kit_game.sum ? kit_game.sum() : 0u); fflush(trace); }
    if ((int)run_no == shot_at) { FILE *f = fopen(shot_path, "wb");
        if (f) { fprintf(f, "P6 %d %d 255\n", SW, SH);
            for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++) { u16 p = view[y * FW + x]; u8 c[3] = { (u8)((p >> 11) * 255 / 31), (u8)(((p >> 5) & 63) * 255 / 63), (u8)((p & 31) * 255 / 31) }; fwrite(c, 1, 3, f); }
            fclose(f); } }
    double wall = now_ms() - t0;
    if (tlog) {
        double iv = last > 0 ? t0 - last : 0; last = t0;
        for (int i = 0; i < 5; i++) acc[i] += ms[i];
        acc[5] += snd_ms;
        tot += wall; if (wall > worst) worst = wall; iv_acc += iv; if (iv > iv_mx) iv_mx = iv; if (iv > 20.0) late++;
        if (++n == 600) {
            fprintf(tlog, "frames %u: %.2f ms a frame (longest %.2f): rules %.2f, writing lights %.2f, wide glow %.2f, full-size pass %.2f, sharp details %.2f; sound %.2f on a spare thread; frames every %.2f ms (longest gap %.2f, %d of 600 later than 20 ms)",
                    run_no, tot / n, worst, acc[0] / n, acc[1] / n, acc[2] / n, acc[3] / n, acc[4] / n, acc[5] / n, iv_acc / n, iv_mx, late);
            if (elastic) fprintf(tlog, "; sound topped up %d times, %d samples", topups, topup_n);
            fputc('\n', tlog); topups = topup_n = 0;
            fflush(tlog); for (int i = 0; i < 6; i++) acc[i] = 0; tot = worst = iv_acc = iv_mx = 0; late = n = 0;
        }
    }
    video_cb(view, SW, SH, FW * 2);
    if (wav) fwrite(audio, 4, (size_t)snd_n, wav);
    if (audio_cb) audio_cb(audio, (size_t)snd_n);
}
unsigned retro_get_region(void) { return RETRO_REGION_NTSC; }
size_t retro_serialize_size(void) { return 0; }
bool retro_serialize(void *d, size_t n) { (void)d; (void)n; return false; }
bool retro_unserialize(const void *d, size_t n) { (void)d; (void)n; return false; }
void retro_cheat_reset(void) {}
void retro_cheat_set(unsigned i, bool e, const char *c) { (void)i; (void)e; (void)c; }
void *retro_get_memory_data(unsigned id) { (void)id; return 0; }
size_t retro_get_memory_size(unsigned id) { (void)id; return 0; }
