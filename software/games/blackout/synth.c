// Blackout: the band. Two rhythm guitars, a bass, drums, two lead guitars and a clean guitar, all made here.
//   A guitar string is a loop of noise that is fed back through a small filter (Karplus and Strong's plucked
//   string, Computer Music Journal 7(2), 1983): strike it and it rings at the pitch its length gives, then dies.
//   A rhythm guitar is three such strings (root, fifth, octave) into an amplifier: bass cut, a great deal of gain,
//   two soft clippers one after the other, then a speaker's tone (body at two hundred, mids scooped, nothing above five thousand).
//   The palm mute is the same string made to die in a tenth of a second. Each guitar is played twice, left and
//   right, a hundredth of a second apart and a hair out of tune, as records are made.
//   Leads are a saw wave into their own amplifier, with a slide between notes, a vibrato that comes in late and an
//   echo. Drums are sine drops and filtered noise.
// It plays the events the rules give it (bo_mf), to the sample, and nothing here feeds back into the rules.
// Filter formulas: Robert Bristow-Johnson's Audio EQ Cookbook (https://www.w3.org/TR/audio-eq-cookbook/).
#include "bo.h"
#include <math.h>
#define SR 44100.0f
#define PI 3.14159265f
MFrame bo_mf;

static u32 nz = 22222u;
static inline float frand(void) { nz = nz * 1664525u + 1013904223u; return (float)(int)(nz >> 9) / 4194304.0f - 1.0f; }
static inline float psin(float ph) { float p = 2.0f * ph - 1.0f; return -4.0f * p * (1.0f - fabsf(p)); }   // a sine near enough, ph 0..1
static inline float clip(float x) { return x / (1.0f + fabsf(x)); }
static float note_hz(int n) { return 440.0f * powf(2.0f, (float)(n - 69) / 12.0f); }

typedef struct { float b0, b1, b2, a1, a2, z1, z2; } Bq;
static void bq_set(Bq *q, int kind, float f, float Q, float dB) {   // kind 0 low pass, 1 high pass, 2 peak
    float w = 2.0f * PI * f / SR, cs = cosf(w), al = sinf(w) / (2.0f * Q), A = powf(10.0f, dB / 40.0f), a0;
    if (kind == 0) { q->b0 = (1 - cs) / 2; q->b1 = 1 - cs; q->b2 = (1 - cs) / 2; a0 = 1 + al; q->a1 = -2 * cs; q->a2 = 1 - al; }
    else if (kind == 1) { q->b0 = (1 + cs) / 2; q->b1 = -(1 + cs); q->b2 = (1 + cs) / 2; a0 = 1 + al; q->a1 = -2 * cs; q->a2 = 1 - al; }
    else { q->b0 = 1 + al * A; q->b1 = -2 * cs; q->b2 = 1 - al * A; a0 = 1 + al / A; q->a1 = -2 * cs; q->a2 = 1 - al / A; }
    q->b0 /= a0; q->b1 /= a0; q->b2 /= a0; q->a1 /= a0; q->a2 /= a0; q->z1 = q->z2 = 0;
}
static inline float bq(Bq *q, float x) { float y = q->b0 * x + q->z1; q->z1 = q->b1 * x - q->a1 * y + q->z2 + 1e-20f; q->z2 = q->b2 * x - q->a2 * y; return y; }

// ---- a string
#define KM 2047
typedef struct { float buf[KM + 1]; u32 w; int n, life; float fr, loss, lp; } Str;
static void pluck(Str *s, float hz, float t60, float dark, float gain) {
    float N = SR / hz - 0.5f, lp = 0, mean = 0, tmp[KM + 1]; if (N < 8) N = 8; if (N > 2000) N = 2000;
    s->n = (int)N; s->fr = N - (float)s->n; s->loss = powf(0.001f, 1.0f / (t60 * hz)); s->life = (int)(t60 * SR * 1.4f); s->lp = 0;
    int n = s->n + 2;
    for (int i = 0; i < n; i++) { lp += dark * (frand() - lp); tmp[i] = lp; mean += lp; }
    mean /= (float)n; gain *= 0.6f / sqrtf(dark);
    for (int i = 0; i < n; i++) s->buf[(s->w - (u32)n + (u32)i) & KM] = (tmp[i] - mean) * gain;
}
static inline float str(Str *s) {
    if (s->life <= 0) return 0;
    float a = s->buf[(s->w - (u32)s->n) & KM], b = s->buf[(s->w - (u32)s->n - 1u) & KM], o = a + s->fr * (b - a), y = 0.5f * (o + s->lp);
    s->lp = o; s->buf[s->w & KM] = y * s->loss; s->w++; s->life--; return o;
}

