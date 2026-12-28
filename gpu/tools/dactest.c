// dactest: render each of a game's one-voice sounds to raw 32-bit float mono at 44,100 Hz, one file a sound, and
// print how long each lasts. For tools/dacsheet.py, which draws them, since the builder cannot hear.
//   dactest OUTDIR     (built against games/nightshoal/sounds.h)
#include <stdio.h>
#include "eng.h"
#include "sounds.h"
Eng E; void (*e_snd_game)(float *, int);
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    for (int s = 0; s <= S_COUNT; s++) {
        char path[512]; snprintf(path, sizeof path, "%s/%02d-%s.f32", argv[1], s, s < S_COUNT ? SOUND[s].name : "thrust"); FILE *o = fopen(path, "wb"); if (!o) return 1;
        int frames = 0; static float lr[2 * 441];
        e_dac_stop(); e_dac_back(0, 0);
        if (s < S_COUNT) e_dac(SOUND[s].seq, SOUND[s].n, SOUND[s].rank, 256, SOUND[s].loud);
        for (int b = 0; b < 400; b++) {                              // up to four seconds, in hundredths
            if (s == S_COUNT) e_dac_back(8 + b / 2, 150); else if (!e_dac_busy() && b > 2) break;
            for (int i = 0; i < 882; i++) lr[i] = 0;
            e_dac_mix(lr, 441); for (int i = 0; i < 441; i++) fwrite(&lr[2 * i], 4, 1, o); frames += 441; if (s == S_COUNT && b >= 200) break; }
        fclose(o); printf("%-12s rank %d  %5d ms\n", s < S_COUNT ? SOUND[s].name : "thrust", s < S_COUNT ? SOUND[s].rank : 0, frames * 1000 / 44100);
    }
    return 0;
}
