// Nightshoal (working title): step one, a look test on the new engine. Not the finished game.
// The kind of play is the side-scrolling rescue shooter: a ring of sea that wraps round, little ones living on the
// reef, takers that come down out of the dark to carry them off, and one ship to stop them. Shoot a taker and the
// little one it held sinks; catch it and set it down on the reef and it is home again. Everything here is original
// work: the look (all light, no pictures), the names, the sounds and the rules' figures are this game's own.
// What it is for: to see on the cabinet what the graphics-chip engine can show (full 1024 x 768, thousands of
// separate lights with a real glow, smooth scrolling) and how it feels to fly. All tuning is a first guess.
// Stick flies, button 1 fires, button 2 is the pulse. With nobody at the stick the computer flies.
#include "eng.h"
#include "sounds.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define WW 8192.0f             // once round the ring, in pixels
#define NL 10                  // little ones
#define MAXE 40
#define MAXSHOT 8
#define MAXBOLT 24
#define MAXPART 7000
#define NMOTE 2600
#define MAXPOP 8
#define TOP 66.0f              // the dark above: a little one carried past here is lost
#define TAU 6.2831853f

enum { ST_ATTRACT, ST_PLAY, ST_OVER };
enum { K_NONE, K_TAKER, K_HUNTER, K_POD, K_DART };
enum { T_SEEK, T_DIVE, T_LIFT };
enum { L_HOME, L_TAKEN, L_FALL, L_CARRIED, L_LOST };

#define C_SHIP 0xCFF4FF
#define C_JET 0x40C8FF
#define C_SHOT 0xFFF2A0
#define C_TAKER 0xFF3C8C
#define C_TENDRIL 0xB040FF
#define C_HUNTER 0xFF5A1E
#define C_POD 0x9CFF3C
#define C_DART 0xD8FF5A
#define C_BOLT 0xFF4040
#define C_REEF 0x28C0A8
#define C_KELP 0x1C8A56
#define C_FAR 0x0E3A58
#define C_MOTE 0x4A90C0
#define C_BONE 0xE8ECCD

typedef struct { float x, y, vx, vy; int face, alive, dead_t, grace, carry, cd; } Ship;
typedef struct { int kind, st, tgt, fire; float x, y, vx, vy, ph, born; } Enemy;
typedef struct { int st, by; float x, y, vy, ph, fear; } Little;
typedef struct { float x, y, vx; int life; } Shot;
typedef struct { float x, y, vx, vy; int life; } Bolt;
typedef struct { float x, y, vx, vy, size; int life, max; u32 rgb; } Part;
typedef struct { float x, y, vx, vy, p, heat; u32 tw; } Mote;
typedef struct { float x, y; int life; u32 rgb; char s[28]; } Pop;

static const char *NAME[NL] = { "PIP", "MOSS", "EMBER", "DOT", "WREN", "FINN", "IVY", "NOOK", "TAM", "BRIAR" };
static const u32 LCOL[NL] = { 0xFFC060, 0xFFE070, 0xFF9A60, 0xFFD8A0, 0xA8FFB0, 0x90E0FF, 0xC8FF80, 0xFFB0D0, 0xFFF0C0, 0xFFA840 };
static const int LNOTE[NL] = { 523, 587, 659, 784, 880, 1047, 1175, 1319, 1568, 1760 };

static struct {
    int state, t, wave, to_take, to_pod, spawn_t, clear_t, over_t, score, best, lives, pulses, human;
    float cam, off, pulse_r, pulse_x, pulse_y; int banner_t; char banner[40], banner2[40];
    Ship ship; Enemy e[MAXE]; Little l[NL]; Shot shot[MAXSHOT]; Bolt bolt[MAXBOLT]; Pop pop[MAXPOP];
} G;
static Part part[MAXPART]; static int npart;
static Mote mote[NMOTE];
static float kelp_x[28], kelp_h[28];

static const ETune TUNE_DRIVE = { 138, { 45, 45, 41, 43 }, { 1, 1, 0, 0 }, 0x5555, 0x9494, 0x1111, 0x4444, { 0, 2, 3, 2, 4, 2, 3, 1 }, 120, 150 };
static const ETune TUNE_CALM = { 92, { 45, 41, 48, 43 }, { 1, 0, 0, 0 }, 0x0101, 0x1010, 0, 0, { 0, 2, 3, 4, 2, 3, 1, 2 }, 256, 110 };

// ---- sound. One voice in the old arcade manner and no tune; or, chosen with button 3 on the title, the tune and soft sounds the first
// look had. i is the little one, where one is meant: each has a pitch of its own.
static int soft_sound;
static int pan_of(float x);
static void sfx(int ev, float x, int i) {
    if (!soft_sound) { e_dac(SOUND[ev].seq, SOUND[ev].n, SOUND[ev].rank, ev == S_TAKEN || ev == S_HOME || ev == S_LAND || ev == S_LOST ? 220 + i * 18 : 256, SOUND[ev].loud); return; }
    int pan = pan_of(x);
    switch (ev) {
    case S_SHOT: e_snd(7, 980, 260, 90, 95, pan); break;
    case S_BOLT: e_snd(4, 300, 180, 140, 100, pan); break;
    case S_KILL_TAKER: case S_KILL_HUNTER: case S_KILL_POD: e_snd(5, 260, 50, 380, 230, pan); break;
    case S_KILL_DART: e_snd(5, 520, 50, 180, 230, pan); break;
    case S_DROP: e_snd(4, 900, 500, 260, 160, pan); break;
    case S_LAND: e_snd(3, LNOTE[i], LNOTE[i] * 2, 500, 110, pan); break;
    case S_TAKEN: e_snd(4, 660, 990, 160, 230, pan); e_snd_after(11, 4, 660, 990, 160, 230, pan); e_snd_after(22, 4, 660, 990, 160, 230, pan); break;
    case S_CAUGHT: { static const int up[4] = { 523, 659, 784, 1047 }; e_snd_run(up, 4, 4, 300, 150); break; }
    case S_HOME: e_snd(3, LNOTE[i], LNOTE[i] * 2, 900, 200, pan); e_snd_after(8, 3, LNOTE[i] * 3 / 2, LNOTE[i] * 3, 900, 160, pan); break;
    case S_LOST: e_snd(1, 300, 60, 900, 330, pan); break;
    case S_TIDE: { static const int up[5] = { 392, 523, 659, 784, 1047 }; e_snd_run(up, 5, 5, 420, 170); break; }
    case S_PULSE: e_snd(6, 0, 0, 700, 380, 128); e_snd(1, 200, 40, 600, 380, 128); break;
    case S_START: e_snd(3, 660, 990, 500, 200, 128); break;
    case S_SHIP: e_snd(5, 180, 30, 900, 420, pan); e_snd(1, 120, 30, 700, 400, 128); break;
    default: break;
    }
}
static void tune(const ETune *t) { e_music(soft_sound ? t : 0); }