// ---- a guitar amplifier and its speaker
typedef struct { float hp, lp; Bq cut, scoop, bite, top; } Amp;   // bite: the body of the speaker box
static void amp_set(Amp *a, float top) { a->hp = a->lp = 0; bq_set(&a->cut, 1, 80.0f, 0.8f, 0); bq_set(&a->scoop, 2, 650.0f, 0.8f, -3.5f); bq_set(&a->bite, 2, 220.0f, 0.8f, 4.0f); bq_set(&a->top, 0, top, 0.75f, 0); }
static inline float amp(Amp *a, float x, float drive) {
    a->hp += 0.013f * (x - a->hp); x -= a->hp;               // the low end is cut before the gain, or it turns to mud
    x = clip(x * drive); x = clip(x * 3.0f + 0.25f) - 0.2f;  // the second clipper leans to one side, for the growl
    x = bq(&a->top, bq(&a->bite, bq(&a->scoop, bq(&a->cut, x))));
    a->lp += 0.42f * (x - a->lp); return a->lp;
}

static Str gs[2][3], cs[8]; static Amp ga[2], la[2];
static struct { int wait, note, open; } gpend[2];
static float b_ph, b_hz, b_env, b_dec, b_lp;
static float k_ph, k_f, k_env, k_cl, k_vel, s_ph, s_f, s_env, s_nz, s_hp, s_vel, h_env, h_hp, cr_env, cr_hp, cr_lp, ch_env, ch_hp, ch_hold, st_env, st_ph;
static struct { float ph, f, f2, env, vel; } tom[2]; static int ch_n;
static struct { float ph, hz, to, glide, env, gate, lfo, age, pre, wob; int off_in; } ld[2];
#define DM 16383
static float dl[DM + 1], dr[DM + 1]; static u32 dw; static float vol, sq_env, sq_ph;
static int ready, cs_next;

