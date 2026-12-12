// Copyright (c) Meta Platforms, Inc. and affiliates.

/*
 * ALMA -- the avatar for this board.
 *
 * Name: Alma ("soul" in Portuguese). She is a girl: Ana's friend and
 * personal assistant, a little Tamagotchi-like companion. Playful and
 * cheeky, warm and curious.
 *
 * Shape: a small translucent LIGHT-BLUE WATER DROP, a teardrop with its
 * point at the top. The point stays visible in every mode and every
 * frame. A soft lighter-blue highlight sits on the upper left, the blue
 * deepens toward the bottom, and a hint of see-through shimmer is made
 * with dithering. Pixel-art Tamagotchi style.
 *
 * Face: big round BLACK eyes with a small white shine and long eyelashes
 * (2-3 lashes per eye, flicking outward), rosy pink BLUSH cheeks, and a
 * small gentle smile.
 *
 * Extras: a tiny PINK BOW sitting on the teardrop point, and two little
 * FEET at the bottom (small stubby rounded feet, slightly darker blue).
 * She has NO arms.
 *
 * Colours: light-blue body tones, deep-blue shadow, black eyes, white
 * shine, pink blush, pink bow, and a soft blue glow per mode.
 *
 * Personality in motion: she leans, squashes and stretches, wobbles,
 * hops, wiggles her bow, and taps or lifts her feet -- her whole body
 * does the talking where the default avatar used arms or paws.
 *
 * Looks: alma_set_look(outfit, mood) dresses her and sets her mood.
 * Outfits (0 none, 1 rain, 2 sun, 3 cold, 4 snow, 5 wind, 6 night) show
 * in every mode. Moods (0 normal, 1 hungry, 2 sleepy, 3 sad, 4 sick,
 * 5 excited) change her face only while she is IDLE; other modes and
 * the happy petting reaction keep their usual face. With no call to
 * alma_set_look she is exactly her normal self, outfit 0, mood 0.
 */

#include "muse_pixel.h"
#include "muse_speaking.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define W MUSE_PX_W
#define H MUSE_PX_H
#define TAU 6.2831853f

/* ---------------------------------------------------------------------------
 * Palette
 * ------------------------------------------------------------------------- */

enum {
    C_BG = 0,
    C_OUT,       /* outline */
    C_OUT2,      /* soft outline where the face panel meets the body */
    C_BD,        /* body dark */
    C_BM,        /* body mid */
    C_BL,        /* body light */
    C_BH,        /* body highlight */
    C_RIM,       /* state-tinted rim light */
    C_SKIND,     /* face panel shade */
    C_SKIN,
    C_SKINL,
    C_IRIS,      /* eyes */
    C_SHINE,
    C_BROW,
    C_BLUSH,
    C_BLUSHD,
    C_MOUTH,
    C_TONGUE,
    C_G0,        /* state glow ramp, bright ... */
    C_G1,
    C_G2,
    C_G3,        /* ... deep */
    C_AURA1,
    C_AURA2,
    C_SPK,
    C_ACC,
    C_SHADOW,
    C_HEART,
    C_WHITE,
    C_BOW,       /* pink bow */
    C_BOWD,      /* bow shade */
    C_YEL,       /* yellow: raincoat, umbrella, straw hat */
    C_COUNT,     /* 32 entries: the palette limit */
};

enum {
    ALMA_OUTFIT_NONE = 0,
    ALMA_OUTFIT_RAIN = 1,
    ALMA_OUTFIT_SUN = 2,
    ALMA_OUTFIT_COLD = 3,
    ALMA_OUTFIT_SNOW = 4,
    ALMA_OUTFIT_WIND = 5,
    ALMA_OUTFIT_NIGHT = 6,
};

enum {
    ALMA_MOOD_NORMAL = 0,
    ALMA_MOOD_HUNGRY = 1,
    ALMA_MOOD_SLEEPY = 2,
    ALMA_MOOD_SAD = 3,
    ALMA_MOOD_SICK = 4,
    ALMA_MOOD_EXCITED = 5,
    ALMA_MOOD_LONELY = 6,
};

/* alma_set_look() just stores two ints; render reads them each frame. */
static volatile int s_alma_outfit;
static volatile int s_alma_shades;
static volatile int s_alma_clouds, s_alma_wind;
static volatile int s_alma_mood;
static bool s_sick_tint;

/* Sunglasses over any outfit (clear sunny day); the night look ignores them. */
void alma_set_shades(int on) { s_alma_shades = on ? 1 : 0; }
/* Wind overlay over any outfit (the wind outfit itself also turns it on). */
void alma_set_wind(int on) { s_alma_wind = on ? 1 : 0; }
/* Background clouds for a cloudy day: 0 none, 1 partly cloudy, 2 overcast. */
void alma_set_clouds(int amount) { s_alma_clouds = (amount < 0 || amount > 2) ? 0 : amount; }

void alma_set_look(int outfit, int mood)
{
    s_alma_outfit = (outfit >= ALMA_OUTFIT_NONE && outfit <= ALMA_OUTFIT_NIGHT) ? outfit : ALMA_OUTFIT_NONE;
    s_alma_mood = (mood >= ALMA_MOOD_NORMAL && mood <= ALMA_MOOD_LONELY) ? mood : ALMA_MOOD_NORMAL;
}

/* Alma reacts to handling (alma_handle.c): a flip tumbles her, a plug-in
 * surprises her. Each lasts 2.5 s. The triggers are latched here in pose
 * time (seconds since boot, p->t), so the animation is driven by the same
 * clock as every other motion and cannot run twice from one trigger. */
static volatile int s_tumble_req, s_plug_req;
static float s_tumble_t0 = -1, s_plug_t0 = -1;
#define ALMA_TUMBLE_SECS 2.5f
#define ALMA_PLUG_SECS 2.5f

/* Cheer (a hop with a happy face and hearts) and the dizzy shake grumble.
 * kind 0 = a quick hello (1.8 s), 1 = a bigger celebration (2.6 s). */
static volatile int s_cheer_req = -1, s_shake_req;
static int s_cheer_kind;
static float s_cheer_t0 = -1, s_shake_t0 = -1;
#define ALMA_SHAKE_SECS 2.4f
static volatile int s_alma_sky_min = -1;

void alma_avatar_cheer(int kind) { s_cheer_req = kind ? 1 : 0; }
void alma_avatar_shake(void) { s_shake_req = 1; }
/* Time-of-day sky: minute of the local day (0..1439), -1 = clock unknown (no sky). */
void alma_set_sky_time(int m) { s_alma_sky_min = (m >= 0 && m < 1440) ? m : -1; }

void alma_avatar_tumble(void) { s_tumble_req = 1; }
void alma_avatar_plug(void) { s_plug_req = 1; }

typedef struct {
    float r, g, b;
} rgb_t;

/* Per-mode glow ramp (bright -> deep) and accent. */
typedef struct {
    uint32_t f[4];
    uint32_t acc;
} scheme_t;

static const scheme_t SCHEMES[MUSE_MODE_COUNT] = {
    [MUSE_MODE_BOOT]      = { { 0xffffff, 0xcfe0ff, 0x8fa8ff, 0x5a5fe0 }, 0xa9c0ff },
    [MUSE_MODE_IDLE]      = { { 0xf4e8ff, 0xc7a4ff, 0x9a6bff, 0x5b3fd9 }, 0xa77dff },
    [MUSE_MODE_LISTENING] = { { 0xe8faff, 0x8fdcff, 0x3fa2ff, 0x2a5bd7 }, 0x5cb8ff },
    [MUSE_MODE_THINKING]  = { { 0xffe6ff, 0xff9cf0, 0xd35bff, 0x7a2bd9 }, 0xe07bff },
    [MUSE_MODE_SPEAKING]  = { { 0xeafff4, 0x9ff5cf, 0x3fd9a0, 0x1f9a7a }, 0x6ff0bf },
    [MUSE_MODE_ERROR]     = { { 0xffd6d6, 0xff6b6b, 0xc7304a, 0x6b1a3a }, 0xff5c5c },
    [MUSE_MODE_OFF]       = { { 0xd8d4ff, 0x8f86d9, 0x5a4fb0, 0x2e2870 }, 0x7c72d0 },
};

/* THINKING while Muse works on a call (pose->working): warm and busy. */
static const scheme_t WORKING_SCHEME = { { 0xfff4dc, 0xffcf7a, 0xffa23f, 0xc9651f }, 0xffb54d };

/* Light-blue water drop, pale face panel, pink blush and bow. */
static const uint32_t FIXED[C_COUNT] = {
    [C_BG] = 0x000000,
    [C_OUT] = 0x0d2f4a,
    [C_OUT2] = 0x5a8fc0,
    [C_BD] = 0x2a7fc4,
    [C_BM] = 0x5fb3e8,
    [C_BL] = 0x9ad6f5,
    [C_BH] = 0xd6efff,
    [C_SKIND] = 0x7ec8f0,
    [C_SKIN] = 0xa8dcf8,
    [C_SKINL] = 0xd2f0ff,
    [C_IRIS] = 0x0a0a12,
    [C_SHINE] = 0xffffff,
    [C_BROW] = 0x144a6b,
    [C_BLUSH] = 0xff9ab5,
    [C_BLUSHD] = 0xf07a9e,
    [C_MOUTH] = 0x12324a,
    [C_TONGUE] = 0xff7a9e,
    [C_SHADOW] = 0x16101f,
    [C_HEART] = 0xff4f8b,
    [C_WHITE] = 0xffffff,
    [C_BOW] = 0xff7fb0,
    [C_BOWD] = 0xe85a8a,
    [C_YEL] = 0xffd23f,
};

static rgb_t s_scheme[5];      /* live, blended: f0..f3, acc */
static bool s_scheme_init;
static uint32_t s_background;
void muse_pixel_set_background(uint32_t rgb) {s_background=rgb&0xffffff;}
static uint16_t s_pal[C_COUNT];
static uint16_t s_pal_dim[C_COUNT];

static uint8_t s_fb[W * H];
static uint8_t s_mask[W * H];

static const uint8_t BAYER4[4][4] = {
    { 0, 8, 2, 10 },
    { 12, 4, 14, 6 },
    { 3, 11, 1, 9 },
    { 15, 7, 13, 5 },
};

/*
 * The per-pixel work is fixed point (Q12: ONE = 1.0), with tables for the
 * powers and roots: chips without an FPU (ESP32-C6) emulate float in
 * software, which made a frame take 250 ms. At 64 px the quantisation is
 * invisible.
 */
#define Q 12
#define ONE (1 << Q)
#define QF(v) ((int32_t)((v) * ONE))
#define POW_LUT_N 256
#define POW_LUT_MAX_Q QF(1.2f)          /* body_field() bails out beyond this */
#define SQRT_LUT_N 1024                 /* indexed by x >> 2 */
static int16_t s_pow_dome[POW_LUT_N + 1];   /* |u|^2.7 */
static int16_t s_pow_base[POW_LUT_N + 1];   /* |u|^3.6 */
static int16_t s_sqrt[SQRT_LUT_N + 1];

static void init_luts(void)
{
    for (int i = 0; i <= POW_LUT_N; i++) {
        float u = (float)i * POW_LUT_MAX_Q / POW_LUT_N / ONE;
        s_pow_dome[i] = (int16_t)(powf(u, 2.7f) * ONE);
        s_pow_base[i] = (int16_t)(powf(u, 3.6f) * ONE);
    }
    for (int i = 0; i <= SQRT_LUT_N; i++) {
        s_sqrt[i] = (int16_t)(sqrtf((float)i / SQRT_LUT_N) * ONE);
    }
}

