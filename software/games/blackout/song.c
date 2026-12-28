// Blackout: the tune, as the rules count it. Whole numbers only: this is part of the game, because the marchers
// step when the guitar is struck, fire on the snare, and the players' guns keep time with it.
// A riff is two bars, thirty-two sixteenths, written as letters: a small letter is a palm-muted note, a capital an
// open chord that rings, a dot nothing. d e i f j g h a b c o are 0 1 2 3 4 5 6 7 8 10 12 semitones above the low D
// the guitars are tuned down to (D, E flat, F, G, A, B flat, C: the Phrygian mode, the dark one). The tune over a
// riff uses the same letters two octaves up, capitals an octave above that; a dash holds the note.
// How hard the band plays (the level, 0 to 4) follows how few marchers are left; it changes on a bar line, after a
// roll round the drums.
#include "bo.h"
Seq SQ;
typedef struct { const char *g, *m; } Riff;
static const Riff RIFF[] = {
    /*  0 the march      */ { "D...d.dd..d.F...D...d.dd..d.E.h.", 0 },
    /*  1                */ { "D...d.dd..d.F...D...d.d.B...C...", 0 },
    /*  2 the gallop     */ { "D.ddd.ddD.ddF.ddD.ddd.ddB.bbC.cc", 0 },
    /*  3                */ { "D.ddd.ddD.ddF.ddD.ddd.ddE.eeh.hh", 0 },
    /*  4 the charge     */ { "d.dFd.dGd.dFd.dEd.dFd.dGd.dBd.dA", "a---------g-f---g---------f-e---" },
    /*  5                */ { "d.dFd.dGd.dFd.dEd.dFd.dGd.dBd.dA", "f-----------e-f-g-------a-------" },
    /*  6                */ { "d.dFd.dGd.dFd.dEd.dFd.dGd.dBd.dA", "D---------c-b---c---------b-a---" },
    /*  7                */ { "d.dFd.dGd.dBd.dAB.b.C.c.D.dddddd", "b-----a-----g---a---------------" },
    /*  8 the storm      */ { "DdddddddFfffEeeeDdddddddBbbbCccc", "D-------F---E---D-------b---c---" },
    /*  9                */ { "DdddddddFfffGgggAaaaaaaaBbbbCccc", "D-------F---G---A-------B---C---" },
    /* 10                */ { "DdddddddFfffEeeeDdddHhhhAaaaAAAA", "D-------F---E---D---H---A-------" },
    /* 11 the last few   */ { "ddeeiiffjjgghhaaddeeiiffjjgghhaa", 0 },
    /* 12                */ { "aaaahhhhggggjjjjffffiiiieeeedddd", 0 },
    /* 13 the headliner  */ { "D...d...H...h...D...d.d.H...E.E.", 0 },
    /* 14                */ { "D...d...H...h...D.d.H.h.E.e.d.dd", 0 },
    /* 15                */ { "D.d.d.ddH.h.h.hhD.d.d.ddE.e.F.f.", "D-------H-------D-------E---F---" },
    /* 16                */ { "D.d.d.ddH.h.h.hhB.b.b.bbA.a.A.AA", "D-------H-------b-------a-------" },
};
enum { DR_HALF, DR_BACK, DR_DOUBLE, DR_BLAST };
static const u8 PHRASE[2][5][4] = { { { 0, 0, 0, 1 }, { 2, 2, 2, 3 }, { 4, 5, 6, 7 }, { 8, 9, 8, 10 }, { 11, 12, 11, 12 } },
                                    { { 13, 13, 13, 14 }, { 15, 15, 15, 16 }, { 4, 5, 6, 7 }, { 8, 9, 8, 10 }, { 11, 12, 11, 12 } } };
static const u8 STYLE[2][5] = { { DR_HALF, DR_BACK, DR_BACK, DR_DOUBLE, DR_BLAST }, { DR_HALF, DR_HALF, DR_BACK, DR_DOUBLE, DR_BLAST } };
static const u8 MODE7[7] = { 0, 1, 3, 5, 7, 8, 10 };
// the title: a clean guitar picking four chords, D minor, B flat, C, A
static const u8 ARP[32] = { 50, 57, 62, 64, 65, 64, 62, 57,  46, 53, 58, 62, 65, 62, 58, 53,  48, 55, 60, 64, 67, 64, 60, 55,  45, 52, 57, 61, 64, 61, 57, 52 };
// a solo: runs of sixteen notes, as steps of the mode above the D two octaves up
static const signed char LICK[5][16] = { { 0, 1, 2, 3, 1, 2, 3, 4, 2, 3, 4, 5, 3, 4, 5, 6 }, { 7, 4, 2, 4, 7, 4, 2, 4, 8, 5, 3, 5, 8, 5, 3, 5 }, { 0, 2, 4, 7, 9, 11, 14, 11, 9, 7, 4, 2, 0, 2, 4, 7 },
                                { 14, 13, 12, 11, 13, 12, 11, 10, 12, 11, 10, 9, 11, 10, 9, 8 }, { 7, 9, 11, 9, 7, 9, 11, 14, 11, 9, 11, 14, 16, 14, 11, 14 } };