static void gtr_strike(int g, int note, int open) {
    float hz = note_hz(note) * (g ? 1.004f : 0.997f);
    if (open) { pluck(&gs[g][0], hz, 2.6f, 0.75f, 1.0f); pluck(&gs[g][1], hz * 1.4983f, 2.2f, 0.75f, 0.85f); pluck(&gs[g][2], hz * 2.0f, 1.8f, 0.7f, 0.7f); }
    else { pluck(&gs[g][0], hz, 0.11f, 0.22f, 1.1f); pluck(&gs[g][1], hz * 1.4983f, 0.09f, 0.22f, 0.6f); gs[g][2].life = 0; }
}
static void lead_note(int v, int note) {
    float hz = note_hz(note) * (v ? 1.003f : 1.0f);
    if (ld[v].gate < 0.5f || ld[v].env < 0.05f) { ld[v].hz = hz; ld[v].age = 0; }      // a fresh note is struck; one that follows another slides to it
    ld[v].to = hz; ld[v].glide = 0.006f; ld[v].gate = 1; ld[v].wob = 0; ld[v].off_in = 0; if (ld[v].age > 0.12f) ld[v].age = 0.12f;
}
static void fire(const MEv *e) {
    float vel = e->b ? (float)e->b / 255.0f : 1.0f;
    switch (e->type) {
        case EV_GTR: gtr_strike(0, e->a, e->b); gpend[1].wait = 480; gpend[1].note = e->a; gpend[1].open = e->b;
            b_hz = note_hz(e->a); b_env = 1.0f; b_dec = e->b ? 0.99997f : 0.9993f; break;
        case EV_MUTE: for (int g = 0; g < 2; g++) for (int i = 0; i < 3; i++) { gs[g][i].loss = 0.5f; if (gs[g][i].life > 3000) gs[g][i].life = 3000; } b_dec = 0.998f; break;
        case EV_KICK: k_ph = 0; k_f = 190.0f; k_env = 1; k_cl = 1; k_vel = vel; break;
        case EV_SNARE: s_ph = 0; s_f = 290.0f; s_env = 1; s_nz = 1; s_vel = vel; break;
        case EV_HAT: h_env = vel; break;
        case EV_CRASH: cr_env = vel; break;
        case EV_CHINA: ch_env = vel; break;
        case EV_TOM: { int i = e->a & 1; tom[i].ph = 0; tom[i].f = i ? 150.0f : 215.0f; tom[i].f2 = i ? 78.0f : 118.0f; tom[i].env = 1; tom[i].vel = vel; break; }
        case EV_LEAD: lead_note(0, e->a); break;
        case EV_HARM: lead_note(1, e->a); break;
        case EV_LEAD_OFF: ld[0].gate = ld[1].gate = 0; break;
        case EV_CLEAN: { Str *s = &cs[cs_next++ & 7]; pluck(s, note_hz(e->a), 2.4f, 0.5f, vel); break; }
        case EV_STICK: st_env = 1; st_ph = 0; break;
        case EV_DIVE: ld[0].hz = note_hz(86); ld[0].to = note_hz(38); ld[0].glide = 0.00008f; ld[0].gate = 1; ld[0].age = 1; ld[0].wob = 1; ld[0].off_in = 52000; ld[1].gate = 0; break;   // the bar pushed all the way down
        case EV_SQUEAL: sq_env = 1; break;                   // a pinched harmonic, to open a solo
        case EV_OFF: for (int g = 0; g < 2; g++) { gpend[g].wait = 0; for (int i = 0; i < 3; i++) { gs[g][i].loss = 0.4f; if (gs[g][i].life > 2500) gs[g][i].life = 2500; } }
            b_dec = 0.997f; ld[0].gate = ld[1].gate = 0; cr_env *= 0.2f; ch_env = 0; break;
    }
}
static void init(void) {
    amp_set(&ga[0], 4700.0f); amp_set(&ga[1], 4300.0f); amp_set(&la[0], 3600.0f); amp_set(&la[1], 3600.0f);
    for (int v = 0; v < 2; v++) { ld[v].hz = ld[v].to = 440.0f; ld[v].glide = 0.006f; }
    ready = 1;
}
static inline float lead(int v) {
    if (ld[v].env < 0.0005f && ld[v].gate < 0.5f) return 0;
    if (ld[v].off_in > 0 && --ld[v].off_in == 0) ld[v].gate = 0;
    ld[v].hz += ld[v].glide * (ld[v].to - ld[v].hz); ld[v].age += 1.0f / SR;
    ld[v].env += (ld[v].gate > 0.5f ? 0.004f : 0.0006f) * (ld[v].gate - ld[v].env);
    ld[v].lfo += (ld[v].wob > 0.5f ? 9.0f : 5.6f) / SR; if (ld[v].lfo >= 1) ld[v].lfo -= 1;
    float depth = ld[v].wob > 0.5f ? 0.03f : ld[v].age < 0.16f ? 0 : (ld[v].age - 0.16f) * 0.05f; if (depth > 0.011f && ld[v].wob < 0.5f) depth = 0.011f;
    float dt = ld[v].hz * (1.0f + depth * psin(ld[v].lfo)) / SR; ld[v].ph += dt; if (ld[v].ph >= 1) ld[v].ph -= 1;
    float t = ld[v].ph, saw = 2.0f * t - 1.0f;               // a saw with its step rounded off, so the high notes do not ring false
    if (t < dt) { float u = t / dt; saw -= u + u - u * u - 1.0f; } else if (t > 1.0f - dt) { float u = (t - 1.0f) / dt; saw -= u * u + u + u + 1.0f; }
    float x = saw + (t < 0.5f ? 0.3f : -0.3f);
    ld[v].pre += 0.35f * (x - ld[v].pre);
    return amp(&la[v], ld[v].pre * ld[v].env, 11.0f);
}
void bo_synth(float *lr, int frames) {
    if (!ready) init();
    int cnt = bo_mf.n, off[64], ord[64], e = 0; if (cnt > 64) cnt = 64;
    u32 span = bo_mf.c1 > bo_mf.c0 ? bo_mf.c1 - bo_mf.c0 : 1;
    for (int i = 0; i < cnt; i++) { u32 t = bo_mf.ev[i].t > bo_mf.c0 ? bo_mf.ev[i].t - bo_mf.c0 : 0; int o = (int)((u64)t * (u32)frames / span); off[i] = o >= frames ? frames - 1 : o;
        int j = i; while (j > 0 && off[ord[j - 1]] > off[i]) { ord[j] = ord[j - 1]; j--; } ord[j] = i; }
    float want = K.music ? (float)bo_mf.gain / 256.0f : 0.0f;
    for (int n = 0; n < frames; n++) {
        while (e < cnt && off[ord[e]] <= n) fire(&bo_mf.ev[ord[e++]]);
        vol += 0.0004f * (want - vol);
        if (gpend[1].wait > 0 && --gpend[1].wait == 0) gtr_strike(1, gpend[1].note, gpend[1].open);
        float g0 = amp(&ga[0], str(&gs[0][0]) + str(&gs[0][1]) + str(&gs[0][2]), 16.0f);
        float g1 = amp(&ga[1], str(&gs[1][0]) + str(&gs[1][1]) + str(&gs[1][2]), 16.0f);
        // the bass: under the guitars, the same notes
        float bs = 0;
        if (b_env > 0.001f) { b_ph += b_hz / SR; if (b_ph >= 1) b_ph -= 1; float x = ((2.0f * b_ph - 1.0f) * 0.6f + psin(b_ph)) * b_env; b_env *= b_dec; b_lp += 0.10f * (x - b_lp); bs = clip(b_lp * 2.5f); }
        // the drums
        float dm = 0, cyl = 0, cyr = 0;
        if (k_env > 0.001f) { k_ph += k_f / SR; if (k_ph >= 1) k_ph -= 1; k_f += (47.0f - k_f) * 0.0022f; dm += (psin(k_ph) * k_env + frand() * k_cl * 0.5f) * k_vel; k_env *= 0.99915f; k_cl *= 0.975f; }
        if (s_nz > 0.001f) { s_ph += s_f / SR; if (s_ph >= 1) s_ph -= 1; s_f += (185.0f - s_f) * 0.004f; float w = frand(); s_hp += 0.25f * (w - s_hp);
            dm += (psin(s_ph) * s_env * 0.7f + (w - s_hp) * s_nz * 1.1f) * s_vel; s_env *= 0.9982f; s_nz *= 0.99945f; }
        for (int i = 0; i < 2; i++) if (tom[i].env > 0.001f) { tom[i].ph += tom[i].f / SR; if (tom[i].ph >= 1) tom[i].ph -= 1; tom[i].f += (tom[i].f2 - tom[i].f) * 0.0007f;
            float s = psin(tom[i].ph) * tom[i].env * tom[i].vel * 0.8f; tom[i].env *= 0.99955f; dm += s * 0.7f; if (i) cyr += s * 0.3f; else cyl += s * 0.3f; }
        if (st_env > 0.001f) { st_ph += 1750.0f / SR; if (st_ph >= 1) st_ph -= 1; dm += (psin(st_ph) + frand() * 0.4f) * st_env * 0.5f; st_env *= 0.996f; }
        if (h_env > 0.001f) { float w = frand(); h_hp += 0.7f * (w - h_hp); float s = (w - h_hp) * h_env * 0.5f; h_env *= 0.9975f; cyl += s * 0.4f; cyr += s * 0.6f; }
        if (cr_env > 0.001f) { float w = frand(); cr_hp += 0.45f * (w - cr_hp); cr_lp += 0.6f * ((w - cr_hp) - cr_lp); float s = cr_lp * cr_env * (0.6f + 0.4f * cr_env); cr_env *= 0.99994f - 0.00004f * cr_env; cyl += s * 0.65f; cyr += s * 0.4f; }
        if (ch_env > 0.001f) { if ((ch_n++ & 3) == 0) ch_hold = frand(); ch_hp += 0.5f * (ch_hold - ch_hp); float s = (ch_hold - ch_hp) * ch_env * 0.55f; ch_env *= 0.99975f; cyl += s * 0.35f; cyr += s * 0.7f; }
        // the leads, the clean guitar, and the echo they share
        float l0 = lead(0), l1 = lead(1), cl = 0, cr = 0;
        for (int i = 0; i < 8; i++) if (cs[i].life > 0) { float s = str(&cs[i]); if (i & 1) { cl += s * 0.35f; cr += s; } else { cl += s; cr += s * 0.35f; } }
        if (sq_env > 0.001f) { sq_ph += (2350.0f + 900.0f * (1.0f - sq_env)) / SR; if (sq_ph >= 1) sq_ph -= 1; float s = clip(psin(sq_ph) * 5.0f) * sq_env * 0.5f; sq_env *= 0.99992f; l0 += s; }
        float ea = dl[(dw - 11800u) & DM], eb = dr[(dw - 11800u) & DM];
        dl[dw & DM] = (l0 + l1) * 0.5f + cl * 0.5f + eb * 0.36f; dr[dw & DM] = cr * 0.5f + ea * 0.36f; dw++;
        float l = g0 * 0.50f + g1 * 0.07f + bs * 0.30f + dm * 0.62f + cyl * 0.30f + l0 * 0.33f + l1 * 0.17f + cl * 1.2f + ea * 0.3f;
        float r = g1 * 0.50f + g0 * 0.07f + bs * 0.30f + dm * 0.62f + cyr * 0.30f + l1 * 0.33f + l0 * 0.17f + cr * 1.2f + eb * 0.3f;
        lr[2 * n] += l * vol; lr[2 * n + 1] += r * vol;
    }
    bo_mf.n = 0;
}