/* a in [0, POW_LUT_MAX_Q] */
static inline int32_t pow_q(const int16_t *lut, int32_t a)
{
    return lut[(a * (POW_LUT_N * 65536 / POW_LUT_MAX_Q)) >> 16];
}

/* sqrt of x in [0, ONE] */
static inline int32_t sqrt_q(int32_t x)
{
    return s_sqrt[x >> 2];
}

static inline int32_t bayer_q(int x, int y)
{
    return BAYER4[y & 3][x & 3] * (ONE / 16) + ONE / 32;
}

static inline float bayer(int x, int y)
{
    /* Exact dyadic values of (BAYER4 + 0.5f) / 16. Avoid software int-to-float,
     * addition and multiplication on every ring/shadow/blush/wave sample. */
    static const float VALUES[4][4] = {
        { 0.03125f, 0.53125f, 0.15625f, 0.65625f },
        { 0.78125f, 0.28125f, 0.90625f, 0.40625f },
        { 0.21875f, 0.71875f, 0.09375f, 0.59375f },
        { 0.96875f, 0.46875f, 0.84375f, 0.34375f },
    };
    return VALUES[y & 3][x & 3];
}

static inline rgb_t hex_rgb(uint32_t c)
{
    return (rgb_t){ (float)((c >> 16) & 0xff), (float)((c >> 8) & 0xff), (float)(c & 0xff) };
}

