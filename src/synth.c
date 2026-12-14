/* The game's sound effects and music, synthesized at boot.
 *
 * tools/make-assets.mjs makes every sound in the game with a small Atari
 * 2600 (TIA) style synth: square, buzz and noise voices stepped once per
 * 60 Hz frame. Instead of shipping its 1.2 MB of WAV output (77 KB
 * compressed), the cart runs the same synth here, with the same arithmetic,
 * and gets the same 8-bit samples (tools/check-synth.sh compares them).
 * Music note lists come from src/music.h (tools/gen-music.mjs). */
#include "music.h"

enum {
    SND_APPEAR, SND_BLAST, SND_BOSS, SND_BOSSDIE, SND_BOSSHIT, SND_BUMP,
    SND_CHECKPOINT, SND_CLEAR, SND_DEATH, SND_FIREWORK, SND_GAMEOVER, SND_HURT,
    SND_JUMP, SND_KICK, SND_KLAXON, SND_NUT, SND_ONEUP, SND_PAUSE, SND_POUND,
    SND_POWERUP, SND_SPIT, SND_STEAM, SND_STOMP, SND_THEME, SND_THROW,
    SND_TICK, SND_WARN, SND_COUNT
};

#define SYNTH_RATE 22050
#define SYNTH_FRAME 367.5            /* samples per 60 Hz frame */
enum { W_SQ, W_SQ6, W_BUZZ, W_NOISE, W_NONE = 255 };

static const double TIA_BASE[4] = { 15700, 5233, 1013, 31400 };

static double tia_hz(int wave, int f) {
    if (f < 0) f = 0;
    if (f > 31) f = 31;
    return TIA_BASE[wave] / (f + 1);
}

/* JavaScript's Math.round */
static double js_round(double x) { return floor(x + 0.5); }

/* one frame of a voice: wave, pitch in Hz, volume 0..15 (W_NONE: silent) */
typedef struct { int wave; double hz; double vol; } vframe_t;

static vframe_t *frames_buf;    /* scratch frame list */
static int frames_n;

static void fr(int wave, int f, double vol) {
    frames_buf[frames_n].wave = wave;
    frames_buf[frames_n].hz = wave == W_NONE ? 0 : tia_hz(wave, f);
    frames_buf[frames_n].vol = vol;
    frames_n++;
}
static void fr_rest(void) { fr(W_NONE, 0, 0); }

/* render the frame list into out (float32, additive), as make-assets' voice() */
static void voice(float *out, int out_len, const vframe_t *frames, int n_frames) {
    double phase = 0, noise_acc = 0;
    int lfsr = 0x1ff, noise_bit = 1;
    for (int n = 0; n < n_frames; n++) {
        int s0 = (int)js_round(n * SYNTH_FRAME), s1 = (int)js_round((n + 1) * SYNTH_FRAME);
        const vframe_t *f = &frames[n];
        if (f->wave == W_NONE) continue;
        double v15 = js_round(f->vol);
        if (v15 < 0) v15 = 0;
        if (v15 > 15) v15 = 15;
        double amp = (v15 / 15) * 0.3;
        double step = f->hz / SYNTH_RATE;
        for (int s = s0; s < s1 && s < out_len; s++) {
            double v;
            if (f->wave == W_NOISE) {
                noise_acc += step;
                while (noise_acc >= 1) {
                    noise_acc -= 1;
                    int b = ((lfsr >> 0) ^ (lfsr >> 4)) & 1;
                    lfsr = (lfsr >> 1) | (b << 8);
                    noise_bit = lfsr & 1;
                }
                v = noise_bit ? 1 : -1;
            } else {
                phase = fmod(phase + step, 1.0);
                v = f->wave == W_BUZZ ? (phase < 18.0 / 31 ? 1 : -1) : (phase < 0.5 ? 1 : -1);
            }
            out[s] = (float)((double)out[s] + v * amp);
        }
    }
}

