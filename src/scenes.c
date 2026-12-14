/* The scenes (title, intro, play, paused, dying, clear, final, ending),
 * Game's mode switches and its fixed-step loop. */

static struct {
    int kind, frames;
    int play_frames;            /* Paused: the Play scene's own count */
    int final_win;              /* Final: 0 game over, 1 win */
    int rush_armed, code_index; /* Title */
} scene;

static int scene_kind(void) { return scene.kind; }
static int playing(void) { return scene.kind == SC_PLAY; }
static void switch_to(int kind) { scene.kind = kind; scene.frames = 0; }
static int blink(int period) { return even(scene.frames / period); }

static void save_high_score(void) {
    if (!(G.run.score > G.high_score)) return;
    G.high_score = G.run.score;
    wc_save[0] = (uint32_t)G.high_score;
}

static void to_title(void) {
    switch_to(SC_TITLE);
    scene.rush_armed = 0;
    scene.code_index = 0;
    G.run.rush = 0;
    load_level(0, 0);
    stop_music();
}

static void to_intro(void) {
    switch_to(SC_INTRO);
    stop_music();
    load_level(G.level_index, 1);
    bench_after_intro();
}

static void new_game(int rush) {
    run_new(rush);
    G.level_index = 0;
    to_intro();
}

static void die(void) {
    if (!playing()) return;
    switch_to(SC_DYING);
    G.run.powered = 0;
    G.player.a.vx = 0.0;
    G.player.a.vy = 0.0;
    music(SND_DEATH, 0);
}

static void finish(int win) {
    switch_to(SC_FINAL);
    scene.final_win = win;
    save_high_score();
    music(win ? SND_CLEAR : SND_GAMEOVER, 0);
}

static void next_level(void) {
    G.level_index += 1;
    G.run.checkpoint_level = -1;
    if (G.level_index >= level_count) finish(1);
    else to_intro();
}

/* ── Ending ────────────────────────────────────────────────────────── */
#define END_BURST 150
#define END_SLOW (END_BURST + 220)
#define END_FIRE (END_SLOW + 70)
#define END_TEXT (END_FIRE + 24)
#define END_CREDITS (END_TEXT + 240)
#define END_THANKS (END_CREDITS + 400)
#define END_PROMPT (END_THANKS + 150)
#define CREDIT_GAP 90
#define RUSTY_FALL (END_THANKS + 40)
#define RUSTY_FALL_SPEED 12
#define END_TOP_SPEED 36.0
#define END_LOCK_Y 380
#define FIREWORK_GRAVITY 0.14
#define MAX_STEAM 1024
#define MAX_FIREWORKS 64
static const char *CREDITS[3] = {"CODE: JAY MCGAVREN", "CONCEPT: CPRO", "WASMCART: LUIS MONTES"};
static const rgb_t FIREWORK_COLORS[3] = {{255, 48, 48}, {48, 255, 96}, {64, 112, 255}};

typedef struct { double x, y, vx, vy; int life, width; } steam_puff_t;
typedef struct { int x, y, color, timer; } firework_t;
static struct {
    double spin;
    int flying; double valve_x, valve_y, valve_speed;
    double rise, rise_speed;
    int locked;
    steam_puff_t steam[MAX_STEAM]; int steam_n;
    firework_t fireworks[MAX_FIREWORKS]; int firework_n;
    int launched, next_firework_at, rng;
    int twinkle; double twinkle_x; int twinkle_timer;
    double shake;
} ending;

static void start_ending(void) {
    switch_to(SC_ENDING);
    memset(&ending, 0, sizeof ending);
    ending.next_firework_at = END_FIRE;
    ending.rng = 12345;
    bank_time(G.run.time);
    save_high_score();
    stop_music();
}

static void start_clear(void) {
    if (G.level_index == level_count - 1) { start_ending(); return; }
    switch_to(SC_CLEAR);
    G.run.powered = G.player.powered;
    music(SND_CLEAR, 0);
}