static void ev(u32 t, int type, int a, int b) { if (bo_mf.n < 64) bo_mf.ev[bo_mf.n++] = (MEv){ t, (u8)type, (u8)a, (u8)b, 0 }; }
void seq_ev(int type, int a, int b) { ev(bo_mf.c0, type, a, b); }
static int semi(char ch) {
    switch (ch | 32) { case 'd': return 0; case 'e': return 1; case 'i': return 2; case 'f': return 3; case 'j': return 4; case 'g': return 5; case 'h': return 6; case 'a': return 7; case 'b': return 8; case 'c': return 10; case 'o': return 12; }
    return 0;
}
static int third_above(int n) {                              // the note two steps up the mode: the second guitar's line
    int s = ((n - 62) % 12 + 12) % 12;
    for (int i = 0; i < 7; i++) if (MODE7[i] == s) return n + (i + 2 < 7 ? MODE7[i + 2] - s : MODE7[i + 2 - 7] + 12 - s);
    return n + 3;
}
static int deg_note(int d) { return 74 + 12 * (d / 7) + MODE7[d % 7]; }
void seq_reset(void) { memset(&SQ, 0, sizeof SQ); SQ.bpm = SQ.bpm_to = 96 * 16; bo_mf.n = 0; bo_mf.gain = 256; }
void seq_mode(int m) { SQ.mode_to = m + 1; }                 // taken up at the start of the next frame, with everything cut
void seq_solo(int steps) { if (SQ.solo <= 0) { SQ.solo_n = 0; seq_ev(EV_SQUEAL, 0, 0); } if (steps > SQ.solo) SQ.solo = steps; }

