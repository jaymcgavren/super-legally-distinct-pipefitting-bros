/* Game: the world's update and draw, and the HUD. */

/* controls, filled in by main.c */
static struct {
    int left, right, jump_held, run_held;
    int jump_pressed, throw_pressed, start_pressed, left_pressed, right_pressed;
    int code_press;   /* 0 none, 1 up, 2 down, 3 left, 4 right */
} controls;

static void vent_sounds(int dx);
static void finish(int win);

/* ── modes ─────────────────────────────────────────────────────────── */
static void clear_world(void) {
    G.enemy_n = G.lift_n = G.vent_n = G.cone_n = G.item_n = G.particle_n = G.popup_n = 0;
    G.bump_n = G.hits_n = G.dropped_n = 0;
    G.has_wrench = 0; G.has_goal = 0; G.has_boss = 0; G.boss_on = 0;
    G.shot_n = 0;
    G.camera_x = 0.0; G.shake = 0;
    G.banner = 0;
}

static void spawn_boss(int c, int r, int seed);

/* load_level */
static void load_level(int index, int use_checkpoint) {
    level_new(index);
    clear_world();
    /* place_markers: top row first, left to right; markers clear to air except vents */
    int start_c = 2, start_r = 7, boss_c = -1, boss_r = 0;
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < level.columns; c++) {
            char t = level.grid[r][c];
            switch (t) {
            case 'P': start_c = c; start_r = r; break;
            case 'r': enemy_add(BLOB, c * TILE + 8, tile_bottom(r)); break;
            case 'v': { enemy_t *e = enemy_add(CRAB, c * TILE + 6, tile_bottom(r)); if (e) e->cycle = (c * 29) % 200; break; }
            case 'L': case 'H': lift_new(c, r, t == 'H'); break;
            case 'S': vent_new(c, r); break;
            case 'K': { cone_t *k = &G.cones[G.cone_n++]; k->c = c; k->r = r; k->x = c * TILE; k->y = tile_bottom(r); k->lit = 0; break; }
            case 'G': goal_new(c, r); break;
            case 'B': boss_c = c; boss_r = r; break;
            default: continue;
            }
            if (t != 'S') level.grid[r][c] = '.';
        }
    }
    if (boss_c >= 0) spawn_boss(boss_c, boss_r, 1 + index * 31);
    /* player_start */
    if (use_checkpoint && G.run.checkpoint_level >= 0 && G.run.checkpoint_level == index) {
        cone_t *k = &G.cones[G.run.checkpoint_cone];
        start_c = k->c; start_r = k->r;
        /* this cone and every one behind it, or the first frame would pick
           up an earlier cone again and make it the checkpoint */
        for (int i = 0; i < G.cone_n; i++) if (G.cones[i].x <= k->x) G.cones[i].lit = 1;
    }
    if (G.run.rush && G.has_boss) {
        start_c = G.arena_column + 1; start_r = 7;
        int n = 0;
        for (int i = 0; i < G.enemy_n; i++) if (!(G.enemies[i].a.x < (G.arena_column + 1) * TILE)) G.enemies[n++] = G.enemies[i];
        G.enemy_n = n;
    }
    player_new(start_c * TILE + 12, tile_bottom(start_r));
    if (use_checkpoint) G.player.powered = G.run.powered;
    if (G.run.rush) G.player.powered = 1;
    start_shift(level.data->time ? level.data->time : SHIFT_LENGTH);
    camera_jump_to(G.player.a.x - 480);
}

/* ── gameplay ──────────────────────────────────────────────────────── */
static void update_timer(void) {
    if (G.has_boss && G.boss.a.state == ST_DEAD) return;
    if (!tick_clock()) return;
    if (low_time_warning()) { sound_play(SND_WARN, 1.0f); music_pitch(1.15); }
    if (G.run.time <= 0) die();
}