static void steam_add(double x, double y, double vx, double vy, int life, int width) {
    if (ending.steam_n >= MAX_STEAM) return;
    steam_puff_t *s = &ending.steam[ending.steam_n++];
    s->x = x; s->y = y; s->vx = vx; s->vy = vy; s->life = life; s->width = width;
}
static int ending_rand(int n) {
    ending.rng = (ending.rng * 75 + 74) % 65537;
    return ending.rng % n;
}
static int ending_shake_dx(void) {
    double a = ending.shake;
    return a > 0 ? (int)(imod(G.frame, 4) < 2 ? a : -a) : 0;
}
static void ease_rise(void) {
    ending.rise_speed -= (ending.rise_speed - 1.5) * 0.04;
    ending.rise += ending.rise_speed;
}
static void spawn_firework(void) {
    int x = 160 + ending_rand(960);
    int y = 180 + ending_rand(400);
    int color = ending_rand(3);
    if (ending.firework_n < MAX_FIREWORKS) {
        firework_t *f = &ending.fireworks[ending.firework_n++];
        f->x = x; f->y = y; f->color = color; f->timer = 0;
    }
    ending.launched += 1;
    sound_play(SND_FIREWORK, 1.0f);
}

static void ending_update(void) {
    int elapsed = scene.frames;
    goal_t *goal = &G.goal;
    /* follow_valve */
    settle_player(goal->x > G.player.a.x ? 1 : -1);
    update_effects();
    update_wrench();
    double vx = goal->x + 32, vy = goal->y + 2 * TILE;
    if (elapsed < END_BURST) {
        /* spin_up */
        ending.spin += dmin(0.2 + elapsed / 120.0, 1.0);
        goal->turn = (int)(ending.spin * 5);
        int every = imax(36 - elapsed / 5, 4);
        if (elapsed % every == 0) sound_play(SND_STEAM, 1.0f);
        int n = elapsed / 40 + 1;
        for (int i = 0; i < n; i++) {
            double angle = ((elapsed * 37 + i * 101) % 360) * 0.01745;
            steam_add(vx + cos(angle) * 24, vy + 40 + sin(angle) * 24, cos(angle) * 2.5, 1.5 + (i % 3), 24, 8 + (elapsed % 3) * 4);
        }
        ending.shake = elapsed > 80 ? (elapsed - 80) / 14.0 : 0.0;
    } else if (elapsed == END_BURST) {
        /* blast_off */
        goal->gone = 1;
        ending.flying = 1; ending.valve_x = vx - 32; ending.valve_y = vy; ending.valve_speed = 14.0;
        ending.shake = 16.0;
        sound_play(SND_BLAST, 1.0f);
        sound_play(SND_POUND, 1.0f);
        for (int i = 0; i < 24; i++) {
            double angle = i * 0.2618;
            steam_add(vx, vy + 20, cos(angle) * 9, fabs(sin(angle)) * 6 + 1, 40, 48);
        }
    }
    if (elapsed > END_BURST && ending.shake > 0) ending.shake -= 0.3;
    if (ending.flying) {
        /* fly_valve */
        ending.valve_speed = dmin(ending.valve_speed + 2.2, END_TOP_SPEED);
        ending.valve_y += ending.valve_speed;
        if (ending.valve_y - ending.rise < 800)
            steam_add(ending.valve_x + 32 + (elapsed % 3 - 1) * 6, ending.valve_y - 8, (elapsed % 5 - 2) * 0.6,
                      -ending.valve_speed * 0.15, 18, 32);
        if (elapsed < END_SLOW) {
            if (!ending.locked && ending.valve_y - ending.rise > END_LOCK_Y) ending.locked = 1;
            if (ending.locked) {
                double new_rise = ending.valve_y - END_LOCK_Y;
                ending.rise_speed = new_rise - ending.rise;
                ending.rise = new_rise;
            }
        } else {
            ease_rise();
            if (!ending.twinkle && ending.valve_y - ending.rise > 720) {
                ending.twinkle = 1; ending.twinkle_x = ending.valve_x + 32; ending.twinkle_timer = 0;
                sound_play(SND_APPEAR, 1.0f);
            }
        }
        if (ending.valve_y - ending.rise > 1600) ending.flying = 0;
    } else if (elapsed > END_BURST) ease_rise();
    if (ending.twinkle) ending.twinkle_timer += 1;
    int n = 0;
    for (int i = 0; i < ending.steam_n; i++) {
        steam_puff_t *s = &ending.steam[i];
        s->x += s->vx; s->y += s->vy; s->vx *= 0.94; s->life -= 1; s->width += 1;
        if (s->life > 0) ending.steam[n++] = *s;
    }
    ending.steam_n = n;
    if (elapsed >= END_FIRE) {
        /* update_fireworks */
        if (elapsed == END_FIRE) music(SND_CLEAR, 0);
        if (elapsed > END_FIRE + 30 && !music_playing()) music(SND_THEME, 1);
        if (elapsed >= ending.next_firework_at) {
            int k = ending_rand(4) == 0 ? 2 : 1;
            for (int i = 0; i < k; i++) spawn_firework();
            int r = ending_rand(10);
            ending.next_firework_at = elapsed + (r < 3 ? 8 + ending_rand(10) : r < 8 ? 22 + ending_rand(26) : 55 + ending_rand(30));
        }
        n = 0;
        for (int i = 0; i < ending.firework_n; i++) {
            firework_t *f = &ending.fireworks[i];
            f->timer += 1;
            if (!(f->timer > 72)) ending.fireworks[n++] = *f;
        }
        ending.firework_n = n;
    }
    /* hiss_vents */
    if (elapsed < END_BURST) vent_sounds(ending_shake_dx());
    else if ((int)ending.rise < 720) vent_sounds(0);
    if (elapsed == RUSTY_FALL + 6) sound_play(SND_HURT, 1.0f);
    if (!(elapsed > END_PROMPT && (controls.start_pressed || controls.jump_pressed))) return;
    to_title();
}