static inline rgb_t mix(rgb_t a, rgb_t b, float t)
{
    return (rgb_t){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

static inline rgb_t scale_rgb(rgb_t a, float k)
{
    return (rgb_t){ a.r * k, a.g * k, a.b * k };
}

static inline uint16_t to565(rgb_t c)
{
    int r = (int)(c.r + 0.5f), g = (int)(c.g + 0.5f), b = (int)(c.b + 0.5f);
    r = r < 0 ? 0 : (r > 255 ? 255 : r);
    g = g < 0 ? 0 : (g > 255 ? 255 : g);
    b = b < 0 ? 0 : (b > 255 ? 255 : b);
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

uint32_t muse_pixel_accent(muse_mode_t mode)
{
    return SCHEMES[mode < MUSE_MODE_COUNT ? mode : MUSE_MODE_IDLE].acc;
}

uint32_t muse_pixel_working_accent(void)
{
    return WORKING_SCHEME.acc;
}

static void update_palette(const scheme_t *target, float dt)
{
    rgb_t tgt[5];
    for (int i = 0; i < 4; i++) {
        tgt[i] = hex_rgb(target->f[i]);
    }
    tgt[4] = hex_rgb(target->acc);

    float k = s_scheme_init ? 1.0f - expf(-dt * 7.0f) : 1.0f;
    for (int i = 0; i < 5; i++) {
        s_scheme[i] = mix(s_scheme[i], tgt[i], k);
    }
    rgb_t pal[C_COUNT];
    if (!s_scheme_init) {
        for (int i = 0; i < C_COUNT; i++) {
            pal[i] = hex_rgb(FIXED[i]);
        }
    } else {
        /* Only these fixed colours participate in the live palette blends. */
        pal[C_BL] = hex_rgb(FIXED[C_BL]);
        pal[C_WHITE] = hex_rgb(FIXED[C_WHITE]);
    }
    pal[C_BG] = hex_rgb(s_background);
    rgb_t acc = s_scheme[4];
    pal[C_G0] = s_scheme[0];
    pal[C_G1] = s_scheme[1];
    pal[C_G2] = s_scheme[2];
    pal[C_G3] = s_scheme[3];
    pal[C_ACC] = acc;
    pal[C_RIM] = mix(pal[C_BL], acc, 0.45f);
    pal[C_AURA1] = mix(pal[C_BG], acc, 0.16f);
    pal[C_AURA2] = mix(pal[C_BG], acc, 0.34f);
    pal[C_SPK] = mix(acc, pal[C_WHITE], 0.45f);

    /* Fixed colours (including their float-rounded dim variants) only need
     * conversion on the first frame. Keep the live blend arithmetic exact. */
    if (!s_scheme_init) {
        for (int i = 0; i < C_COUNT; i++) {
            s_pal[i] = to565(pal[i]);
            s_pal_dim[i] = to565(scale_rgb(pal[i], 0.72f));
        }
    }
    /* The background is live too: the appearance can change it. */
    static const uint8_t LIVE[] = {
        C_BG, C_G0, C_G1, C_G2, C_G3, C_ACC, C_RIM, C_AURA1, C_AURA2, C_SPK,
    };
    for (unsigned i = 0; i < sizeof(LIVE); i++) {
        uint8_t c = LIVE[i];
        s_pal[c] = to565(pal[c]);
        /* The block edge shade gives the enlarged pixels a faint grid texture. */
        s_pal_dim[c] = c == C_BG ? s_pal[c] : to565(scale_rgb(pal[c], 0.72f));
    }
    s_scheme_init = true;
}

/* ---------------------------------------------------------------------------
 * Primitive helpers
 * ------------------------------------------------------------------------- */

static inline void px(int x, int y, uint8_t c)
{
    if ((unsigned)x < W && (unsigned)y < H) {
        s_fb[y * W + x] = c;
    }
}

static inline uint8_t get_px(int x, int y)
{
    if ((unsigned)x < W && (unsigned)y < H) {
        return s_fb[y * W + x];
    }
    return C_BG;
}

uint16_t muse_pixel_cell_rgb565(int x, int y)
{
    return s_pal[get_px(x, y)];
}

static inline int iround(float v)
{
    return (int)floorf(v + 0.5f);
}

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float fracf(float v)
{
    return v - floorf(v);
}

/* Cheap deterministic pseudo-random for idle behaviour. */
static uint32_t s_rng = 0x9e3779b9u;
static float frand(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return (float)(s_rng & 0xffffff) / (float)0x1000000;
}

/* Draw a small bitmap given as rows of '.'/'#'/'o' characters. */
static void stamp(const char *const *rows, int nrows, int x0, int y0, uint8_t fill, uint8_t alt)
{
    for (int r = 0; r < nrows; r++) {
        for (int c = 0; rows[r][c]; c++) {
            char ch = rows[r][c];
            if (ch == '#') {
                px(x0 + c, y0 + r, fill);
            } else if (ch == 'o') {
                px(x0 + c, y0 + r, alt);
            }
        }
    }
}

/* ---------------------------------------------------------------------------
 * Idle behaviour: blinking and gaze
 * ------------------------------------------------------------------------- */

typedef struct {
    float next_blink;
    float blink_start;
    float next_gaze;
    float gx, gy;          /* current gaze, -1..1 */
    float tgx, tgy;        /* target gaze */
    float last_t;
} eyes_t;

static eyes_t s_eyes = { .next_blink = 1.5f, .blink_start = -10, .next_gaze = 1.0f };

static float eyes_update(const muse_pose_t *p, float dt)
{
    eyes_t *e = &s_eyes;

    if (p->t >= e->next_blink) {
        e->blink_start = p->t;
        /* Occasionally double-blink. */
        e->next_blink = p->t + (frand() < 0.2f ? 0.28f : 2.2f + frand() * 3.0f);
    }

    if (p->t >= e->next_gaze) {
        e->next_gaze = p->t + 1.2f + frand() * 2.4f;
        if (frand() < 0.35f) {
            e->tgx = 0;
            e->tgy = 0;
        } else {
            e->tgx = frand() * 2 - 1;
            e->tgy = (frand() * 2 - 1) * 0.6f;
        }
    }

    float tgx = e->tgx, tgy = e->tgy;
    if (p->mode == MUSE_MODE_THINKING && p->working > 0.5f) {
        /* Eyes down on the busy feet, scanning along. */
        tgx = 0.35f * sinf(p->mode_t * 2.1f);
        tgy = 0.45f;
    } else switch (p->mode) {
    case MUSE_MODE_LISTENING:
        tgx = 0;
        tgy = 0.1f;
        break;
    case MUSE_MODE_THINKING:
        tgx = 0.75f * sinf(p->mode_t * 1.3f) + 0.25f;
        tgy = -0.85f;
        break;
    case MUSE_MODE_SPEAKING:
        tgx *= 0.55f;
        tgy = 0;
        break;
    default:
        break;
    }
    float k = 1.0f - expf(-dt * 14.0f);
    e->gx += (tgx - e->gx) * k;
    e->gy += (tgy - e->gy) * k;

    /* Blink curve: 0 = open, 1 = shut. */
    float bt = (p->t - e->blink_start) / 0.16f;
    if (bt < 0 || bt > 1) {
        return 0;
    }
    return 1.0f - fabsf(bt * 2 - 1);
}

/* ---------------------------------------------------------------------------
 * Scene layers
 * ------------------------------------------------------------------------- */

static void draw_aura(float cx, float cy, float radius, float strength)
{
    int x0 = (int)(cx - radius - 1), x1 = (int)(cx + radius + 1);
    int y0 = (int)(cy - radius - 1), y1 = (int)(cy + radius + 1);
    /* Distances in 1/16 px; the root of d2 / r2 comes from the table. */
    int32_t cx16 = (int32_t)(cx * 16), r2 = (int32_t)(radius * radius * 256);
    int32_t to_idx = (int32_t)((float)SQRT_LUT_N * 65536 / r2);
    int32_t str = QF(strength);
    for (int y = y0; y <= y1; y++) {
        int32_t dy = (int32_t)((y + 0.5f - cy) * 1.1f * 16);
        int32_t dy2 = dy * dy;
        if (dy2 >= r2) {
            continue;
        }
        for (int x = x0; x <= x1; x++) {
            int32_t dx = x * 16 + 8 - cx16;
            int32_t d2 = dx * dx + dy2;
            if (d2 >= r2) {
                continue;
            }
            int32_t i = ((ONE - s_sqrt[(d2 * to_idx) >> 16]) * str) >> Q;
            int32_t b = bayer_q(x, y);
            if (i > QF(0.55f) + ((b * QF(0.35f)) >> Q)) {
                px(x, y, C_AURA2);
            } else if (i > (b * QF(0.9f)) >> Q) {
                px(x, y, C_AURA1);
            }
        }
    }
}

/* Expanding dotted rings (listening / speaking). The angles depend only on
 * the integer dot count, not time, radius or mode. Two bounded slots keep the
 * original sinf/cosf results without doing software trig for every dot on every
 * frame. A count change is a cold miss; no approximate trig/recurrence is used. */
#define RING_N_MAX 68                   /* (int)(31 * 2.2f), level in [0, 1] */
/* MUSE_PIXEL_RING_CACHE=0 (components/muse/CMakeLists.txt: builds without
 * BLE gadget audio) leaves the slots out, 1 KB of internal RAM, and computes
 * every dot as before them; the same pixels either way. */
#ifndef MUSE_PIXEL_RING_CACHE
#define MUSE_PIXEL_RING_CACHE 1
#endif
#if MUSE_PIXEL_RING_CACHE
typedef struct {
    int n;
    float c[RING_N_MAX], s[RING_N_MAX];
} ring_angles_t;
static ring_angles_t s_ring_angles[2];
#endif

static void draw_rings(float cx, float cy, float t, float level, float speed)
{
    for (int k = 0; k < 2; k++) {
        float ph = fracf(t * speed + k * 0.5f);
        float r = 20 + ph * 11;
        float fade = (1 - ph) * (0.35f + level);
        int n = (int)(r * 2.2f);
#if MUSE_PIXEL_RING_CACHE
        ring_angles_t *angles = n > 0 && n <= RING_N_MAX ? &s_ring_angles[k] : NULL;
        if (angles && angles->n != n) {
            for (int i = 0; i < n; i++) {
                float a = i * TAU / n;
                angles->c[i] = cosf(a);
                angles->s[i] = sinf(a);
            }
            angles->n = n;
        }
#endif
        for (int i = 0; i < n; i++) {
            float c, s;
#if MUSE_PIXEL_RING_CACHE
            if (angles) {
                c = angles->c[i];
                s = angles->s[i];
            } else
#endif
            {
                float a = i * TAU / n;
                c = cosf(a);
                s = sinf(a);
            }
            int x = iround(cx + c * r);
            int y = iround(cy + s * r * 0.92f);
            if (get_px(x, y) == C_BG || get_px(x, y) == C_AURA1) {
                if (bayer(x, y) < fade) {
                    px(x, y, fade > 0.6f ? C_ACC : C_AURA2);
                }
            }
        }
    }
}

static void draw_shadow(float cx, float y, float half_w)
{
    for (int row = 0; row < 3; row++) {
        float hw = half_w * (row == 1 ? 1.0f : 0.72f);
        for (int x = iround(cx - hw); x <= iround(cx + hw); x++) {
            float edge = fabsf(x + 0.5f - cx) / hw;
            if (bayer(x, (int)y + row) > edge * 0.8f) {
                px(x, (int)y + row, C_SHADOW);
            }
        }
    }
}

/* Stable per-position hash (0..65535) so shimmer does not flicker as the avatar moves. */
static inline int32_t hash16(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (int32_t)((h ^ (h >> 16)) & 0xffff);
}

/*
 * Alma: a water drop shaped like a teardrop, point at the top, with a
 * paler face panel, big eyes, blush cheeks, a pink bow on the point,
 * and two little feet. No arms.
 */
typedef struct {
    float cx, cy;   /* body centre */
    float a, b;     /* half width, half height */
    float fx, fy;   /* face panel centre */
    float fa, fb;   /* face panel half extents */
} avatar_t;

/* Per-row parts of the body and face fields, in Q12. */
typedef struct {
    int32_t v;          /* body: normalised y */
    int32_t inv_a;      /* 1 / half width at this row */
    const int16_t *lut;
    bool body;          /* |v| inside the table */
    int32_t v_pow;      /* |v|^n */
    int32_t fv, fv4;    /* face: normalised y, and its 4th power */
} row_t;

static inline void row_setup(const avatar_t *j, float y, row_t *r)
{
    float v = (y - j->cy) / j->b;
    /* Teardrop taper: the half width shrinks to ~8% at the point (v = -1)
     * and is full below the middle, so the top reads as a point. */
    float topness = clampf(-v, 0, 1);
    float taper = 1.0f - 0.92f * topness * topness * topness;
    float a = j->a * taper * (1 + 0.07f * clampf(v, -1, 1));
    r->v = QF(v);
    r->inv_a = QF(1.0f / a);
    r->lut = v < 0 ? s_pow_dome : s_pow_base;
    r->body = abs(r->v) <= POW_LUT_MAX_Q;
    r->v_pow = r->body ? pow_q(r->lut, abs(r->v)) : 0;
    float fv = clampf((y - j->fy) / j->fb, -8, 8);
    r->fv = QF(fv);
    r->fv4 = QF(fminf(fv * fv * fv * fv, 16));
}

/* Superellipse field for the body: round dome on top, squarer bottom. */
static inline int32_t body_field(const row_t *r, int32_t dx, int32_t *ux)
{
    int32_t u = (dx * r->inv_a) >> Q;
    *ux = u;
    if (!r->body || abs(u) > POW_LUT_MAX_Q) {
        return 2 * ONE;
    }
    return pow_q(r->lut, abs(u)) + r->v_pow;
}

/* Water-drop tone from a surface normal, with a soft shimmer for texture.
 * Sick Alma is one step paler all over (s_sick_tint, set per frame). */
static uint8_t drop_shade(int32_t nx, int32_t ny, int x, int y, int ox, int oy)
{
    int32_t r2 = (nx * nx + ny * ny) >> Q;
    int32_t nz = r2 >= ONE ? 0 : sqrt_q(ONE - r2);
    int32_t l = (-QF(0.40f) * nx - QF(0.50f) * ny + QF(0.76f) * nz) >> Q;
    int32_t b = bayer_q(x, y);
    int rx = x - ox, ry = y - oy;
    int32_t shimmer = (hash16(rx, (ry + (rx & 1) * 2) / 3) >> 4) - ONE / 2;
    int32_t lv = l + (((b - ONE / 2) * QF(0.2f)) >> Q) + ((shimmer * QF(0.12f)) >> Q);
    if (r2 > QF(0.86f) && ((nx * QF(0.6f) + ny * QF(0.8f)) >> Q) > QF(0.72f) && b < QF(0.4f)) {
        return C_RIM;
    }
    if (s_sick_tint) {
        return lv > QF(0.62f) ? C_BH : lv > QF(0.28f) ? C_BL : C_BM;
    }
    return lv > QF(0.95f) ? C_BH : lv > QF(0.62f) ? C_BL : lv > QF(0.28f) ? C_BM : C_BD;
}

typedef struct {
    float x, y;
    float angle;    /* radians; positive tips the bottom outward to the right */
} limb_t;

/* A limb ellipse, set up for Q12 hit tests. */
typedef struct {
    int32_t x, y, c, s, inv_rx, inv_ry, r;
} limb_q_t;

static void limb_setup(const limb_t *l, float rx, float ry, limb_q_t *q)
{
    q->x = QF(l->x);
    q->y = QF(l->y);
    q->c = QF(cosf(l->angle));
    q->s = QF(sinf(l->angle));
    q->inv_rx = QF(1.0f / rx);
    q->inv_ry = QF(1.0f / ry);
    q->r = QF(rx > ry ? rx : ry);
}

static inline bool in_limb(const limb_q_t *l, int32_t x, int32_t y, int32_t *lx, int32_t *ly)
{
    int32_t dx = x - l->x, dy = y - l->y;
    if (abs(dx) > l->r || abs(dy) > l->r) {
        return false;
    }
    int32_t u = ((((dx * l->c) >> Q) + ((dy * l->s) >> Q)) * l->inv_rx) >> Q;
    int32_t v = ((((dy * l->c) >> Q) - ((dx * l->s) >> Q)) * l->inv_ry) >> Q;
    *lx = u;
    *ly = v;
    return u * u + v * v <= ONE * ONE;
}

enum { M_NONE, M_BODY, M_FOOT, M_FACE };

static void draw_avatar(const avatar_t *j, const limb_t feet[2])
{
    memset(s_mask, 0, sizeof(s_mask));
    limb_q_t foot_q[2];
    for (int i = 0; i < 2; i++) {
        limb_setup(&feet[i], 4.4f, 2.6f, &foot_q[i]);
    }
    /* Only rows/columns that can hold the avatar are shaded. */
    int x0 = (int)(j->cx - j->a * 1.1f - 8), x1 = (int)(j->cx + j->a * 1.1f + 8);
    int y0 = (int)(j->cy - j->b - 8), y1 = (int)(j->cy + j->b + 5);
    x0 = x0 < 0 ? 0 : x0;
    y0 = y0 < 0 ? 0 : y0;
    x1 = x1 >= W ? W - 1 : x1;
    y1 = y1 >= H ? H - 1 : y1;
    int ox = iround(j->cx), oy = iround(j->cy);
    int32_t cx = QF(j->cx), fcx = QF(j->fx), inv_fa = QF(1.0f / j->fa);
    /* The horizontal face field is invariant across rows. Keep the original
     * Q12 truncations and clamp, but compute them once per column. */
    int32_t face_u2[W], face_u4[W];
    for (int x = x0; x <= x1; x++) {
        int32_t fu = (((x * ONE + ONE / 2) - fcx) * inv_fa) >> Q;
        fu = fu > 3 * ONE ? 3 * ONE : fu < -3 * ONE ? -3 * ONE : fu;
        face_u2[x] = (fu * fu) >> Q;
        face_u4[x] = (face_u2[x] * face_u2[x]) >> Q;
    }

    for (int y = y0; y <= y1; y++) {
        row_t row;
        row_setup(j, y + 0.5f, &row);
        int32_t fy = y * ONE + ONE / 2;
        bool foot_row[2];
        for (int i = 0; i < 2; i++) {
            foot_row[i] = abs(fy - foot_q[i].y) <= foot_q[i].r;
        }
        for (int x = x0; x <= x1; x++) {
            int32_t fx = x * ONE + ONE / 2;
            int32_t lx, ly;

            int32_t ux, uy = row.v;
            int32_t v = body_field(&row, fx - cx, &ux);
            /* The soft edge spans exactly [-328, 327] in Q12. Hash only the
             * narrow silhouette band: interior is always in, exterior always out. */
            int32_t edge_amp = QF(0.16f);
            bool body = v <= ONE - (edge_amp + 1) / 2;
            if (!body && v <= ONE + edge_amp / 2) {
                int32_t edge = ((hash16(x - ox, y - oy) - 32768) * edge_amp) >> 16;
                body = v <= ONE + edge;
            }
            if (body) {
                /* Beyond this vertical field the face/seam tests cannot pass. */
                int32_t fu2 = face_u2[x];
                int32_t ff = row.fv4 >= QF(1.75f) ? QF(1.75f) : face_u4[x] + row.fv4;
                int32_t b = bayer_q(x, y);
                if (ff <= ONE) {
                    s_mask[y * W + x] = M_FACE;
                    int32_t fv = row.fv, fv1 = fv + QF(0.15f);
                    uint8_t c = C_SKIN;
                    if (fv < -QF(0.55f) && b < ((-fv - QF(0.45f)) * QF(1.8f)) >> Q) {
                        c = C_SKIND;   /* the drop shades the top of the face */
                    } else if (((fu2 * QF(1.4f)) >> Q) + ((fv1 * fv1) >> Q) < QF(0.32f) && b < QF(0.55f)) {
                        c = C_SKINL;
                    } else if (fv > QF(0.75f) && b < QF(0.4f)) {
                        c = C_SKIND;
                    }
                    px(x, y, c);
                } else {
                    s_mask[y * W + x] = M_BODY;
                    /* The body darkens where it tucks around the face. */
                    if (ff < QF(1.75f) && (ff < QF(1.3f) || b < ((QF(1.75f) - ff) * QF(1.4f)) >> Q)) {
                        px(x, y, ff < QF(1.3f) ? C_OUT2 : C_BD);
                    } else {
                        px(x, y, drop_shade((ux * QF(0.95f)) >> Q, (uy * QF(0.95f)) >> Q, x, y, ox, oy));
                    }
                }
                continue;
            }

            for (int f = 0; f < 2; f++) {
                if (foot_row[f] && in_limb(&foot_q[f], fx, fy, &lx, &ly)) {
                    s_mask[y * W + x] = M_FOOT;
                    px(x, y, ly < -QF(0.2f) ? C_BM : C_BD);
                    break;
                }
            }
        }
    }

    /* Hard outline on the silhouette, and seams where parts overlap: a body
     * or foot cell next to (4-neighbour) nothing, the body next to a foot.
     * Each part's neighbours that make an edge, as bits by mask value;
     * off the panel counts as nothing. */
    static const uint8_t EDGE[4] = {
        [M_BODY] = 1 << M_NONE | 1 << M_FOOT,
        [M_FOOT] = 1 << M_NONE,
    };
    /* Only the box the parts can reach (every cell outside it is M_NONE, which
     * the pass skips), a pixel past each part, inside the shading box: the
     * body (with its soft edge and the LUT's step, |u| and |v| stay under
     * 1.035; the base widens 7 %) and each foot's |d| <= r square. */
    int bx0 = (int)(j->cx - j->a * 1.12f) - 1, bx1 = (int)(j->cx + j->a * 1.12f) + 1;
    int by0 = (int)(j->cy - j->b * 1.04f) - 1, by1 = (int)(j->cy + j->b * 1.04f) + 1;
    const limb_q_t *limbs[2] = { &foot_q[0], &foot_q[1] };
    for (int i = 0; i < 2; i++) {
        int lx0 = (limbs[i]->x - limbs[i]->r) / ONE - 1, lx1 = (limbs[i]->x + limbs[i]->r) / ONE + 1;
        int ly0 = (limbs[i]->y - limbs[i]->r) / ONE - 1, ly1 = (limbs[i]->y + limbs[i]->r) / ONE + 1;
        bx0 = lx0 < bx0 ? lx0 : bx0;
        bx1 = lx1 > bx1 ? lx1 : bx1;
        by0 = ly0 < by0 ? ly0 : by0;
        by1 = ly1 > by1 ? ly1 : by1;
    }
    bx0 = bx0 < x0 ? x0 : bx0;
    bx1 = bx1 > x1 ? x1 : bx1;
    by0 = by0 < y0 ? y0 : by0;
    by1 = by1 > y1 ? y1 : by1;
    for (int y = by0; y <= by1; y++) {
        const uint8_t *row = &s_mask[y * W];
        for (int x = bx0; x <= bx1; x++) {
            unsigned e = EDGE[row[x]];
            if (!e) {
                continue;   /* nothing, or the face */
            }
            unsigned nr = x + 1 < W ? row[x + 1] : M_NONE, nl = x > 0 ? row[x - 1] : M_NONE;
            unsigned nd = y + 1 < H ? row[x + W] : M_NONE, nu = y > 0 ? row[x - W] : M_NONE;
            if ((e >> nr | e >> nl | e >> nd | e >> nu) & 1) {
                px(x, y, C_OUT);
            }
        }
    }
}

typedef enum {
    EYES_NORMAL,
    EYES_WIDE,
    EYES_HAPPY,
    EYES_X,
    EYES_STAR,
} eye_style_t;

/* Long eyelashes flicking outward from the outer top corner of an eye.
 * side is -1 for the left eye, +1 for the right eye. */
static void draw_lashes(int cx, int cy, int side)
{
    px(cx + side * 3, cy - 3, C_IRIS);
    px(cx + side * 4, cy - 2, C_IRIS);
    px(cx + side * 2, cy - 4, C_IRIS);
}

/* The eyes are big glossy black beads. */
static void draw_eye(float ex, float ey, float openness, eye_style_t style, float gx, float gy, int side)
{
    int cx = iround(ex + gx * 0.8f), cy = iround(ey + gy * 0.7f);

    if (style == EYES_HAPPY) {
        static const char *const HAPPY[] = { ".##.", "#..#" };
        stamp(HAPPY, 2, iround(ex) - 2, iround(ey), C_IRIS, C_IRIS);
        return;
    }
    if (style == EYES_X) {
        static const char *const XS[] = { "#..#", ".##.", ".##.", "#..#" };
        stamp(XS, 4, iround(ex) - 2, iround(ey) - 1, C_IRIS, C_IRIS);
        return;
    }
    if (style == EYES_STAR) {
        static const char *const STAR[] = { ".##.", "#o##", "####", ".##." };
        stamp(STAR, 4, cx - 2, cy - 2, C_IRIS, C_SHINE);
        px(cx - 2, cy - 2, C_WHITE);
        px(cx + 2, cy - 2, C_WHITE);
        px(cx, cy - 2, C_SHINE);
        draw_lashes(cx, cy, side);
        return;
    }
    if (openness < 0.3f) {
        static const char *const SHUT[] = { "#..#", ".##." };
        stamp(SHUT, 2, iround(ex) - 2, iround(ey) + 1, C_IRIS, C_IRIS);
        return;
    }

    static const char *const BEAD[] = { ".##.", "#o##", "####", ".##." };
    static const char *const BIG[] = { ".##.", "#o##", "#o##", "####", ".##." };
    const char *const *rows = style == EYES_WIDE ? BIG : BEAD;
    int n = style == EYES_WIDE ? 5 : 4;
    /* Lids close from the top: skip the upper rows as openness drops. */
    int skip = iround((1 - openness) * (n - 1));
    stamp(rows + skip, n - skip, cx - 2, cy - 2 + skip, C_IRIS, skip ? C_IRIS : C_SHINE);
    if (openness > 0.4f) {
        draw_lashes(cx, cy, side);
    }
}

/* Alma's tiny pink bow, sitting on the teardrop point. The point itself
 * is left one pixel clear above the bow. wiggle moves it side to side,
 * droop lowers it a little (sad mood). */
static void draw_bow(float cx, float top, float wiggle, int droop)
{
    static const char *const BOW[] = { "##.o.##", ".#####.", "##.o.##" };
    stamp(BOW, 3, iround(cx + wiggle) - 3, iround(top) + 1 + droop, C_BOW, C_BOWD);
}

static void draw_blush(int x, int y, float strength)
{
    static const char *const CHEEK[] = { ".##.", "####", ".##." };
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 4; i++) {
            if (CHEEK[j][i] != '#') {
                continue;
            }
            float b = bayer(x + i, y + j);
            if (b < strength) {
                px(x - 2 + i, y + j, (j == 1 && b < strength * 0.5f) ? C_BLUSHD : C_BLUSH);
            }
        }
    }
}

typedef enum {
    MOUTH_SMILE,
    MOUTH_O,
    MOUTH_HMM,
    MOUTH_TALK,
    MOUTH_GRIN,
    MOUTH_FLAT,
    MOUTH_SAD,
} mouth_t;

static void draw_mouth(int x, int y, mouth_t m, float open)
{
    switch (m) {
    case MOUTH_SMILE: {
        static const char *const S[] = { "#..#", ".##." };
        stamp(S, 2, x - 2, y, C_MOUTH, C_MOUTH);
        break;
    }
    case MOUTH_O: {
        static const char *const S[] = { ".##.", "#oo#", ".##." };
        stamp(S, 3, x - 2, y - 1, C_MOUTH, C_TONGUE);
        break;
    }
    case MOUTH_HMM: {
        static const char *const S[] = { "..#", "##." };
        stamp(S, 2, x - 1, y, C_MOUTH, C_MOUTH);
        break;
    }
    case MOUTH_TALK: {
        int h = 1 + iround(clampf(open, 0, .45f) * 4.0f);
        int w = h > 2 ? 5 : 4;
        for (int j = 0; j < h; j++) {
            int inset = (j == 0 || j == h - 1) && h > 2 ? 1 : 0;
            for (int i = inset; i < w - inset; i++) {
                bool tongue = h >= 3 && j == h - 2 && i > inset && i < w - inset - 1;
                px(x - w / 2 + i, y + j, tongue ? C_TONGUE : C_MOUTH);
            }
        }
        break;
    }
    case MOUTH_GRIN: {
        static const char *const S[] = { "#####", ".#o#.", "..#.." };
        stamp(S, 3, x - 2, y, C_MOUTH, C_TONGUE);
        break;
    }
    case MOUTH_FLAT: {
        static const char *const S[] = { "##" };
        stamp(S, 1, x - 1, y + 1, C_MOUTH, C_MOUTH);
        break;
    }
    case MOUTH_SAD: {
        static const char *const S[] = { ".##.", "#..#" };
        stamp(S, 2, x - 2, y, C_MOUTH, C_MOUTH);
        break;
    }
    }
}

static void draw_sparkle(int x, int y, float twinkle, bool front)
{
    uint8_t arm = front ? C_ACC : C_AURA2;
    uint8_t core = front ? C_WHITE : C_SPK;
    if (twinkle > 0.8f) {
        px(x, y, core);
        for (int k = 1; k <= 2; k++) {
            uint8_t c = k == 1 ? (front ? C_SPK : arm) : arm;
            px(x + k, y, c);
            px(x - k, y, c);
            px(x, y + k, c);
            px(x, y - k, c);
        }
    } else if (twinkle > 0.45f) {
        px(x, y, front ? C_SPK : arm);
        px(x + 1, y, arm);
        px(x - 1, y, arm);
        px(x, y + 1, arm);
        px(x, y - 1, arm);
    } else if (twinkle > 0.15f) {
        px(x, y, arm);
    }
}

static void draw_sparkles(const muse_pose_t *p, float cx, float cy, bool front, float speed, int count)
{
    for (int i = 0; i < count; i++) {
        float a = p->t * speed + i * TAU / count;
        float s = sinf(a);
        if ((s > 0) != front) {
            continue;
        }
        float rr = 25.0f + 2.0f * sinf(i * 1.9f + p->t * 0.7f);
        int x = iround(cx + cosf(a) * rr);
        int y = iround(cy - 3 + s * rr * 0.42f);
        float tw = 0.5f + 0.5f * sinf(p->t * 5.0f + i * 1.7f);
        draw_sparkle(x, y, tw, front);
    }
}

/* Sound waves either side of the head. */
static void draw_waves(float cx, float cy, float body_rx, float level, float t)
{
    int n = 1 + (int)(clampf(level, 0, 1) * 3.2f);
    if (n > 3) {
        n = 3;
    }
    for (int k = 0; k < n; k++) {
        float r = body_rx + 5.0f + k * 3.0f;
        int span = 2 + k;
        float flick = 0.5f + 0.5f * sinf(t * 12.0f - k * 1.4f);
        for (int side = -1; side <= 1; side += 2) {
            for (int j = -span; j <= span; j++) {
                float xo = r - (float)(j * j) / (2.0f * r) * 3.0f;
                int x = iround(cx + side * xo);
                int y = iround(cy - 2 + j);
                if (k == 0 || bayer(x, y) < 0.35f + flick * 0.65f) {
                    px(x, y, k == 0 ? C_ACC : (k == 1 ? C_G1 : C_G2));
                }
            }
        }
    }
}

static void draw_thought_dots(float x, float y, float t)
{
    int active = (int)(fracf(t * 1.6f) * 3.0f);
    for (int i = 0; i < 3; i++) {
        int bx = iround(x + i * 4);
        int by = iround(y - i * 3) - (i == active ? 1 : 0);
        uint8_t c = i == active ? C_G0 : C_ACC;
        px(bx, by, c);
        px(bx + 1, by, c);
        px(bx, by + 1, c);
        px(bx + 1, by + 1, i == active ? C_G1 : C_G2);
    }
}

/* A loading spinner: eight dots round a centre, one bright with a short tail. */
static void draw_spinner(float x, float y, float t)
{
    static const int8_t RING[8][2] = { { 0, -3 }, { 2, -2 }, { 3, 0 }, { 2, 2 }, { 0, 3 }, { -2, 2 }, { -3, 0 }, { -2, -2 } };
    int head = (int)(fracf(t * 1.25f) * 8.0f);
    int cx = iround(x), cy = iround(y);
    for (int i = 0; i < 8; i++) {
        int behind = (head - i + 8) % 8;
        uint8_t c = behind == 0 ? C_G0 : behind == 1 ? C_G1 : behind == 2 ? C_G2 : C_G3;
        px(cx + RING[i][0], cy + RING[i][1], c);
    }
}

/* A little keyboard under the feet; the key under the tapping foot lights up. */
static void draw_keys(float cx, float y, float t)
{
    int x0 = iround(cx) - 7, y0 = iround(y);
    for (int c = 0; c < 15; c++) {
        px(x0 + c, y0, C_G1);
        px(x0 + c, y0 + 1, C_G3);
    }
    int lit = sinf(t * 11.0f) > 0 ? 4 : 10;
    lit += (int)(fracf(t * 0.9f) * 2.0f);
    px(x0 + lit, y0, C_WHITE);
}

static void draw_hearts(float cx, float top, float t, float amount)
{
    static const char *const HEART[] = { ".#.#.", "#o###", "#####", ".###.", "..#.." };
    for (int i = 0; i < 2; i++) {
        float ph = fracf(t * 0.9f + i * 0.5f);
        if (ph > amount) {
            continue;
        }
        int hx = iround(cx + (i ? 13 : -18) + sinf(ph * TAU + i) * 2);
        int hy = iround(top - ph * 10);
        stamp(HEART, 5, hx, hy, C_HEART, C_WHITE);
    }
}

static void draw_alert(int x, int y)
{
    static const char *const BANG[] = { ".##.", ".##.", ".##.", ".##.", "....", ".##." };
    stamp(BANG, 6, x - 2, y, C_ACC, C_ACC);
}

/* ---------------------------------------------------------------------------
 * Alma looks: outfits and mood props, via alma_set_look()
 * ------------------------------------------------------------------------- */

/* ---- outfit helpers --------------------------------------------------
 * Every outfit is fitted to her real silhouette (s_mask, filled by
 * draw_avatar) instead of fixed offsets, and nothing sits above the bow:
 * hats hug the dome from the row under the bow down to the brow, so a hop
 * or a stretch can never push an outfit off the top of the screen. */

static bool body_span(int y, int *xl, int *xr)
{
    if (y < 0 || y >= H) {
        return false;
    }
    int l = -1, r = -1;
    for (int x = 0; x < W; x++) {
        uint8_t m = s_mask[y * W + x];
        if (m == M_BODY || m == M_FACE) {
            if (l < 0) {
                l = x;
            }
            r = x;
        }
    }
    if (l < 0) {
        return false;
    }
    *xl = l;
    *xr = r;
    return true;
}

static void hline(int y, int x0, int x1, uint8_t c)
{
    for (int x = x0; x <= x1; x++) {
        px(x, y, c);
    }
}

static bool in_body(int x, int y)
{
    if (x < 0 || x >= W || y < 0 || y >= H) {
        return false;
    }
    uint8_t m = s_mask[y * W + x];
    return m == M_BODY || m == M_FACE;
}

/* Body pixel that is not on the silhouette outline (clothes paint on these only). */
static bool body_inner(int x, int y)
{
    return x >= 1 && x < W - 1 && y >= 1 && y < H - 1 && s_mask[y * W + x] == M_BODY &&
           in_body(x - 1, y) && in_body(x + 1, y) && in_body(x, y - 1) && in_body(x, y + 1);
}

/* Rows [y0, y1] following the silhouette, grown by `grow` each side, with
 * a dark outline on both ends. `rib` > 0 shades every rib-th column in c2. */
static void wrap_rows(int y0, int y1, int grow, uint8_t c, uint8_t c2, int rib)
{
    for (int y = y0; y <= y1; y++) {
        int l, r;
        if (!body_span(y, &l, &r)) {
            continue;
        }
        l -= grow;
        r += grow;
        for (int x = l; x <= r; x++) {
            px(x, y, (rib > 0 && ((x - l) % rib) == rib - 1) ? c2 : c);
        }
        px(l - 1, y, C_OUT);
        px(r + 1, y, C_OUT);
    }
}

/* Dark outline on top of the first row and under the last row of a wrap. */
static void cap_edges(int y0, int y1, int grow)
{
    int l, r;
    if (body_span(y0, &l, &r)) {
        hline(y0 - 1, l - grow, r + grow, C_OUT);
    }
    if (body_span(y1, &l, &r)) {
        hline(y1 + 1, l - grow - 1, r + grow + 1, C_OUT);
    }
}

/* Soft highlight down the left and shade down the right of a flat colour. */
static void shade_rows(int y0, int y1, int grow, uint8_t light, uint8_t dark)
{
    for (int y = y0; y <= y1; y++) {
        int l, r;
        if (!body_span(y, &l, &r)) {
            continue;
        }
        l -= grow;
        r += grow;
        if (bayer(l + 1, y) < 0.7f) {
            px(l + 1, y, light);
        }
        if (bayer(l + 2, y) < 0.35f) {
            px(l + 2, y, light);
        }
        if (bayer(r - 1, y) < 0.6f) {
            px(r - 1, y, dark);
        }
    }
}

/* Head and body clothes: drawn BEFORE the bow, so the bow always sits on
 * top of whatever she wears, and before the face, so nothing covers it. */
static void draw_alma_clothes(const avatar_t *j, int outfit)
{
    int T = iround(j->cy - j->b);              /* teardrop point */
    int face_bot = iround(j->fy + j->fb);      /* bottom of the face panel */
    int base = iround(j->cy + j->b);

    switch (outfit) {
    case ALMA_OUTFIT_RAIN: {
        /* Yellow slicker with collar, buttons and hem, plus a sou'wester. */
        for (int y = face_bot; y <= base - 4; y++) {
            for (int x = 0; x < W; x++) {
                if (body_inner(x, y)) {
                    px(x, y, C_YEL);
                }
            }
        }
        shade_rows(face_bot, base - 4, -1, C_WHITE, C_OUT);
        for (int y = face_bot + 3; y <= base - 6; y += 4) {
            px(iround(j->cx), y, C_OUT);
        }
        int l, r;
        if (body_span(face_bot, &l, &r)) {
            hline(face_bot, l + 1, r - 1, C_OUT);          /* collar seam */
        }
        for (int x = 0; x < W; x++) {
            if (body_inner(x, base - 4) && ((x & 1) == 0)) {
                px(x, base - 4, C_OUT);                      /* hem */
            }
        }
        wrap_rows(T + 3, T + 7, 1, C_YEL, C_YEL, 0);          /* crown */
        cap_edges(T + 3, T + 7, 1);
        shade_rows(T + 3, T + 7, 1, C_WHITE, C_OUT);
        wrap_rows(T + 8, T + 9, 4, C_YEL, C_YEL, 0);          /* brim */
        hline(T + 10, 0, 0, C_OUT);
        if (body_span(T + 9, &l, &r)) {
            hline(T + 10, l - 4, r + 4, C_OUT);
        }
        break;
    }
    case ALMA_OUTFIT_SUN: {
        /* Straw sun hat with a red band and a wide brim. */
        wrap_rows(T + 3, T + 7, 1, C_YEL, C_YEL, 0);
        cap_edges(T + 3, T + 7, 1);
        shade_rows(T + 3, T + 7, 1, C_WHITE, C_BOWD);
        int l, r;
        if (body_span(T + 7, &l, &r)) {
            hline(T + 7, l, r, C_HEART);                      /* hat band */
        }
        wrap_rows(T + 8, T + 9, 7, C_YEL, C_YEL, 0);          /* wide brim */
        for (int y = T + 8; y <= T + 9; y++) {
            if (body_span(y, &l, &r)) {
                for (int x = l - 7; x <= r + 7; x++) {
                    if (((x + y) & 3) == 0) {
                        px(x, y, C_WHITE);                    /* straw weave */
                    }
                }
            }
        }
        if (body_span(T + 9, &l, &r)) {
            hline(T + 10, l - 8, r + 8, C_OUT);
        }
        break;
    }
    case ALMA_OUTFIT_COLD:
    case ALMA_OUTFIT_SNOW: {
        bool snow = outfit == ALMA_OUTFIT_SNOW;
        uint8_t cap = snow ? C_OUT : C_YEL;
        uint8_t rib = snow ? C_BD : C_BOWD;
        uint8_t sc1 = snow ? C_WHITE : C_HEART;
        uint8_t sc2 = snow ? C_BM : C_WHITE;
        /* Knitted beanie: ribbed crown and a folded white cuff. */
        wrap_rows(T + 3, T + 6, 1, cap, rib, 3);
        cap_edges(T + 3, T + 6, 1);
        wrap_rows(T + 7, T + 8, 2, C_WHITE, C_BH, 3);
        int l, r;
        if (body_span(T + 8, &l, &r)) {
            hline(T + 9, l - 3, r + 3, C_OUT);
        }
        /* Striped scarf wrapped under the chin, with a tail on her right. */
        int sy = face_bot - 1;
        for (int y = sy; y <= sy + 2; y++) {
            if (!body_span(y, &l, &r)) {
                continue;
            }
            for (int x = l - 1; x <= r + 1; x++) {
                px(x, y, (((x - l + 1) / 2) & 1) ? sc2 : sc1);
            }
            px(l - 2, y, C_OUT);
            px(r + 2, y, C_OUT);
        }
        if (body_span(sy + 2, &l, &r)) {
            hline(sy + 3, l - 1, r + 1, C_OUT);
        }
        int tx = iround(j->cx) + 5;
        for (int y = sy + 3; y <= sy + 9; y++) {
            for (int x = tx; x <= tx + 3; x++) {
                px(x, y, (y & 2) ? sc2 : sc1);
            }
            px(tx - 1, y, C_OUT);
            px(tx + 4, y, C_OUT);
        }
        hline(sy + 10, tx - 1, tx + 4, C_OUT);
        for (int x = tx; x <= tx + 3; x += 2) {
            px(x, sy + 11, sc1);                              /* fringe */
        }
        break;
    }
    case ALMA_OUTFIT_NIGHT: {
        /* Blue nightcap with a white band and a drooping tip with a pom-pom. */
        wrap_rows(T + 3, T + 7, 1, C_G3, C_G1, 4);
        cap_edges(T + 3, T + 7, 1);
        wrap_rows(T + 8, T + 8, 2, C_WHITE, C_WHITE, 0);
        int l, r;
        if (body_span(T + 8, &l, &r)) {
            hline(T + 9, l - 3, r + 3, C_OUT);
        }
        int cx = iround(j->cx);
        /* Tip of the cap flops out over her right side, ending in a pom-pom. */
        static const int8_t TAIL[][2] = { { 4, 2 }, { 5, 2 }, { 6, 2 }, { 7, 3 }, { 8, 3 }, { 9, 4 }, { 10, 4 }, { 10, 5 }, { 11, 5 } };
        for (unsigned i = 0; i < sizeof(TAIL) / sizeof(TAIL[0]); i++) {
            px(cx + TAIL[i][0], T + TAIL[i][1], C_G1);
            px(cx + TAIL[i][0], T + TAIL[i][1] + 1, C_G3);
        }
        for (int dy = 0; dy < 3; dy++) {
            hline(T + 6 + dy, cx + 10, cx + 12, dy == 1 ? C_WHITE : C_BH);   /* pom-pom */
        }
        break;
    }
    default:
        break;
    }
}

/* Sunglasses: two rounded lenses with a bridge, arms and a glint. */
static void draw_sunglasses(const avatar_t *j, float eye_y, float eye_dx)
{
    int ey = iround(eye_y);
    int ex[2] = { iround(j->fx - eye_dx), iround(j->fx + eye_dx) };
    for (int i = 0; i < 2; i++) {
        for (int y = ey - 2; y <= ey + 2; y++) {
            bool corner = (y == ey - 2 || y == ey + 2);
            for (int x = ex[i] - 3 + (corner ? 1 : 0); x <= ex[i] + 3 - (corner ? 1 : 0); x++) {
                px(x, y, C_IRIS);
            }
        }
        px(ex[i] - 2, ey - 1, C_SHINE);
        px(ex[i] - 1, ey - 1, C_SHINE);
        px(ex[i] - 2, ey, C_WHITE);
    }
    hline(ey - 1, ex[0] + 4, ex[1] - 4, C_IRIS);          /* bridge */
    px(ex[0] - 4, ey - 1, C_IRIS);
    px(ex[0] - 5, ey - 2, C_IRIS);
    px(ex[1] + 4, ey - 1, C_IRIS);
    px(ex[1] + 5, ey - 2, C_IRIS);
}

/* Rain falling at the sides of the screen, clear of the body. */
static void draw_raindrops(float t)
{
    for (int i = 0; i < 9; i++) {
        int side = i & 1;
        int x = side ? 54 + (i * 3) % 8 : 2 + (i * 5) % 8;
        float ph = fracf(t * (1.1f + 0.13f * (i % 4)) + i * 0.37f);
        int y = 3 + iround(ph * 52.0f);
        px(x, y, C_BL);
        px(x, y + 1, C_BM);
        if (ph > 0.9f) {
            px(x - 1, y + 3, C_BM);                       /* splash */
            px(x + 1, y + 3, C_BM);
        }
    }
}

/* Snowflakes drifting down at the sides. */
static void draw_snowfall(float t)
{
    for (int i = 0; i < 10; i++) {
        int side = i & 1;
        int bx = side ? 53 + (i * 3) % 9 : 2 + (i * 4) % 9;
        float ph = fracf(t * (0.35f + 0.07f * (i % 3)) + i * 0.29f);
        int x = bx + iround(sinf(t * 1.3f + i) * 1.5f);
        int y = 2 + iround(ph * 54.0f);
        px(x, y, C_WHITE);
        if (i % 3 == 0) {
            px(x - 1, y, C_BH);
            px(x + 1, y, C_BH);
            px(x, y - 1, C_BH);
            px(x, y + 1, C_BH);
        }
    }
}

/* Wind: fast gust streaks blowing left to right across the whole screen
 * (over her body too, never over her face), a pink ribbon streaming off
 * the bow, and flying specks. Everything stays on the grid. */
static void draw_wind(const avatar_t *j, float t)
{
    static const uint8_t ROW[8] = { 5, 12, 20, 29, 38, 46, 52, 58 };
    for (int i = 0; i < 8; i++) {
        int len = 10 + (i * 5) % 9;
        float speed = 0.9f + 0.17f * (float)((i * 3) % 5);
        float ph = fracf(t * speed + i * 0.318f);
        int head = iround(ph * (float)(W + len)) - 1;   /* leading edge, left to right */
        int y = ROW[i] + iround(sinf(t * 5.0f + i * 1.7f) * 1.0f);
        for (int k = 0; k < len; k++) {
            int x = head - k;
            if (x < 0 || x >= W) {
                continue;
            }
            if (s_mask[y * W + x] == M_FACE) {
                continue;                                  /* never cover her face */
            }
            if (bayer(x, y) < 1.0f - (float)k / (float)len) {
                px(x, y, k < 3 ? C_WHITE : C_BH);
            }
        }
        if (i % 2 == 0 && head < W - 2 && head > 3) {      /* curl at the head of the gust */
            px(head + 1, y - 1, C_BH);
            px(head + 2, y - 2, C_BH);
        }
    }
    /* Bow ribbon streaming downwind. */
    int top = iround(j->cy - j->b);
    int cx = iround(j->cx);
    for (int k = 0; k < 9; k++) {
        int y = top + 2 + iround(sinf(t * 14.0f - k * 0.9f) * (0.4f + 0.18f * k));
        px(cx + 4 + k, y, k < 5 ? C_BOW : C_BOWD);
    }
    /* Flying specks. */
    for (int i = 0; i < 6; i++) {
        float ph = fracf(t * (1.6f + 0.3f * (float)(i % 3)) + i * 0.41f);
        int x = iround(ph * 66.0f) - 2;
        int y = 8 + (i * 9) % 48 + iround(sinf(t * 6.0f + i) * 2.0f);
        if (x >= 0 && x < W && s_mask[y * W + x] != M_FACE) {
            px(x, y, C_BH);
        }
    }
}

/* Cloudy sky: soft pixel clouds drifting slowly left to right BEHIND her
 * (drawn before the body), kept to the upper part of the screen. */
static void draw_clouds(float t, int amount)
{
    static const char *const CLOUD[] = {
        "....####......",
        "..########.##.",
        ".############.",
        "##############",
        ".############.",
    };
    static const struct { uint8_t y; uint8_t speed; uint8_t phase; } C[4] = {
        { 3, 5, 10 }, { 17, 3, 40 }, { 29, 4, 25 }, { 9, 2, 55 },
    };
    int n = amount >= 2 ? 4 : 2;
    for (int i = 0; i < n; i++) {
        int span = W + 14;
        int x = (int)fmodf(t * (float)C[i].speed + (float)C[i].phase, (float)span) - 14;
        for (int r = 0; r < 5; r++) {
            for (int c = 0; CLOUD[r][c]; c++) {
                if (CLOUD[r][c] != '#') {
                    continue;
                }
                px(x + c, C[i].y + r, r == 0 ? C_BL : (r == 4 ? C_BD : C_OUT2));
            }
        }
    }
}

/* Lonely: a slow "..." thought beside her head, one dot more every couple of seconds. */
static void draw_lonely_dots(const avatar_t *j, float t)
{
    int cx = iround(j->cx);
    int top = iround(j->cy - j->b);
    int n = 1 + ((int)(t * 0.5f) % 3);
    for (int i = 0; i < n; i++) {
        px(cx + 13 + i * 3, top + 8, C_WHITE);
        px(cx + 14 + i * 3, top + 8, C_BL);
    }
}

/* Dizzy stars circling her head after a hard shake. */
static void draw_dizzy_stars(const avatar_t *j, float t)
{
    int cx = iround(j->cx);
    int y0 = iround(j->cy - j->b) + 6;
    for (int i = 0; i < 3; i++) {
        float a = t * 9.0f + (float)i * 2.0944f;
        int x = cx + iround(cosf(a) * 11.0f);
        int y = y0 + iround(sinf(a) * 2.5f);
        px(x, y, C_YEL);
        px(x + 1, y, C_YEL);
    }
}

/* Time-of-day sky, drawn behind everything: a sun that crosses the top of the
 * screen from 06:00 to 19:00 (low and warm near the horizon), then a crescent
 * moon and twinkling stars from 19:00 to 06:00. No clock = no sky. It is
 * decoration only: dim, small, kept to the upper screen, never over her. */
static void sky_disc(int cx, int cy, int r, uint8_t c)
{
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r * r + r / 2) {
                px(cx + dx, cy + dy, c);
            }
        }
    }
}

