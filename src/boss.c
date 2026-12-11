/* Big Rusty's fight (app/rusty.rb, app/rusty/ files and the fight half of
 * app/game.rb). */

#define BOLT_WARNING 64
#define WARN_LENGTH 160
#define WARN_AHEAD 12
#define BOSS_FLOOR 128
static const char *MOVE_NAMES[8] = {"HOP", "GROUND POUND", "RUST SPIT", "BLOB BELCH", "BULL CHARGE", "SPIKED CROWN", "BOLT STORM", "SHORT FUSE"};
static const int MOVE_STATES[7] = {ST_HOP, ST_POUND, ST_SPIT, ST_SUMMON, ST_CHARGE, ST_SPIKES, ST_BOLTS};

static void spawn_boss(int c, int r, int seed) {
    rusty_t *b = &G.boss;
    memset(b, 0, sizeof *b);
    actor_init(&b->a, c * TILE - 24, tile_bottom(r), 112, 104);
    b->encounter = level.data->boss ? level.data->boss : 1;
    b->arena_column = level.columns - 20;
    b->rng = seed;
    b->max_hp = b->hp = 6 + b->encounter;
    b->cooldown = 90;
    b->a.state = ST_WAIT;
    G.has_boss = 1;
    G.boss_on = 0;
    G.arena_column = b->arena_column;
    G.shot_n = 0;
    G.banner = 0;
    G.warning = 0;
    G.boss_warned = 0;
    G.fight_on = 0;
}

static int boss_rand(int n) {
    G.boss.rng = (G.boss.rng * 75 + 74) % 65537;
    return G.boss.rng % n;
}
static double boss_pace(int angry) { return angry ? 1.5 : 1.0; }
static void boss_idle(int cooldown) {
    rusty_t *b = &G.boss;
    b->a.state = ST_WALK; b->a.timer = 0;
    b->cooldown = b->angry ? cooldown / 2 : cooldown;
}

static shot_t *shot_add(int type, double x, double y, int w, int h, double vx, double vy, int timer) {
    if (G.shot_n >= MAX_SHOTS) return 0;
    shot_t *s = &G.shots[G.shot_n++];
    memset(s, 0, sizeof *s);
    s->type = type; s->x = x; s->y = y; s->w = w; s->h = h; s->vx = vx; s->vy = vy; s->timer = timer;
    return s;
}

static void choose_move(void) {
    rusty_t *b = &G.boss;
    int known[7], n = 0;
    for (int i = 0; i < 7 && i < b->encounter; i++) known[n++] = MOVE_STATES[i];
    int newest = known[n - 1];
    int move = boss_rand(10) < 4 ? newest : known[boss_rand(n)];
    if (move == ST_SUMMON) {
        int minions = 0;
        for (int i = 0; i < G.enemy_n; i++) if (G.enemies[i].minion && G.enemies[i].a.state == ST_WALK) minions++;
        if (minions >= 2) move = ST_HOP;
    }
    if (move == ST_SPIKES && b->spiky > 0) move = ST_HOP;
    b->a.state = move;
    b->a.timer = 0;
}