static void drums(u32 t, int b, int style, int gh, int fill, int first) {
    if (first) { ev(t, EV_CRASH, 0, 255); ev(t, EV_KICK, 0, 255); SQ.hit |= F_CRASH | F_KICK; }
    if (fill) {                                              // a roll round the kit before the change
        if (b < 14) { ev(t, EV_SNARE, 0, b == 12 ? 255 : 200); SQ.hit |= F_ROLL; } else ev(t, EV_TOM, b - 14, 240);
        if (b == 12) { ev(t, EV_KICK, 0, 255); SQ.hit |= F_KICK; }
        return;
    }
    int kick = 0, snare = 0;
    if (style == DR_HALF) { snare = b == 8; kick = gh && b != 8; if ((b & 3) == 0) ev(t, EV_CHINA, 0, b == 0 ? 220 : 150); }
    else if (style == DR_BACK) { snare = b == 4 || b == 12; kick = (gh || b == 0 || b == 8) && !snare; if (!(b & 1)) ev(t, EV_HAT, 0, (b & 3) ? 130 : 220); }
    else if (style == DR_DOUBLE) { snare = b == 4 || b == 12; kick = !snare; if ((b & 3) == 0) ev(t, EV_CHINA, 0, 170); else if (!(b & 1)) ev(t, EV_HAT, 0, 150); }
    else { kick = !(b & 1); if (b & 1) { ev(t, EV_SNARE, 0, (b & 3) == 1 ? 180 : 230); SQ.hit |= F_ROLL; } snare = 0; if ((b & 3) == 0) ev(t, EV_CRASH, 0, 120); if (b == 4 || b == 12) SQ.hit |= F_SNARE; }
    if (kick && !first) { ev(t, EV_KICK, 0, style == DR_DOUBLE || style == DR_BLAST ? 215 : 255); SQ.hit |= F_KICK; }
    if (snare) { ev(t, EV_SNARE, 0, 255); SQ.hit |= F_SNARE; }
}
static void solo_step(u32 t) {
    int left = SQ.solo, two = SQ.bpm < 150 * 16;             // at a slow tempo the fingers go twice as fast
    if (left <= 6) { if (left == 6) { ev(t, EV_LEAD, deg_note(14), 0); ev(t, EV_HARM, deg_note(16), 0); } }   // the last note is held and shaken
    else for (int h = 0; h <= two; h++) { int k = SQ.solo_n++, lick = (k >> 4) % 5; ev(t + (u32)h * 2048u, EV_LEAD, deg_note(LICK[lick][k & 15]), 0); }
    SQ.lead_on = 1;
    if (--SQ.solo == 0) { ev(t + 4000u, EV_LEAD_OFF, 0, 0); SQ.lead_on = 0; }
}
static void step(u32 t) {
    SQ.hit |= F_STEP; int b = SQ.pos & 15;
    if (b == 0) SQ.hit |= F_BAR; if ((b & 3) == 0) SQ.hit |= F_BEAT;
    switch (SQ.mode) {
        case SQ_TITLE: {
            int p = SQ.pos & 63;
            if (!(p & 1)) { ev(t, EV_CLEAN, ARP[p >> 1], (p & 15) == 0 ? 255 : 170); SQ.hit |= F_GTR; }
            if (b == 0 || b == 3) { ev(t, EV_KICK, 0, b ? 110 : 160); SQ.hit |= F_KICK; }
            if (b == 8) SQ.hit |= F_SNARE;
            break; }
        case SQ_COUNT:
            if ((b & 3) == 0) ev(t, EV_STICK, 0, 0);
            if (SQ.pos == 15) { SQ.mode = SQ_PLAY; SQ.level = SQ.want; SQ.boss = SQ.want_boss; SQ.pos = -1; }
            break;
        case SQ_PLAY: case SQ_JUKE: {
            if (b == 0 && SQ.pos > 0 && (SQ.want != SQ.level || SQ.want_boss != SQ.boss)) { SQ.level = SQ.want; SQ.boss = SQ.want_boss; SQ.pos = 0; }
            int pos = SQ.pos & 127, s = pos & 31; const Riff *r = &RIFF[PHRASE[SQ.boss][SQ.level][pos >> 5]];
            char g = r->g[s]; int gh = 0;
            if (g != '.') { int open = g < 'a'; ev(t, EV_GTR, 38 + semi(g), open); gh = 1; SQ.hit |= F_GTR | (open ? F_OPEN : 0); }
            int fill = b >= 12 && (pos >= 124 || SQ.want != SQ.level || SQ.want_boss != SQ.boss);
            drums(t, b, STYLE[SQ.boss][SQ.level], gh, fill, pos == 0);
            if (SQ.solo > 0) solo_step(t);
            else if (r->m) { char m = r->m[s]; if (m == '.') { if (SQ.lead_on) ev(t, EV_LEAD_OFF, 0, 0); SQ.lead_on = 0; }
                else if (m != '-') { int n = (m < 'a' ? 74 : 62) + semi(m); ev(t, EV_LEAD, n, 0); ev(t, EV_HARM, third_above(n), 0); SQ.lead_on = 1; } }
            else if (SQ.lead_on) { ev(t, EV_LEAD_OFF, 0, 0); SQ.lead_on = 0; }
            break; }
        case SQ_CLEAR:                                       // the chord that is left ringing when the last light goes out
            if (SQ.pos == 0) { ev(t, EV_GTR, 38, 1); ev(t, EV_CRASH, 0, 255); ev(t, EV_KICK, 0, 255); ev(t, EV_CHINA, 0, 255); SQ.hit |= F_KICK | F_CRASH | F_GTR | F_OPEN; }
            if (SQ.pos < 8) { static const u8 up[8] = { 74, 77, 81, 86, 89, 93, 98, 98 }; if (SQ.pos < 7) ev(t, EV_LEAD, up[SQ.pos], 0); if (SQ.pos == 6) ev(t, EV_HARM, 93, 0); }
            if (SQ.pos == 30) ev(t, EV_LEAD_OFF, 0, 0);
            break;
        case SQ_OVER: {                                      // four chords going down, and the bar pushed after them
            static const u8 down[4] = { 38, 36, 34, 33 };
            if ((SQ.pos & 7) == 0 && SQ.pos < 32) { int i = SQ.pos >> 3; ev(t, EV_GTR, down[i], 1); ev(t, EV_KICK, 0, 255); ev(t, i == 3 ? EV_CRASH : EV_CHINA, 0, 255); SQ.hit |= F_KICK | F_GTR | F_OPEN; }
            if (SQ.pos == 32) ev(t, EV_DIVE, 0, 0);
            if (SQ.pos == 60) ev(t, EV_OFF, 0, 0);
            break; }
    }
    SQ.pos++;
}
void seq_frame(void) {
    SQ.hit = 0; bo_mf.n = 0; bo_mf.c0 = SQ.frac;
    if (SQ.mode_to) { SQ.mode = SQ.mode_to - 1; SQ.mode_to = 0; SQ.pos = 0; SQ.solo = 0; SQ.lead_on = 0; ev(bo_mf.c0, EV_OFF, 0, 0); if (SQ.mode == SQ_PLAY || SQ.mode == SQ_JUKE) { SQ.level = SQ.want; SQ.boss = SQ.want_boss; } }
    int d = SQ.bpm_to - SQ.bpm; if (d) SQ.bpm += d > 0 ? (d + 15) / 16 : -((-d + 15) / 16);
    u32 x = SQ.frac + (u32)(SQ.bpm * 64 / 225);              // sixteenths a frame, times 4096: (bpm / 16) x 4 / 3600 x 4096
    u32 k = 1; while (x >= 4096u * k) { step(4096u * k); k++; }
    bo_mf.c1 = x; SQ.frac = x - 4096u * (k - 1);
}