static float wrapx(float x) { while (x < 0) x += WW; while (x >= WW) x -= WW; return x; }
static float dxw(float a, float b) { float d = a - b; if (d > WW / 2) d -= WW; if (d < -WW / 2) d += WW; return d; }
static float reef(float x) { float t = x * (TAU / WW); return 648.0f + 36.0f * sinf(t * 3) + 20.0f * sinf(t * 7 + 1.3f) + 9.0f * sinf(t * 19 + 0.4f); }
static float sx_of(float x) { return dxw(x, G.cam) + SW / 2; }
static int pan_of(float x) { return e_clamp((int)(sx_of(x) * 256.0f / SW), 0, 256); }

// ---- small things that come and go
static void spray(float x, float y, int n, float speed, u32 rgb, float size, int life, float vx0, float vy0) {
    for (int i = 0; i < n && npart < MAXPART; i++) { Part *p = &part[npart++]; float a = e_frand() * TAU, s = speed * (0.15f + 0.85f * e_frand());
        p->x = x; p->y = y; p->vx = cosf(a) * s + vx0; p->vy = sinf(a) * s + vy0; p->size = size * (0.5f + e_frand()); p->max = p->life = life / 2 + (int)(e_rnd() % (unsigned)(life / 2 + 1)); p->rgb = rgb; }
}
static void pop(float x, float y, u32 rgb, const char *a, const char *b) {
    Pop *p = &G.pop[0]; for (int i = 0; i < MAXPOP; i++) { if (G.pop[i].life <= 0) { p = &G.pop[i]; break; } if (G.pop[i].life < p->life) p = &G.pop[i]; }
    p->x = x; p->y = y; p->life = 110; p->rgb = rgb; snprintf(p->s, sizeof p->s, "%s%s", a, b);
}
static void banner(const char *a, const char *b, int t) { snprintf(G.banner, sizeof G.banner, "%s", a); snprintf(G.banner2, sizeof G.banner2, "%s", b); G.banner_t = t; }
static void score(int n, float x, float y) { G.score += n; if (n >= 300) { char b[12]; snprintf(b, sizeof b, "+%d", n); pop(x, y - 26, C_BONE, b, ""); } }

// ---- the tide: who comes, and when
static int homes(void) { int n = 0; for (int i = 0; i < NL; i++) if (G.l[i].st != L_LOST) n++; return n; }
static int alive_enemies(void) { int n = 0; for (int i = 0; i < MAXE; i++) if (G.e[i].kind) n++; return n; }
static Enemy *spawn(int kind, float x, float y) {
    for (int i = 0; i < MAXE; i++) if (!G.e[i].kind) { Enemy *e = &G.e[i]; memset(e, 0, sizeof *e); e->kind = kind; e->x = wrapx(x); e->y = y; e->tgt = -1; e->ph = e_frand() * TAU; e->fire = 120 + (int)(e_rnd() % 200); return e; }
    return 0;
}
static void tide(int n) {
    G.wave = n; G.to_take = 3 + n > 11 ? 11 : 3 + n; G.to_pod = n < 2 ? 0 : n - 1 > 4 ? 4 : n - 1; G.spawn_t = 100; G.clear_t = 0;
    char b[24]; snprintf(b, sizeof b, "TIDE %d", n); banner(b, n == 1 ? "KEEP THE LITTLE ONES HOME" : "", 170);
}
static struct { u32 magic; int best; } K;                         // what the cabinet keeps between visits: the best score (a small file beside the game file, eng.h e_keep_save)
static void keep_best(void) { if (!E.demo && G.best > K.best) { K.best = G.best; e_keep_save(&K, sizeof K); } }      // never from a run with the computer at the stick
static void new_game(int state) {
    int best = G.best; float cam = G.cam; memset(&G, 0, sizeof G); G.best = best; G.cam = cam; G.state = state; npart = 0;
    G.lives = 3; G.pulses = 3; G.human = state == ST_PLAY;
    G.ship.x = wrapx(cam); G.ship.y = 330; G.ship.face = 1; G.ship.alive = 1; G.ship.grace = 120; G.ship.carry = -1; G.off = 200;
    for (int i = 0; i < NL; i++) { Little *l = &G.l[i]; l->st = L_HOME; l->by = -1; l->x = wrapx((i + 0.5f) * WW / NL + (e_frand() - 0.5f) * 300.0f); l->y = reef(l->x) - 10; l->ph = e_frand() * TAU; }
    tide(1); e_note("new game, %s", state == ST_PLAY ? "a person playing" : "the computer playing");
    tune(state == ST_PLAY ? &TUNE_DRIVE : &TUNE_CALM);
}
static void g_init(void) {
    for (int i = 0; i < NMOTE; i++) { Mote *m = &mote[i]; m->x = e_frand() * 2048.0f; m->y = 70 + e_frand() * 640.0f; m->p = 0.35f + 0.75f * e_frand(); m->vx = (e_frand() - 0.5f) * 0.2f; m->vy = (e_frand() - 0.5f) * 0.12f; m->tw = e_rnd(); }
    for (int k = 0; k < 28; k++) { kelp_x[k] = (k + e_frand() * 0.7f) * WW / 28; kelp_h[k] = 60 + e_frand() * 120; }
    E.back = 0x010309; E.glow_near = 0.75f; E.glow_wide = 1.6f;
    e_snd_game = e_dac_mix; if (getenv("NS_SOFT")) soft_sound = 1;
    if (!e_keep_load(&K, sizeof K) || K.magic != 0x4e533031u || K.best < 0) { memset(&K, 0, sizeof K); K.magic = 0x4e533031u; }
    G.best = K.best; e_table_seed(K.best); G.cam = 1000; new_game(ST_ATTRACT);
}