static void draw_sky(float t, int minute)
{
    if (minute < 0) {
        return;
    }
    float h = (float)minute / 60.0f;
    if (h >= 6.0f && h < 19.0f) {
        float f = (h - 6.0f) / 13.0f;                       /* 0 sunrise .. 1 sunset */
        int x = 7 + iround(f * 50.0f);
        int y = 22 - iround(sinf(f * 3.1416f) * 17.0f);     /* peaks at y=5: clear of her bow */
        bool low = f < 0.12f || f > 0.88f;                  /* warm near the horizon */
        sky_disc(x, y, 3, C_YEL);
        if (low) {
            for (int dy = 1; dy <= 3; dy++) {               /* lower half glows pink: a sinking sun */
                for (int dx = -3; dx <= 3; dx++) {
                    if (dx * dx + dy * dy <= 11) {
                        px(x + dx, y + dy, C_BOWD);
                    }
                }
            }
        } else {
            sky_disc(x, y, 1, C_WHITE);
        }
        if (!low && ((int)(t * 1.5f) & 1)) {                /* slow twinkle of rays */
            px(x - 5, y, C_YEL); px(x + 5, y, C_YEL); px(x, y - 5, C_YEL); px(x, y + 5, C_YEL);
        } else if (!low) {
            px(x - 4, y - 4, C_YEL); px(x + 4, y - 4, C_YEL); px(x - 4, y + 4, C_YEL); px(x + 4, y + 4, C_YEL);
        }
    } else {
        float n = (h >= 19.0f ? h - 19.0f : h + 5.0f) / 11.0f;   /* 0 dusk .. 1 dawn */
        int x = 7 + iround(n * 50.0f);
        int y = 22 - iround(sinf(n * 3.1416f) * 17.0f);
        sky_disc(x, y, 3, C_BH);
        sky_disc(x + 2, y - 1, 3, C_BG);                    /* bite out of the disc: a crescent */
        int stars = (h >= 20.0f || h < 5.0f) ? 14 : 6;      /* fewer at dusk and dawn */
        for (int i = 0; i < stars; i++) {
            int sx = 2 + (i * 37 + 11) % 60;
            int sy = 2 + (i * 23 + 5) % 34;
            if (abs(sx - x) < 5 && abs(sy - y) < 5) {
                continue;                                   /* not on the moon */
            }
            if (fracf(t * 0.35f + (float)i * 0.37f) < 0.8f) {
                px(sx, sy, (i % 3) ? C_BL : C_WHITE);
            }
        }
    }
}