static void one_up(double x, double y) {
    G.run.lives += 1;
    sound_play(SND_ONEUP, 1.0f);
    popup(x, y, "1UP");
}
static void add_score(int n, double x, double y) {
    char text[16];
    G.run.score += n;
    put_int(text, n);
    popup(x, y, text);
}
static void add_nut(void) {
    int extra = run_add_nut();
    sound_play(SND_NUT, 0.75f);
    if (extra) one_up(G.player.a.x, G.player.a.y + 90);
}
static void collect_nuts(const actor_t *a) {
    int r0 = row_at(a->y + a->h - 8), r1 = row_at(a->y + 8);
    int c0 = column_at(a->x + 6), c1 = column_at(a->x + a->w - 6);
    for (int r = r0; r <= r1; r++) {
        if (r < 0 || r >= ROWS) continue;
        for (int c = c0; c <= c1; c++) {
            if (cell(c, r) != 'o') continue;
            set_cell(c, r, '.');
            add_nut();
            sparkle(c * TILE + 32, tile_bottom(r) + 32);
        }
    }
}
static void knock(enemy_t *e, int direction) { enemy_knock(e, direction); sound_play(SND_KICK, 1.0f); }

static void pop_nut(int x, int top) { item_add(POPNUT, x, top); add_nut(); }

static int *bump_slot(int key) {
    for (int i = 0; i < G.bump_n; i++) if (G.bumps[i].key == key) return &G.bumps[i].left;
    if (G.bump_n >= MAX_BUMPS) return 0;
    G.bumps[G.bump_n].key = key;
    return &G.bumps[G.bump_n++].left;
}
static int bump_left(int key) {
    for (int i = 0; i < G.bump_n; i++) if (G.bumps[i].key == key) return G.bumps[i].left;
    return 0;
}

static void bump(int c, int r) {
    char t = cell(c, r);
    int key = r * 10000 + c;
    int *slot = bump_slot(key);
    if (slot) *slot = 8;
    int x = c * TILE, top = tile_top(r);
    switch (t) {
    case 'C': set_cell(c, r, 'U'); pop_nut(x, top); break;
    case 'M': {
        int i;
        for (i = 0; i < G.hits_n && G.hits_left[i].key != key; i++) {}
        if (i == G.hits_n) { G.hits_left[i].key = key; G.hits_left[i].left = 8; G.hits_n++; }
        int n = G.hits_left[i].left;
        pop_nut(x, top);
        G.hits_left[i].left = n - 1;
        if (n - 1 <= 0) set_cell(c, r, 'U');
        break;
    }
    case 'W': set_cell(c, r, 'U'); item_add(WRENCH_ITEM, x, top); sound_play(SND_APPEAR, 1.0f); break;
    case 'I': set_cell(c, r, 'U'); item_add(LUNCH, x, top); sound_play(SND_APPEAR, 1.0f); break;
    default: sound_play(SND_BUMP, 1.0f); break;
    }
    for (int i = 0; i < G.enemy_n; i++) {
        enemy_t *e = &G.enemies[i];
        if (!(e->a.active && e->a.state == ST_WALK)) continue;
        if (!(fabs(e->a.y - top) < 6 && e->a.x + e->a.w > x && e->a.x < x + TILE)) continue;
        knock(e, x + 32 < e->a.x + e->a.w / 2 ? 1 : -1);
        add_score(200, e->a.x, e->a.y + 60);
    }
}

static void hurt(void) {
    player_t *p = &G.player;
    if (invulnerable() || !playing()) return;
    if (p->powered) {
        p->powered = 0;
        if (!G.has_wrench) drop_wrench();   /* a thrown wrench just flies on */
        p->invulnerable = 120;
        sound_play(SND_HURT, 1.0f);
    } else die();
}

/* after the valve's turned: the player just drops to the ground */
static void settle_player(int facing) {
    player_t *p = &G.player;
    p->a.vy -= GRAVITY_FALL;
    p->a.vx = 0.0;
    move_y_simple(&p->a, 1);
    p->a.facing = facing;
}

