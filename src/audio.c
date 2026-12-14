/* Sound, as the Ruby version's Sound class drove its runtime: one-shot effects
 * queued once per frame and started after the frame is drawn (as
 * outputs.sounds is), and two controllable channels, :music and :code
 * (args.audio), changed during the tick and synced at the end of the frame. */

static int played[SND_COUNT];
typedef struct { unsigned char id; float gain; } queued_t;
static queued_t sound_queue[SND_COUNT];
static int sound_queued;

/* args.audio entries */
enum { AUDIO_MUSIC, AUDIO_CODE, AUDIO_KEYS };
typedef struct {
    int on, channel;
    double gain, pitch; int paused;          /* applied */
    double opt_pitch; int opt_paused;        /* the opts hash */
} audio_entry_t;
static audio_entry_t audio_entries[AUDIO_KEYS];

static void audio_init(void) {
    wc_mixer_init();
    synth_all();
    for (int i = 0; i < SND_COUNT; i++) {
        wc_mixer_sounds[i].samples = sound_pcm[i];
        wc_mixer_sounds[i].length = sound_len[i];
        wc_mixer_sounds[i].channels = 1;
        wc_mixer_sounds[i].sample_rate = 22050;
        wc_mixer_sounds[i].active = 1;
    }
}

static void sound_new_frame(void) { memset(played, 0, sizeof played); }

/* Sound#play: sounds/<name>.wav, once per frame */
static void sound_play(int id, float gain) {
    if (played[id]) return;
    played[id] = 1;
    sound_queue[sound_queued].id = (unsigned char)id;
    sound_queue[sound_queued].gain = gain;
    sound_queued++;
}

static void audio_delete(int key) {
    audio_entry_t *e = &audio_entries[key];
    if (e->on) wc_mixer_stop(e->channel);
    e->on = 0;
}

/* args.audio[key] = { input:, gain:, looping:, pitch: } */
static void audio_set(int key, int id, double gain, int looping, double pitch) {
    audio_delete(key);
    int ch = wc_mixer_play(id, (float)gain, looping);
    if (ch < 0) return;
    audio_entry_t *e = &audio_entries[key];
    e->on = 1; e->channel = ch;
    e->gain = gain; e->pitch = 1.0; e->paused = 0;
    e->opt_pitch = pitch; e->opt_paused = 0;
    if (pitch != 1.0) wc_mixer_set_pitch(ch, (float)pitch);
}

/* the nut chime, `semitones` up, on its own channel */
static const double CHIME_PITCH[13] = {
    1.0, 1.0594630943592953, 1.122462048309373, 1.189207115002721, 1.2599210498948732,
    1.3348398541700344, 1.4142135623730951, 1.4983070768766815, 1.5874010519681994,
    1.681792830507429, 1.7817974362806785, 1.8877486253633868, 2.0 };
static void sound_chime(int semitones) { audio_set(AUDIO_CODE, SND_NUT, 1.0, 0, CHIME_PITCH[semitones]); }

#define MUSIC_GAIN 0.375
static void music(int id, int looping) {
    audio_delete(AUDIO_MUSIC);
    audio_set(AUDIO_MUSIC, id, MUSIC_GAIN, looping, 1.0);
}
static void stop_music(void) { audio_delete(AUDIO_MUSIC); }
static int music_playing(void) { return audio_entries[AUDIO_MUSIC].on; }
static void pause_music(int paused) { if (audio_entries[AUDIO_MUSIC].on) audio_entries[AUDIO_MUSIC].opt_paused = paused; }
static void music_pitch(double pitch) { if (audio_entries[AUDIO_MUSIC].on) audio_entries[AUDIO_MUSIC].opt_pitch = pitch; }

/* after the frame is drawn: start the queued effects, then sync the channels */
static void audio_end_frame(void) {
    for (int i = 0; i < sound_queued; i++) wc_mixer_play(sound_queue[i].id, sound_queue[i].gain, 0);
    sound_queued = 0;
    for (int k = 0; k < AUDIO_KEYS; k++) {
        audio_entry_t *e = &audio_entries[k];
        if (!e->on) continue;
        if (e->opt_pitch != e->pitch) { wc_mixer_set_pitch(e->channel, (float)e->opt_pitch); e->pitch = e->opt_pitch; }
        if (e->opt_paused != e->paused) { wc_mixer_set_paused(e->channel, e->opt_paused); e->paused = e->opt_paused; }
        if (!e->paused && !wc_mixer_is_playing(e->channel)) e->on = 0;
    }
}
