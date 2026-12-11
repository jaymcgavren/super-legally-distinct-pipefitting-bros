/* The 2D renderer: everything the game draws is a coloured or sprite-textured
 * quad, queued per output (the screen, or the ending's render target) in the
 * order the Ruby original queued them (solids, then sprites, then labels),
 * and drawn with one shader and one texture: the sprite atlas, whose white
 * texel stands in for a plain colour. Labels are the runtime's 5x7 bitfont,
 * one quad per run of lit pixels, exactly as wasmcart-mruby rasterizes them.
 */

#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_NEAREST 0x2600
#define GL_UNSIGNED_BYTE 0x1401
#define GL_RGBA 0x1908
#define GL_FRAMEBUFFER 0x8D40
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_TEXTURE0 0x84C0
#define GL_BLEND 0x0BE2
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_STATIC_DRAW 0x88E4
#define GL_FLOAT 0x1406
#define GL_TRIANGLES 0x0004
#define GL_UNSIGNED_SHORT 0x1403
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_TEXTURE_2D 0x0DE1

typedef struct { float x, y, u, v, r, g, b, a; } vertex_t;

/* one queue of quads */
typedef struct { vertex_t *v; int n, cap; } quads_t;
/* an output: the screen, or a render target */
typedef struct { quads_t solids, sprites, labels; int has_bg; unsigned char bg[3]; int any; } output_t;

static output_t out_screen, out_world;
static output_t *out = &out_screen;      /* where drawing goes now */
static unsigned char screen_bg[3];       /* outputs.background_color: kept between frames */
static unsigned char clear_bg[3];        /* last frame's, which the runtime clears with */

static GLuint gl_program, gl_vao, gl_vbo, gl_ibo, gl_atlas, world_tex, world_fbo;
static float ndc_x = 2.0f / 1280.0f, ndc_y = 2.0f / 720.0f;
#define MAX_QUADS 8192
static uint16_t quad_indices[MAX_QUADS * 6];

static const char *VERTEX_SHADER =
    "#version 300 es\n"
    "in vec2 a_pos;\nin vec2 a_uv;\nin vec4 a_color;\n"
    "out vec2 v_uv;\nout vec4 v_color;\n"
    "void main() { gl_Position = vec4(a_pos, 0.0, 1.0); v_uv = a_uv; v_color = a_color; }\n";
static const char *FRAGMENT_SHADER =
    "#version 300 es\nprecision mediump float;\n"
    "in vec2 v_uv;\nin vec4 v_color;\nout vec4 frag_color;\nuniform sampler2D u_tex;\n"
    "void main() { frag_color = v_color * texture(u_tex, v_uv); }\n";

static vertex_t *quad_push(quads_t *q) {
    if (q->n + 4 > q->cap) {
        int cap = q->cap ? q->cap * 2 : 1024;
        vertex_t *v = malloc((size_t)cap * sizeof(vertex_t));
        if (q->n) memcpy(v, q->v, (size_t)q->n * sizeof(vertex_t));
        q->v = v;   /* the bump allocator never reuses the old block: fine, it grows a few times at most */
        q->cap = cap;
    }
    vertex_t *v = &q->v[q->n];
    q->n += 4;
    out->any = 1;
    return v;
}

/* positions: dest rect (x, y bottom-left, w, h) into the current output's NDC */
static void quad_pos(vertex_t *v, int x, int y, int w, int h, float sx, float sy) {
    float x0 = (float)x * sx - 1.0f, y0 = (float)y * sy - 1.0f;
    float x1 = (float)(x + w) * sx - 1.0f, y1 = (float)(y + h) * sy - 1.0f;
    v[0].x = x0; v[0].y = y0; v[1].x = x1; v[1].y = y0;
    v[2].x = x1; v[2].y = y1; v[3].x = x0; v[3].y = y1;
}

static void quad_color(vertex_t *v, float r, float g, float b, float a) {
    for (int i = 0; i < 4; i++) { v[i].r = r; v[i].g = g; v[i].b = b; v[i].a = a; }
}

/* The ending's target is 1280x720 like the screen, so one NDC scale serves both. */
static void put_solid(quads_t *q, int x, int y, int w, int h, int r, int g, int b, int a) {
    if (w <= 0 || h <= 0) return;
    vertex_t *v = quad_push(q);
    quad_pos(v, x, y, w, h, ndc_x, ndc_y);
    float u = (ATLAS_WHITE_X + 0.5f) / ATLAS_W, t = (ATLAS_WHITE_Y + 0.5f) / ATLAS_H;
    for (int i = 0; i < 4; i++) { v[i].u = u; v[i].v = t; }
    quad_color(v, (float)(r & 255) / 255.0f, (float)(g & 255) / 255.0f, (float)(b & 255) / 255.0f, (float)a / 255.0f);
}

