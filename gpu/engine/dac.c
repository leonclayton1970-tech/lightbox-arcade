// The engine's one-voice sound, in the manner of the early-1980s arcade boards that had no sound chip: a small
// program writes an 8-bit level to a converter, waits, and writes again, and the length of the wait is the pitch.
// Nothing here is copied from any
// of them: the routines are written from the description of the method, and every wave and figure is this engine's
// or the game's own.
// What is kept of the method:
//   - an 8-bit level held for a number of ticks of a pretend 895 kHz clock, never a sample rate; each sample sent to
//     the sound card (44,100 a second) is the average of the levels held during its 20.3 ticks, so edges stay hard
//     and pitch slides stay smooth;
//   - five kinds of routine: a short wave played through a list of pitches with fading, distorting repeats; a pulse
//     whose high and low times move separately; hiss that is all or nothing; a rumble that slides between random
//     levels; and a crackle of random flips whose gaps grow or shrink;
//   - one voice. A sound asked for with the same or a higher rank cuts the one playing dead; a lower one is not
//     heard at all. When nothing plays, the background rumble (the engine's thrust) comes back.
#include "eng.h"

#define CLOCK 895000.0f
#define TPS (CLOCK / 44100.0f)                 // ticks in one sample for the sound card

static const u8 WAVE[5][32] = {                 // the engine's own shapes: round, hard, ramp, jagged, and a round one with a ring to it
    { 128, 177, 218, 246, 255, 246, 218, 177, 128, 79, 38, 10, 0, 10, 38, 79 },
    { 240, 240, 240, 240, 16, 16, 16, 16 },
    { 0, 17, 34, 51, 68, 85, 102, 119, 136, 153, 170, 187, 204, 221, 238, 255 },
    { 255, 40, 200, 90, 160, 20, 230, 128, 60, 250, 10, 180, 100, 220, 0, 140 },
    { 128, 190, 232, 236, 208, 172, 154, 166, 200, 232, 236, 200, 128, 56, 20, 24, 56, 90, 102, 84, 48, 20, 24, 66, 128, 150, 128, 106, 128, 150, 128, 106 } };
static const u8 WLEN[5] = { 16, 8, 16, 16, 32 };

static struct {
    const EDac *seq; int left, rank, tune, loud;      // what is playing: the rest of its sequence, its rank, its pitch (256 = as written)
    int kind, vol; float level, hold;           // the level now and how many ticks of it are left
    u8 w[32]; int wl, wave, k, cyc, i, pass, add, started, live;      // wave with repeats
    int h, l, bh, bl, n, again;                 // pulse (sixteenths of a tick)
    int ticks, v, count;                        // hiss
    int lev, target, step, upd;                 // rumble
    int wait;                                   // crackle
} V;
static struct { int lev, target, step, vol; float hold, level; } B;      // the background rumble
static u32 lfsr = 0xACE1u; static float dc_x, dc_y;
static inline int bit(void) { u32 b = ((lfsr >> 0) ^ (lfsr >> 2) ^ (lfsr >> 3) ^ (lfsr >> 5)) & 1u; lfsr = (lfsr >> 1) | (b << 15); return (int)(lfsr & 1u); }      // a 16-bit shift register, the taps a well-known full-length set
static inline int rnd8(void) { int v = 0; for (int i = 0; i < 8; i++) v = v << 1 | bit(); return v; }