/* ── the player's step ─────────────────────────────────────────────── */
static void move_player(player_t *p) {
    ride_lift(p);
    int direction = (controls.right ? 1 : 0) - (controls.left ? 1 : 0);
    int skidding = apply_input(p, direction, controls.run_held);
    if (skidding && imod(G.frame, 4) == 0) dust(p->a.x + p->a.w / 2, p->a.y);
    if (player_jump(p, controls.jump_pressed)) sound_play(SND_JUMP, 1.0f);
    apply_gravity(p, controls.jump_held);
    if (move_x(&p->a)) p->a.vx = 0.0;
    int cols[16], row = 0;
    int n = move_y(&p->a, 1, 1, cols, &row);
    if (p->a.on_ground) { p->jumping = 0; p->combo = 0; }
    if (n) {
        /* bump_nearest */
        double cx = p->a.x + p->a.w / 2;
        int best = cols[0];
        for (int i = 0; i < n; i++)
            if (fabs((cols[i] * TILE + TILE / 2) - cx) < fabs((best * TILE + TILE / 2) - cx)) best = cols[i];
        bump(best, row);
    }
    player_animate(p);
}

static int goal_touched(const player_t *p) {
    if (!G.has_goal) return 0;
    int goal_x = G.goal.x;
    if (p->a.x < goal_x) return p->a.x + p->a.w > goal_x + 8;
    return p->a.x < goal_x + TILE - 8 && p->a.y < G.goal.y + 3 * TILE;
}

static void update_player(void) {
    player_t *p = &G.player;
    move_player(p);
    if (controls.throw_pressed && p->powered && !G.has_wrench) {
        wrench_new();
        p->throw_timer = 12;
        sound_play(SND_THROW, 1.0f);
    }
    collect_nuts(&p->a);
    for (int i = 0; i < G.vent_n; i++) {
        vent_t *v = &G.vents[i];
        if (!jetting(v, G.frame)) continue;
        if (rect_hit(&p->a, v->x + 14, v->top, 36, v->height - 8)) hurt();
    }
    for (int i = 0; i < G.cone_n; i++) {
        cone_t *k = &G.cones[i];
        if (k->lit || p->a.x < k->x) continue;
        k->lit = 1;
        G.run.checkpoint_level = G.level_index; G.run.checkpoint_cone = i;
        sound_play(SND_CHECKPOINT, 1.0f);
        popup(k->x, k->y + TILE + 20, "CHECKPOINT");
    }
    if (goal_touched(p)) {
        if (p->a.x < G.goal.x) p->a.x = G.goal.x + 8 - p->a.w;
        p->a.vx = 0.0;
        start_clear();
        return;
    }
    if (p->a.y < -140) die();
}

static void stomp(enemy_t *e) {
    player_t *p = &G.player;
    if (p->combo >= 8) one_up(e->a.x, e->a.y + 60);
    else add_score(e->type == CRAB ? COMBO[p->combo] * 2 : COMBO[p->combo], e->a.x + 20, e->a.y + 60);
    p->combo += 1;
    p->a.vy = controls.jump_held ? 17.0 : 10.0;
    p->jumping = controls.jump_held;
    puff(e->a.x + e->a.w / 2, e->a.y + 10);
    sound_play(SND_STOMP, 1.0f);
    enemy_stomp(e, p->a.facing);
    if (e->a.state == ST_DEAD) sound_play(SND_KICK, 1.0f);
}