static void firework_draw(const firework_t *f) {
    int age = f->timer;
    int alpha = 150 - age * 2;
    if (alpha <= 0) return;
    if (age < 5) rect(f->x - 80, f->y - 80, 160, 160, WHITE, 200 - age * 30);
    double droop = age * age * FIREWORK_GRAVITY / 2;
    static const double RINGS[3][3] = {{1.0, 0.0, 64}, {0.72, 0.13, 48}, {0.45, 0.26, 32}};
    for (int k = 0; k < 3; k++) {
        double r = (40 + age * 10) * RINGS[k][0];
        int size = (int)RINGS[k][2];
        for (int i = 0; i < 12; i++) {
            double angle = i * 0.5236 + RINGS[k][1];
            int star_x = (int)((f->x + cos(angle) * r) / 16) * 16;
            int star_y = (int)((f->y + sin(angle) * r - droop) / 16) * 16;
            rect(star_x - size / 2, star_y - size / 2, size, size, FIREWORK_COLORS[f->color], alpha);
        }
    }
}

static void ending_draw(void) {
    int elapsed = scene.frames;
    double amplitude = ending.shake;
    int sx = ending_shake_dx();
    int sy = amplitude > 0 ? idiv((int)(imod(G.frame, 6) < 3 ? amplitude : -amplitude), 2) : 0;
    int rise = (int)ending.rise;
    /* draw_backdrop */
    if (elapsed < END_BURST) draw_world_shifted(sx, 1, 1);
    else {
        /* draw_space */
        double k = dmin(ending.rise / 4000.0, 1.0);
        unsigned char bg[3] = {(unsigned char)(int)(8 - 6 * k), (unsigned char)(int)(12 - 10 * k), (unsigned char)(int)(48 - 36 * k)};
        background(bg);
        double speed = ending.rise_speed;
        for (int i = 0; i < 70; i++) {
            int star_x = (i * 389 + 41) % VIEW_WIDTH, star_y = (i * 157 + 23) % 760, depth = i % 3;
            double star_speed = 0.35 + depth * 0.3;
            double y = rmod(star_y - ending.rise * star_speed, 760) - 20;
            int length = imax((int)(speed * star_speed * 0.9), 4);
            int c = 150 + depth * 50;
            solid(star_x, (int)y, depth == 2 ? 8 : 4, length, c, c, 255);
        }
        if (rise < 720) {
            world_target_begin();
            draw_world(1, 0);
            world_target_end();
            world_target_sprite(sx, sy - rise);
        }
    }
    int camera_x = (int)G.camera_x;
    for (int i = 0; i < ending.steam_n; i++) {
        steam_puff_t *s = &ending.steam[i];
        int x = (int)s->x - camera_x + sx;
        int y = (int)s->y - rise + sy;
        if (y < -80 || y > 760) continue;
        int size = s->width;
        rect(x - idiv(size, 2), y - idiv(size, 2), size, size, STEAM, imin(s->life * 5, 200));
    }
    if (ending.flying) {
        int x = (int)ending.valve_x - camera_x + sx;
        int y = (int)ending.valve_y - rise + sy;
        if (y < 760) tile(FI(FR_VALVE, elapsed % 3), x, y);
    }
    if (ending.twinkle && ending.twinkle_timer < 40) {
        int k = ending.twinkle_timer;
        int flare = k < 20 ? k * 2 : (40 - k) * 2;
        int x = (int)(ending.twinkle_x - camera_x);
        rect(x - flare, 690, flare * 2 + 8, 8, TWINKLE, 255);
        rect(x, 690 - flare, 8, flare * 2 + 8, TWINKLE, 255);
    }
    for (int i = 0; i < ending.firework_n; i++) firework_draw(&ending.fireworks[i]);
    if (elapsed >= RUSTY_FALL) {
        int rusty_y = 760 - (elapsed - RUSTY_FALL) * RUSTY_FALL_SPEED;
        if (rusty_y > -140)
            sprite(FR_RUSTY(RUSTY_HURT), 576 + ((elapsed / 3) % 2) * 8 - 4, rusty_y, 128, 112, even(elapsed / 6), 1, 255);
    }
    /* draw_captions */
    char text[40];
    if (elapsed >= END_THANKS) label(640, 420, "THANK YOU FOR PLAYING!!!", 7, PALE_YELLOW, 1);
    else if (elapsed >= END_CREDITS) {
        for (int i = 0; i < 3; i++) {
            if (elapsed < END_CREDITS + i * CREDIT_GAP) continue;
            label(640, 500 - i * 110, CREDITS[i], 5, WHITE, 1);
        }
    } else if (elapsed >= END_TEXT) {
        label(640, 470, "CONGRATULATION!", 12, PALE_YELLOW, 1);
        label(640, 330, "JOB COMPLETE", 6, WHITE, 1);
    }
    if (!(elapsed > END_PROMPT)) return;
    pad6(put_str(text, "FINAL SCORE "), G.run.score);
    label(640, 200, text, 4, WHITE, 1);
    if (even(elapsed / 30)) label(640, 130, "PRESS START", 3, WHITE, 1);
}

