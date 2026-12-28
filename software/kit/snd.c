// The kit: sound, all of it made here from sine waves, saw waves and noise. Taken from Wardlight's snd.c.
// The rules ask for a sound (k_snd) or set a hum going (k_hum); the music is a step sequencer. A tune is a tempo,
// a row of chords a bar long, and which sixteenths the bass, the plucked line, the kick and the hat sound on.
// It is mixed on the spare thread while the picture is drawn. Nothing here feeds back into the rules.
#include "kit.h"
#include <math.h>
#define RATE 44100.0f
#define NV 16
#define TAB 2048
#define NHUM 4
typedef struct { int type, on; float t, dur, f, f2, gain, pan, lp; u32 ph, ph2; } Voice;   // 1 thud 2 tick 3 bell 4 ping 5 crash 6 whoosh 7 zap
typedef struct { int delay, type; float f, f2, dur, gain, pan; } Later;
static Voice v[NV]; static Later later[24]; static float sine[TAB + 1]; static u32 nz = 12345, inc[128]; static int ready;
static u32 hum_ph[NHUM]; static float hum_g[NHUM], hum_want[NHUM], hum_f[NHUM], hum_fw[NHUM], hum_pan[NHUM], hum_lp[NHUM];
static inline float noise(void) { nz = nz * 1664525u + 1013904223u; return (float)(int)(nz >> 9) / 4194304.0f - 1.0f; }
static inline float osc(u32 ph) { return sine[ph >> 21]; }
static inline float saw(u32 ph) { return (float)(int)ph / 2147483648.0f; }
static inline u32 hz(float f) { return (u32)(f * (4294967296.0f / RATE)); }
static void init(void) { for (int i = 0; i <= TAB; i++) sine[i] = sinf(6.2831853f * (float)i / TAB); for (int n = 0; n < 128; n++) inc[n] = hz(440.0f * powf(2.0f, (float)(n - 69) / 12.0f)); for (int i = 0; i < NHUM; i++) { hum_pan[i] = 0.5f; hum_f[i] = hum_fw[i] = 110.0f; } ready = 1; }
static void start(int type, float f, float f2, float dur, float gain, float pan) {
    Voice *o = &v[0]; for (int i = 0; i < NV; i++) { if (!v[i].on) { o = &v[i]; break; } if (v[i].t / v[i].dur > o->t / o->dur) o = &v[i]; }
    memset(o, 0, sizeof *o); o->type = type; o->on = 1; o->f = f; o->f2 = f2; o->dur = dur < 0.01f ? 0.01f : dur; o->gain = gain; o->pan = pan < 0 ? 0 : pan > 1 ? 1 : pan;
}
void k_snd(int type, int f, int f2, int ms, int gain, int pan) { if (!K.fuzz) start(type, (float)f, (float)f2, (float)ms / 1000.0f, (float)gain / 1000.0f, (float)pan / 256.0f); }
void k_snd_after(int frames, int type, int f, int f2, int ms, int gain, int pan) {
    for (int i = 0; i < 24; i++) if (!later[i].type) { later[i] = (Later){ frames, type, (float)f, (float)f2, (float)ms / 1000.0f, (float)gain / 1000.0f, (float)pan / 256.0f }; return; }
}
void k_snd_run(const int *f, int n, int gap, int ms, int gain) { for (int i = 0; i < n; i++) k_snd_after(1 + i * gap, 3, f[i], f[i] * 2, ms, gain, 128); }
// hums: 0 and 1 are triangle waves, 2 is wind (noise through a filter that opens with hz), 3 is a soft saw
void k_hum(int i, int f, int gain, int pan) { if ((unsigned)i >= NHUM) return; hum_fw[i] = (float)(f < 1 ? 1 : f); hum_want[i] = (float)gain / 1000.0f; hum_pan[i] = (float)k_clamp(pan, 0, 256) / 256.0f; }