/* Hungry: a small bowl beside her feet. */
static void draw_bowl(const avatar_t *j)
{
    int cx = iround(j->cx);
    int y0 = iround(j->cy + j->b) - 2;
    for (int x = cx + 8; x <= cx + 13; x++) {
        px(x, y0, C_OUT);
        px(x, y0 + 1, C_BM);
    }
    for (int x = cx + 9; x <= cx + 12; x++) {
        px(x, y0 + 2, C_BD);
    }
}

/* Sad: a tear sliding down from her right eye. */
static void draw_tear(const avatar_t *j, float eye_y, float t)
{
    int tx = iround(j->fx + j->fa * 0.48f);
    int ty = iround(eye_y) + 4 + (int)(fracf(t * 0.5f) * 3.0f);
    px(tx, ty, C_SHINE);
    px(tx, ty + 1, C_G1);
}

/* Sick: a small thermometer beside her head. */
static void draw_thermometer(const avatar_t *j)
{
    int cx = iround(j->cx);
    int top = iround(j->cy - j->b);
    for (int y = top + 2; y <= top + 6; y++) {
        px(cx + 18, y, C_WHITE);
    }
    px(cx + 18, top + 7, C_HEART);
    px(cx + 17, top + 7, C_HEART);
}

/* Night: tiny floating z's rising beside her. */
static void draw_zs(const avatar_t *j, float t)
{
    static const char *const Z[] = { ".##", ".#.", "##." };
    int cx = iround(j->cx);
    int top = iround(j->cy - j->b);
    for (int i = 0; i < 2; i++) {
        float ph = fracf(t * 0.3f + i * 0.5f);
        int zy = iround(top + 2 - ph * 8.0f);
        if (zy >= 1) {   /* never drawn above the screen */
            stamp(Z, 3, cx + 14 + i * 3, zy, C_WHITE, C_WHITE);
        }
    }
}