/* ── Title ─────────────────────────────────────────────────────────── */
static const int RUSH_CODE[8] = {1, 1, 2, 2, 3, 4, 3, 4};
static const int CODE_STEPS[8] = {0, 2, 4, 5, 7, 9, 11, 12};
static int feed_code(void) {
    int press = controls.code_press;
    if (!press) return 0;
    if (press == RUSH_CODE[scene.code_index]) scene.code_index += 1;
    else scene.code_index = press == 1 ? (scene.code_index == 2 ? 2 : 1) : 0;
    if (scene.code_index > 0) sound_chime(CODE_STEPS[scene.code_index - 1]);
    if (scene.code_index != 8) return 0;
    scene.code_index = 0;
    return 1;
}
static void title_update(void) {
    G.camera_x = rmod(scene.frames * 1.5, max_camera_x());
    if (controls.left_pressed || controls.right_pressed) { G.bro = 1 - G.bro; sound_play(SND_TICK, 1.0f); }
    if (!scene.rush_armed && feed_code()) { scene.rush_armed = 1; sound_play(SND_ONEUP, 1.0f); }
    if (!(controls.start_pressed || controls.jump_pressed)) return;
    sound_play(SND_CHECKPOINT, 1.0f);
    new_game(scene.rush_armed);
}
static void title_draw(void) {
    static const rgb_t BOX = {20, 20, 40}, NAME_OFF = {140, 140, 140}, SMALL = {180, 180, 180};
    char text[40];
    draw_world(0, 1);
    rect(0, 0, VIEW_WIDTH, 720, BLACK, 120);
    label(640, 640, "SUPER LEGALLY DISTINCT", 5, PALE_YELLOW, 1);
    label(640, 580, "PIPEFITTING", 12, ORANGE, 1);
    label(640, 470, "BROTHERS", 12, GOLD, 1);
    for (int i = 0; i < 2; i++) {
        int x = 480 + i * 320;
        int selected = i == G.bro;
        rect(x - 56, 196, 112, 120, selected ? PALE_YELLOW : DARK_GRAY, 255);
        rect(x - 48, 204, 96, 104, BOX, 255);
        frame_t f = selected ? FI(FR_BRO(BRO_SHEETS[i], BRO_RUN), (scene.frames / 8) % 3) : FR_BRO(BRO_SHEETS[i], BRO_STAND);
        sprite(f, x - 32, 216, 64, 80, i == 1, 0, 255);
        label(x, 180, BRO_NAMES[i], 4, selected ? PALE_YELLOW : NAME_OFF, 1);
    }
    if (blink(30)) label(640, 120, "PRESS START", 4, WHITE, 1);
    if (scene.rush_armed) label(640, 366, "BOSS RUSH", 4, ALERT_RED, 1);
    pad6(put_str(text, "TOP "), G.high_score);
    label(640, 70, text, 3, LIGHT_GRAY, 1);
    label(640, 30, "ANY RESEMBLANCE TO PLUMBERS LIVING OR DEAD IS PURELY COINCIDENTAL", 2, SMALL, 1);
}

