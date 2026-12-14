/* The world: constants, the level grid, physics, and everything that lives
 * in a level. Ported line for line from the Ruby version (see README.md);
 * the comments name the Ruby method each function stands for. Ruby's integer
 * division floors and its Float#% is a floored modulo, so the game keeps
 * those through idiv / imod / rmod wherever a value can be negative. */

#define TILE 64
#define ROWS 10
#define VIEW_WIDTH 1280
#define PLAY_HEIGHT 640
#define WALK_MAX 4.2
#define RUN_MAX 6.8
#define PLAYER_HEIGHT 72
#define JUMP_VELOCITY 19.0
#define JUMP_VELOCITY_RUN 21.4
#define RUN_JUMP_SPEED (RUN_MAX * 0.9)
#define SHIFT_LENGTH 300
#define TICK_LENGTH 24

static int idiv(int a, int b) { int q = a / b; if ((a % b != 0) && ((a < 0) != (b < 0))) q--; return q; }
static int imod(int a, int b) { int m = a % b; if (m != 0 && ((m < 0) != (b < 0))) m += b; return m; }
static double rmod(double x, double y) { double m = fmod(x, y); if (y * m < 0) m += y; return m; }
static int even(int n) { return (n & 1) == 0; }
static double dmin(double a, double b) { return a < b ? a : b; }
static double dmax(double a, double b) { return a > b ? a : b; }
static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

typedef unsigned char rgb_t[3];
static const rgb_t WHITE = {255, 255, 255}, BLACK = {0, 0, 0}, PALE_YELLOW = {252, 240, 160},
    ORANGE = {244, 120, 24}, GOLD = {236, 212, 64}, ALERT_RED = {232, 72, 64}, WARNING_RED = {232, 40, 40},
    WARNING_YELLOW = {252, 220, 40}, STEAM = {236, 236, 236}, LIGHT_GRAY = {200, 200, 200},
    DARK_GRAY = {60, 60, 60}, NEAR_BLACK = {16, 16, 16}, TWINKLE = {255, 255, 220};

/* FRAMES: [source_x, source_y, source_w, source_h] in a sheet */
static frame_t F(int sheet, int x, int y, int w, int h) { frame_t f = { (unsigned char)sheet, (unsigned char)x, (unsigned char)y, (unsigned char)w, (unsigned char)h }; return f; }
/* frame(name, index): an animation's frame `index` */
static frame_t FI(frame_t f, int index) { f.x = (unsigned char)(f.x + index * f.w); return f; }
#define T8(sheet, x) F(sheet, x, 0, 8, 16)
#define FR_BRICK(s) T8(s, 0)
#define FR_BRICK_TOP(s) T8(s, 8)
#define FR_GIRDER(s) T8(s, 16)
#define FR_CRATE(s) T8(s, 24)
#define FR_CRATE_USED(s) T8(s, 32)
#define FR_PIPE(s) T8(s, 40)
#define FR_PIPE_FLANGE(s) T8(s, 48)
#define FR_PIPE_STAND(s) T8(s, 56)
#define FR_VENT(s) T8(s, 64)
#define FR_STANDPIPE(s) T8(s, 72)
#define FR_LIFT(s) T8(s, 80)
#define FR_BACK_WALL(s) T8(s, 88)
#define FR_WOOD_FLOOR(s) T8(s, 96)
#define FR_SUBFLOOR(s) T8(s, 104)
#define FR_NUT T8(SHEET_ITEMS, 0)
#define FR_WRENCH_ITEM T8(SHEET_ITEMS, 32)
#define FR_LUNCHBOX T8(SHEET_ITEMS, 40)
#define FR_CONE_OFF T8(SHEET_ITEMS, 48)
#define FR_CONE_LIT T8(SHEET_ITEMS, 56)
#define FR_VALVE T8(SHEET_ITEMS, 64)
#define FR_BLOB F(SHEET_ENEMIES, 0, 0, 8, 12)
#define FR_BLOB_FLAT F(SHEET_ENEMIES, 16, 0, 8, 12)
#define FR_CRAB F(SHEET_ENEMIES, 24, 0, 8, 12)
#define FR_CRAB_SPIN F(SHEET_ENEMIES, 40, 0, 8, 12)
#define FR_BRO(s, x) F(s, x, 0, 8, 20)
enum { BRO_STAND = 0, BRO_RUN = 8, BRO_JUMP = 32, BRO_SKID = 40, BRO_DIE = 48, BRO_THROW = 56 };
#define FR_WRENCH_SPIN T8(SHEET_WRENCH, 0)
#define FR_WRENCH_BACK T8(SHEET_WRENCH, 56)
#define FR_RUSTY(x) F(SHEET_RUSTY, x, 0, 8, 28)
enum { RUSTY_WALK = 0, RUSTY_CROUCH = 16, RUSTY_AIR = 24, RUSTY_HURT = 32, RUSTY_MOUTH = 40, RUSTY_ANGRY = 48, RUSTY_CROWN = 56 };
#define FR_GLOB T8(SHEET_SHOTS, 0)
#define FR_BOLT T8(SHEET_SHOTS, 8)

static int SOLID(char t) { return t == '#' || t == 'F' || t == '=' || t == 'C' || t == 'W' || t == 'M' || t == 'U' || t == 'S'; }
static const int COMBO[8] = {100, 200, 400, 800, 1000, 2000, 4000, 8000};
static const int BUMP_ARC[8] = {0, 8, 13, 16, 14, 10, 6, 2};