/* Outfits show in every mode; mood props only in IDLE (eff_mood is 0
 * outside IDLE). Sunglasses, hats and the hood are drawn over the body;
 * the coat recolour only touches body pixels. */
static void draw_alma_look(const avatar_t *j, float eye_y, float eye_dx, float t, int outfit, int eff_mood, bool idle)
{
    switch (outfit) {
    case ALMA_OUTFIT_RAIN:
        draw_raindrops(t);
        break;
    case ALMA_OUTFIT_SUN:
        draw_sunglasses(j, eye_y, eye_dx);
        break;
    case ALMA_OUTFIT_SNOW:
        draw_snowfall(t);
        break;
    case ALMA_OUTFIT_NIGHT:
        if (idle) {
            draw_zs(j, t);
        }
        break;
    default:
        break;
    }
    if (s_alma_wind || outfit == ALMA_OUTFIT_WIND) {
        draw_wind(j, t);   /* gusts and the bow ribbon, over any outfit */
    }
    if (s_alma_shades && outfit != ALMA_OUTFIT_SUN && outfit != ALMA_OUTFIT_NIGHT) {
        draw_sunglasses(j, eye_y, eye_dx);   /* clear daytime sky: shades over any outfit */
    }
    if (!idle) {
        return;
    }
    switch (eff_mood) {
    case ALMA_MOOD_LONELY:
        draw_lonely_dots(j, t);
        break;
    case ALMA_MOOD_HUNGRY:
        draw_bowl(j);
        break;
    case ALMA_MOOD_SAD:
        draw_tear(j, eye_y, t);
        break;
    case ALMA_MOOD_SICK:
        draw_thermometer(j);
        break;
    default:
        break;
    }
}