/* ── the rest ──────────────────────────────────────────────────────── */
static void scene_update(void) {
    switch (scene.kind) {
    case SC_TITLE: title_update(); break;
    case SC_INTRO:
        if (!(scene.frames > 150)) break;
        switch_to(SC_PLAY);
        music(SND_THEME, 1);
        break;
    case SC_PLAY:
        if (controls.start_pressed) {
            scene.play_frames = scene.frames;
            switch_to(SC_PAUSED);
            sound_play(SND_PAUSE, 1.0f);
            pause_music(1);
            vent_sounds(0);
            break;
        }
        update_world();
        break;
    case SC_PAUSED:
        if (!controls.start_pressed) break;
        scene.kind = SC_PLAY; scene.frames = scene.play_frames;
        sound_play(SND_PAUSE, 1.0f);
        pause_music(0);
        break;
    case SC_DYING: {
        player_t *p = &G.player;
        if (scene.frames >= 31) {
            if (scene.frames == 31) p->a.vy = 15.0;
            p->a.vy -= 0.8;
            p->a.y += p->a.vy;
        }
        update_effects();
        vent_sounds(0);
        if (scene.frames < 190) break;
        G.run.lives -= 1;
        if (G.run.lives <= 0) finish(0);
        else to_intro();
        break;
    }
    case SC_CLEAR:
        settle_player(1);
        if (scene.frames < 100) G.goal.turn += 1;
        if (scene.frames > 110 && G.run.time > 0) {
            bank_time(2);
            if (scene.frames % 4 == 0) sound_play(SND_TICK, 1.0f);
        }
        update_effects();
        update_wrench();
        camera_follow(G.boss_on);
        vent_sounds(0);
        if (G.run.time <= 0 && scene.frames > 300) next_level();
        break;
    case SC_FINAL:
        if (scene.frames > 120 && (controls.start_pressed || controls.jump_pressed)) to_title();
        break;
    case SC_ENDING: ending_update(); break;
    }
}

