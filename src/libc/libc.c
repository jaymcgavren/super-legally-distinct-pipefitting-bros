/* The few libc pieces the cart needs. The cart is built freestanding
 * (clang --target=wasm32 + wasm-ld, no sysroot), so it brings its own:
 * memory and string helpers, a bump allocator, and sin/cos.
 *
 * sin and cos are the FreeBSD msun / fdlibm algorithms that musl (and so
 * emscripten, which built the old mruby runtime) uses, so the game's
 * trigonometry rounds the same way the Ruby version's did. */
#include <stddef.h>
#include <stdint.h>
#include "string.h"
#include "stdlib.h"
#include "math.h"

void *memset(void *d, int c, size_t n) {
    unsigned char *p = d;
    while (n--) *p++ = (unsigned char)c;
    return d;
}

void *memcpy(void *d, const void *s, size_t n) {
    unsigned char *p = d;
    const unsigned char *q = s;
    while (n--) *p++ = *q++;
    return d;
}

void *memmove(void *d, const void *s, size_t n) {
    unsigned char *p = d;
    const unsigned char *q = s;
    if (p < q) {
        while (n--) *p++ = *q++;
    } else {
        p += n; q += n;
        while (n--) *--p = *--q;
    }
    return d;
}

int memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *p = a, *q = b;
    for (; n; n--, p++, q++) if (*p != *q) return *p - *q;
    return 0;
}

size_t strlen(const char *s) {
    const char *p = s;
    while (*p) p++;
    return (size_t)(p - s);
}

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

int abs(int x) { return x < 0 ? -x : x; }

/* ── bump allocator ───────────────────────────────────────────────────
 * Everything the cart allocates (decoded sprites, sound samples) lives for
 * the whole run, so memory is handed out once and never returned; free()
 * only takes back the most recent block (scratch buffers). */
extern unsigned char __heap_base;
static uintptr_t heap_top;
static uintptr_t last_block;

void *malloc(size_t n) {
    if (!heap_top) heap_top = (uintptr_t)&__heap_base;
    uintptr_t p = (heap_top + 15) & ~(uintptr_t)15;
    uintptr_t end = p + n;
    uintptr_t have = __builtin_wasm_memory_size(0) * 65536u;
    if (end > have) {
        size_t pages = (end - have + 65535u) / 65536u;
        if (__builtin_wasm_memory_grow(0, pages) == (size_t)-1) return 0;
    }
    heap_top = end;
    last_block = p;
    return (void *)p;
}

void *aligned_alloc(size_t align, size_t n) {
    if (align <= 16) return malloc(n);
    void *p = malloc(n + align);
    if (!p) return 0;
    return (void *)(((uintptr_t)p + align - 1) & ~(uintptr_t)(align - 1));
}

void free(void *ptr) {
    if (ptr && (uintptr_t)ptr == last_block) {
        heap_top = last_block;
        last_block = 0;
    }
}

/* ── math ───────────────────────────────────────────────────────────── */

double sqrt(double x) { return __builtin_sqrt(x); }
double floor(double x) { return __builtin_floor(x); }
double ceil(double x) { return __builtin_ceil(x); }
double fabs(double x) { return __builtin_fabs(x); }

/* fmod for the game's whole-number divisors (screen widths and the like):
 * exact, as C's fmod is, while |x| < 2^52. */
double fmod(double x, double y) {
    double n = __builtin_trunc(x / y);
    double r = x - n * y;
    if (x >= 0) {
        if (r < 0) r += y;
        else if (r >= y) r -= y;
    } else {
        if (r > 0) r -= y;
        else if (r <= -y) r += y;
    }
    return r;
}

static uint64_t bits(double x) { union { double f; uint64_t i; } u = { x }; return u.i; }

static const double
S1 = -1.66666666666666324348e-01,
S2 =  8.33333333332248946124e-03,
S3 = -1.98412698298579493134e-04,
S4 =  2.75573137070700676789e-06,
S5 = -2.50507602534068634195e-08,
S6 =  1.58969099521155010221e-10,
C1 =  4.16666666666666019037e-02,
C2 = -1.38888888888741095749e-03,
C3 =  2.48015872894767294178e-05,
C4 = -2.75573143513906633035e-07,
C5 =  2.08757232129817482790e-09,
C6 = -1.13596475577881948265e-11;

static double k_sin(double x, double y, int iy) {
    double z = x * x, w = z * z;
    double r = S2 + z * (S3 + z * S4) + z * w * (S5 + z * S6);
    double v = z * x;
    if (iy == 0) return x + v * (S1 + z * r);
    return x - ((z * (0.5 * y - v * r) - y) - v * S1);
}

static double k_cos(double x, double y) {
    double z = x * x, w = z * z;
    double r = z * (C1 + z * (C2 + z * C3)) + w * w * (C4 + z * (C5 + z * C6));
    double hz = 0.5 * z;
    w = 1.0 - hz;
    return w + (((1.0 - w) - hz) + (z * r - x * y));
}