static void kill(Enemy *e, int by_player) {
    static const u32 c[5] = { 0, C_TAKER, C_HUNTER, C_POD, C_DART }; static const int pts[5] = { 0, 150, 200, 100, 50 };
    spray(e->x, e->y, e->kind == K_DART ? 50 : 170, e->kind == K_DART ? 4.0f : 6.5f, c[e->kind], 4.5f, 70, e->vx * 0.4f, e->vy * 0.4f);
    spray(e->x, e->y, 24, 2.5f, 0xFFFFFF, 6.0f, 26, 0, 0);
    sfx(e->kind == K_TAKER ? S_KILL_TAKER : e->kind == K_HUNTER ? S_KILL_HUNTER : e->kind == K_POD ? S_KILL_POD : S_KILL_DART, e->x, 0);
    if (by_player) score(pts[e->kind], e->x, e->y);
    if (e->kind == K_TAKER && e->st == T_LIFT && e->tgt >= 0 && G.l[e->tgt].st == L_TAKEN) { Little *l = &G.l[e->tgt]; l->st = L_FALL; l->by = -1; l->vy = 0; sfx(S_DROP, l->x, e->tgt); }
    if (e->kind == K_POD) for (int k = 0; k < 5; k++) { Enemy *d = spawn(K_DART, e->x, e->y); if (d) { d->vx = (e_frand() - 0.5f) * 8.0f; d->vy = (e_frand() - 0.5f) * 5.0f; d->born = 1; } }
    e->kind = K_NONE;
}
static void lose_ship(void) {
    Ship *s = &G.ship; if (!s->alive || s->grace) return;
    spray(s->x, s->y, 520, 9.0f, C_SHIP, 5.0f, 110, s->vx * 0.5f, 0); spray(s->x, s->y, 200, 4.0f, C_JET, 7.0f, 80, s->vx * 0.5f, 0);
    sfx(S_SHIP, s->x, 0);
    if (s->carry >= 0) { G.l[s->carry].st = L_FALL; G.l[s->carry].vy = 0; s->carry = -1; }
    s->alive = 0; s->dead_t = 110; G.lives--;
}

// ---- the computer at the stick
static u16 pilot(void) {
    Ship *s = &G.ship; u16 b = 0; if (!s->alive) return 0;
    float tx = s->x, ty = s->y; int go = 0, shoot = 0; float bd = 1e9f;
    for (int i = 0; i < NL; i++) if (G.l[i].st == L_FALL) { float d = fabsf(dxw(G.l[i].x, s->x)); if (d < bd && d < 1400) { bd = d; tx = G.l[i].x; ty = G.l[i].y + 6; go = 1; } }
    if (!go && s->carry >= 0) { tx = s->x + s->face * 60; ty = reef(s->x) - 34; go = 1; }
    if (!go) { Enemy *t = 0; bd = 1e9f;
        for (int i = 0; i < MAXE; i++) { Enemy *e = &G.e[i]; if (!e->kind) continue; float d = fabsf(dxw(e->x, s->x)) + (e->kind == K_TAKER && e->st == T_LIFT ? -2500.0f : 0) + (e->kind == K_HUNTER ? -400.0f : 0); if (d < bd) { bd = d; t = e; } }
        if (t) { float dx = dxw(t->x, s->x); ty = t->y;
            if (fabsf(dx) > 360) b |= dx > 0 ? P_RIGHT : P_LEFT; else if ((dx > 0) != (s->face > 0)) b |= dx > 0 ? P_RIGHT : P_LEFT; else if (fabsf(dx) < 130 && fabsf(s->vx) < 3) b |= dx > 0 ? P_LEFT : P_RIGHT;
            if (fabsf(t->y - s->y) < 15 && (dx > 0) == (s->face > 0) && fabsf(dx) < 640) shoot = 1; }
    } else { float dx = dxw(tx, s->x), stop = s->vx * fabsf(s->vx) * 0.5f / 0.42f;      // how far the ship runs on if it lets go now
        if (dx - stop > 24) b |= P_RIGHT; else if (dx - stop < -24) b |= P_LEFT; }
    if (ty - s->y > 7) b |= P_DOWN; else if (ty - s->y < -7) b |= P_UP;
    for (int i = 0; i < MAXBOLT; i++) { Bolt *o = &G.bolt[i]; if (o->life <= 0) continue; float dx = dxw(o->x, s->x), dy = o->y - s->y; if (fabsf(dx) < 150 && fabsf(dy) < 36) { b &= (u16)~(P_UP | P_DOWN); b |= dy > 0 ? P_UP : P_DOWN; } }
    for (int i = 0; i < MAXE; i++) { Enemy *e = &G.e[i]; if (!e->kind) continue; float dx = dxw(e->x, s->x), dy = e->y - s->y; if (fabsf(dx) < 90 && fabsf(dy) < 40 && !shoot) { b &= (u16)~(P_UP | P_DOWN); b |= dy > 0 ? P_UP : P_DOWN; } }
    if (shoot) b |= P_B1;
    int near = 0; for (int i = 0; i < MAXE; i++) if (G.e[i].kind && fabsf(dxw(G.e[i].x, s->x)) < 520) near++;
    if (near >= 7 && G.pulses && G.pulse_r <= 0 && (E.tick & 1)) b |= P_B2;
    return b;
}