static void update_enemies(void) {
    player_t *p = &G.player;
    double camera_x = G.camera_x;
    for (int i = 0; i < G.enemy_n; i++) {
        enemy_t *e = &G.enemies[i];
        if (!enemy_update(e, camera_x)) continue;
        if (!(playing() && OVERLAP(&p->a, &e->a))) continue;
        if (p->a.vy < 0 && p->a.previous_y >= e->a.y + e->a.h * 0.4 && !enemy_spiky(e)) stomp(e);
        else if (rect_hit(&p->a, e->a.x + 8, e->a.y, e->a.w - 16, e->a.h - 8)) hurt();
    }
    int n = 0;
    for (int i = 0; i < G.enemy_n; i++) {
        actor_t *a = &G.enemies[i].a;
        if (a->state == ST_GONE || (a->state == ST_DEAD && a->y < -200)) continue;
        G.enemies[n++] = G.enemies[i];
    }
    G.enemy_n = n;
}

static void update_wrench(void) {
    if (!G.has_wrench) return;
    wrench_t *w = &G.wrench;
    int flying = wrench_step();
    if (w->a.state == ST_GONE) { G.has_wrench = 0; return; }
    if (!flying) return;
    collect_nuts(&w->a);
    for (int i = 0; i < G.enemy_n; i++) {
        enemy_t *e = &G.enemies[i];
        if (!(e->a.active && e->a.state == ST_WALK && OVERLAP(&w->a, &e->a))) continue;
        knock(e, wrench_heading());
        add_score(200, e->a.x, e->a.y + 60);
    }
    if (G.has_boss && G.boss_on && OVERLAP(&w->a, &G.boss.a)) {   /* going or coming back */
        boss_hit(1);
        w->back = 1;
    }
    if (G.has_goal && playing() && rect_hit(&w->a, G.goal.x, G.goal.y, TILE, 3 * TILE)) {
        wrench_bounce_off();
        sound_play(SND_BUMP, 1.0f);
        popup(G.goal.x, G.goal.y + 3 * TILE + 80, "NICE SHOT");
        start_clear();
        return;
    }
    if (w->a.timer > 150) G.has_wrench = 0;
}

static void update_items(void) {
    player_t *p = &G.player;
    for (int i = 0; i < G.item_n; i++) {
        item_t *it = &G.items[i];
        if (!item_update(it)) continue;
        if (!OVERLAP(&p->a, &it->a)) continue;
        it->a.state = ST_GONE;
        if (it->type == LUNCH) one_up(it->a.x, it->a.y + 70);
        else {
            add_score(1000, it->a.x, it->a.y + 70);
            p->powered = 1;
            sound_play(SND_POWERUP, 1.0f);
        }
    }
    int n = 0;
    for (int i = 0; i < G.item_n; i++) if (G.items[i].a.state != ST_GONE) G.items[n++] = G.items[i];
    G.item_n = n;
}

/* update_world: one step of play */
static void update_world(void) {
    update_timer();
    for (int i = 0; i < G.lift_n; i++) lift_update(&G.lifts[i], G.frame);
    update_player();
    if (playing()) update_enemies();
    if (G.has_boss && playing()) boss_update();
    update_wrench();
    update_items();
    update_effects();
    camera_follow(G.boss_on);
    vent_sounds(shake_x());
}

/* a vent on screen hisses as its plume shoots up */
static void vent_sounds(int dx) {
    int camera_x = (int)G.camera_x + dx;
    for (int i = 0; i < G.vent_n; i++) {
        vent_t *v = &G.vents[i];
        if (!jet_starts(v, G.frame)) continue;
        int x = v->x - camera_x;
        if (!(x < -TILE || x > VIEW_WIDTH)) sound_play(SND_STEAM, 1.0f);
    }
}

/* ── drawing ───────────────────────────────────────────────────────── */
static const int TREES[6][3] = {{16, 96, 232}, {240, 144, 296}, {512, 80, 208}, {784, 128, 272}, {1056, 112, 312}, {1300, 96, 248}};
static const int CLOUDS[4][2] = {{100, 560}, {620, 600}, {1050, 520}, {1500, 580}};
static const int MOON[7][2] = {{6, 0}, {10, 1}, {12, 2}, {12, 3}, {12, 4}, {10, 5}, {6, 6}};

