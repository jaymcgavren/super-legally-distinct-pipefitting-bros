/* Super Legally Distinct Pipefitting Bros, in C: the wasmcart entry points.
 * One translation unit (a unity build) so the compiler sees everything. */
#include <stdint.h>
#include <stddef.h>
#include "string.h"
#include "stdlib.h"
#include "math.h"

#define WC_USE_GL
#include "wasmcart.h"
#include "wc_cart.h"
#define WC_PCM_MIXER_IMPLEMENTATION
#include "wc_pcm_mixer.h"

#define DEFAULT_WIDTH 1280
#define DEFAULT_HEIGHT 720
#define MAX_WIDTH 1280
#define MAX_HEIGHT 720
#define AUDIO_CAP 4096
WC_CART_BUFFERS;
WC_DETERMINISTIC_RNG
static uint32_t wc_save[64];

/* bench builds (tools/build-c.sh bench): start where tools/bench_start.rb does */
#ifndef BENCH_MODE
#define BENCH_MODE 0   /* 0 title, 1 level, 2 arena, 3 ending */
#endif
#ifndef BENCH_LEVEL
#define BENCH_LEVEL 0
#endif
static void bench_after_intro(void);

#include "atlas.h"
#include "sun.h"
#include "synth.c"
#include "gfx.c"
#include "audio.c"
#include "world.c"
#include "game.c"
#include "boss.c"
#include "scenes.c"

/* ── controls (app/controls.rb over the runtime's Keys) ────────────── */
enum { BTN_A = 1 << 0, BTN_B = 1 << 1, BTN_X = 1 << 2, BTN_START = 1 << 6,
       BTN_UP = 1 << 8, BTN_DOWN = 1 << 9, BTN_LEFT = 1 << 10, BTN_RIGHT = 1 << 11 };
static uint32_t pad_bits, pad_prev, pressed;
static int pad_lx;

/* Controls#poll: once per host frame, latch this frame's new presses */
static void controls_poll(void) {
    uint32_t down = pad_bits & ~pad_prev;
    pressed |= down & (BTN_A | BTN_B | BTN_X | BTN_START | BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT);
}
/* Controls#read: once per update step */
static void controls_read(void) {
    double analog_x = pad_lx / 32767.0;
    controls.left = (pad_bits & BTN_LEFT) || analog_x < -0.5;
    controls.right = (pad_bits & BTN_RIGHT) || analog_x > 0.5;
    controls.jump_held = (pad_bits & BTN_A) != 0;
    controls.run_held = (pad_bits & (BTN_B | BTN_X)) != 0;
    controls.jump_pressed = (pressed & BTN_A) != 0;
    controls.throw_pressed = (pressed & (BTN_B | BTN_X)) != 0;
    controls.start_pressed = (pressed & BTN_START) != 0;
    controls.left_pressed = (pressed & BTN_LEFT) != 0;
    controls.right_pressed = (pressed & BTN_RIGHT) != 0;
    controls.code_press = (pressed & BTN_UP) ? 1 : (pressed & BTN_DOWN) ? 2 : (pressed & BTN_LEFT) ? 3 : (pressed & BTN_RIGHT) ? 4 : 0;
    pressed = 0;
}

/* ── debug fields, as the Ruby runtime names them ──────────────────── */
static uint32_t dbg_tick;
static int32_t dbg_score, dbg_aux;
WC_DEBUG_FIELDS(
    WC_DBG("tick_count", dbg_tick, WC_DBG_U32),
    WC_DBG("score", dbg_score, WC_DBG_I32),
    WC_DBG("aux", dbg_aux, WC_DBG_I32)
)

WC_EXPORT wc_info_t *wc_get_info(void) {
    WC_FILL_INFO(WC_FLAG_DEBUG | WC_FLAG_DETERMINISTIC);
    wc_info.gpu_api = 1;
    wc_info.audio_sample_rate = 48000;
    wc_info.save_ptr = (uint32_t)(uintptr_t)wc_save;
    wc_info.save_size = sizeof wc_save;
    return &wc_info;
}

/* runs at the end of every to_intro, as bench_start.rb's patch does */
static void bench_after_intro(void) {
    if (BENCH_MODE < 2 || !G.has_boss) return;
    int arena = G.arena_column;
    if (BENCH_MODE == 2) {
        G.player.a.x = (arena + 3) * TILE + 12;
        G.player.a.y = (ROWS - 1 - 7) * TILE;
    } else if (BENCH_MODE == 3) {
        G.has_boss = 0;
        goal_new(arena + 10, 7);
        G.player.a.x = (arena + 9) * TILE + 12;
        G.player.a.y = (ROWS - 1 - 7) * TILE;
        G.camera_x = max_camera_x();
        start_ending();
    }
}

static unsigned char *load(const char *path, int *size) {
    int n = (int)wc_asset_size(path, (uint32_t)strlen(path));
    unsigned char *p = (unsigned char *)malloc((size_t)n);
    wc_load_asset(path, (uint32_t)strlen(path), p, (uint32_t)n);
    if (size) *size = n;
    return p;
}

WC_EXPORT_INIT void wc_init(void) {
    /* the atlas: palette, then one index per texel */
    unsigned char *a = load("atlas.bin", 0);
    int colors = a[0] + 1;
    const unsigned char *palette = a + 1, *index = a + 1 + colors * 4;
    unsigned char *rgba = (unsigned char *)malloc(ATLAS_W * ATLAS_H * 4);
    for (int i = 0; i < ATLAS_W * ATLAS_H; i++) memcpy(rgba + i * 4, palette + index[i] * 4, 4);
    gfx_init(rgba);
    levels_load(load("levels.bin", 0));
    audio_init();
    G.high_score = (int)wc_save[0];
    run_new(0);
    G.bro = 0;
    to_title();
    if (BENCH_MODE != 0) {
        /* new_game(false), as bench_start.rb does it */
        run_new(0);
        G.level_index = 0;
        to_intro();
        G.run.lives = 99;
        G.level_index = BENCH_MODE == 3 ? level_count - 1 : BENCH_LEVEL;
        to_intro();
    }
}

WC_EXPORT_RENDER void wc_render(void) {
    gfx_begin();
    pad_bits = wc_pads[0].buttons;
    pad_lx = wc_pads[0].left_x;
    sound_new_frame();   /* each effect may play again this frame (Sound#new_frame) */
    controls_poll();
    game_tick(wc_time.delta_ms);
    dbg_score = G.run.score;
    dbg_aux = (int)G.player.a.x;
    gfx_flush();
    audio_end_frame();
    pad_prev = pad_bits;

    /* mix: time-based, as the runtime does */
    double delta = wc_time.delta_ms;
    if (delta <= 0 || delta > 100) delta = 1000.0 / 60.0;
    int frames = (int)(48000.0 * delta / 1000.0);
    int active = 0;
    for (int i = 0; i < WC_MIXER_MAX_CHANNELS; i++)
        if (wc_mixer_channels[i].active && !wc_mixer_channels[i].paused) active = 1;
    if (active) wc_mixer_mix_f32(wc_audio_ring, AUDIO_CAP, &wc_audio_write_cursor, frames);
    else {
        for (int i = 0; i < frames; i++) {
            uint32_t w = wc_audio_write_cursor % AUDIO_CAP;
            wc_audio_ring[w * 2] = 0.0f;
            wc_audio_ring[w * 2 + 1] = 0.0f;
            wc_audio_write_cursor++;
        }
    }
    dbg_tick++;
}