/* outputs.solids << [x, y, w, h, r, g, b] */
static void solid(int x, int y, int w, int h, int r, int g, int b) { put_solid(&out->solids, x, y, w, h, r, g, b, 255); }

/* A sprite from the atlas: sheet `sheet`, source rect (sx, sy, sw, sh) in
 * that sheet's pixels, tinted. */
static void sprite_tint(int sheet, int dx, int dy, int dw, int dh, int sx, int sy, int sw, int sh,
                        int flip_h, int flip_v, int r, int g, int b, int a) {
    vertex_t *v = quad_push(&out->sprites);
    quad_pos(v, dx, dy, dw, dh, ndc_x, ndc_y);
    int ay = SHEET_Y[sheet];
    float u0 = (float)sx / (float)ATLAS_W, u1 = (float)(sx + sw) / (float)ATLAS_W;
    float v0 = (float)(ay + sy) / (float)ATLAS_H, v1 = (float)(ay + sy + sh) / (float)ATLAS_H;
    if (flip_h) { float t = u0; u0 = u1; u1 = t; }
    if (flip_v) { float t = v0; v0 = v1; v1 = t; }
    v[0].u = u0; v[0].v = v1; v[1].u = u1; v[1].v = v1;
    v[2].u = u1; v[2].v = v0; v[3].u = u0; v[3].v = v0;
    quad_color(v, (float)(r & 255) / 255.0f, (float)(g & 255) / 255.0f, (float)(b & 255) / 255.0f, (float)a / 255.0f);
}

/* a frame from FRAMES (see game.h), untinted */
typedef struct { unsigned char sheet, x, y, w, h; } frame_t;
static void sprite(frame_t f, int dx, int dy, int dw, int dh, int flip_h, int flip_v, int alpha) {
    sprite_tint(f.sheet, dx, dy, dw, dh, f.x, f.y, f.w, f.h, flip_h, flip_v, 255, 255, 255, alpha);
}
/* Screen#tile */
static void tile(frame_t f, int x, int y) { sprite(f, x, y, 64, 64, 0, 0, 255); }

/* Screen#rect: a tinted 1x1 white sprite (sprites/px.png) */
static void rect(int x, int y, int w, int h, const unsigned char *c, int alpha) {
    vertex_t *v = quad_push(&out->sprites);
    quad_pos(v, x, y, w, h, ndc_x, ndc_y);
    float u = (ATLAS_WHITE_X + 0.5f) / ATLAS_W, t = (ATLAS_WHITE_Y + 0.5f) / ATLAS_H;
    for (int i = 0; i < 4; i++) { v[i].u = u; v[i].v = t; }
    quad_color(v, (float)c[0] / 255.0f, (float)c[1] / 255.0f, (float)c[2] / 255.0f, (float)alpha / 255.0f);
}

/* ── the runtime's bitfont ─────────────────────────────────────────── */
static const uint8_t FONT[68][7] = {
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},{0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},{0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},{0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0E},{0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},{0x07,0x02,0x02,0x02,0x02,0x12,0x0C},
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11},{0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11},{0x11,0x19,0x15,0x13,0x11,0x11,0x11},
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},{0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},{0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},{0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},{0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11},{0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04},{0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
    /* 26: digits */
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F},{0x0E,0x11,0x01,0x06,0x01,0x11,0x0E},
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},{0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},{0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
    /* 36: space - . ! : > */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x00,0x1F,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C},{0x04,0x04,0x04,0x04,0x04,0x00,0x04},
    {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00},{0x00,0x04,0x02,0x1F,0x02,0x04,0x00},
    /* 42: lowercase a-z */
    {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F},{0x10,0x10,0x1E,0x11,0x11,0x11,0x1E},
    {0x00,0x00,0x0F,0x10,0x10,0x10,0x0F},{0x01,0x01,0x0F,0x11,0x11,0x11,0x0F},
    {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E},{0x06,0x09,0x08,0x1C,0x08,0x08,0x08},
    {0x00,0x0F,0x11,0x11,0x0F,0x01,0x0E},{0x10,0x10,0x1E,0x11,0x11,0x11,0x11},
    {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E},{0x02,0x00,0x06,0x02,0x02,0x12,0x0C},
    {0x10,0x10,0x12,0x14,0x18,0x14,0x12},{0x0C,0x04,0x04,0x04,0x04,0x04,0x0E},
    {0x00,0x00,0x1A,0x15,0x15,0x15,0x15},{0x00,0x00,0x1E,0x11,0x11,0x11,0x11},
    {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E},{0x00,0x00,0x1E,0x11,0x1E,0x10,0x10},
    {0x00,0x00,0x0F,0x11,0x0F,0x01,0x01},{0x00,0x00,0x16,0x19,0x10,0x10,0x10},
    {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E},{0x08,0x08,0x1C,0x08,0x08,0x09,0x06},
    {0x00,0x00,0x11,0x11,0x11,0x13,0x0D},{0x00,0x00,0x11,0x11,0x11,0x0A,0x04},
    {0x00,0x00,0x11,0x11,0x15,0x15,0x0A},{0x00,0x00,0x11,0x0A,0x04,0x0A,0x11},
    {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E},{0x00,0x00,0x1F,0x02,0x04,0x08,0x1F},
};