static void draw_background(void) {
    const theme_t *th = level.theme;
    int floor_y = th->indoor ? 128 : 0;
    /* draw_sky */
    background(th->sky[0]);
    if (th->sky_n > 1) {
        for (int i = 0; i < th->sky_n; i++) {
            int top = PLAY_HEIGHT - i * 72;
            int bottom = i == th->sky_n - 1 ? floor_y : top - 72;
            solid(0, bottom, VIEW_WIDTH, top - bottom, th->sky[i][0], th->sky[i][1], th->sky[i][2]);
        }
    } else solid(0, floor_y, VIEW_WIDTH, PLAY_HEIGHT - floor_y, th->sky[0][0], th->sky[0][1], th->sky[0][2]);
    if (th->stars) {
        for (int i = 0; i < 40; i++) {
            double star_x = rmod((i * 211 + 57) - G.camera_x * 0.05, VIEW_WIDTH);
            int star_y = 300 + (i * 97) % 330;
            int brightness = (G.frame / 20 + i) % 7 == 0 ? 120 : 230;
            solid((int)star_x, star_y, 8, 4, brightness, brightness, 255);
        }
        for (int i = 0; i < 7; i++) solid(1040 - MOON[i][0] * 4, 560 - MOON[i][1] * 8, MOON[i][0] * 8, 8, 236, 232, 196);
    }
    if (th->sun) for (int i = 0; i < SUN_COUNT; i++) {
        const short *s = SUN_ROWS[i];
        solid(s[0], s[1], s[2], s[3], s[4], s[5], s[6]);
    }
    const unsigned char *cl = th->cloud;
    for (int i = 0; i < 4; i++) {
        int cy = CLOUDS[i][1];
        int x = (int)(rmod(CLOUDS[i][0] - G.camera_x * 0.25, 1800) - 260);
        solid(x + 32, cy, 64, 16, cl[0], cl[1], cl[2]);
        solid(x, cy - 16, 160, 16, cl[0], cl[1], cl[2]);
        solid(x - 16, cy - 32, 208, 16, cl[0], cl[1], cl[2]);
    }
    const unsigned char *b = th->bush, *d = th->bush_dark;
    for (int i = 0; i < 6; i++) {
        int w = TREES[i][1], cy = TREES[i][2];
        int x = (int)(rmod(TREES[i][0] - G.camera_x * 0.5, 1600) - 160);
        int trunk_width = w >= 120 ? 24 : 16;
        int trunk_x = x + w / 2 - trunk_width / 2;
        solid(trunk_x, floor_y, trunk_width, cy + 8 - floor_y, 104, 68, 36);
        solid(trunk_x, floor_y, 8, cy + 8 - floor_y, 72, 44, 20);
        solid(x, cy, w, 16, d[0], d[1], d[2]);
        solid(x - 8, cy + 16, w + 16, 40, b[0], b[1], b[2]);
        solid(x, cy + 56, w, 24, b[0], b[1], b[2]);
        solid(x + 16, cy + 80, w - 32, 16, b[0], b[1], b[2]);
        solid(x + w / 4 + 8, cy + 96, w / 2 - 16, 16, b[0], b[1], b[2]);
    }
    if (th->indoor) solid(0, 0, VIEW_WIDTH, 128, 0, 0, 0);
}