/* a melody part: notes to per-frame voice frames, as make-assets' melody() */
static void melody(const unsigned char *notes, int n_bytes, int vol, int decay) {
    for (int k = 0; k < n_bytes; k += 3) {
        int wave = notes[k], f = notes[k + 1], len = notes[k + 2];
        for (int i = 0; i < len; i++) {
            if (wave == W_NONE || (i >= len - 1 && len > 3)) { fr_rest(); continue; }
            double a = vol - decay, b = vol - (double)(i * decay) / len;
            fr(wave, f, a > b ? a : b);
        }
    }
}

static float *mix_buf;
static int mix_len;

static void mix_clear(int len) {
    mix_len = len;
    memset(mix_buf, 0, sizeof(float) * (size_t)len);
}

static int16_t *mix_to_pcm(void) {
    int16_t *pcm = malloc(sizeof(int16_t) * (size_t)mix_len);
    for (int i = 0; i < mix_len; i++) {
        double x = js_round(128 + (double)mix_buf[i] * 127);
        int b = x < 0 ? 0 : x > 255 ? 255 : (int)x;
        pcm[i] = (int16_t)((b - 128) * 256);   /* as wc_mixer_load_wav reads 8-bit */
    }
    return pcm;
}

static int16_t *sfx(int *length) {
    mix_clear((int)ceil((frames_n + 2) * SYNTH_FRAME));
    voice(mix_buf, mix_len, frames_buf, frames_n);
    *length = mix_len;
    return mix_to_pcm();
}

#define MAX_TRACK_FRAMES 2048
#define MELODY(buf, name) melody(buf, (int)sizeof buf, name##_VOL, name##_DECAY)

/* a track: parts mixed in order; each part built by `build(part)` */
static int16_t *track(int parts, void (*build)(int), int *length) {
    /* lengths first: the track is as long as its longest part */
    static vframe_t *part_frames[3];
    static int part_n[3];
    int len = 0;
    for (int p = 0; p < parts; p++) {
        frames_n = 0;
        build(p);
        if (!part_frames[p]) part_frames[p] = malloc(sizeof(vframe_t) * MAX_TRACK_FRAMES);
        memcpy(part_frames[p], frames_buf, sizeof(vframe_t) * (size_t)frames_n);
        part_n[p] = frames_n;
        if (frames_n > len) len = frames_n;
    }
    mix_clear((int)ceil(len * SYNTH_FRAME));
    for (int p = 0; p < parts; p++) voice(mix_buf, mix_len, part_frames[p], part_n[p]);
    *length = mix_len;
    return mix_to_pcm();
}

static void build_theme(int part) {
    if (part == 0) MELODY(MUSIC_THEME_LEAD, MUSIC_THEME_LEAD);
    else if (part == 1) MELODY(MUSIC_THEME_BASS, MUSIC_THEME_BASS);
    else {
        static const double kick_hz[3] = {1100, 900, 700}, kick_vol[3] = {11, 8, 5}, snare_vol[3] = {9, 6, 3};
        for (int bar = 0; bar < 16; bar++) for (int e = 0; e < 8; e++) {
            for (int i = 0; i < 12; i++) {
                if (e % 4 == 0 && i < 3) { fr(W_NOISE, 0, kick_vol[i]); frames_buf[frames_n - 1].hz = kick_hz[i]; }
                else if (e % 4 == 2 && i < 3) { fr(W_NOISE, 0, snare_vol[i]); frames_buf[frames_n - 1].hz = 9000; }
                else if (e % 2 == 1 && i < 1) { fr(W_NOISE, 0, 3); frames_buf[frames_n - 1].hz = 31400; }
                else fr_rest();
            }
        }
    }
}