/* ---------------------------------------------------------------------------
 * Frame
 * ------------------------------------------------------------------------- */

/*
 * Screen pixel -> grid cell, with 0x80 set on a cell's last screen pixel. When
 * cells are 3+ pixels, that edge is drawn dimmer so the pixel grid shows.
 */
#define MAP_MAX 512
static uint8_t s_map[MAP_MAX];
static int s_size;

void muse_pixel_set_size(int px)
{
    s_size = px < MAP_MAX ? px : MAP_MAX;
    bool grid = s_size >= 3 * W;
    for (int i = 0; i < s_size; i++) {
        int cell = i * W / s_size;
        bool edge = grid && (i + 1) * W / s_size != cell;
        s_map[i] = (uint8_t)(cell | (edge ? 0x80 : 0));
    }
}

void muse_pixel_scale(uint16_t *dst, int stride_px, int x0, int x1, int y0, int y1)
{
    int n = x1 - x0 + 1;
    const uint8_t *xmap = &s_map[x0];
    const uint16_t *prev = NULL;
    uint8_t prev_m = 0;
    for (int y = y0; y <= y1; y++, dst += stride_px) {
        uint8_t m = s_map[y];
        if (prev && m == prev_m) {
            memcpy(dst, prev, n * sizeof(uint16_t));
            continue;
        }
        const uint8_t *row = &s_fb[(m & 0x7f) * W];
        if (m & 0x80) {
            for (int i = 0; i < n; i++) {
                dst[i] = s_pal_dim[row[xmap[i] & 0x7f]];
            }
        } else {
            for (int i = 0; i < n; i++) {
                uint8_t xm = xmap[i];
                uint8_t c = row[xm & 0x7f];
                dst[i] = xm & 0x80 ? s_pal_dim[c] : s_pal[c];
            }
        }
        prev = dst;
        prev_m = m;
    }
}