static void boss_step(int direction, int angry) {
    rusty_t *b = &G.boss;
    actor_t *a = &b->a;
    player_t *p = &G.player;
    double speed = boss_pace(angry);
    switch (a->state) {
    case ST_WAIT:
        a->vx = 0.0;
        if (G.banner < 120) a->state = ST_WALK;
        break;
    case ST_WALK:
        a->facing = direction;
        a->vx = direction * 1.3 * speed;
        b->cooldown -= 1;
        if (b->cooldown <= 0 && a->on_ground) choose_move();
        break;
    case ST_HOP:
        if (a->timer == 1) { a->vy = 13.0; a->vx = direction * 3.0 * speed; }
        else if (a->on_ground && a->timer > 3) boss_idle(50);
        break;
    case ST_POUND:
        if (a->timer < 20) a->vx = 0.0;
        else if (a->timer == 20) {
            a->vy = 21.0;
            b->airborne = 1;
            a->vx = (p->a.x - a->x) / 42.0;
            if (a->vx > 7) a->vx = 7.0;
            if (a->vx < -7) a->vx = -7.0;
        } else if (a->on_ground && b->airborne && a->timer > 22) {
            b->airborne = 0;
            a->vx = 0.0;
            G.shake = 20;
            sound_play(SND_POUND, 1.0f);
            int waves = angry ? 2 : 1;
            for (int i = 0; i < waves; i++)
                for (int side = -1; side <= 1; side += 2) {
                    shot_t *s = shot_add(STEAM_WAVE, a->x + a->w / 2 - 20 + side * 50, a->y, 40, 36, side * (6.0 + i * 2.5) * speed, 0.0, 0);
                    if (s) { s->left = b->arena_column * TILE; s->right = level_width(); }
                }
            boss_idle(60);
        }
        break;
    case ST_SPIT: {
        a->vx = 0.0;
        int n = angry ? 3 : 1 + (b->encounter >= 6 ? 1 : 0);
        if (a->timer == 24 || (n > 1 && a->timer == 38) || (n > 2 && a->timer == 52)) {
            sound_play(SND_SPIT, 1.0f);
            double dx = p->a.x - a->x;
            shot_add(RUST_GLOB, a->x + a->w / 2 - 16, a->y + 70, 32, 32, dx / 50.0 + (a->timer - 38) * 0.08, 12.0, 0);
        }
        if (a->timer > 30 + n * 14) boss_idle(50);
        break;
    }
    case ST_SUMMON:
        a->vx = 0.0;
        if (a->timer == 30) {
            sound_play(SND_APPEAR, 1.0f);
            enemy_t *e = enemy_add(BLOB, a->x + a->w / 2 - 24, a->y + 60);
            if (e) { e->a.active = 1; e->a.vx = direction * 1.0; e->a.vy = 8.0; e->minion = 1; }
        }
        if (a->timer > 50) boss_idle(60);
        break;
    case ST_CHARGE:
        if (a->timer < 45) {
            a->vx = 0.0;
            if (a->timer == 1) a->facing = direction;
            if (a->timer == 1) sound_play(SND_WARN, 1.0f);
        } else {
            a->vx = a->facing * 9.0 * speed;
            if (a->timer > 240) boss_idle(30);
        }
        break;
    case ST_STUNNED:
        a->vx = 0.0;
        if (a->timer > 70) boss_idle(40);
        break;
    case ST_SPIKES:
        a->vx = 0.0;
        if (a->timer == 1) b->warn_spiky = 40;
        if (a->timer > 40) boss_idle(30);
        break;
    case ST_BOLTS:
        a->vx = 0.0;
        if (a->timer == 1) {
            sound_play(SND_WARN, 1.0f);
            int count = angry ? 5 : 3;
            for (int i = 0; i < count; i++) {
                int c = b->arena_column + 2 + boss_rand(16);
                if (i == 0) c = column_at(p->a.x + p->a.w / 2);
                shot_add(BOLT, c * TILE + 16, 700.0, 32, 40, 0.0, 0.0, -i * 12);
            }
        }
        if (a->timer > 60) boss_idle(40);
        break;
    }
}

static void move_in_arena(void) {
    rusty_t *b = &G.boss;
    actor_t *a = &b->a;
    fall(a);
    a->previous_y = a->y;
    a->y += a->vy;
    a->on_ground = 0;
    if (a->y <= BOSS_FLOOR) { a->y = (double)BOSS_FLOOR; a->vy = 0.0; a->on_ground = 1; }
    a->x += a->vx;
    int min_x = (b->arena_column + 1) * TILE + 4;
    int max_x = level_width() - a->w - 4;
    if (!(a->x < min_x || a->x > max_x)) return;
    a->x = a->x < min_x ? (double)min_x : (double)max_x;
    if (a->state == ST_CHARGE) {
        G.shake = 16;
        sound_play(SND_POUND, 1.0f);
        a->state = ST_STUNNED;
        a->timer = 0;
    }
    a->vx = 0.0;
}