static void build_boss(int part) {
    if (part == 0) MELODY(MUSIC_BOSS_LEAD, MUSIC_BOSS_LEAD);
    else if (part == 1) MELODY(MUSIC_BOSS_BASS, MUSIC_BOSS_BASS);
    else {
        static const double kick_hz[3] = {1100, 900, 700}, kick_vol[3] = {11, 7, 4}, hat_vol[2] = {6, 3};
        for (int bar = 0; bar < 8; bar++) for (int e = 0; e < 8; e++) {
            for (int i = 0; i < 10; i++) {
                if (e % 2 == 0 && i < 3) { fr(W_NOISE, 0, kick_vol[i]); frames_buf[frames_n - 1].hz = kick_hz[i]; }
                else if (e % 2 == 1 && i < 2) { fr(W_NOISE, 0, hat_vol[i]); frames_buf[frames_n - 1].hz = 9000; }
                else fr_rest();
            }
        }
    }
}

static void build_clear(int part) {
    if (part == 0) MELODY(MUSIC_CLEAR_LEAD, MUSIC_CLEAR_LEAD);
    else MELODY(MUSIC_CLEAR_BASS, MUSIC_CLEAR_BASS);
}
static void build_death(int part) {
    if (part == 0) MELODY(MUSIC_DEATH_LEAD, MUSIC_DEATH_LEAD);
    else MELODY(MUSIC_DEATH_BASS, MUSIC_DEATH_BASS);
}
static void build_gameover(int part) {
    if (part == 0) MELODY(MUSIC_GAMEOVER_LEAD, MUSIC_GAMEOVER_LEAD);
    else MELODY(MUSIC_GAMEOVER_BASS, MUSIC_GAMEOVER_BASS);
}

/* a run of `n` notes, each `per` frames, fading by 4 over the note */
static void notes(const unsigned char *seq, int n, int per) {
    for (int k = 0; k < n; k++)
        for (int i = 0; i < per; i++) fr(seq[2 * k], seq[2 * k + 1], 10 - i * (4.0 / per));
}

