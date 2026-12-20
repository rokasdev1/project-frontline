#ifndef FRONTLINE_TYPES_H
#define FRONTLINE_TYPES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <math.h>

#define FL_PI 3.14159265358979323846f
#define FL_TAU 6.28318530717958647692f
#define FL_HALF_PI 1.57079632679489661923f

#define MAP_W 128
#define MAP_H 128
#define MAP_CELLS (MAP_W * MAP_H)

/* 1 tile = 3.5 meters -> 128x128 = 448m x 448m huge 6-zone battlefield! */
#define TILE_METERS 3.5f

#define MAX_FB_W 960
#define MAX_FB_H 540

#define MAX_NPCS 512
#define MAX_OBJECTIVES 3
#define MAX_PARTICLES 512
#define MAX_TRACERS 128
#define MAX_PROPS 512

#define FIXED_DT (1.0f / 60.0f)
#define AUDIO_SAMPLE_RATE 22050

/* Packed 0xFFRRGGBB pixel (matches Win32 BI_RGB and macOS 32Little NoneSkipFirst) */
static inline uint32_t fl_rgb(uint8_t r, uint8_t g, uint8_t b) {
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t fl_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

/* Fast integer color scale (shade 0..256) */
static inline uint32_t fl_shade(uint32_t c, uint32_t shade) {
    uint32_t rb = (((c & 0x00FF00FFu) * shade) >> 8) & 0x00FF00FFu;
    uint32_t g  = (((c & 0x0000FF00u) * shade) >> 8) & 0x0000FF00u;
    return 0xFF000000u | rb | g;
}

/* Fast integer lerp between c0 and c1 by t (0..256) */
static inline uint32_t fl_lerp_rgb(uint32_t c0, uint32_t c1, uint32_t t) {
    uint32_t inv = 256u - t;
    uint32_t rb = ((((c0 & 0x00FF00FFu) * inv) + ((c1 & 0x00FF00FFu) * t)) >> 8) & 0x00FF00FFu;
    uint32_t g  = ((((c0 & 0x0000FF00u) * inv) + ((c1 & 0x0000FF00u) * t)) >> 8) & 0x0000FF00u;
    return 0xFF000000u | rb | g;
}

static inline float fl_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline int fl_clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float fl_lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

static inline float fl_wrap_angle(float a) {
    while (a > FL_PI)  a -= FL_TAU;
    while (a < -FL_PI) a += FL_TAU;
    return a;
}

/* Deterministic fast PRNG (xorshift32) */
typedef struct {
    uint32_t state;
} Rng;

static inline void rng_seed(Rng *r, uint32_t seed) {
    r->state = seed ? seed : 0x19390901u;
}

static inline uint32_t rng_u32(Rng *r) {
    uint32_t x = r->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->state = x;
    return x;
}

static inline float rng_f01(Rng *r) {
    return (float)(rng_u32(r) & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

static inline float rng_range(Rng *r, float lo, float hi) {
    return lo + (hi - lo) * rng_f01(r);
}

static inline int rng_int(Rng *r, int lo, int hi) {
    if (hi <= lo) return lo;
    return lo + (int)(rng_u32(r) % (uint32_t)(hi - lo + 1));
}

typedef enum {
    SIDE_ATTACKER = 0,
    SIDE_DEFENDER = 1
} Side;

typedef enum {
    WEATHER_CLEAR = 0,
    WEATHER_OVERCAST = 1,
    WEATHER_SMOKE = 2
} WeatherType;

typedef enum {
    TIME_DAWN = 0,
    TIME_MORNING = 1,
    TIME_AFTERNOON = 2,
    TIME_DUSK = 3
} TimeOfDay;

typedef struct {
    float x, y;
} Vec2;

#endif /* FRONTLINE_TYPES_H */