/* indoors: windows every 13 columns where rows 4..6 are clear */
static int window_at(int c) {
    int phase = imod(c, 13);
    if (!(phase == 6 || phase == 7)) return 0;
    int left = c - (phase - 6);
    for (int r = 4; r <= 6; r++) if (SOLID(cell(left, r)) || SOLID(cell(left + 1, r))) return 0;
    return 1;
}
static const rgb_t WOOD = {140, 88, 44}, SILL = {196, 148, 92};
static void draw_back_wall(int camera_x, int s, int c0, int c1) {
    for (int c = c0; c <= c1 + 1; c++) {
        int window = window_at(c);
        int x = c * TILE - camera_x;
        for (int r = 0; r < 8; r++) {
            if (window && r >= 4 && r <= 6) continue;
            tile(FR_BACK_WALL(s), x, tile_bottom(r));
        }
    }
    for (int c = c0; c <= c1 + 1; c++) {
        if (!(imod(c, 13) == 6 && window_at(c))) continue;
        int x = c * TILE - camera_x;
        int bottom = tile_bottom(6), top = tile_top(4), w = 2 * TILE;
        rect(x, bottom, w, 8, SILL, 255);
        rect(x - 8, bottom - 8, w + 16, 8, WOOD, 255);
        rect(x, top - 8, w, 8, WOOD, 255);
        rect(x, bottom, 8, top - bottom, WOOD, 255);
        rect(x + w - 8, bottom, 8, top - bottom, WOOD, 255);
        rect(x + TILE - 4, bottom, 8, top - bottom, WOOD, 255);
        rect(x, (bottom + top) / 2 - 4, w, 8, WOOD, 255);
    }
}

static void draw_pipe(int s, int c, int r, int x, int y, int bumped_y) {
    if (cell(c, r + 1) == '|') tile(FR_PIPE_STAND(s), x, y);
    if (cell(c + 1, r) != '-') sprite(FR_PIPE_FLANGE(s), x, bumped_y, TILE, TILE, 1, 0, 255);
    else if (cell(c - 1, r) != '-' || imod(c, 4) == 0) tile(FR_PIPE_FLANGE(s), x, bumped_y);
    else tile(FR_PIPE(s), x, bumped_y);
}

static void draw_tiles(void) {
    int camera_x = (int)G.camera_x;
    int s = level.theme->tiles;
    int c0 = imax(idiv(camera_x, TILE), 0);
    int c1 = imin(idiv(camera_x + VIEW_WIDTH, TILE), level.columns - 1);
    int nut_f = (G.frame / 8) % 4;
    if (level.theme->indoor) draw_back_wall(camera_x, s, c0, c1);
    for (int r = 0; r < ROWS; r++) {
        int y = tile_bottom(r);
        for (int c = c0; c <= c1; c++) {
            char t = level.grid[r][c];
            if (t == '.' || t == 'I') continue;
            int x = c * TILE - camera_x;
            int b = bump_left(r * 10000 + c);
            int by = b ? y + BUMP_ARC[8 - b] : y;
            switch (t) {
            case '#': tile(r == 0 || SOLID(cell(c, r - 1)) ? FR_BRICK(s) : FR_BRICK_TOP(s), x, by); break;
            case 'F': tile(cell(c, r - 1) == 'F' ? FR_SUBFLOOR(s) : FR_WOOD_FLOOR(s), x, by); break;
            case '=': tile(FR_GIRDER(s), x, by); break;
            case 'C': case 'W': case 'M': tile(FR_CRATE(s), x, by); break;
            case 'U': tile(FR_CRATE_USED(s), x, by); break;
            case '-': draw_pipe(s, c, r, x, y, by); break;
            case '|': tile(FR_PIPE_STAND(s), x, by); break;
            case 'S': tile(FR_VENT(s), x, by); break;
            case 'o': tile(FI(FR_NUT, nut_f), x, by); break;
            }
        }
    }
}