/* the effects, as make-assets.mjs's sfx() calls */
static void build_sfx(int id) {
    int i;
    frames_n = 0;
    switch (id) {
    case SND_JUMP: for (i = 0; i < 12; i++) fr(W_SQ, (int)js_round(24 - i * 1.5), 10 - i * 0.5); break;
    case SND_STOMP:
        for (i = 0; i < 3; i++) fr(W_NOISE, 10, 12);
        for (i = 0; i < 7; i++) fr(W_SQ6, 6 + i * 2, 10 - i);
        break;
    case SND_NUT:
        for (i = 0; i < 3; i++) fr(W_SQ, 9, 10);
        for (i = 0; i < 12; i++) fr(W_SQ, 6, 10 - i * 0.7);
        break;
    case SND_BUMP: for (i = 0; i < 7; i++) fr(W_BUZZ, 6 + i, 13 - i * 1.6); break;
    case SND_APPEAR: {
        static const unsigned char s[] = {W_SQ6, 14, W_SQ6, 11, W_SQ6, 9, W_SQ6, 7};
        notes(s, 4, 4);
        break;
    }
    case SND_POWERUP: {
        static const unsigned char s[] = {W_SQ6, 15, W_SQ6, 12, W_SQ6, 10, W_SQ6, 7, W_SQ6, 12, W_SQ6, 10,
                                          W_SQ6, 7, W_SQ6, 5, W_SQ6, 10, W_SQ6, 7, W_SQ6, 5, W_SQ6, 4};
        notes(s, 12, 3);
        break;
    }
    case SND_THROW: for (i = 0; i < 8; i++) fr(W_NOISE, 2 + (i % 2) * 3, 9 - i); break;
    case SND_HURT: for (i = 0; i < 24; i++) fr(W_SQ6, 6 + i, 12 - i / 2.0); break;
    case SND_ONEUP: {
        static const unsigned char s[] = {W_SQ, 9, W_SQ, 7, W_SQ, 5, W_SQ, 9, W_SQ, 7, W_SQ, 5, W_SQ, 4};
        notes(s, 7, 5);
        break;
    }
    case SND_KICK: for (i = 0; i < 14; i++) fr(W_BUZZ, 2 + i, 12 - i * 0.8); break;
    case SND_STEAM: for (i = 0; i < 30; i++) fr(W_NOISE, 0, 6 - i * 0.18); break;
    case SND_TICK: for (i = 0; i < 2; i++) fr(W_SQ, 5, 8); break;
    case SND_CHECKPOINT:
        for (i = 0; i < 6; i++) fr(W_SQ6, 9, 10);
        for (i = 0; i < 14; i++) fr(W_SQ6, 6, 10 - i * 0.6);
        break;
    case SND_PAUSE:
        for (i = 0; i < 4; i++) fr(W_SQ, 10, 9);
        for (i = 0; i < 4; i++) fr_rest();
        for (i = 0; i < 4; i++) fr(W_SQ, 10, 9);
        break;
    case SND_WARN: {
        static const unsigned char s[] = {W_SQ6, 6, W_SQ6, 8, W_SQ6, 6, W_SQ6, 8};
        notes(s, 4, 6);
        break;
    }
    case SND_POUND:
        for (i = 0; i < 4; i++) fr(W_NOISE, 30, 15);
        for (i = 0; i < 26; i++) fr(W_BUZZ, 18 + (i >> 2), 13 - i * 0.5);
        break;
    case SND_BOSSHIT:
        for (i = 0; i < 4; i++) fr(W_NOISE, 4, 14);
        for (i = 0; i < 16; i++) fr(W_SQ6, 20 - i, 12 - i * 0.7);
        break;
    case SND_BOSSDIE: for (i = 0; i < 90; i++) fr(i % 6 < 3 ? W_NOISE : W_BUZZ, 8 + (i >> 3), 14 - i * 0.15); break;
    case SND_SPIT: for (i = 0; i < 10; i++) fr(W_BUZZ, 4 + i, 11 - i); break;
    case SND_BLAST: for (i = 0; i < 80; i++) fr(W_NOISE, 14 - (i >> 2) > 0 ? 14 - (i >> 2) : 0, 15 - i * 0.17); break;
    case SND_FIREWORK:
        for (i = 0; i < 4; i++) fr(W_NOISE, 3, 15);
        for (i = 0; i < 44; i++) {
            if (i % 3 == 0 || i % 7 == 0) fr(W_NOISE, 1 + (i % 4), 11 - i * 0.22);
            else fr_rest();
        }
        break;
    case SND_KLAXON:
        for (i = 0; i < 144; i++) {
            int k = i % 48;
            if (k < 36) fr(k % 2 ? W_SQ6 : W_BUZZ, k % 2 ? 16 - (k >> 2) : 3, 13 - (k >> 4));
            else fr_rest();
        }
        break;
    }
}

/* every sound, decoded to 16-bit like the WAVs were: SND_* index → samples */
static int16_t *sound_pcm[SND_COUNT];
static int sound_len[SND_COUNT];

static void synth_all(void) {
    frames_buf = malloc(sizeof(vframe_t) * MAX_TRACK_FRAMES);
    mix_buf = malloc(sizeof(float) * (size_t)(MAX_TRACK_FRAMES * SYNTH_FRAME + 1));
    for (int id = 0; id < SND_COUNT; id++) {
        switch (id) {
        case SND_THEME: sound_pcm[id] = track(3, build_theme, &sound_len[id]); break;
        case SND_BOSS: sound_pcm[id] = track(3, build_boss, &sound_len[id]); break;
        case SND_CLEAR: sound_pcm[id] = track(2, build_clear, &sound_len[id]); break;
        case SND_DEATH: sound_pcm[id] = track(2, build_death, &sound_len[id]); break;
        case SND_GAMEOVER: sound_pcm[id] = track(2, build_gameover, &sound_len[id]); break;
        default: build_sfx(id); sound_pcm[id] = sfx(&sound_len[id]); break;
        }
    }
}