/* Rusty#update */
static void rusty_update(void) {
    rusty_t *b = &G.boss;
    actor_t *a = &b->a;
    if (b->invulnerable > 0) b->invulnerable -= 1;
    a->timer += 1;
    if (a->state == ST_DEAD) { a->vy -= 0.6; a->y += a->vy; return; }
    int angry = b->angry;
    if (b->encounter > 7 && !angry && b->hp * 2 <= b->max_hp) {
        /* short_fuse */
        b->angry = 1;
        popup(a->x, a->y + 140, "RUSTY IS FUMING!");
        sound_play(SND_WARN, 1.0f);
        music_pitch(1.2);
    }
    if (b->spiky > 0) b->spiky -= 1;
    if (b->warn_spiky > 0) b->warn_spiky -= 1;
    if (b->warn_spiky == 1) b->spiky = angry ? 220 : 160;
    player_t *p = &G.player;
    int direction = p->a.x + p->a.w / 2 > a->x + a->w / 2 ? 1 : -1;
    boss_step(direction, angry);
    move_in_arena();
}

static void rusty_draw(int camera_x) {
    rusty_t *b = &G.boss;
    actor_t *a = &b->a;
    int dead = a->state == ST_DEAD;
    if (b->invulnerable > 0 && even(b->invulnerable / 3) && !dead) return;
    int src;
    switch (a->state) {
    case ST_DEAD: case ST_STUNNED: src = RUSTY_HURT; break;
    case ST_POUND: src = a->timer < 20 ? RUSTY_CROUCH : RUSTY_AIR; break;
    case ST_HOP: src = a->on_ground ? RUSTY_CROUCH : RUSTY_AIR; break;
    case ST_SPIT: case ST_SUMMON: src = RUSTY_MOUTH; break;
    case ST_CHARGE: src = a->timer < 45 ? RUSTY_CROUCH : RUSTY_ANGRY; break;
    default: src = b->angry ? RUSTY_ANGRY : RUSTY_WALK + ((a->timer / 12) % 2) * 8; break;
    }
    if (b->invulnerable > 0 && !dead) src = RUSTY_HURT;
    int x = (int)a->x - camera_x - 8;
    int shake = a->state == ST_CHARGE && a->timer < 45 ? ((a->timer / 2) % 2) * 8 - 4 : 0;
    sprite(FR_RUSTY(src), x + shake, (int)a->y, 128, 112, a->facing > 0, dead, 255);
    if (!(b->spiky > 0 || (b->warn_spiky > 0 && even(b->warn_spiky / 4)))) return;
    sprite(FR_RUSTY(RUSTY_CROWN), x + shake, (int)a->y + 24, 128, 112, 0, 0, 255);
}