static int glyph_index(char ch) {
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return 42 + (ch - 'a');
    if (ch >= '0' && ch <= '9') return 26 + (ch - '0');
    switch (ch) {
        case ' ': return 36; case '-': return 37; case '.': return 38;
        case '!': return 39; case ':': return 40; case '>': return 41;
    }
    return 36;
}

/* outputs.labels << { x:, y:, text:, size_px:, alignment_enum:, r:, g:, b: }
 * (y is the top of the text; alignment 0 left, 1 centre, 2 right) */
static void label_at(int x, int y_top, const char *s, int scale, int align, const unsigned char *c) {
    if (scale < 1) scale = 1;
    int len = (int)strlen(s);
    int wpx = (6 * len - 1) * scale;
    if (align == 1) x -= wpx / 2;
    else if (align == 2) x -= wpx;
    int cx = x;
    for (; *s; s++) {
        const uint8_t *g = FONT[glyph_index(*s)];
        for (int row = 0; row < 7; row++) {
            int col = 0;
            while (col < 5) {
                if (!(g[row] & (0x10 >> col))) { col++; continue; }
                int start = col++;
                while (col < 5 && (g[row] & (0x10 >> col))) col++;
                put_solid(&out->labels, cx + start * scale, y_top - (row + 1) * scale,
                          (col - start) * scale, scale, c[0], c[1], c[2], 255);
            }
        }
        cx += 6 * scale;
    }
}

static const unsigned char C_BLACK[3] = {0, 0, 0};
/* Screen#label: centred, with an optional drop shadow */
static void label(int x, int y, const char *text, int size, const unsigned char *c, int shadow) {
    if (shadow) label_at(x + size, y - size, text, size, 1, C_BLACK);
    label_at(x, y, text, size, 1, c);
}

/* ── GL ────────────────────────────────────────────────────────────── */

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    const char *strings[1] = { src };
    glShaderSource(s, 1, strings, 0);
    glCompileShader(s);
    return s;
}

/* rgba: the decoded atlas, ATLAS_W x ATLAS_H */
static void gfx_init(const unsigned char *rgba) {
    GLuint vs = compile(GL_VERTEX_SHADER, VERTEX_SHADER), fs = compile(GL_FRAGMENT_SHADER, FRAGMENT_SHADER);
    gl_program = glCreateProgram();
    glAttachShader(gl_program, vs);
    glAttachShader(gl_program, fs);
    glBindAttribLocation(gl_program, 0, "a_pos");
    glBindAttribLocation(gl_program, 1, "a_uv");
    glBindAttribLocation(gl_program, 2, "a_color");
    glLinkProgram(gl_program);
    glUseProgram(gl_program);
    glUniform1i(glGetUniformLocation(gl_program, "u_tex"), 0);

    glGenVertexArrays(1, &gl_vao);
    glBindVertexArray(gl_vao);
    glGenBuffers(1, &gl_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, gl_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(vertex_t), (const void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(vertex_t), (const void *)8);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, 0, sizeof(vertex_t), (const void *)16);
    for (int i = 0; i < MAX_QUADS; i++) {
        uint16_t *q = &quad_indices[i * 6], b = (uint16_t)(i * 4);
        q[0] = b; q[1] = b + 1; q[2] = b + 2; q[3] = b; q[4] = b + 2; q[5] = b + 3;
    }
    glGenBuffers(1, &gl_ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gl_ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(quad_indices), quad_indices, GL_STATIC_DRAW);

    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1, &gl_atlas);
    glBindTexture(GL_TEXTURE_2D, gl_atlas);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, ATLAS_W, ATLAS_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(0, 0, 1280, 720);
}