static void scene_draw(void) {
    char text[48], *t;
    switch (scene.kind) {
    case SC_TITLE: title_draw(); break;
    case SC_INTRO:
        background(BLACK);
        draw_hud();
        label(640, 440, level.data->name, 6, PALE_YELLOW, 0);
        label(640, 370, level.data->title, 4, ORANGE, 0);
        if (G.run.rush) {
            t = put_str(text, "BOSS RUSH "); t = put_int(t, G.level_index + 1);
            t = put_str(t, " OF "); put_int(t, level_count);
            label(640, 560, text, 4, ALERT_RED, 0);
        }
        sprite(FR_BRO(BRO_SHEETS[G.bro], BRO_STAND), 560, 210, 64, 80, 0, 0, 255);
        put_int(put_str(text, "x "), G.run.lives);
        label(680, 270, text, 5, WHITE, 0);
        break;
    case SC_PLAY: draw_world_shifted(shake_x(), 1, 1); break;
    case SC_PAUSED:
        draw_world(1, 1);
        rect(0, 0, VIEW_WIDTH, PLAY_HEIGHT, BLACK, 140);
        label(640, 380, "COFFEE BREAK", 7, PALE_YELLOW, 0);
        label(640, 300, "PRESS START", 3, WHITE, 0);
        break;
    case SC_DYING: draw_world(1, 1); break;
    case SC_CLEAR:
        draw_world(1, 1);
        label(640, 470, "MAIN SHUTOFF CLOSED!", 5, PALE_YELLOW, 1);
        if (scene.frames > 110) label(640, 420, "TIME BONUS", 3, WHITE, 1);
        break;
    case SC_FINAL:
        background(BLACK);
        draw_hud();
        if (!scene.final_win) {
            label(640, 440, "GAME OVER", 8, ALERT_RED, 0);
            label(640, 350, "YOU ARE FIRED", 4, WHITE, 0);
        } else {
            label(640, 500, G.run.rush ? "BOSS RUSH CLEARED!" : "ALL MAINS SHUT OFF!", 6, PALE_YELLOW, 0);
            label(640, 420, G.run.rush ? "BIG RUSTY IS SCRAP" : "OVERTIME APPROVED", 4, ORANGE, 0);
            pad6(put_str(text, "FINAL SCORE "), G.run.score);
            label(640, 340, text, 4, WHITE, 0);
        }
        pad6(put_str(text, "TOP "), G.high_score);
        label(640, 260, text, 3, LIGHT_GRAY, 0);
        if (scene.frames > 120 && blink(30)) label(640, 160, "PRESS START", 3, WHITE, 0);
        break;
    case SC_ENDING: ending_draw(); break;
    }
}

/* Game#update: one 60 Hz step */
static void controls_read(void);
static void game_update(void) {
    if (scene.kind != SC_PAUSED) G.frame += 1;
    scene.frames += 1;
    controls_read();
    scene_update();
}

/* Game#tick: as many fixed steps as the elapsed time calls for, then draw */
#define STEP_MS (1000.0 / 60)
static double step_accumulator;
static void game_tick(double delta_ms) {
    double ms = fabs(delta_ms - STEP_MS) < 1.0 ? STEP_MS : dmin(dmax(delta_ms, 0.0), 250.0);
    step_accumulator += ms;
    int n = 0;
    while (step_accumulator >= STEP_MS && n < 4) {
        game_update();
        step_accumulator -= STEP_MS;
        n += 1;
    }
    if (step_accumulator >= STEP_MS) step_accumulator = 0.0;
    scene_draw();
}