/* ── the shots ─────────────────────────────────────────────────────── */
static int shot_harmful(const shot_t *s) { return !s->gone && (s->type != BOLT || s->timer >= BOLT_WARNING); }
static void glob_burst(shot_t *s, int dy) { s->gone = 1; puff(s->x + 16, s->y + dy); }
static void shot_update(shot_t *s) {
    s->timer += 1;
    switch (s->type) {
    case STEAM_WAVE:
        s->x += s->vx;
        if (s->x < s->left || s->x > s->right) s->gone = 1;
        break;
    case RUST_GLOB:
        s->vy -= 0.5; s->x += s->vx; s->y += s->vy;
        if (s->y <= BOSS_FLOOR || SOLID(cell(column_at(s->x + 16), row_at(s->y)))) glob_burst(s, 0);
        break;
    case BOLT:
        if (s->timer < BOLT_WARNING) return;
        s->vy -= 0.506; s->y += s->vy;
        if (s->y > BOSS_FLOOR) return;
        s->gone = 1;
        puff(s->x + 16, BOSS_FLOOR);
        sound_play(SND_BUMP, 1.0f);
        break;
    }
}
static void shot_draw(const shot_t *s, int camera_x) {
    int x = (int)s->x - camera_x;
    switch (s->type) {
    case STEAM_WAVE:
        for (int i = 0; i < 3; i++) {
            int h = 36 - i * 10 + ((s->timer / 3 + i) % 2) * 6;
            rect(x + i * 12 - (s->vx > 0 ? 0 : 12), BOSS_FLOOR, 16, h, STEAM, 220 - i * 50);
        }
        break;
    case RUST_GLOB:
        sprite(FR_GLOB, (int)s->x - camera_x, (int)s->y, 32, 32, 0, 0, 255);
        break;
    case BOLT: {
        if (s->timer >= BOLT_WARNING) { sprite(FR_BOLT, x - 8, (int)s->y, 48, 48, 0, 0, 255); break; }
        int k = s->timer < 0 ? 0 : s->timer;
        int flash = even(k / 4);
        int w = 32 + (k * 48 / BOLT_WARNING);
        int cx = x + 16;
        if (k > 0) rect(cx - 16, BOSS_FLOOR, 32, 592, WARNING_RED, flash ? 80 : 45);
        rect(cx - w / 2 - 8, 124, w + 16, 26, flash ? WARNING_YELLOW : WARNING_RED, 255);
        rect(cx - w / 2, 130, w, 14, BLACK, 235);
        if (k > 0) label(cx, 236, "!", 6, flash ? WARNING_YELLOW : WARNING_RED, 1);
        break;
    }
    }
}

static void update_shots(void) {
    player_t *p = &G.player;
    for (int i = 0; i < G.shot_n; i++) {
        shot_t *s = &G.shots[i];
        shot_update(s);
        if (!shot_harmful(s)) continue;
        if (playing() && rect_hit(&p->a, s->x + 4, s->y, s->w - 8, s->h - 4)) hurt();
        if (G.has_wrench && s->type == RUST_GLOB && OVERLAP(&G.wrench.a, s)) glob_burst(s, 16);
    }
    int n = 0;
    for (int i = 0; i < G.shot_n; i++) if (!G.shots[i].gone) G.shots[n++] = G.shots[i];
    G.shot_n = n;
}

/* ── the fight (Game) ──────────────────────────────────────────────── */
static int boss_hit(int damage) {
    rusty_t *b = &G.boss;
    if (b->invulnerable > 0 || b->a.state == ST_DEAD) return 0;
    b->hp -= damage;
    b->invulnerable = 45;
    if (b->hp <= 0) { b->a.state = ST_DEAD; b->a.timer = 0; b->a.vy = 14.0; }
    sound_play(SND_BOSSHIT, 1.0f);
    add_score(500, b->a.x + 30, b->a.y + 140);
    if (b->a.state == ST_DEAD) {
        G.shot_n = 0;
        for (int i = 0; i < G.enemy_n; i++) if (G.enemies[i].minion && G.enemies[i].a.state == ST_WALK) knock(&G.enemies[i], 1);
        add_score(5000, b->a.x + 30, b->a.y + 170);
        stop_music();
        sound_play(SND_BOSSDIE, 0.75f);
    }
    return 1;
}

static int away_from(void) {
    player_t *p = &G.player; rusty_t *b = &G.boss;
    return p->a.x + p->a.w / 2 < b->a.x + b->a.w / 2 ? -1 : 1;
}