typedef struct {
    const unsigned char (*sky)[3]; int sky_n;
    const unsigned char *cloud, *bush, *bush_dark;
    int tiles, sun, stars, indoor;
} theme_t;
static const unsigned char SKY_DAY[1][3] = {{84, 138, 236}};
static const unsigned char SKY_DUSK[6][3] = {{72, 0, 120}, {120, 16, 136}, {160, 40, 120}, {200, 72, 88}, {228, 112, 56}, {240, 160, 72}};
static const unsigned char SKY_NIGHT[1][3] = {{8, 12, 48}};
static const rgb_t CLOUD_DAY = {236, 236, 236}, BUSH_DAY = {56, 156, 40}, BUSH_DARK_DAY = {24, 104, 24};
static const rgb_t CLOUD_DUSK = {248, 184, 168}, BUSH_DUSK = {48, 100, 80}, BUSH_DARK_DUSK = {28, 64, 52};
static const rgb_t CLOUD_NIGHT = {52, 60, 108}, BUSH_NIGHT = {28, 84, 48}, BUSH_DARK_NIGHT = {12, 52, 28};
/* day, dusk, night, indoor, indoor_dusk, indoor_night (the order c-assets.mjs numbers them) */
static const theme_t THEMES[6] = {
    { SKY_DAY, 1, CLOUD_DAY, BUSH_DAY, BUSH_DARK_DAY, SHEET_TILES_DAY, 0, 0, 0 },
    { SKY_DUSK, 6, CLOUD_DUSK, BUSH_DUSK, BUSH_DARK_DUSK, SHEET_TILES_DUSK, 1, 0, 0 },
    { SKY_NIGHT, 1, CLOUD_NIGHT, BUSH_NIGHT, BUSH_DARK_NIGHT, SHEET_TILES_NIGHT, 0, 1, 0 },
    { SKY_DAY, 1, CLOUD_DAY, BUSH_DAY, BUSH_DARK_DAY, SHEET_TILES_INDOOR, 0, 0, 1 },
    { SKY_DUSK, 6, CLOUD_DUSK, BUSH_DUSK, BUSH_DARK_DUSK, SHEET_TILES_INDOOR, 1, 0, 1 },
    { SKY_NIGHT, 1, CLOUD_NIGHT, BUSH_NIGHT, BUSH_DARK_NIGHT, SHEET_TILES_INDOOR, 0, 1, 1 },
};
static const char *BRO_NAMES[2] = {"DEZ", "OZZIE"};
static const int BRO_SHEETS[2] = {SHEET_DEZ, SHEET_OZZIE};