static void begin(const EDac *s) {
    V.kind = s->kind; V.vol = 255; V.started = 0;
    switch (s->kind) {
    case D_PAT: V.wave = e_clamp(s->p[0], 0, 4); V.wl = WLEN[V.wave]; memcpy(V.w, WAVE[V.wave], 32); V.k = V.cyc = V.i = V.pass = V.add = V.live = 0; V.vol = s->p[5] ? s->p[5] : 255; break;
    case D_PULSE: V.bh = V.h = s->p[0] * 16 * V.tune / 256; V.bl = V.l = s->p[1] * 16 * V.tune / 256; V.n = 0; V.again = s->p[6]; V.i = 0; V.vol = 235; break;
    case D_HISS: V.ticks = s->p[0]; V.v = s->p[3]; V.count = 0; break;
    case D_SLIDE: V.lev = V.target = 128 << 4; V.step = s->p[1]; V.upd = 0; V.vol = s->p[5] ? s->p[5] : 255; break;
    case D_CRACKLE: V.wait = s->p[0] * 16; V.count = 0; break;
    default: V.count = 1; break;
    }
}
// The next level and how long it is held. 0 when the sound has ended.
static int next(void) {
    const EDac *s = V.seq;
    switch (V.kind) {
    case D_PAT: {
        for (;;) {
            if (V.k >= s->n) {                                           // the list has been played: fade the wave and go round again, a step up or down
                if (!V.live || ++V.pass >= s->p[3]) return 0;
                for (int j = 0; j < V.wl; j++) V.w[j] = (u8)(V.w[j] - (WAVE[V.wave][j] >> s->p[4]));      // eight bits, so it may wrap: that is part of the sound
                V.add += s->p[2]; V.k = V.cyc = V.i = 0; V.live = 0; continue; }
            int period = s->list[V.k] * V.tune / 256 + V.add;
            if (period < 5 || period > 400) { V.k++; V.cyc = V.i = 0; continue; }      // a pitch that has slid out of range is dropped
            V.live = 1; V.level = (float)V.w[V.i]; V.hold = (float)period;
            if (++V.i >= V.wl) { V.i = 0; if (++V.cyc >= s->p[1]) { V.cyc = 0; V.k++; } }
            return 1; }
    }
    case D_PULSE:
        if (V.i == 0) { V.i = 1; V.level = 255; V.hold = (float)V.h / 16.0f; return 1; }
        V.i = 0; V.level = 0; V.hold = (float)V.l / 16.0f;
        if (++V.n % (s->p[4] > 0 ? s->p[4] : 1) == 0) { V.h += s->p[2]; V.l += s->p[3]; }
        if ((s->p[2] > 0 && V.h >= s->p[5] * 16) || (s->p[2] < 0 && V.h <= s->p[5] * 16) || V.h < 64 || V.l < 64 || V.n > 6000) {
            if (V.again-- <= 0) { V.kind = D_REST; V.count = 1; return 1; }         // let the last low time sound, then end
            V.bh += s->p[7] * 16; V.bl += s->p[7] * 16; if (V.bh < 64 || V.bl < 64) { V.kind = D_REST; V.count = 1; return 1; }
            V.h = V.bh; V.l = V.bl; }
        return 1;
    case D_HISS:
        if (V.v <= 0) return 0;
        V.level = bit() ? (float)V.v : 0; V.hold = (float)V.ticks;
        if (++V.count >= s->p[2]) { V.count = 0; V.v -= s->p[4]; V.ticks += s->p[1]; }
        return 1;
    case D_SLIDE: {
        if (V.upd >= s->p[4] || V.step < 3) return 0;
        if (V.lev == V.target) V.target = rnd8() << 4;
        int st = V.step; if (s->p[3] && bit()) st &= rnd8() | 0x0f;                  // the distortion: now and then the stride is cut at random
        if (st < 1) st = 1;
        if (V.lev < V.target) { V.lev += st; if (V.lev > V.target) V.lev = V.target; } else { V.lev -= st; if (V.lev < V.target) V.lev = V.target; }
        V.level = (float)(V.lev >> 4); V.hold = (float)s->p[0] * (0.75f + (float)rnd8() / 512.0f);       // an uneven stride, so the rate itself is not heard as a whine
        if (++V.upd, s->p[2] && V.upd % s->p[2] == 0) V.step -= (V.step >> 3) + 1;   // shorter strides: the roar darkens as it dies
        return 1; }
    case D_CRACKLE:
        if (++V.count > s->p[4] || (s->p[1] > 0 && V.wait >= s->p[2] * 16) || (s->p[1] < 0 && V.wait <= s->p[2] * 16)) return 0;
        V.level = bit() ? (float)s->p[3] : 0; V.hold = (float)V.wait / 16.0f * (0.4f + (float)rnd8() / 213.0f); V.wait += s->p[1];
        return 1;
    default:                                                              // a rest: silence at the middle level
        if (V.count-- <= 0) return 0;
        V.level = 128; V.hold = V.kind == D_REST && s->kind == D_REST ? (float)s->p[0] * (CLOCK / 1000.0f) : 1.0f;
        return 1;
    }
}
void e_dac(const EDac *seq, int count, int rank, int tune, int loud) {
    if (!seq || count < 1 || (V.seq && rank < V.rank)) return;
    V.seq = seq; V.left = count; V.rank = rank; V.tune = tune > 0 ? tune : 256; V.loud = loud > 0 ? loud : 255; V.hold = 0; begin(seq);
}
void e_dac_stop(void) { V.seq = 0; V.hold = 0; }
int e_dac_busy(void) { return V.seq ? V.rank : 0; }
void e_dac_back(int stride, int vol) { B.step = stride; B.vol = vol; }

// The frame's samples, added to both sides of the mix. Give this to e_snd_game.
void e_dac_mix(float *lr, int frames) {
    for (int n = 0; n < frames; n++) {
        float need = TPS, acc = 0;
        while (need > 0) {
            if (V.seq) {
                if (V.hold <= 0) { if (!next()) { if (--V.left > 0) { V.seq++; begin(V.seq); } else V.seq = 0; continue; } }
                float t = V.hold < need ? V.hold : need; acc += (128.0f + (V.level - 128.0f) * (float)(V.vol * V.loud) / 65025.0f) * t; V.hold -= t; need -= t;
            } else {
                if (B.hold <= 0) {                                         // the rumble: slide towards a random level, pick another
                    if (B.vol <= 0 || B.step <= 0) { B.level = 128; B.hold = need; B.lev = B.target = 128 << 4; }
                    else { if (B.lev == B.target) B.target = rnd8() << 4;
                        if (B.lev < B.target) { B.lev += B.step; if (B.lev > B.target) B.lev = B.target; } else { B.lev -= B.step; if (B.lev < B.target) B.lev = B.target; }
                        B.level = 128.0f + ((float)(B.lev >> 4) - 128.0f) * (float)B.vol / 255.0f; B.hold = 110.0f + (float)rnd8() * 0.35f; } }
                float t = B.hold < need ? B.hold : need; acc += B.level * t; B.hold -= t; need -= t;
            }
        }
        float x = (acc / TPS - 128.0f) / 128.0f, y = x - dc_x + 0.9957f * dc_y; dc_x = x; dc_y = y;      // take out the standing level, as a speaker's capacitor would
        float out = y * 0.55f; lr[2 * n] += out; lr[2 * n + 1] += out;
    }
}