static void draw_player(void) {
    player_t *p = &G.player;
    if (invulnerable() && even(p->invulnerable / 3) && playing()) return;
    int camera_x = (int)G.camera_x;
    int dying = scene_kind() == SC_DYING;
    int pose = dying ? BRO_DIE : p->throw_timer > 0 ? BRO_THROW : !p->a.on_ground ? BRO_JUMP
             : p->skid ? BRO_SKID : fabs(p->a.vx) > 0.3 ? BRO_RUN : BRO_STAND;
    static const int RUN_CYCLE[4] = {0, 1, 2, 1};
    int run_frame = pose == BRO_RUN ? RUN_CYCLE[((int)p->animation) % 4] : 0;
    int flip = pose == BRO_SKID ? p->a.facing > 0 : p->a.facing < 0;
    if (pose == BRO_DIE) flip = 0;
    int x = (int)p->a.x - camera_x - 12;
    if (p->powered && pose != BRO_DIE && !G.has_wrench) {
        int wrench_x = p->a.facing > 0 ? x - 6 : x + 22;
        sprite(FR_WRENCH_BACK, wrench_x, (int)p->a.y + 22, 40, 40, p->a.facing > 0, 0, 255);
    }
    sprite(FI(FR_BRO(BRO_SHEETS[G.bro], pose), run_frame), x, (int)p->a.y, 64, 80, flip, 0, 255);
}

static void draw_hud(void) {
    char text[40], *t;
    rect(0, PLAY_HEIGHT, VIEW_WIDTH, 720 - PLAY_HEIGHT, NEAR_BLACK, 255);
    rect(0, PLAY_HEIGHT, VIEW_WIDTH, 4, DARK_GRAY, 255);
    t = put_str(text, BRO_NAMES[G.bro]); t = put_str(t, " x"); put_int(t, G.run.lives);
    label_at(24, 700, text, 4, 0, GOLD);
    pad6(text, G.run.score);
    label_at(230, 700, text, 4, 0, WHITE);
    t = put_str(text, "NUTS x"); put_int(t, G.run.nuts);
    label_at(470, 700, text, 4, 0, GOLD);
    label_at(720, 700, level.data->name, 4, 0, GOLD);
    int shift_time = G.run.time >= 0 ? G.run.time : SHIFT_LENGTH;
    const unsigned char *tc = shift_time <= 100 && even(G.frame / 15) ? ALERT_RED : GOLD;
    t = put_str(text, "SHIFT "); pad3(t, shift_time);
    label_at(1256, 700, text, 4, 2, tc);
}

static void draw_world(int entities, int hud) {
    draw_background();
    int camera_x = (int)G.camera_x;
    draw_tiles();
    for (int i = 0; i < G.lift_n; i++) lift_draw(&G.lifts[i], camera_x);
    for (int i = 0; i < G.cone_n; i++) cone_draw(&G.cones[i], camera_x, G.frame);
    if (G.has_goal) goal_draw(camera_x);
    for (int i = 0; i < G.vent_n; i++) vent_draw(&G.vents[i], camera_x, G.frame);
    if (!entities) return;
    for (int i = 0; i < G.item_n; i++) item_draw(&G.items[i], camera_x, G.frame);
    for (int i = 0; i < G.enemy_n; i++) {
        int x = (int)G.enemies[i].a.x - camera_x;
        if (!(x < -TILE || x > VIEW_WIDTH + TILE)) enemy_draw(&G.enemies[i], x);
    }
    if (G.has_boss) draw_boss(camera_x);
    draw_player();
    draw_dropped_wrenches(camera_x);
    if (G.has_boss) draw_boss_hud();
    if (G.has_wrench) wrench_draw(camera_x);
    for (int i = 0; i < G.particle_n; i++) {
        particle_t *p = &G.particles[i];
        rect((int)p->x - camera_x, (int)p->y, 8, 8, p->color, imin(p->life * 20, 255));
    }
    for (int i = 0; i < G.popup_n; i++) {
        popup_t *p = &G.popups[i];
        label((int)p->x - camera_x + 20, (int)p->y, p->text, 3, WHITE, 1);
    }
    if (hud) draw_hud();
}

/* draw_world with the view shifted dx px (Camera#offset_by) */
static void draw_world_shifted(int dx, int entities, int hud) {
    G.camera_x += dx;
    draw_world(entities, hud);
    G.camera_x -= dx;
}