// ---- the music
static const KTune *tune, *want_tune; static int step, pluck_n; static float fade, samp, per_step;
static u32 b_ph, b_inc, p_ph, p_inc, pad_ph[6], pad_inc[6], k_ph; static float b_env, b_lp, p_env, pad_env, pad_lp, k_env, k_f, h_env;
static const KTune *asked;
void k_music(const KTune *t) { asked = t; }
static void music_step(void) {
    const KTune *t = tune; int bar = (step >> 4) & 3, s = step & 15, root = t->root[bar], third = t->minor[bar] ? 3 : 4;
    static const signed char tone[5] = { 0, 0, 7, 12, 0 };
    if (s == 0) { int n[3] = { root + 12, root + 12 + third, root + 19 }; for (int i = 0; i < 6; i++) pad_inc[i] = inc[n[i >> 1] & 127] + ((i & 1) ? inc[n[i >> 1] & 127] >> 8 : 0); pad_env = 0.0f; }
    if (t->bass >> s & 1) { b_inc = inc[(root - 12 + ((s == 14 && (step & 16)) ? 7 : 0)) & 127]; b_env = 1.0f; }
    if (t->pluck >> s & 1) { int k = t->shape[pluck_n++ & 7] % 5, semi = k == 1 ? third : k == 4 ? 12 + third : tone[k]; p_inc = inc[(root + 24 + semi) & 127]; p_env = 1.0f; }
    if (t->kick >> s & 1) { k_env = 1.0f; k_f = 150.0f; k_ph = 0; }
    if (t->hat >> s & 1) h_env = 1.0f;
    step++;
}
// A game that wants more than the step sequencer (a whole band, say) makes its own sound here: it is given the
// frame's samples as left, right pairs of floats, all zero, and adds to them. They join the mix before the limiter.
void (*k_snd_game)(float *lr, int frames);
void k_snd_mix(s16 *out, int frames) {
    static float gx[2 * 1536]; int have = k_snd_game && frames <= 1536;
    if (!ready) init();
    if (have) { memset(gx, 0, sizeof(float) * 2 * (size_t)frames); k_snd_game(gx, frames); }
    for (int i = 0; i < 24; i++) if (later[i].type && --later[i].delay <= 0) { start(later[i].type, later[i].f, later[i].f2, later[i].dur, later[i].gain, later[i].pan); later[i].type = 0; }
    want_tune = K.music ? asked : 0;
    for (int n = 0; n < frames; n++) {
        float l = 0, r = 0;
        // the music: a tune fades out before the next comes in
        if (tune != want_tune) { fade -= 1.0f / (0.35f * RATE); if (fade <= 0) { fade = 0; tune = want_tune; step = 0; pluck_n = 0; samp = 0; b_env = p_env = k_env = h_env = pad_env = 0; if (tune) per_step = RATE * 60.0f / (float)(tune->bpm < 30 ? 30 : tune->bpm) / 4.0f; } }
        else if (fade < 1.0f) fade += 1.0f / (0.5f * RATE);
        if (tune) {
            const KTune *t = tune;
            if ((samp -= 1.0f) <= 0) { samp += per_step; music_step(); }
            b_ph += b_inc; b_lp += (0.05f + 0.10f * b_env) * (saw(b_ph) * b_env - b_lp); b_env *= 0.99985f;
            p_ph += p_inc; float pl = (osc(p_ph) + 0.3f * osc(p_ph * 2)) * p_env; p_env *= 0.99975f;
            float pd = 0; for (int i = 0; i < 6; i++) { pad_ph[i] += pad_inc[i]; pd += saw(pad_ph[i]); } if (pad_env < 1.0f) pad_env += 1.0f / (0.6f * RATE); pad_lp += 0.035f * (pd * pad_env - pad_lp);
            k_ph += hz(k_f); k_f += (44.0f - k_f) * 0.0009f; float kk = osc(k_ph) * k_env * k_env; k_env *= 0.99965f;
            float hh = noise() * h_env * h_env; h_env *= 0.9985f;
            float m = (b_lp * 0.30f + kk * 0.34f) * fade, s1 = pl * 0.085f * (float)t->lead / 256.0f * fade, s2 = pad_lp * 0.030f * (float)t->pad / 256.0f * fade, s3 = hh * 0.035f * fade;
            l += m + s1 * 0.75f + s2 + s3 * 0.6f; r += m + s1 * 1.0f + s2 + s3;
        }
        for (int k = 0; k < NHUM; k++) {
            hum_g[k] += 0.0008f * (hum_want[k] - hum_g[k]); hum_f[k] += 0.002f * (hum_fw[k] - hum_f[k]);
            if (hum_g[k] < 0.0002f) continue;
            float s;
            if (k == 2) { float c = hum_f[k] / 8000.0f; if (c > 0.6f) c = 0.6f; hum_lp[k] += c * (noise() - hum_lp[k]); s = hum_lp[k] * 2.0f; }
            else { hum_ph[k] += hz(hum_f[k]); s = k == 3 ? (hum_lp[k] += 0.08f * (saw(hum_ph[k]) - hum_lp[k]), hum_lp[k]) : 2.0f * fabsf(saw(hum_ph[k])) - 1.0f; }
            l += s * hum_g[k] * (1 - hum_pan[k]); r += s * hum_g[k] * hum_pan[k];
        }
        for (int i = 0; i < NV; i++) { Voice *o = &v[i]; if (!o->on) continue;
            float u = o->t / o->dur, s = 0, d = 1 - u; if (u >= 1) { o->on = 0; continue; }
            switch (o->type) {
                case 1: o->ph += hz(o->f2 + (o->f - o->f2) * d * d * d); s = osc(o->ph) * d * d; break;
                case 2: s = noise() * d; break;
                case 3: o->ph += hz(o->f); o->ph2 += hz(o->f2); s = (osc(o->ph) + 0.35f * osc(o->ph2) * d) * d * d * d * (u < 0.01f ? u * 100 : 1); break;
                case 4: o->ph += hz(o->f + (o->f2 - o->f) * u); s = osc(o->ph) * d * d; break;
                case 5: o->ph += hz(o->f2 + (o->f - o->f2) * d * d * d); o->lp += (0.5f * d * d * d + 0.01f) * (noise() - o->lp); s = (o->lp * 1.6f + osc(o->ph) * 0.8f) * d; break;
                case 6: o->lp += (0.03f + 0.5f * u) * (noise() - o->lp); s = o->lp * 1.8f * d * (u < 0.1f ? u * 10 : 1); break;
                case 7: o->ph += hz(o->f + (o->f2 - o->f) * u); s = (saw(o->ph) > 0 ? 0.5f : -0.5f) * d * d; break;
            }
            l += s * o->gain * (1 - o->pan) * 1.4f; r += s * o->gain * o->pan * 1.4f; o->t += 1 / RATE;
        }
        if (have) { l += gx[2 * n]; r += gx[2 * n + 1]; }
        l = l / (1.0f + fabsf(l) * 0.5f); r = r / (1.0f + fabsf(r) * 0.5f);
        out[2 * n] = (s16)(l * 30000); out[2 * n + 1] = (s16)(r * 30000);
    }
}
