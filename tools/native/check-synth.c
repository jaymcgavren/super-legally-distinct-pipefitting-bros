/* Native check: the C synth's samples against the WAVs make-assets.mjs wrote.
 * Built and run by tools/check-synth.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "../../src/synth.c"

static const char *NAMES[SND_COUNT] = {
    "appear", "blast", "boss", "bossdie", "bosshit", "bump", "checkpoint", "clear", "death",
    "firework", "gameover", "hurt", "jump", "kick", "klaxon", "nut", "oneup", "pause", "pound",
    "powerup", "spit", "steam", "stomp", "theme", "throw", "tick", "warn"};

int main(int argc, char **argv) {
    synth_all();
    int bad = 0;
    for (int id = 0; id < SND_COUNT; id++) {
        char path[256];
        snprintf(path, sizeof path, "%s/%s.wav", argv[1], NAMES[id]);
        FILE *f = fopen(path, "rb");
        if (!f) { printf("%s: missing\n", path); bad++; continue; }
        static unsigned char buf[1 << 21];
        size_t n = fread(buf, 1, sizeof buf, f);
        fclose(f);
        int len = (int)(n - 44), diff = 0;
        if (len != sound_len[id]) { printf("%-10s length %d, synth %d\n", NAMES[id], len, sound_len[id]); bad++; continue; }
        for (int i = 0; i < len; i++) if (((int)buf[44 + i] - 128) * 256 != sound_pcm[id][i]) diff++;
        printf("%-10s %7d samples, %d differ\n", NAMES[id], len, diff);
        if (diff) bad++;
    }
    return bad ? 1 : 0;
}