static const double
toint   = 6755399441055744.0,              /* 1.5 / DBL_EPSILON */
pio4    = 0x1.921fb6p-1,
invpio2 = 6.36619772367581382433e-01,
pio2_1  = 1.57079632673412561417e+00,
pio2_1t = 6.07710050650619224932e-11,
pio2_2  = 6.07710050630396597660e-11,
pio2_2t = 2.02226624879595063154e-21,
pio2_3  = 2.02226624871116645580e-21,
pio2_3t = 8.47842766036889956997e-32;

/* x reduced by a multiple of pi/2: y[0] + y[1], and the multiple. Only the
 * small and medium cases (|x| < 2^20 pi/2, far beyond anything the game
 * passes); larger x falls back to the medium case, less precisely. */
static int rem_pio2(double x, double *y) {
    uint64_t u = bits(x);
    int sign = (int)(u >> 63);
    uint32_t ix = (uint32_t)(u >> 32) & 0x7fffffff;
    double z, w, t, r, fn;
    int n, ex, ey;
    if (ix <= 0x400f6a7a) {
        if ((ix & 0xfffff) == 0x921fb) goto medium;
        if (ix <= 0x4002d97c) {
            if (!sign) { z = x - pio2_1; y[0] = z - pio2_1t; y[1] = (z - y[0]) - pio2_1t; return 1; }
            z = x + pio2_1; y[0] = z + pio2_1t; y[1] = (z - y[0]) + pio2_1t; return -1;
        }
        if (!sign) { z = x - 2 * pio2_1; y[0] = z - 2 * pio2_1t; y[1] = (z - y[0]) - 2 * pio2_1t; return 2; }
        z = x + 2 * pio2_1; y[0] = z + 2 * pio2_1t; y[1] = (z - y[0]) + 2 * pio2_1t; return -2;
    }
    if (ix <= 0x401c463b) {
        if (ix <= 0x4015fdbc) {
            if (ix == 0x4012d97c) goto medium;
            if (!sign) { z = x - 3 * pio2_1; y[0] = z - 3 * pio2_1t; y[1] = (z - y[0]) - 3 * pio2_1t; return 3; }
            z = x + 3 * pio2_1; y[0] = z + 3 * pio2_1t; y[1] = (z - y[0]) + 3 * pio2_1t; return -3;
        }
        if (ix == 0x401921fb) goto medium;
        if (!sign) { z = x - 4 * pio2_1; y[0] = z - 4 * pio2_1t; y[1] = (z - y[0]) - 4 * pio2_1t; return 4; }
        z = x + 4 * pio2_1; y[0] = z + 4 * pio2_1t; y[1] = (z - y[0]) + 4 * pio2_1t; return -4;
    }
medium:
    fn = x * invpio2 + toint - toint;
    n = (int)fn;
    r = x - fn * pio2_1;
    w = fn * pio2_1t;
    if (r - w < -pio4) { n--; fn--; r = x - fn * pio2_1; w = fn * pio2_1t; }
    else if (r - w > pio4) { n++; fn++; r = x - fn * pio2_1; w = fn * pio2_1t; }
    y[0] = r - w;
    ey = (int)(bits(y[0]) >> 52 & 0x7ff);
    ex = (int)(ix >> 20);
    if (ex - ey > 16) {
        t = r; w = fn * pio2_2; r = t - w;
        w = fn * pio2_2t - ((t - r) - w);
        y[0] = r - w;
        ey = (int)(bits(y[0]) >> 52 & 0x7ff);
        if (ex - ey > 49) {
            t = r; w = fn * pio2_3; r = t - w;
            w = fn * pio2_3t - ((t - r) - w);
            y[0] = r - w;
        }
    }
    y[1] = (r - y[0]) - w;
    return n;
}

double sin(double x) {
    double y[2];
    uint32_t ix = (uint32_t)(bits(x) >> 32) & 0x7fffffff;
    if (ix <= 0x3fe921fb) {
        if (ix < 0x3e500000) return x;
        return k_sin(x, 0.0, 0);
    }
    if (ix >= 0x7ff00000) return x - x;
    switch (rem_pio2(x, y) & 3) {
    case 0: return k_sin(y[0], y[1], 1);
    case 1: return k_cos(y[0], y[1]);
    case 2: return -k_sin(y[0], y[1], 1);
    default: return -k_cos(y[0], y[1]);
    }
}

double cos(double x) {
    double y[2];
    uint32_t ix = (uint32_t)(bits(x) >> 32) & 0x7fffffff;
    if (ix <= 0x3fe921fb) {
        if (ix < 0x3e46a09e) return 1.0;
        return k_cos(x, 0.0);
    }
    if (ix >= 0x7ff00000) return x - x;
    switch (rem_pio2(x, y) & 3) {
    case 0: return k_cos(y[0], y[1]);
    case 1: return -k_sin(y[0], y[1], 1);
    case 2: return -k_cos(y[0], y[1]);
    default: return k_sin(y[0], y[1], 1);
    }
}