/* ── text ──────────────────────────────────────────────────────────── */
static char *put_int(char *p, int n) {
    char tmp[12]; int i = 0;
    unsigned u = n < 0 ? (unsigned)-n : (unsigned)n;
    do { tmp[i++] = (char)('0' + u % 10); u /= 10; } while (u);
    if (n < 0) *p++ = '-';
    while (i) *p++ = tmp[--i];
    *p = 0;
    return p;
}
static char *put_str(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *put_padded(char *p, int n, int width) {
    char digits[12]; put_int(digits, n);
    for (int k = (int)strlen(digits); k < width; k++) *p++ = '0';
    return put_str(p, digits);
}
/* pad6 / pad3 */
static char *pad6(char *p, int n) { return put_padded(p, n, 6); }
static char *pad3(char *p, int n) { return put_padded(p, imax(n, 0), 3); }

/* ── levels (build/c-assets/levels.bin, from assets/levels.txt) ─────── */
typedef struct { char name[24], title[24]; int theme, boss, time, columns; const char *rows; } level_data_t;
static level_data_t LEVELS[8];
static int level_count;

static void levels_load(const unsigned char *p) {
    level_count = *p++;
    for (int i = 0; i < level_count; i++) {
        level_data_t *l = &LEVELS[i];
        char *d = l->name;
        while (*p != '\n') *d++ = (char)*p++;
        p++;
        d = l->title;
        while (*p != '\n') *d++ = (char)*p++;
        p++;
        l->theme = p[0]; l->boss = p[1]; l->time = p[2] | (p[3] << 8); l->columns = p[4] | (p[5] << 8);
        p += 6;
        l->rows = (const char *)p;
        p += l->columns * ROWS;
    }
}

/* Level: this level's grid, a copy the game can change */
static struct {
    int index, columns;
    const level_data_t *data;
    const theme_t *theme;
    char grid[ROWS][512];
} level;

static void level_new(int index) {
    level.index = index;
    level.data = &LEVELS[index];
    level.theme = &THEMES[level.data->theme];
    level.columns = level.data->columns;
    for (int r = 0; r < ROWS; r++) memcpy(level.grid[r], level.data->rows + r * level.columns, (size_t)level.columns);
}
static char cell(int c, int r) {
    if (c < 0 || c >= level.columns) return '#';
    if (r < 0 || r >= ROWS) return '.';
    return level.grid[r][c];
}
static void set_cell(int c, int r, char t) { level.grid[r][c] = t; }
static int column_at(double x) { return (int)floor(x / TILE); }
static int row_at(double y) { return ROWS - 1 - (int)floor(y / TILE); }
static int tile_bottom(int r) { return (ROWS - 1 - r) * TILE; }
static int tile_top(int r) { return (ROWS - r) * TILE; }
static int level_width(void) { return level.columns * TILE; }
static int max_camera_x(void) { return level_width() - VIEW_WIDTH; }

/* ── actors ────────────────────────────────────────────────────────── */
enum { ST_WALK, ST_DEAD, ST_GONE, ST_FLAT,
       /* Rusty's */ ST_WAIT, ST_HOP, ST_POUND, ST_SPIT, ST_SUMMON, ST_CHARGE, ST_SPIKES, ST_BOLTS, ST_STUNNED };

typedef struct {
    double x, y; int w, h; double vx, vy;
    int on_ground, state, timer, facing, active;
    double previous_y;
    int riding;   /* lift index, or -1 */
} actor_t;

static void actor_init(actor_t *a, double x, double y, int w, int h) {
    memset(a, 0, sizeof *a);
    a->x = x; a->y = y; a->w = w; a->h = h;
    a->state = ST_WALK; a->facing = -1;
    a->previous_y = y; a->riding = -1;
}

/* Player */
typedef struct {
    actor_t a;
    int powered, invulnerable, coyote, buffer, jumping, combo, skid, throw_timer;
    double animation;
} player_t;

/* Lift */
#define LIFT_WIDTH (2 * TILE)
#define LIFT_HEIGHT 16
#define LIFT_PERIOD 240
typedef struct { double x, y; int w, h, axis_x; double base_x, base_y; int amplitude; double phase, dx, dy; } lift_t;

typedef struct { int c, r, x, top, phase, height; } vent_t;
typedef struct { int c, r, x, y, lit; } cone_t;
typedef struct { int c, r, x, y, turn, gone; } goal_t;

/* Enemy: Blob or Crab */
enum { BLOB, CRAB };
typedef struct {
    actor_t a;
    int type, minion;
    int cycle, spiky, warning;   /* crab */
    int flat_t;                  /* blob */
} enemy_t;

/* PopNut, WrenchItem, Lunch */
enum { POPNUT, WRENCH_ITEM, LUNCH };
typedef struct { actor_t a; int type, rise; } item_t;

typedef struct { actor_t a; int back, bounce; } wrench_t;
/* a wrench knocked off the player's back: spins up a little, then falls off the screen */
typedef struct { double x, y, vx, vy; int timer, facing; } dropped_wrench_t;
#define MAX_DROPPED 4
typedef struct { double x, y, vx, vy; int life; const unsigned char *color; } particle_t;
typedef struct { double x, y; char text[28]; int timer; } popup_t;

/* Rusty's shots */
enum { STEAM_WAVE, RUST_GLOB, BOLT };
typedef struct { int type; double x, y; int w, h; double vx, vy; int timer, gone; int left, right; } shot_t;

typedef struct {
    actor_t a;
    int encounter, arena_column, rng, max_hp, hp, invulnerable, cooldown, spiky, warn_spiky, angry, airborne;
} rusty_t;

/* ── the world's state (Game's instance variables) ─────────────────── */
#define MAX_ENEMIES 160
#define MAX_LIFTS 32
#define MAX_VENTS 48
#define MAX_CONES 16
#define MAX_ITEMS 64
#define MAX_PARTICLES 1024
#define MAX_POPUPS 96
#define MAX_SHOTS 96
#define MAX_BUMPS 64

typedef struct {
    int score, lives, nuts, time, rush, powered;
    int checkpoint_level, checkpoint_cone;   /* -1: none */
    int clock_frames, warned;
} run_t;

static struct {
    run_t run;
    int bro, frame, level_index;
    player_t player;
    enemy_t enemies[MAX_ENEMIES]; int enemy_n;
    lift_t lifts[MAX_LIFTS]; int lift_n;
    vent_t vents[MAX_VENTS]; int vent_n;
    cone_t cones[MAX_CONES]; int cone_n;
    item_t items[MAX_ITEMS]; int item_n;
    particle_t particles[MAX_PARTICLES]; int particle_n;
    popup_t popups[MAX_POPUPS]; int popup_n;
    struct { int key, left; } bumps[MAX_BUMPS]; int bump_n;
    struct { int key, left; } hits_left[MAX_BUMPS]; int hits_n;
    wrench_t wrench; int has_wrench;
    dropped_wrench_t dropped[MAX_DROPPED]; int dropped_n;
    goal_t goal; int has_goal;
    rusty_t boss; int has_boss;
    int boss_on, arena_column, banner, warning, boss_warned, fight_on;
    shot_t shots[MAX_SHOTS]; int shot_n;
    double camera_x; int shake;
    int high_score;
} G;

enum { SC_TITLE, SC_INTRO, SC_PLAY, SC_PAUSED, SC_DYING, SC_CLEAR, SC_FINAL, SC_ENDING };
static int scene_kind(void);
static int playing(void);
static void die(void);
static void start_clear(void);
static void boss_update(void);
static int boss_hit(int damage);
static void draw_boss(int camera_x);
static void draw_boss_hud(void);
static void popup(double x, double y, const char *text);

/* ── Run ───────────────────────────────────────────────────────────── */
#define NUT_POINTS 50
#define NUTS_PER_LIFE 50
#define TIME_POINTS 50
#define LOW_TIME 100
static void run_new(int rush) {
    memset(&G.run, 0, sizeof G.run);
    G.run.rush = rush;
    G.run.lives = rush ? 5 : 3;
    G.run.powered = rush;
    G.run.checkpoint_level = -1;
    G.run.time = -1;
}
static int run_add_nut(void) {
    G.run.nuts += 1;
    G.run.score += NUT_POINTS;
    if (G.run.nuts < NUTS_PER_LIFE) return 0;
    G.run.nuts -= NUTS_PER_LIFE;
    return 1;
}
static void start_shift(int length) { G.run.time = length; G.run.clock_frames = 0; G.run.warned = 0; }
static int tick_clock(void) {
    G.run.clock_frames += 1;
    if (G.run.clock_frames < TICK_LENGTH) return 0;
    G.run.clock_frames = 0;
    G.run.time -= 1;
    return 1;
}
static int low_time_warning(void) {
    if (!(G.run.time == LOW_TIME && !G.run.warned)) return 0;
    G.run.warned = 1;
    return 1;
}
static int bank_time(int n) {
    n = imin(G.run.time, n);
    G.run.time -= n;
    G.run.score += n * TIME_POINTS;
    return n;
}

/* ── Camera ────────────────────────────────────────────────────────── */
static void camera_jump_to(double x) { G.camera_x = dmin(dmax(x, 0), max_camera_x()); }
static void camera_follow(int arena) {
    player_t *p = &G.player;
    double target = p->a.x + p->a.w / 2 - 560 + p->a.facing * 90;
    if (arena) target = max_camera_x();
    G.camera_x += (target - G.camera_x) * 0.1;
    if (G.camera_x < 0) G.camera_x = 0.0;
    if (G.camera_x > max_camera_x()) G.camera_x = (double)max_camera_x();
}
static void camera_settle(void) { if (G.shake > 0) G.shake -= 1; }
static int shake_x(void) { return G.shake > 0 ? (imod(G.frame, 4) < 2 ? 6 : -6) : 0; }

/* ── Physics ───────────────────────────────────────────────────────── */
#define GRAVITY_HOLD 0.65
#define GRAVITY_CUT 1.6
#define GRAVITY_FALL 1.0
#define FALL_MAX -15.0

static void fall(actor_t *a) {
    a->vy -= GRAVITY_FALL;
    if (a->vy < FALL_MAX) a->vy = FALL_MAX;
}
static int box_free(double x, double y, int w, int h) {
    int r0 = row_at(y + h - 0.01), r1 = row_at(y + 0.01);
    int c0 = column_at(x + 0.01), c1 = column_at(x + w - 0.01);
    for (int r = r0; r <= r1; r++) for (int c = c0; c <= c1; c++) if (SOLID(cell(c, r))) return 0;
    return 1;
}
static int overlap(const actor_t *a, double bx, double by, int bw, int bh) {
    return a->x < bx + bw && a->x + a->w > bx && a->y < by + bh && a->y + a->h > by;
}
#define OVERLAP(a, b) overlap((a), (b)->x, (b)->y, (b)->w, (b)->h)
static int rect_hit(const actor_t *a, double x, double y, double w, double h) {
    return a->x < x + w && a->x + a->w > x && a->y < y + h && a->y + a->h > y;
}

/* move_x: horizontal move with tile collision; true on a wall hit */
static int move_x(actor_t *a) {
    a->x += a->vx;
    int r0 = row_at(a->y + a->h - 0.01), r1 = row_at(a->y + 0.01);
    if (a->vx > 0) {
        int c = column_at(a->x + a->w - 0.01);
        for (int r = r0; r <= r1; r++) {
            if (!SOLID(cell(c, r))) continue;
            a->x = c * TILE - a->w;
            return 1;
        }
    } else if (a->vx < 0) {
        int c = column_at(a->x);
        for (int r = r0; r <= r1; r++) {
            if (!SOLID(cell(c, r))) continue;
            a->x = (c + 1) * TILE;
            return 1;
        }
    }
    return 0;
}

static void land_on_tiles(actor_t *a, double previous_y, int c0, int c1) {
    int r = row_at(a->y);
    int top = tile_top(r);
    for (int c = c0; c <= c1; c++) {
        char t = cell(c, r);
        if (!(SOLID(t) || (t == '-' && previous_y >= top - 0.01))) continue;
        a->y = top; a->vy = 0.0; a->on_ground = 1;
        break;
    }
}
static void land_on_lift(actor_t *a, double previous_y) {
    for (int i = 0; i < G.lift_n; i++) {
        lift_t *l = &G.lifts[i];
        double lift_top = l->y + l->h;
        int over = a->x + a->w > l->x + 4 && a->x < l->x + l->w - 4;
        if (!(over && a->y <= lift_top && previous_y >= lift_top - 14)) continue;
        a->y = lift_top; a->vy = 0.0; a->on_ground = 1; a->riding = i;
        break;
    }
}
static int slip_past_corner(actor_t *a, int c) {
    double left_over = a->x + a->w - c * TILE;
    double right_over = (c + 1) * TILE - a->x;
    if (left_over <= 18 && box_free(a->x - left_over, a->y, a->w, a->h)) { a->x -= left_over; return 1; }
    if (right_over <= 18 && box_free(a->x + right_over, a->y, a->w, a->h)) { a->x += right_over; return 1; }
    return 0;
}
/* head_hits: fills cols with the columns hit in row *row; returns the count */
static int head_hits(actor_t *a, double previous_y, int c0, int c1, int corner_fix, int *cols, int *row) {
    int r = row_at(a->y + a->h);
    int n = 0;
    for (int c = c0; c <= c1; c++) { char t = cell(c, r); if (SOLID(t) || t == 'I') cols[n++] = c; }
    if (!n) return 0;
    int m = 0;
    for (int i = 0; i < n; i++) if (cell(cols[i], r) != 'I' || previous_y + a->h <= tile_bottom(r) + 0.01) cols[m++] = cols[i];
    n = m;
    if (!n) return 0;
    if (corner_fix && n == 1 && slip_past_corner(a, cols[0])) return 0;
    a->y = tile_bottom(r) - a->h;
    a->vy = 0.0;
    *row = r;
    return n;
}
/* move_y: returns how many head hits (columns in cols, the row in *row) */
static int move_y(actor_t *a, int use_lifts, int corner_fix, int *cols, int *row) {
    double previous_y = a->y;
    a->y += a->vy;
    a->on_ground = 0;
    a->riding = -1;
    int c0 = column_at(a->x + 0.01), c1 = column_at(a->x + a->w - 0.01);
    if (a->vy > 0) return head_hits(a, previous_y, c0, c1, corner_fix, cols, row);
    land_on_tiles(a, previous_y, c0, c1);
    if (use_lifts && !a->on_ground) land_on_lift(a, previous_y);
    return 0;
}
static void move_y_simple(actor_t *a, int use_lifts) { int cols[16], row; move_y(a, use_lifts, 0, cols, &row); }

/* ── Player ────────────────────────────────────────────────────────── */
static void player_new(double x, double y) {
    player_t *p = &G.player;
    memset(p, 0, sizeof *p);
    actor_init(&p->a, x, y, 40, PLAYER_HEIGHT);
    p->a.facing = 1;
}
static int invulnerable(void) { return G.player.invulnerable > 0; }
static void ride_lift(player_t *p) {
    if (p->a.riding >= 0) { p->a.x += G.lifts[p->a.riding].dx; p->a.y += G.lifts[p->a.riding].dy; }
    p->a.previous_y = p->a.y;
}
static int apply_input(player_t *p, int direction, int run) {
    double max_speed = run ? RUN_MAX : WALK_MAX;
    int ground = p->a.on_ground;
    p->skid = 0;
    if (direction == 0) {
        double friction = ground ? 0.25 : 0.04;
        p->a.vx = fabs(p->a.vx) <= friction ? 0.0 : p->a.vx - friction * (p->a.vx > 0 ? 1 : -1);
    } else {
        if (p->a.vx * direction < 0) {
            p->a.vx += direction * (ground ? 0.5 : 0.3);
            p->skid = ground && fabs(p->a.vx) > 1.5;
        } else if (fabs(p->a.vx) <= max_speed) {
            p->a.vx += direction * (ground ? (run ? 0.28 : 0.2) : 0.18);
            if (fabs(p->a.vx) > max_speed) p->a.vx = max_speed * direction;
        } else if (ground) {
            p->a.vx -= direction * 0.12;
        }
        p->a.facing = direction;
    }
    return p->skid;
}
static int player_jump(player_t *p, int pressed) {
    p->buffer = pressed ? 7 : p->buffer - 1;
    p->coyote = p->a.on_ground ? 6 : p->coyote - 1;
    if (!(p->buffer > 0 && p->coyote > 0)) return 0;
    p->a.vy = fabs(p->a.vx) >= RUN_JUMP_SPEED ? JUMP_VELOCITY_RUN : JUMP_VELOCITY;
    p->buffer = 0; p->coyote = 0; p->jumping = 1; p->a.riding = -1;
    return 1;
}
static void apply_gravity(player_t *p, int jump_held) {
    double gravity = p->a.vy > 0 ? (p->jumping && jump_held ? GRAVITY_HOLD : GRAVITY_CUT) : GRAVITY_FALL;
    p->a.vy -= gravity;
    if (p->a.vy < FALL_MAX) p->a.vy = FALL_MAX;
}
static void player_animate(player_t *p) {
    if (fabs(p->a.vx) > 0.3 && p->a.on_ground) p->animation += fabs(p->a.vx) * 0.05;
    if (p->invulnerable > 0) p->invulnerable -= 1;
    if (p->throw_timer > 0) p->throw_timer -= 1;
}

/* ── Lift ──────────────────────────────────────────────────────────── */
#define JUMP_RISE (JUMP_VELOCITY_RUN * JUMP_VELOCITY_RUN / (2 * GRAVITY_HOLD))
static void lift_new(int c, int r, int axis_x) {
    lift_t *l = &G.lifts[G.lift_n++];
    l->x = (double)(c * TILE);
    l->y = (double)(tile_top(r) - LIFT_HEIGHT);
    l->w = LIFT_WIDTH; l->h = LIFT_HEIGHT; l->axis_x = axis_x;
    l->base_x = l->x; l->base_y = l->y;
    l->amplitude = 2 * TILE;
    l->phase = c * 0.7;
    l->dx = 0.0; l->dy = 0.0;
    if (axis_x) return;
    /* fit_under_ceiling */
    for (int col = c; col <= c + 1; col++)
        for (int row = r + 1; row < ROWS; row++) if (SOLID(cell(col, row))) return;
    int ceil_row = -1;
    for (int row = r - 1; row >= 0 && ceil_row < 0; row--)
        if (SOLID(cell(c, row)) || SOLID(cell(c + 1, row))) ceil_row = row;
    if (ceil_row < 0) return;
    double max_top = tile_bottom(ceil_row) - PLAYER_HEIGHT - JUMP_RISE;
    double top = l->y + l->h;
    if (top + 2 * TILE <= max_top) return;
    l->amplitude = TILE;
    l->base_y = max_top - TILE - l->h;
    l->y = l->base_y;
}
static void lift_update(lift_t *l, int frame) {
    double swing = sin(frame * 6.2832 / LIFT_PERIOD + l->phase);
    if (l->axis_x) {
        double nx = l->base_x + swing * l->amplitude;
        l->dx = nx - l->x; l->dy = 0.0; l->x = nx;
    } else {
        double ny = l->base_y + swing * l->amplitude;
        l->dy = ny - l->y; l->dx = 0.0; l->y = ny;
    }
}
static void lift_draw(lift_t *l, int camera_x) {
    int x = (int)l->x - camera_x;
    int s = level.theme->tiles;
    tile(FR_LIFT(s), x, (int)l->y - 48);
    tile(FR_LIFT(s), x + TILE, (int)l->y - 48);
}

/* ── Vent, Cone, Goal ──────────────────────────────────────────────── */
#define VENT_CYCLE 180
#define VENT_SPUTTER 100
#define VENT_JET 130
static void vent_new(int c, int r) {
    vent_t *v = &G.vents[G.vent_n++];
    v->c = c; v->r = r; v->x = c * TILE; v->top = tile_top(r);
    v->phase = (c * 37) % VENT_CYCLE;
    int tiles = 0;
    while (tiles < 3 && !SOLID(cell(c, r - tiles - 1))) tiles++;
    v->height = tiles * TILE;
}
static int cycle_step(const vent_t *v, int frame) { return imod(frame + v->phase, VENT_CYCLE); }
static int jetting(const vent_t *v, int frame) { return v->height > 0 && cycle_step(v, frame) >= VENT_JET; }
static int jet_starts(const vent_t *v, int frame) { return v->height > 0 && cycle_step(v, frame) == VENT_JET; }
static void vent_draw(const vent_t *v, int camera_x, int frame) {
    int k = cycle_step(v, frame);
    if (k < VENT_SPUTTER || v->height <= 0) return;
    int x = v->x - camera_x;
    if (x < -TILE || x > VIEW_WIDTH) return;
    if (k < VENT_JET) {
        if (even(k / 5)) rect(x + 24, v->top + (k % 10) * 2, 16, 8, STEAM, 180);
    } else {
        for (int i = 0; i < v->height / 16; i++) {
            int wobble = ((i + frame / 3) % 3 - 1) * 8;
            int w = 24 + (i * 3) % 16;
            rect(x + 32 - w / 2 + wobble, v->top + i * 16, w, 16, STEAM, 200 - i * 6);
        }
    }
}
static void cone_draw(const cone_t *c, int camera_x, int frame) {
    int on = c->lit && even(frame / 10);
    tile(on ? FR_CONE_LIT : FR_CONE_OFF, c->x - camera_x, c->y);
}
static void goal_new(int c, int r) {
    goal_t *g = &G.goal;
    g->c = c; g->r = r; g->x = c * TILE; g->y = tile_bottom(r); g->turn = 0; g->gone = 0;
    G.has_goal = 1;
}
static void goal_draw(int camera_x) {
    goal_t *g = &G.goal;
    int x = g->x - camera_x, s = level.theme->tiles;
    tile(FR_STANDPIPE(s), x, g->y);
    tile(FR_STANDPIPE(s), x, g->y + TILE);
    if (g->gone) return;
    tile(FI(FR_VALVE, (g->turn / 5) % 3), x, g->y + 2 * TILE);
    label(x + 32, g->y + 3 * TILE + 28, "MAIN", 2, WHITE, 1);
}

/* ── Enemies ───────────────────────────────────────────────────────── */
static enemy_t *enemy_add(int type, double x, double y) {
    if (G.enemy_n >= MAX_ENEMIES) return 0;
    enemy_t *e = &G.enemies[G.enemy_n++];
    memset(e, 0, sizeof *e);
    e->type = type;
    if (type == BLOB) actor_init(&e->a, x, y, 48, 40); else actor_init(&e->a, x, y, 52, 44);
    return e;
}
static double enemy_speed(const enemy_t *e) { return e->type == BLOB ? 1.0 : 1.2; }
static int enemy_spiky(const enemy_t *e) { return e->type == CRAB && e->spiky; }
static void enemy_knock(enemy_t *e, int direction) { e->a.state = ST_DEAD; e->a.vy = 12.0; e->a.vx = direction * 2.0; }
static void enemy_stomp(enemy_t *e, int direction) {
    if (e->type == BLOB) { e->a.state = ST_FLAT; e->flat_t = 1; }
    else enemy_knock(e, direction);
}
/* the walking speed this step (Crab#pace updates its spin state) */
static double enemy_pace(enemy_t *e) {
    if (e->type == BLOB) return 1.0;
    int k = (e->a.timer + e->cycle) % 220;
    e->spiky = k >= 150;
    e->warning = k >= 120 && k < 150;
    return e->spiky ? 2.6 : 1.2;
}
/* Enemy#update: true when walking near the view */
static int enemy_update(enemy_t *e, double camera_x) {
    actor_t *a = &e->a;
    if (!a->active) {
        if (a->x > camera_x + VIEW_WIDTH + 48) return 0;
        a->active = 1;
        a->vx = -enemy_speed(e);
    }
    a->timer += 1;
    if (a->state == ST_DEAD) {
        a->vy -= 0.8; a->x += a->vx; a->y += a->vy;
        return 0;
    }
    if (e->type == BLOB && a->state == ST_FLAT) {
        e->flat_t += 1;
        if (e->flat_t > 30) a->state = ST_GONE;
    }
    if (a->state != ST_WALK) return 0;
    if (a->x < camera_x - 900 || a->x > camera_x + VIEW_WIDTH + 600) return 0;
    a->vx = (a->vx < 0 ? -1 : 1) * enemy_pace(e);
    fall(a);
    if (move_x(a)) a->vx = -a->vx;
    move_y_simple(a, 0);
    if (a->on_ground) {
        double front_x = a->vx > 0 ? a->x + a->w + 2 : a->x - 2;
        char below = cell(column_at(front_x), row_at(a->y - 4));
        if (!(SOLID(below) || below == '-')) a->vx = -a->vx;
    }
    if (a->y < -100) a->state = ST_DEAD;
    for (int i = 0; i < G.enemy_n; i++) {
        actor_t *o = &G.enemies[i].a;
        if (o == a || !o->active || o->state != ST_WALK) continue;
        if (OVERLAP(a, o) && ((o->x - a->x) * a->vx) > 0) a->vx = -a->vx;
    }
    return 1;
}
static void enemy_draw(const enemy_t *e, int x) {
    const actor_t *a = &e->a;
    if (e->type == BLOB) {
        frame_t src = a->state == ST_FLAT ? FR_BLOB_FLAT : FI(FR_BLOB, (a->timer / 10) % 2);
        sprite(src, x - 8, (int)a->y, TILE, 48, a->vx > 0, a->state == ST_DEAD, 255);
    } else {
        frame_t src = e->spiky ? FI(FR_CRAB_SPIN, (a->timer / 4) % 2) : FI(FR_CRAB, (a->timer / 12) % 2);
        int alpha = e->warning && even(a->timer / 3) ? 110 : 255;
        sprite(src, x - 6, (int)a->y, TILE, 48, 0, a->state == ST_DEAD, alpha);
    }
}

/* ── items ─────────────────────────────────────────────────────────── */
static void item_add(int type, int x, int top) {
    if (G.item_n >= MAX_ITEMS) return;
    item_t *it = &G.items[G.item_n++];
    memset(it, 0, sizeof *it);
    it->type = type;
    if (type == POPNUT) { actor_init(&it->a, x, top, 64, 64); it->a.vy = 16.0; }
    else {
        actor_init(&it->a, x + 4, top - 64, 56, 56);
        it->rise = 64;
        if (type == LUNCH) it->a.vx = 2.5;
    }
}
/* update: true when the player can pick it up this step */
static int item_update(item_t *it) {
    actor_t *a = &it->a;
    a->timer += 1;
    if (it->type == POPNUT) {
        a->vy -= 1.2; a->y += a->vy;
        if (a->timer > 26) a->state = ST_GONE;
        return 0;
    }
    if (it->rise > 0) { it->rise -= 2; a->y += 2; return 0; }
    if (it->type == LUNCH) {
        a->vy -= GRAVITY_FALL;
        if (move_x(a)) a->vx = -a->vx;
        move_y_simple(a, 0);
        if (a->y < -100) a->state = ST_GONE;
    }
    return 1;
}
static void item_draw(const item_t *it, int camera_x, int frame) {
    const actor_t *a = &it->a;
    if (it->type == POPNUT) tile(FI(FR_NUT, (a->timer / 3) % 4), (int)a->x - camera_x, (int)a->y);
    else if (it->type == WRENCH_ITEM) {
        int bob = it->rise > 0 ? 0 : ((frame / 12) % 2) * 4;
        tile(FR_WRENCH_ITEM, (int)a->x - camera_x - 4, (int)a->y + bob);
    } else tile(FR_LUNCHBOX, (int)a->x - camera_x - 4, (int)a->y);
}

/* ── the wrench boomerang ──────────────────────────────────────────── */
static void wrench_new(void) {
    player_t *p = &G.player;
    wrench_t *w = &G.wrench;
    memset(w, 0, sizeof *w);
    int facing = p->a.facing;
    actor_init(&w->a, p->a.x + (facing > 0 ? p->a.w : -40), p->a.y + 36, 40, 20);
    w->a.vx = facing * 16.0 + p->a.vx * 0.5;
    w->a.facing = facing;
    G.has_wrench = 1;
}
static int wrench_heading(void) { return G.wrench.a.vx > 0 ? 1 : -1; }
static void wrench_bounce_off(void) {
    wrench_t *w = &G.wrench;
    w->a.vx = w->a.vx > 0 ? -7.0 : 7.0;
    w->a.vy = 7.0; w->back = 1; w->bounce = 14; w->a.timer = 0;
}
static int wrench_step(void) {
    wrench_t *w = &G.wrench;
    actor_t *a = &w->a;
    player_t *p = &G.player;
    a->timer += 1;
    if (w->bounce > 0) {
        w->bounce -= 1;
        a->vy -= 0.7; a->x += a->vx; a->y += a->vy;
        return 0;
    } else if (!w->back) {
        a->vx -= a->facing * 0.5;
        if (a->vx * a->facing <= 0) w->back = 1;
    } else {
        double dx = (p->a.x + p->a.w / 2) - (a->x + a->w / 2);
        double dy = (p->a.y + 40) - (a->y + a->h / 2);
        double distance = sqrt(dx * dx + dy * dy);
        if (distance < 1) distance = 1;
        double speed = dmin(fabs(a->vx) + fabs(a->vy) + 0.6, 13.0);
        a->vx = dx / distance * speed;
        a->vy = dy / distance * speed;
        if (distance < 40) { a->state = ST_GONE; return 0; }
    }
    a->x += a->vx; a->y += a->vy;
    return 1;
}
static void wrench_draw(int camera_x) {
    actor_t *a = &G.wrench.a;
    sprite(FI(FR_WRENCH_SPIN, (a->timer / 2) % 7), (int)a->x - camera_x - 4, (int)a->y - 14, 48, 48, a->facing < 0, 0, 255);
}

/* the wrench on the player's back falls off (hurt while powered) */
static void drop_wrench(void) {
    player_t *p = &G.player;
    if (G.dropped_n >= MAX_DROPPED) return;
    dropped_wrench_t *d = &G.dropped[G.dropped_n++];
    int facing = p->a.facing;
    d->x = p->a.x - 12 + (facing > 0 ? -6 : 22);   /* where draw_player draws it */
    d->y = p->a.y + 22;
    d->vx = -facing * 2.5; d->vy = 7.0;
    d->timer = 0; d->facing = -facing;
}
static void update_dropped_wrenches(void) {
    int n = 0;
    for (int i = 0; i < G.dropped_n; i++) {
        dropped_wrench_t *d = &G.dropped[i];
        d->x += d->vx; d->y += d->vy; d->vy -= 0.5; d->timer += 1;
        if (d->y > -80) G.dropped[n++] = *d;          /* gone once it's below the screen */
    }
    G.dropped_n = n;
}
static void draw_dropped_wrenches(int camera_x) {
    for (int i = 0; i < G.dropped_n; i++) {
        dropped_wrench_t *d = &G.dropped[i];
        sprite(FI(FR_WRENCH_SPIN, (d->timer / 2) % 7), (int)d->x - camera_x - 4, (int)d->y - 4, 48, 48, d->facing < 0, 0, 255);
    }
}

/* ── effects ───────────────────────────────────────────────────────── */
static void particle(double x, double y, double vx, double vy, int life, const unsigned char *color) {
    if (G.particle_n >= MAX_PARTICLES) return;
    particle_t *p = &G.particles[G.particle_n++];
    p->x = x; p->y = y; p->vx = vx; p->vy = vy; p->life = life; p->color = color;
}
static void popup(double x, double y, const char *text) {
    if (G.popup_n >= MAX_POPUPS) return;
    popup_t *p = &G.popups[G.popup_n++];
    p->x = x; p->y = y; p->timer = 0;
    size_t n = strlen(text); if (n > sizeof p->text - 1) n = sizeof p->text - 1;
    memcpy(p->text, text, n); p->text[n] = 0;
}
static void puff(double x, double y) {
    for (int i = 0; i < 6; i++) {
        double angle = i * 1.047;
        particle(x, y, cos(angle) * 3, sin(angle) * 3 + 1, 16, STEAM);
    }
}
static void dust(double x, double y) { particle(x, y + 4, -G.player.a.facing * 1.5, 1.0, 12, LIGHT_GRAY); }
static void sparkle(double x, double y) {
    for (int i = 0; i < 4; i++) {
        double angle = i * 1.571 + 0.785;
        particle(x, y, cos(angle) * 4, sin(angle) * 4, 10, PALE_YELLOW);
    }
}
static void update_effects(void) {
    update_dropped_wrenches();
    int n = 0;
    for (int i = 0; i < G.particle_n; i++) {
        particle_t *p = &G.particles[i];
        p->x += p->vx; p->y += p->vy; p->vy -= 0.15; p->life -= 1;
    }
    for (int i = 0; i < G.particle_n; i++) if (G.particles[i].life > 0) G.particles[n++] = G.particles[i];
    G.particle_n = n;
    for (int i = 0; i < G.popup_n; i++) { G.popups[i].y += 1.5; G.popups[i].timer += 1; }
    n = 0;
    for (int i = 0; i < G.popup_n; i++) if (G.popups[i].timer <= 45) G.popups[n++] = G.popups[i];
    G.popup_n = n;
    n = 0;
    for (int i = 0; i < G.bump_n; i++) { G.bumps[i].left -= 1; if (G.bumps[i].left > 0) G.bumps[n++] = G.bumps[i]; }
    G.bump_n = n;
}