static void boss_vs_player(void) {
    rusty_t *b = &G.boss;
    player_t *p = &G.player;
    if (b->a.state == ST_DEAD || !playing()) return;
    if (!OVERLAP(&p->a, &b->a)) return;
    int closing = (p->a.y - p->a.previous_y) - (b->a.y - b->a.previous_y) < 0;
    if (closing && p->a.previous_y >= b->a.previous_y + b->a.h * 0.6 && !(b->spiky > 0)) {
        /* stomp_boss */
        if (boss_hit(2)) {
            p->a.vy = controls.jump_held ? 18.0 : 14.0;
            p->jumping = controls.jump_held;
            puff(p->a.x + p->a.w / 2, p->a.y);
        } else p->a.vy = 10.0;
        p->a.vx = away_from() * 5.0;
    } else if (rect_hit(&p->a, b->a.x + 12, b->a.y, b->a.w - 24, b->a.h - 12)) {
        hurt();
        p->a.vx = away_from() * 7.0;
        if (p->a.on_ground) p->a.vy = 8.0;
    }
}

/* update_boss: every play step in a level with a boss */
static void boss_update(void) {
    player_t *p = &G.player;
    if (!G.boss_warned) {
        if (!(p->a.x > (G.arena_column - WARN_AHEAD) * TILE)) return;
        G.boss_warned = 1;
        G.warning = WARN_LENGTH;
        sound_play(SND_KLAXON, 1.0f);
        stop_music();
    }
    if (G.warning > 0) G.warning -= 1;
    if (!G.boss_on) {
        if (!(p->a.x > (G.arena_column + 2) * TILE)) return;
        G.boss_on = 1;
        for (int r = 0; r < 8; r++) set_cell(G.arena_column, r, '#');
        sound_play(SND_BUMP, 1.0f);
    }
    if (!G.fight_on) {
        if (G.warning > 0) return;
        G.fight_on = 1;
        G.banner = 180;
        music(SND_BOSS, 1);
    }
    if (G.banner > 0) G.banner -= 1;
    camera_settle();
    rusty_update();
    if (G.boss.a.state == ST_DEAD) {
        if (G.boss.a.timer == 120) {
            /* reveal_valve */
            goal_new(G.arena_column + 10, 7);
            sound_play(SND_APPEAR, 1.0f);
            popup(G.goal.x, tile_top(7) + 60, "MAIN VALVE");
        }
    } else boss_vs_player();
    update_shots();
}

static void draw_boss(int camera_x) {
    for (int i = 0; i < G.shot_n; i++) shot_draw(&G.shots[i], camera_x);
    rusty_draw(camera_x);
}

static const rgb_t HP_RED = {216, 48, 48};
static void draw_boss_hud(void) {
    rusty_t *b = &G.boss;
    if (b->a.state == ST_DEAD) return;
    if (G.warning > 0) {
        int k = (WARN_LENGTH - G.warning) % 48;
        int on = k < 36;
        static const rgb_t RED = {200, 0, 0};
        if (on) rect(0, 0, VIEW_WIDTH, PLAY_HEIGHT, RED, 70 - k * 2);
        if (!(on || G.warning < 16)) return;
        rect(0, 340, VIEW_WIDTH, 240, BLACK, 150);
        label(640, 560, "WARNING", 16, WARNING_RED, 1);
        label(640, 412, "HUGE ENEMY APPROACH", 5, GOLD, 1);
        return;
    }
    if (!G.boss_on) return;
    label(640, 628, "BIG RUSTY", 3, PALE_YELLOW, 1);
    int w = 16 * b->max_hp, left = 640 - w / 2;
    rect(left - 4, 588, w + 8, 20, NEAR_BLACK, 255);
    for (int i = 0; i < b->max_hp; i++)
        rect(left + i * 16 + 2, 592, 12, 12, i < b->hp ? (b->angry ? ORANGE : HP_RED) : DARK_GRAY, 255);
    if (G.banner <= 0) return;
    int n = level.data->boss ? level.data->boss : 1;
    char text[40];
    label(640, 470, n == 1 ? "BIG RUSTY BLOCKS MAIN!!!" : "BIG RUSTY RETURN!!!", 5, PALE_YELLOW, 1);
    put_str(put_str(text, "NEW MOVE: "), MOVE_NAMES[n - 1]);
    label(640, 410, text, 4, ORANGE, 1);
}