void muse_pixel_render(const muse_pose_t *p)
{
    static muse_speaking_t speech;
    static bool s_luts;
    if (!s_luts) {
        init_luts();
        s_luts = true;
    }
    float dt = s_eyes.last_t > 0 ? clampf(p->t - s_eyes.last_t, 0, 0.2f) : 0.04f;
    s_eyes.last_t = p->t;

    muse_mode_t mode = p->mode;
    /* Powering down: Alma wobbles and waves her bow, then nods off as the glow fades. */
    float fade = mode == MUSE_MODE_OFF ? clampf(1.0f - p->mode_t / 1.3f, 0, 1) : 1.0f;
    float happy = p->happy;
    float level = p->level;
    float t = p->t;
    /* Latch handling reactions in pose time (see alma_avatar_tumble/plug). */
    if (s_tumble_req) { s_tumble_req = 0; s_tumble_t0 = t; }
    if (s_plug_req) { s_plug_req = 0; s_plug_t0 = t; }
    float tumble_t = s_tumble_t0 >= 0 ? t - s_tumble_t0 : 99.0f;
    float plug_t = s_plug_t0 >= 0 ? t - s_plug_t0 : 99.0f;
    bool tumbling = tumble_t < ALMA_TUMBLE_SECS;
    bool plugging = plug_t < ALMA_PLUG_SECS;
    if (s_cheer_req >= 0) { s_cheer_kind = s_cheer_req; s_cheer_req = -1; s_cheer_t0 = t; }
    if (s_shake_req) { s_shake_req = 0; s_shake_t0 = t; }
    float cheer_dur = s_cheer_kind ? 2.6f : 1.8f;
    float cheer_t = s_cheer_t0 >= 0 ? t - s_cheer_t0 : 99.0f;
    float shake_t = s_shake_t0 >= 0 ? t - s_shake_t0 : 99.0f;
    bool shaking = shake_t < ALMA_SHAKE_SECS;
    if (cheer_t < cheer_dur && !shaking) {
        /* The cheer rides on the happy (petted) reaction: hop, ^^ eyes, grin,
         * blush and hearts, fading out over its duration. */
        float h = 1.0f - cheer_t / cheer_dur;
        happy = fmaxf(happy, h);
    }
    bool working = mode == MUSE_MODE_THINKING && p->working > 0.5f;
    muse_speaking_update(&speech, mode == MUSE_MODE_SPEAKING, dt, p->mode_t, level);

    /* Alma's look: outfit in every mode, mood face only in IDLE and
     * only when the happy petting reaction is not running. */
    int outfit = s_alma_outfit;
    int mood = s_alma_mood;
    bool idle = mode == MUSE_MODE_IDLE;
    int eff_mood = (idle && happy <= 0.2f) ? mood : ALMA_MOOD_NORMAL;
    bool night_idle = idle && outfit == ALMA_OUTFIT_NIGHT && happy <= 0.2f;
    s_sick_tint = eff_mood == ALMA_MOOD_SICK;

    update_palette(working ? &WORKING_SCHEME : &SCHEMES[mode], dt);
    float blink = eyes_update(p, dt);

    memset(s_fb, C_BG, sizeof(s_fb));

    /* ---- body motion: Alma has no arms, so lean, squash, hops, bow
     * wiggle and foot taps carry every gesture. ---- */
    float bob = 0, breathe_rate = 2.0f, lean = 0, hop = 0, bow_wiggle = 0;
    float foot_lift[2] = { 0, 0 };
    switch (mode) {
    case MUSE_MODE_LISTENING:
        /* Leaning toward the sound, bow perked up. */
        bob = sinf(t * 3.0f) * 0.6f;
        lean = 1.2f;
        bow_wiggle = 0.6f + sinf(t * 3.0f) * 0.3f;
        break;
    case MUSE_MODE_THINKING:
        if (working) {
            bob = sinf(t * 4.2f) * 0.5f;
            /* Quick alternating foot taps. */
            foot_lift[0] = fmaxf(0, sinf(t * 11.0f)) * 1.6f;
            foot_lift[1] = fmaxf(0, -sinf(t * 11.0f)) * 1.6f;
        } else {
            bob = sinf(t * 2.4f) * 0.8f;
            lean = sinf(t * 1.3f) * 1.2f;
            /* Head tilt with one foot lifted, in place of a paw to the chin. */
            foot_lift[1] = 2.0f;
        }
        break;
    case MUSE_MODE_SPEAKING:
        bob = sinf(t * 2.5f) * 0.25f - speech.energy * 0.65f;
        lean = (speech.lift[1] - speech.lift[0]) * 0.65f;
        bow_wiggle = sinf(t * 4.0f) * 0.4f + speech.energy * 0.5f;
        foot_lift[0] = speech.lift[0] * 1.5f;
        foot_lift[1] = speech.lift[1] * 1.5f;
        break;
    case MUSE_MODE_ERROR:
        bob = 1.0f;
        lean = sinf(t * 18.0f) * (p->mode_t < 0.6f ? 1.0f : 0.0f);
        break;
    case MUSE_MODE_OFF:
        lean = sinf(t * 12.0f) * 0.8f * fade;
        bow_wiggle = sinf(t * 12.0f) * 1.0f * fade;
        break;
    default:
        bob = sinf(t * 1.8f) * 1.0f;
        bow_wiggle = sinf(t * 1.8f + 0.6f) * 0.3f;
        break;
    }
    if (outfit == ALMA_OUTFIT_WIND || s_alma_wind) {
        lean += 2.5f + sinf(t * 3.0f) * 0.8f;   /* braces against a steady gust */
        bow_wiggle += 1.5f + sinf(t * 10.0f) * 1.2f;
    }
    if (eff_mood == ALMA_MOOD_EXCITED) {
        hop = fabsf(sinf(t * 12.0f)) * 3.5f;
        bow_wiggle += sinf(t * 14.0f) * 0.8f;
    } else if (happy > 0) {
        hop = fabsf(sinf(t * 9.0f)) * 3.0f * happy;
        bow_wiggle += sinf(t * 14.0f) * 1.2f * happy;
    }
    if (eff_mood == ALMA_MOOD_SICK) {
        lean += sinf(t * 5.0f) * 0.6f;
    }
    if (tumbling) {
        /* The tumble: she rolls side to side, squashes, hops, and her bow
         * spins — still the same drop, point and bow visible throughout.
         * Dizzy first, then a happy landing (face override, below). */
        lean += sinf(tumble_t * 12.0f) * 6.0f;
        hop += fabsf(sinf(tumble_t * 9.0f)) * 4.0f;
        bow_wiggle += sinf(tumble_t * 16.0f) * 1.5f;
    }
    if (shaking) {
        /* Shaken hard: a fast wobble that dies away in a second, then she stands
         * there grumpy. Milder than the tumble: no hop, smaller lean. */
        float k = clampf(1.0f - shake_t / 1.2f, 0, 1);
        lean += sinf(shake_t * 26.0f) * 3.2f * k;
        bow_wiggle += sinf(shake_t * 30.0f) * 1.2f * k;
    }
    if (plugging) {
        /* The plug-in surprise: excited little hops and a spinning bow. */
        hop += fabsf(sinf(plug_t * 10.0f)) * 3.0f;
        bow_wiggle += sinf(plug_t * 14.0f) * 1.0f;
    }

    /* Boot: Alma pops up from a squash, then opens her eyes. */
    float boot = mode == MUSE_MODE_BOOT ? clampf(p->mode_t / 1.4f, 0, 1) : 1.0f;
    float pop = mode == MUSE_MODE_BOOT ? clampf(p->mode_t / 0.6f, 0, 1) : 1.0f;
    float squash = 1.0f - (1.0f - pop) * 0.35f + sinf(pop * 3.1416f) * 0.06f;

    float breathe = sinf(t * breathe_rate + 1.0f) * 0.03f;
    avatar_t j;
    j.a = 16.0f * (1 + breathe) * (2.0f - squash) + level * 0.8f;
    j.b = 23.0f * (1 - breathe) * squash;
    j.cx = 32.0f + lean;
    j.cy = 56.5f - j.b + bob * 0.5f - hop;   /* feet stay near the ground */
    j.fa = j.a * 0.66f;
    j.fb = 7.4f * squash;
    j.fx = j.cx + lean * 0.3f;
    j.fy = j.cy - j.b * 0.30f + bob * 0.3f;
    if (mode == MUSE_MODE_SPEAKING) j.fy += speech.nod * 0.8f;

    /* ---- background layers ---- */
    float aura_r = 29.0f + level * 4.0f + sinf(t * 1.5f) * 1.0f;
    float aura_s = (0.75f * boot + level * 0.4f) * fade;
    draw_sky(t, s_alma_sky_min);
    draw_aura(j.cx, j.cy - 3, aura_r, aura_s);
    if (s_alma_clouds) {
        draw_clouds(t, s_alma_clouds);
    }
    if (mode == MUSE_MODE_LISTENING) {
        draw_rings(j.cx, j.fy + 2, t, level, 0.9f);
    } else if (mode == MUSE_MODE_SPEAKING) {
        draw_rings(j.cx, j.fy + 2, t, level, 0.6f);
    }
    draw_shadow(j.cx, 58.5f, 13.0f - hop * 0.8f);

    float spk_speed = working ? 1.8f : mode == MUSE_MODE_THINKING ? 2.8f : mode == MUSE_MODE_LISTENING ? 1.2f
                    : mode == MUSE_MODE_SPEAKING ? 1.5f : 0.6f;
    int spk_count = mode == MUSE_MODE_BOOT ? (int)(boot * 6) : working ? 3 : (int)(6 * fade);
    draw_sparkles(p, j.cx, j.cy, false, spk_speed, spk_count);

    /* ---- feet ---- */
    float base = j.cy + j.b;
    limb_t feet[2];
    feet[0] = (limb_t){ j.cx - 7.0f, base - 0.5f - foot_lift[0] - hop * 0.3f, -0.15f };
    feet[1] = (limb_t){ j.cx + 7.0f, base - 0.5f - foot_lift[1] - hop * 0.3f, 0.15f };

    draw_avatar(&j, feet);

    /* Hats and clothes, under the bow so it always stays on top. */
    draw_alma_clothes(&j, outfit);

    /* The bow sits on the teardrop point, which stays visible above it. */
    draw_bow(j.cx, j.cy - j.b, bow_wiggle, eff_mood == ALMA_MOOD_SAD ? 2 : (eff_mood == ALMA_MOOD_LONELY ? 1 : 0));

    /* ---- face ---- */
    float eye_y = j.fy - 0.5f;
    float eye_dx = j.fa * 0.48f;
    eye_style_t style = EYES_NORMAL;
    float open = 1.0f - blink;
    mouth_t mouth = MOUTH_SMILE;
    float mouth_open = 0;
    float gaze_y = s_eyes.gy;

    switch (mode) {
    case MUSE_MODE_BOOT:
        open = p->mode_t < 0.9f ? 0.0f : clampf((p->mode_t - 0.9f) / 0.3f, 0, 1);
        break;
    case MUSE_MODE_LISTENING:
        style = EYES_WIDE;
        mouth = MOUTH_O;
        break;
    case MUSE_MODE_THINKING:
        open *= working ? 1.0f : 0.85f;
        mouth = working ? MOUTH_SMILE : MOUTH_HMM;
        break;
    case MUSE_MODE_SPEAKING:
        mouth = MOUTH_TALK;
        /* Real audio drives articulation; caption-only replies have a visual
         * speaking rhythm so their mouth no longer stays fixed shut. This
         * avatar keeps the mouth small: muse_speaking.h's 0..1 range is
         * shared with custom avatars, so the scaling stays here. */
        mouth_open = clampf(speech.mouth * (speech.heard_voice ? 2.0f / 3.0f : .5f), 0, .45f);
        if (speech.heard_voice && speech.quiet > .52f) {
            /* A small closed-eye smile softens a genuine pause in speech. */
            style = EYES_HAPPY;
            mouth = MOUTH_GRIN;
            mouth_open = 0;
        } else if (mouth_open > .16f &&
            (!speech.heard_voice || level < speech.energy * .8f)) mouth = MOUTH_O;
        if (speech.eye_wide > .4f) style = EYES_WIDE;
        break;
    case MUSE_MODE_ERROR:
        style = EYES_X;
        mouth = MOUTH_FLAT;
        break;
    case MUSE_MODE_OFF:
        open = clampf((1.0f - p->mode_t / 1.0f) * 1.5f, 0, 1);
        mouth = MOUTH_SMILE;
        break;
    default:
        break;
    }
    /* Mood faces, IDLE only. Night in IDLE closes her eyes peacefully. */
    if (night_idle) {
        open = 0;
    } else switch (eff_mood) {
    case ALMA_MOOD_HUNGRY:
        gaze_y = 0.7f;
        mouth = MOUTH_SAD;
        break;
    case ALMA_MOOD_SLEEPY:
        open *= 0.45f;
        mouth = fracf(t * 0.25f) < 0.35f ? MOUTH_O : MOUTH_SMILE;
        break;
    case ALMA_MOOD_SAD:
        open *= 0.65f;
        mouth = MOUTH_SAD;
        break;
    case ALMA_MOOD_SICK:
        mouth = MOUTH_SAD;
        break;
    case ALMA_MOOD_EXCITED:
        style = EYES_STAR;
        mouth = MOUTH_GRIN;
        break;
    case ALMA_MOOD_LONELY:
        open *= 0.82f;
        mouth = MOUTH_FLAT;
        break;
    default:
        break;
    }
    if (happy > 0.2f && mode != MUSE_MODE_ERROR) {
        style = EYES_HAPPY;
        mouth = MOUTH_GRIN;
    }
    /* Handling reactions override the face for their 2.5 s, in any mode:
     * dizzy X eyes mid-tumble, then a happy landing; star eyes and a big
     * grin for the plug-in surprise. */
    if (shaking) {
        if (shake_t < 1.1f) {          /* dizzy: X eyes, small "oh" mouth */
            style = EYES_X;
            mouth = MOUTH_O;
        } else {                       /* grumbling: half-lidded eyes, flat mouth */
            style = EYES_NORMAL;
            open *= 0.55f;
            mouth = MOUTH_FLAT;
        }
    } else if (tumbling) {
        style = tumble_t < 1.8f ? EYES_X : EYES_HAPPY;
        mouth = tumble_t < 1.8f ? MOUTH_O : MOUTH_GRIN;
    } else if (plugging) {
        style = EYES_STAR;
        mouth = MOUTH_GRIN;
    }

    float gaze_x = s_eyes.gx;
    if (eff_mood == ALMA_MOOD_LONELY) {   /* a wistful look off to the side and down */
        gaze_x = sinf(t * 0.45f) * 0.7f;
        gaze_y = 0.45f;
    }
    if (eff_mood == ALMA_MOOD_SICK) {
        gaze_x = sinf(t * 7.0f) * 0.5f;
        gaze_y = sinf(t * 5.0f) * 0.3f;
    }
    if (mode == MUSE_MODE_SPEAKING) gaze_x = clampf(gaze_x + speech.gaze, -1, 1);
    draw_eye(j.fx - eye_dx, eye_y, open, style, gaze_x, gaze_y, -1);
    draw_eye(j.fx + eye_dx, eye_y, open, style, gaze_x, gaze_y, 1);

    /* Tiny brows for the expressive states. */
    int bl = iround(j.fx - eye_dx), br = iround(j.fx + eye_dx), by = iround(eye_y) - 4;
    if (shaking && shake_t >= 1.1f) {
        /* Grumpy: brows slanting down toward the middle. */
        px(bl - 1, by - 1, C_BROW); px(bl, by, C_BROW);
        px(br, by, C_BROW); px(br + 1, by - 1, C_BROW);
    } else if (eff_mood == ALMA_MOOD_LONELY && !working && mode == MUSE_MODE_IDLE) {
        /* Wistful: inner ends up, outer ends down. */
        px(bl - 1, by, C_BROW); px(bl, by - 1, C_BROW);
        px(br, by - 1, C_BROW); px(br + 1, by, C_BROW);
    } else if (working) {
        /* Busy, not puzzled: brows up a touch. */
        px(bl - 1, by - 1, C_BROW); px(bl, by - 1, C_BROW);
        px(br - 1, by - 1, C_BROW); px(br, by - 1, C_BROW);
    } else if (mode == MUSE_MODE_THINKING) {
        px(bl - 1, by + 1, C_BROW); px(bl, by + 1, C_BROW);
        px(br - 1, by, C_BROW); px(br, by - 1, C_BROW);
    } else if (mode == MUSE_MODE_LISTENING) {
        px(bl - 1, by - 1, C_BROW); px(bl, by - 1, C_BROW);
        px(br - 1, by - 1, C_BROW); px(br, by - 1, C_BROW);
    } else if (mode == MUSE_MODE_SPEAKING) {
        int raise = iround(speech.brow * 2);
        px(bl - 1, by - raise, C_BROW); px(bl, by - raise, C_BROW);
        px(br - 1, by - raise, C_BROW); px(br, by - raise, C_BROW);
    } else if (eff_mood == ALMA_MOOD_SAD) {
        /* Droopy brows, slanting down toward the middle. */
        px(bl - 1, by - 1, C_BROW); px(bl, by, C_BROW);
        px(br, by, C_BROW); px(br + 1, by - 1, C_BROW);
    }

    float blush = 0.55f + happy * 0.45f + (mode == MUSE_MODE_SPEAKING ? 0.15f : 0.0f);
    draw_blush(iround(j.fx - j.fa * 0.72f), iround(eye_y + 2), blush);
    draw_blush(iround(j.fx + j.fa * 0.72f), iround(eye_y + 2), blush);

    draw_mouth(iround(j.fx), iround(eye_y + 3), mouth, mouth_open);

    /* Outfits and mood props, over the face where they belong. */
    draw_alma_look(&j, eye_y, eye_dx, t, outfit, eff_mood, idle);

    /* ---- foreground ---- */
    draw_sparkles(p, j.cx, j.cy, true, spk_speed, spk_count);
    if (shaking && shake_t < 1.4f) {
        draw_dizzy_stars(&j, t);
    }
    if (tumbling || plugging || cheer_t < cheer_dur) {
        /* Extra twinkles around her for the whole reaction. */
        draw_sparkles(p, j.cx, j.cy, true, 2.0f, 6);
    }

    float top = j.cy - j.b;
    if (mode == MUSE_MODE_LISTENING || mode == MUSE_MODE_SPEAKING) {
        draw_waves(j.cx, j.fy + 2, j.a, level, t);
    }
    if (working) {
        draw_keys(j.cx, base - 2.0f, t);
        draw_spinner(j.cx + 16, top + 3, t);
    } else if (mode == MUSE_MODE_THINKING) {
        draw_thought_dots(j.cx + 14, top + 2, t);
    }
    if (happy > 0) {
        draw_hearts(j.cx, top + 1, t, happy);
    }
    if (mode == MUSE_MODE_ERROR) {
        draw_alert(iround(j.cx + 18), iround(top - 1));
    }

}