static void draw_quads(quads_t *q) {
    for (int at = 0; at < q->n; at += MAX_QUADS * 4) {
        int n = q->n - at;
        if (n > MAX_QUADS * 4) n = MAX_QUADS * 4;
        glBufferData(GL_ARRAY_BUFFER, n * (int)sizeof(vertex_t), q->v + at, GL_DYNAMIC_DRAW);
        glDrawElements(GL_TRIANGLES, n / 4 * 6, GL_UNSIGNED_SHORT, (const void *)0);
    }
    q->n = 0;
}

static void draw_output(output_t *o) {
    draw_quads(&o->solids);
    draw_quads(&o->sprites);
    draw_quads(&o->labels);
    o->any = 0;
}

/* start of a frame: the runtime clears to the background colour the game
 * set on the previous frame */
static void gfx_begin(void) {
    glClearColor((float)clear_bg[0] / 255.0f, (float)clear_bg[1] / 255.0f, (float)clear_bg[2] / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

/* the ending's level, drawn into a render target: the target's background
 * colour fills it first, as the runtime does */
static void world_target_begin(void) {
    out = &out_world;
    out_world.has_bg = 0;
}
static void world_target_end(void) { out = &out_screen; }

/* sprite of the whole target at (x, y) */
static void world_target_sprite(int x, int y) {
    vertex_t *v = quad_push(&out_screen.sprites);
    quad_pos(v, x, y, 1280, 720, ndc_x, ndc_y);
    v[0].u = 0; v[0].v = 0; v[1].u = 1; v[1].v = 0;
    v[2].u = 1; v[2].v = 1; v[3].u = 0; v[3].v = 1;
    quad_color(v, 1, 1, 1, 1);
    v[0].a = -1;   /* marks the quad as the target's: drawn with its texture */
}

static void flush_screen_sprites(void) {
    quads_t *q = &out_screen.sprites;
    int start = 0;
    for (int i = 0; i < q->n; i += 4) {
        if (q->v[i].a >= 0) continue;
        q->v[i].a = 1;
        quads_t part = { q->v + start, i - start, 0 };
        draw_quads(&part);
        glBindTexture(GL_TEXTURE_2D, world_tex);
        quads_t one = { q->v + i, 4, 0 };
        draw_quads(&one);
        glBindTexture(GL_TEXTURE_2D, gl_atlas);
        start = i + 4;
    }
    quads_t rest = { q->v + start, q->n - start, 0 };
    draw_quads(&rest);
    q->n = 0;
}

/* end of the game's tick: what __wc_flush does */
static void gfx_flush(void) {
    if (out_world.any) {
        if (!world_tex) {
            glGenTextures(1, &world_tex);
            glBindTexture(GL_TEXTURE_2D, world_tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1280, 720, 0, GL_RGBA, GL_UNSIGNED_BYTE, (const void *)0);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glGenFramebuffers(1, &world_fbo);
            glBindFramebuffer(GL_FRAMEBUFFER, world_fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, world_tex, 0);
            glBindTexture(GL_TEXTURE_2D, gl_atlas);
        } else {
            glBindFramebuffer(GL_FRAMEBUFFER, world_fbo);
        }
        if (out_world.has_bg) {
            output_t *saved = out;
            out = &out_world;
            quads_t bgq = { 0, 0, 0 };
            vertex_t v[4];
            bgq.v = v; bgq.cap = 4;
            put_solid(&bgq, 0, 0, 1280, 720, out_world.bg[0], out_world.bg[1], out_world.bg[2], 255);
            draw_quads(&bgq);
            out = saved;
        }
        draw_output(&out_world);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    memcpy(clear_bg, screen_bg, 3);
    draw_quads(&out_screen.solids);
    flush_screen_sprites();
    draw_quads(&out_screen.labels);
    out_screen.any = 0;
}

/* outputs.background_color = c (the current output's) */
static void background(const unsigned char *c) {
    if (out == &out_world) { out_world.has_bg = 1; memcpy(out_world.bg, c, 3); }
    else memcpy(screen_bg, c, 3);
}