// ---- one sixtieth of a second
static void g_frame(void) {
    Ship *s = &G.ship; G.t++;
    u16 human = (u16)(E.pad[0] | E.pad[1]), hit = (u16)(E.hit[0] | E.hit[1]), pad, press;
    if (G.state == ST_ATTRACT && (hit & P_B3)) { soft_sound ^= 1; e_dac_stop(); e_dac_back(0, 0); tune(&TUNE_CALM); sfx(S_HOME, 0, 4); hit &= (u16)~P_B3; }
    if (G.state == ST_ATTRACT && (hit & (P_ANY | P_START))) { new_game(ST_PLAY); sfx(S_START, 0, 0); return; }
    if (G.state == ST_PLAY && !E.demo) { pad = human; press = hit; }
    else { static u16 was; pad = pilot(); press = (u16)(pad & ~was); was = pad; }

    // the ship
    if (s->alive) {
        int thrust = 0;
        if (pad & P_RIGHT) { s->vx += 0.42f; s->face = 1; thrust = 1; } else if (pad & P_LEFT) { s->vx -= 0.42f; s->face = -1; thrust = 1; } else s->vx *= 0.975f;
        s->vx = e_clampf(s->vx, -13.0f, 13.0f);
        float want = (pad & P_DOWN) ? 6.5f : (pad & P_UP) ? -6.5f : 0; s->vy += (want - s->vy) * 0.3f;
        s->x = wrapx(s->x + s->vx); s->y = e_clampf(s->y + s->vy, TOP + 22, reef(s->x) - 16);
        if (thrust && (G.t & 1)) spray(s->x - s->face * 34, s->y, 2, 1.3f, 0x2890D8, 4.0f, 26, -s->face * 4.5f + s->vx * 0.4f, 0);
        if (s->cd) s->cd--; if (s->grace) s->grace--;
        if ((pad & P_B1) && !s->cd) for (int i = 0; i < MAXSHOT; i++) if (G.shot[i].life <= 0) { Shot *o = &G.shot[i]; o->x = s->x + s->face * 36; o->y = s->y; o->vx = s->face * 27.0f + s->vx; o->life = 26; s->cd = 6; sfx(S_SHOT, s->x, 0); break; }
        if ((press & P_B2) && G.pulses && G.pulse_r <= 0) { G.pulses--; G.pulse_r = 1; G.pulse_x = s->x; G.pulse_y = s->y; sfx(S_PULSE, s->x, 0); }
        if (soft_sound) { e_hum(0, 70 + (int)(fabsf(s->vx) * 9), thrust ? 150 : 60, pan_of(s->x)); e_hum(2, 300 + (int)(fabsf(s->vx) * 180), (int)(fabsf(s->vx) * 7), 128); e_dac_back(0, 0); }
        else { e_hum(0, 60, 0, 128); e_hum(2, 300, 0, 128); e_dac_back(6 + (int)(fabsf(s->vx) * 3.0f), thrust ? 190 : (int)(fabsf(s->vx) * 7.0f)); }      // the engine: a rumble that rises with speed, heard when nothing else is
    } else { e_hum(0, 60, 0, 128); e_hum(2, 300, 0, 128); e_dac_back(0, 0);
        if (--s->dead_t <= 0) { if (G.lives < 0) { if (G.state != ST_OVER) { G.state = ST_OVER; G.over_t = 420; if (G.score > G.best && G.human) { G.best = G.score; keep_best(); } banner("GAME OVER", "", 420); tune(&TUNE_CALM); e_note("game over: no ships left, score %d, tide %d, %d home", G.score, G.wave, homes()); } }
            else { s->alive = 1; s->grace = 150; s->vx = s->vy = 0; s->y = 330; s->carry = -1; } } }
    G.off += (s->face * 200.0f - G.off) * 0.045f; G.cam = wrapx(s->x + G.off);

    // shots
    for (int i = 0; i < MAXSHOT; i++) { Shot *o = &G.shot[i]; if (o->life <= 0) continue; o->life--; float x0 = o->x; o->x = wrapx(o->x + o->vx);
        for (int k = 0; k < MAXE; k++) { Enemy *e = &G.e[k]; if (!e->kind) continue; float r = e->kind == K_DART ? 13.0f : 19.0f, mid = dxw(e->x, x0) - o->vx * 0.5f;
            if (fabsf(mid) < fabsf(o->vx) * 0.5f + r && fabsf(e->y - o->y) < r) { kill(e, 1); o->life = 0; break; } } }

    // the pulse: a ring of light from the ship that bursts whatever it passes
    if (G.pulse_r > 0) { G.pulse_r += 24;
        for (int k = 0; k < MAXE; k++) { Enemy *e = &G.e[k]; if (!e->kind) continue; float d = hypotf(dxw(e->x, G.pulse_x), e->y - G.pulse_y); if (d < G.pulse_r && d > G.pulse_r - 60) kill(e, 1); }
        for (int k = 0; k < MAXBOLT; k++) { Bolt *o = &G.bolt[k]; if (o->life > 0 && hypotf(dxw(o->x, G.pulse_x), o->y - G.pulse_y) < G.pulse_r) o->life = 0; }
        if (G.pulse_r > 820) G.pulse_r = 0; }

    // those who come out of the dark
    float hard = 1.0f + 0.08f * (G.wave - 1);
    for (int k = 0; k < MAXE; k++) { Enemy *e = &G.e[k]; if (!e->kind) continue; e->ph += 0.06f; if (e->born < 1) e->born += 0.02f;
        float dxs = dxw(s->x, e->x), dys = s->y - e->y;
        if (e->kind == K_TAKER) {
            Little *l = e->tgt >= 0 ? &G.l[e->tgt] : 0;
            if (e->st != T_LIFT && (!l || l->st != L_HOME)) {                // find one nobody else is after
                e->tgt = -1; e->st = T_SEEK; int start = (int)(e_rnd() % NL);
                for (int n = 0; n < NL && e->tgt < 0; n++) { int i = (start + n) % NL, taken = 0; if (G.l[i].st != L_HOME) continue;
                    for (int j = 0; j < MAXE; j++) if (G.e[j].kind == K_TAKER && &G.e[j] != e && G.e[j].tgt == i) taken = 1;
                    if (!taken) e->tgt = i; }
                if (e->tgt < 0) { e->kind = K_HUNTER; continue; }
                l = &G.l[e->tgt];
            }
            if (e->st == T_SEEK) { float dx = dxw(l->x, e->x), cruise = 190 + 50 * sinf(e->ph * 0.3f); e->vx += ((dx > 0 ? 1.7f : -1.7f) * hard - e->vx) * 0.05f; e->x = wrapx(e->x + e->vx); e->y += (cruise - e->y) * 0.02f; if (fabsf(dx) < 10) e->st = T_DIVE; }
            else if (e->st == T_DIVE) { e->x = wrapx(e->x + dxw(l->x, e->x) * 0.1f); e->y += 1.8f * hard; float d = fabsf(dxw(l->x, e->x)); if (d < 160) l->fear = 1;
                if (e->y >= l->y - 22) { l->st = L_TAKEN; l->by = k; e->st = T_LIFT; pop(l->x, l->y - 44, C_TAKER, NAME[e->tgt], " IS TAKEN"); sfx(S_TAKEN, e->x, e->tgt); } }
            else { e->y -= 0.85f * hard; e->x = wrapx(e->x + 0.5f * sinf(e->ph * 0.7f)); l->x = e->x; l->y = e->y + 24; l->fear = 1;
                if (e->y < TOP) { l->st = L_LOST; l->by = -1; pop(e->x, TOP + 30, C_BOLT, NAME[e->tgt], " IS LOST"); sfx(S_LOST, e->x, e->tgt); spray(e->x, e->y + 20, 120, 5.0f, LCOL[e->tgt], 4.0f, 90, 0, 1.0f); e->kind = K_HUNTER; e->tgt = -1; } }
        } else if (e->kind == K_HUNTER) {
            e->vx += (dxs > 0 ? 0.13f : -0.13f) * hard; e->vx = e_clampf(e->vx, -6.2f * hard, 6.2f * hard); e->x = wrapx(e->x + e->vx);
            e->y += ((s->y + 70 * sinf(e->ph * 0.8f)) - e->y) * 0.03f; e->y = e_clampf(e->y, TOP + 20, reef(e->x) - 20);
            if ((G.t & 3) == 0) spray(e->x, e->y, 1, 0.6f, C_HUNTER, 3.0f, 26, -e->vx * 0.3f, 0);
        } else if (e->kind == K_POD) { e->x = wrapx(e->x + 0.5f * sinf(e->ph * 0.11f + k)); e->y += 0.5f * sinf(e->ph * 0.5f); }
        else { e->vx += (dxs > 0 ? 0.22f : -0.22f); e->vx = e_clampf(e->vx, -7.5f, 7.5f); e->vy += (dys > 0 ? 0.08f : -0.08f) + 0.25f * sinf(e->ph * 2.2f); e->vy = e_clampf(e->vy, -3.5f, 3.5f);
            e->x = wrapx(e->x + e->vx); e->y = e_clampf(e->y + e->vy, TOP + 16, reef(e->x) - 14); }
        if (e->kind != K_DART && e->kind != K_POD && --e->fire <= 0) { e->fire = (e->kind == K_HUNTER ? 110 : 210) + (int)(e_rnd() % 160);
            float d = hypotf(dxs, dys); if (s->alive && d < 640 && d > 90) for (int i = 0; i < MAXBOLT; i++) if (G.bolt[i].life <= 0) { Bolt *o = &G.bolt[i]; o->x = e->x; o->y = e->y; o->vx = dxs / d * 3.4f * hard; o->vy = dys / d * 3.4f * hard; o->life = 260; sfx(S_BOLT, e->x, 0); break; } }
        if (s->alive && fabsf(dxs) < 22 && fabsf(dys) < 18) { lose_ship(); if (!s->alive && e->kind) kill(e, 0); }
    }
    for (int i = 0; i < MAXBOLT; i++) { Bolt *o = &G.bolt[i]; if (o->life <= 0) continue; o->life--; o->x = wrapx(o->x + o->vx); o->y += o->vy; if (o->y < TOP - 10 || o->y > reef(o->x)) o->life = 0;
        if (s->alive && fabsf(dxw(o->x, s->x)) < 15 && fabsf(o->y - s->y) < 11) { o->life = 0; lose_ship(); } }

    // the little ones
    for (int i = 0; i < NL; i++) { Little *l = &G.l[i]; l->ph += 0.05f; l->fear *= 0.95f;
        if (l->st == L_FALL) { l->vy += (1.35f - l->vy) * 0.04f; l->y += l->vy; l->x = wrapx(l->x + 0.3f * sinf(l->ph));
            if (s->alive && s->carry < 0 && fabsf(dxw(l->x, s->x)) < 30 && fabsf(l->y - s->y) < 28) { l->st = L_CARRIED; s->carry = i; score(500, l->x, l->y); sfx(S_CAUGHT, l->x, i); }
            else if (l->y >= reef(l->x) - 10) { l->st = L_HOME; l->y = reef(l->x) - 10; sfx(S_LAND, l->x, i); } }
        else if (l->st == L_CARRIED) { l->x = s->x; l->y = s->y + 22;
            if (!s->alive) { l->st = L_FALL; l->vy = 0; }
            else if (s->y > reef(s->x) - 50) { l->st = L_HOME; l->y = reef(l->x) - 10; s->carry = -1; score(500, l->x, l->y); pop(l->x, l->y - 44, LCOL[i], NAME[i], " IS HOME");
                sfx(S_HOME, l->x, i); spray(l->x, l->y, 60, 2.5f, LCOL[i], 3.5f, 70, 0, -1.0f); } }
        else if (l->st == L_HOME) l->y = reef(l->x) - 10 - 2.5f * (1 + sinf(l->ph));
    }

    // lights that fade, and the dust of the sea
    for (int i = 0; i < npart; ) { Part *p = &part[i]; if (--p->life <= 0) { *p = part[--npart]; continue; } p->x = wrapx(p->x + p->vx); p->y += p->vy; p->vx *= 0.965f; p->vy = p->vy * 0.965f + 0.012f; i++; }
    float ssx = sx_of(s->x);
    for (int i = 0; i < NMOTE; i++) { Mote *m = &mote[i]; m->x += m->vx; m->y += m->vy; m->vx += ((float)((m->tw >> 4) & 15) / 80.0f - 0.09f - m->vx) * 0.02f; m->vy *= 0.97f; m->heat *= 0.975f;
        if (m->x < 0) m->x += 2048; else if (m->x >= 2048) m->x -= 2048; if (m->y < 70) m->y += 640; else if (m->y > 710) m->y -= 640;
        if (m->p > 0.75f && s->alive) { float mx = m->x - G.cam * m->p; mx -= 2048.0f * floorf(mx / 2048.0f); mx -= 512.0f; float dx = mx - ssx, dy = m->y - s->y, d2 = dx * dx + dy * dy;
            if (d2 < 120.0f * 120.0f) { float f = (1.0f - d2 / (120.0f * 120.0f)) * 0.16f; m->vx += s->vx * f * 0.6f + dx * f * 0.02f; m->vy += s->vy * f * 0.6f + dy * f * 0.03f; m->heat = 1; } } }
    for (int i = 0; i < MAXPOP; i++) if (G.pop[i].life > 0) { G.pop[i].life--; G.pop[i].y -= 0.35f; }
    if (G.banner_t) G.banner_t--;

    // the tide
    if (G.state == ST_OVER) { if (e_table_busy()) return;                                 // letters for the table are asked for once the game-over words have gone
        if (G.over_t > 0 && --G.over_t <= 0 && G.human && e_table_take(G.score, 2)) return;
        if (G.over_t <= 0) new_game(ST_ATTRACT); return; }
    if (!homes()) { G.state = ST_OVER; G.over_t = 420; if (G.score > G.best && G.human) { G.best = G.score; keep_best(); } banner("THE REEF IS DARK", "", 420); tune(&TUNE_CALM); e_note("game over: the reef is dark, score %d, tide %d", G.score, G.wave); return; }
    if (G.to_take + G.to_pod > 0) { if (--G.spawn_t <= 0) { G.spawn_t = 95; float x = s->x + 700 + e_frand() * (WW - 1400);
        if (G.to_take) { G.to_take--; spawn(K_TAKER, x, TOP + 6); } else { G.to_pod--; spawn(K_POD, x, 200 + e_frand() * 260); } } }      // raiders arrive silently: a burst of noise for each, always off the screen, read as the thrust stuttering
    else if (!alive_enemies()) { if (!G.clear_t) { G.clear_t = 210; int bonus = 100 * homes() * G.wave; G.score += bonus; char a[24], b[40]; snprintf(a, sizeof a, "TIDE %d HELD", G.wave); snprintf(b, sizeof b, "%d HOME   BONUS %d", homes(), bonus); banner(a, b, 200);
            sfx(S_TIDE, s->x, 0); if (G.pulses < 3) G.pulses++; }
        else if (--G.clear_t == 1) { e_note("tide %d held, score %d, %d home, %d ships", G.wave, G.score, homes(), G.lives); tide(G.wave + 1); } }
}

// ---- the picture: nothing but lists of lights, lines and words for the chip
static void arc(float cx, float cy, float r, float a0, float a1, int n, float w, u32 rgb, float a, int glow) {
    float px = cx + cosf(a0) * r, py = cy + sinf(a0) * r;
    for (int i = 1; i <= n; i++) { float t = a0 + (a1 - a0) * i / n, x = cx + cosf(t) * r, y = cy + sinf(t) * r; e_line(px, py, x, y, w, rgb, a, glow); px = x; py = y; }
}
static void draw_little(float x, float y, int i, const Little *l) {
    float sh = l->fear > 0.2f ? sinf(l->ph * 9) * 1.6f : 0; x += sh; u32 c = LCOL[i];
    e_glow(x, y, 70, c, 0.45f); arc(x, y, 10, 0, TAU, 12, 5, c, 1.0f, 0);                                  // a round body of light, dark inside so the eyes show
    e_line(x - 10, y + 2, x - 19 - 2 * sinf(l->ph * 2), y + 5 + 4 * sinf(l->ph * 2), 5, c, 0.8f, 0);      // a tail that wags
    int blink = ((int)(l->ph * 6) % 70) < 3; float eye = l->fear > 0.2f ? 6.5f : 5.0f;
    if (!blink) { e_spark(x - 3.6f, y - 1.5f, eye, 0xFFFFFF, 1); e_spark(x + 3.6f, y - 1.5f, eye, 0xFFFFFF, 1); }
}
static void draw_enemy(float x, float y, const Enemy *e) {
    float a = e->born < 1 ? e->born : 1, t = e->ph;
    if (e->kind == K_TAKER) {
        arc(x, y, 20, 3.14159f, TAU, 8, 6, C_TAKER, a, 1); e_line(x - 20, y, x + 20, y, 5, C_TAKER, a * 0.8f, 0);
        e_spark(x, y - 8, 10, 0xFFD0E8, a); e_glow(x, y - 4, 80, C_TAKER, a * 0.4f);
        float len = e->st == T_LIFT ? 9.0f : 7.0f;
        for (int k = -1; k <= 1; k++) { float px = x + k * 12, py = y + 1; for (int j = 1; j <= 3; j++) { float nx = x + k * 12 + sinf(t * 1.3f + k + j) * 3.5f * j * 0.6f - (e->st == T_LIFT ? k * j * 1.6f : 0), ny = y + 1 + j * len; e_line(px, py, nx, ny, 5, C_TENDRIL, a * (1.0f - j * 0.15f), 0); px = nx; py = ny; } }
    } else if (e->kind == K_HUNTER) {
        float f = e->vx >= 0 ? 1 : -1, j = 2 * sinf(t * 5);
        e_line(x + f * 26, y, x - f * 14, y - 11 + j, 6, C_HUNTER, 1, 1); e_line(x + f * 26, y, x - f * 14, y + 11 - j, 6, C_HUNTER, 1, 1);
        e_line(x - f * 14, y - 11 + j, x - f * 4, y, 5, C_HUNTER, 1, 0); e_line(x - f * 14, y + 11 - j, x - f * 4, y, 5, C_HUNTER, 1, 0);
        e_spark(x + f * 6, y, 8, 0xFFE0A0, 1); e_glow(x, y, 80, C_HUNTER, 0.6f);
    } else if (e->kind == K_POD) {
        float r = 13 + 2.5f * sinf(t * 1.5f); for (int k = 0; k < 8; k++) { float an = t * 0.4f + k * TAU / 8; e_spark(x + cosf(an) * r, y + sinf(an) * r, 7, C_POD, a); }
        e_spark(x, y, 10, 0xF0FFD0, a); e_glow(x, y, 76, C_POD, a * 0.5f);
    } else { float f = e->vx >= 0 ? 1 : -1; e_line(x + f * 13, y, x - f * 8, y - 7, 5, C_DART, 1, 1); e_line(x + f * 13, y, x - f * 8, y + 7, 5, C_DART, 1, 1); e_glow(x, y, 34, C_DART, 0.4f); }
}
static void g_draw(void) {
    Ship *s = &G.ship; float t = (float)G.t;
    // the dark above, the far reef, the weed and the reef itself
    for (int i = -1; i < 34; i++) { float x0 = i * 32.0f, u0 = G.cam * 0.55f + x0, u1 = u0 + 32;
        e_line(x0, 566 + 46 * sinf(u0 * 0.004184f) + 22 * sinf(u0 * 0.011156f + 2), x0 + 32, 566 + 46 * sinf(u1 * 0.004184f) + 22 * sinf(u1 * 0.011156f + 2), 7, C_FAR, 1.0f, 0);
        float w0 = G.cam + x0 - 512, w1 = w0 + 32; e_line(x0, TOP - 16 + 5 * sinf(w0 * 0.0184f + t * 0.03f), x0 + 32, TOP - 16 + 5 * sinf(w1 * 0.0184f + t * 0.03f), 5, 0x4060C0, 0.45f, 1); }
    for (int k = 0; k < 7; k++) { float u = k * 420.0f - G.cam * 0.22f; u -= 2940.0f * floorf(u / 2940.0f); u -= 900.0f;
        e_glow(u, 250 + 150 * sinf(k * 2.4f) + 20 * sinf(t * 0.006f + k), 200, k & 1 ? 0x2030A0 : 0x103C80, 0.30f); e_glow(u + 90, 300 + 150 * sinf(k * 2.4f), 200, 0x301470, 0.22f); }
    float w0 = floorf((G.cam - 560) / 24.0f) * 24.0f;
    for (int i = 0; i < 48; i++) { float wx = w0 + i * 24, x = dxw(wx, G.cam) + 512, y0 = reef(wx), y1 = reef(wx + 24);
        e_line(x, y0, x + 24, y1, 8, C_REEF, 0.9f, 1); e_line(x, y0 + 15, x + 24, y1 + 15, 6, C_REEF, 0.3f, 0);
        if (((int)(wx / 24) & 1) == 0) e_line(x, y0 + 26, x - 6, y0 + 62, 5, C_REEF, 0.2f, 0); }
    for (int k = 0; k < 28; k++) { float x = sx_of(kelp_x[k]); if (x < -60 || x > SW + 60) continue; float base = reef(kelp_x[k]), px = x, py = base;
        for (int j = 1; j <= 6; j++) { float f = j / 6.0f, nx = x + sinf(t * 0.021f + k * 1.7f + f * 2) * 16 * f * f, ny = base - kelp_h[k] * f; e_line(px, py, nx, ny, 8 - f * 3.5f, C_KELP, 0.7f, 0); px = nx; py = ny; }
        e_spark(px, py, 8, 0x80FFB0, 0.6f + 0.3f * sinf(t * 0.05f + k)); e_glow(px, py, 44, 0x40FF90, 0.3f); }
    // the dust of the sea
    for (int i = 0; i < NMOTE; i++) { Mote *m = &mote[i]; float x = m->x - G.cam * m->p; x -= 2048.0f * floorf(x / 2048.0f); x -= 512.0f; if (x < -6 || x > SW + 6) continue;
        float tw = 0.6f + 0.4f * sinf(t * 0.03f + (float)(m->tw & 255)), a = (0.38f + 0.62f * (m->p - 0.35f)) * tw;
        if (m->heat > 0.03f) { e_spark(x, m->y, 3.5f + m->p * 3 + m->heat * 4, 0xB0F0FF, a + m->heat * 0.8f); if (m->heat > 0.5f && (i & 3) == 0) e_glow(x, m->y, 22, C_JET, m->heat * 0.25f); }
        else e_spark(x, m->y, 3.0f + m->p * 3, C_MOTE, a); }
    // the little ones, and who has come for them
    for (int i = 0; i < NL; i++) if (G.l[i].st != L_LOST) draw_little(sx_of(G.l[i].x), G.l[i].y, i, &G.l[i]);
    for (int k = 0; k < MAXE; k++) if (G.e[k].kind) { float x = sx_of(G.e[k].x); if (x > -60 && x < SW + 60) draw_enemy(x, G.e[k].y, &G.e[k]); }
    for (int i = 0; i < MAXBOLT; i++) if (G.bolt[i].life > 0) { float x = sx_of(G.bolt[i].x), y = G.bolt[i].y; e_spark(x, y, 10 + 2 * sinf(t * 0.6f + i), C_BOLT, 1); e_spark(x, y, 4, 0xFFFFFF, 1); e_glow(x, y, 40, C_BOLT, 0.7f); }
    for (int i = 0; i < MAXSHOT; i++) if (G.shot[i].life > 0) { float x = sx_of(G.shot[i].x), d = G.shot[i].vx > 0 ? 1 : -1; e_line(x, G.shot[i].y, x - d * 64, G.shot[i].y, 6, C_SHOT, 1, 1); e_spark(x, G.shot[i].y, 9, 0xFFFFFF, 1); }
    // lights that fade
    int soft = 0;
    for (int i = 0; i < npart; i++) { Part *p = &part[i]; float x = sx_of(p->x); if (x < -10 || x > SW + 10) continue; float f = (float)p->life / (float)p->max;
        e_spark(x, p->y, p->size * (0.5f + f), p->rgb, f * 1.2f); if (f > 0.55f && (i & 3) == 0 && soft < 900) { e_glow(x, p->y, p->size * 7, p->rgb, f * 0.3f); soft++; } }
    // the pulse
    if (G.pulse_r > 0) { float cx = sx_of(G.pulse_x), a = 1.0f - G.pulse_r / 820.0f; arc(cx, G.pulse_y, G.pulse_r, 0, TAU, 56, 7, 0xC0F0FF, a, 1); arc(cx, G.pulse_y, G.pulse_r - 26, 0, TAU, 40, 4, C_JET, a * 0.5f, 0);
        if (G.pulse_r < 200) e_glow(cx, G.pulse_y, 200, 0xFFFFFF, 1.0f - G.pulse_r / 200.0f); }
    // the ship
    if (s->alive && !(s->grace && (G.t & 4))) { float x = sx_of(s->x), y = s->y, f = (float)s->face;
        e_line(x + f * 36, y, x - f * 24, y - 14, 5, C_SHIP, 0.95f, 0); e_line(x + f * 36, y, x - f * 24, y + 14, 5, C_SHIP, 0.95f, 0);      // an arrowhead, dark inside
        e_line(x - f * 24, y - 14, x - f * 11, y, 5, C_SHIP, 0.95f, 0); e_line(x - f * 24, y + 14, x - f * 11, y, 5, C_SHIP, 0.95f, 0);
        e_spark(x + f * 6, y, 7, 0xFFFFFF, 1); e_spark(x - f * 20, y, 9 + 3 * sinf(t * 0.9f), C_JET, 0.8f); e_glow(x, y, 110, C_JET, 0.22f); }
    // words that float up from where something happened
    for (int i = 0; i < MAXPOP; i++) if (G.pop[i].life > 0) { float a = G.pop[i].life > 20 ? 1 : G.pop[i].life / 20.0f; e_text_mid(0, sx_of(G.pop[i].x), G.pop[i].y, G.pop[i].rgb, a, 0, G.pop[i].s); }

    // the top line: score, tide, ships and pulses left
    char b[48];
    snprintf(b, sizeof b, "%d", G.score); e_text(1, 22, 10, C_BONE, 1, 0, b);
    snprintf(b, sizeof b, "TIDE %d", G.wave); e_text(1, SW - 22 - e_text_w(1, b), 10, C_BONE, 0.9f, 0, b);
    for (int i = 0; i < G.lives; i++) { float x = 420 + i * 30, y = 28; e_line(x + 11, y, x - 8, y - 6, 4.5f, C_SHIP, 1, 0); e_line(x + 11, y, x - 8, y + 6, 4.5f, C_SHIP, 1, 0); }
    for (int i = 0; i < G.pulses; i++) arc(540 + i * 26, 28, 8, 0, TAU, 12, 4.5f, C_JET, 1, 0);
    // the whole ring at a glance, along the bottom, with the ship in the middle
    { float y0 = 742, h = 18, k = 1000.0f / WW; e_line(12, y0 - 3, SW - 12, y0 - 3, 2, C_REEF, 0.25f, 0); e_line(12, y0 + h + 3, SW - 12, y0 + h + 3, 2, C_REEF, 0.25f, 0);
        float vl = 512 + (dxw(G.cam, s->x) - 512) * k, vr = 512 + (dxw(G.cam, s->x) + 512) * k; e_line(vl, y0 - 3, vl, y0 + h + 3, 2, C_BONE, 0.5f, 0); e_line(vr, y0 - 3, vr, y0 + h + 3, 2, C_BONE, 0.5f, 0);
#define MAPX(wx) (512 + dxw((wx), s->x) * k)
#define MAPY(wy) (y0 + ((wy) - TOP) / (712.0f - TOP) * h)
        for (int i = 0; i < NL; i++) if (G.l[i].st != L_LOST) e_spark(MAPX(G.l[i].x), MAPY(G.l[i].y), G.l[i].st == L_TAKEN ? 7 + 2 * sinf(t * 0.5f) : 5, LCOL[i], 1);
        for (int i = 0; i < MAXE; i++) if (G.e[i].kind) e_spark(MAPX(G.e[i].x), MAPY(G.e[i].y), G.e[i].kind == K_DART ? 3.5f : 5, G.e[i].kind == K_TAKER ? C_TAKER : G.e[i].kind == K_HUNTER ? C_HUNTER : C_POD, 1);
        if (s->alive) e_spark(512, MAPY(s->y), 6, 0xFFFFFF, 1); }
    // words in the middle
    if (G.banner_t) { float a = G.banner_t > 30 ? 1 : G.banner_t / 30.0f; float by = G.state == ST_ATTRACT ? 300 : 230; e_text_mid(1, 512, by, C_BONE, a, 1, G.banner); if (G.banner2[0]) e_text_mid(0, 512, by + 46, C_BONE, a * 0.9f, 0, G.banner2); }
    if (G.state == ST_ATTRACT) {
        e_text_mid(2, 512, 96, 0xBFEFFF, 0.95f, 1, "NIGHTSHOAL");
        e_text_mid(0, 512, 206, C_BONE, 0.8f, 0, "A FIRST LOOK ON THE NEW ENGINE");
        if ((G.t / 40) & 1) e_text_mid(1, 512, 440, C_BONE, 1, 1, "PRESS ANY BUTTON");
        e_text_mid(0, 512, 486, C_BONE, 0.7f, 0, "STICK FLIES   BUTTON 1 FIRES   BUTTON 2 PULSE");
        e_text_mid(0, 512, 520, C_BONE, 0.55f, 0, soft_sound ? "BUTTON 3 CHANGES THE SOUND: NOW A TUNE" : "BUTTON 3 CHANGES THE SOUND: NOW ARCADE");
        if (G.best) { snprintf(b, sizeof b, "BEST %d", G.best); e_text_mid(0, 512, 40, C_BONE, 0.8f, 0, b); }
        e_table_draw(0, 512, 262, C_BONE, 0.8f);
    }
}

const EngGame eng_game = { "Nightshoal", "shoal", g_init, g_frame, g_draw };
