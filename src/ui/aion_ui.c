/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Axo (AION) */
/* AION's screens on Pendel's canvas. Pendel's ui.c comes in whole (its fonts, palettes, splash and notices for the
 * update); AION draws its own frames with the same canvas: a header (the world, HOLD, the tape), the scene (each
 * world's living picture, moved by the sound), a footer (the value PUSH + turn sets) and the overlays. */
#define ui_splash pendel_ui_splash
#include "ui.c"
#undef ui_splash

#include "aion_ui.h"
#include "pd_tables.h"

#ifndef AION_VERSION
#define AION_VERSION "dev"
#endif

#define AHEAD_H 30
#define SC0 AHEAD_H                     /* the scene: rows SC0 .. SC1 - 1 */
#define SC1 206
#define FOOT0 SC1

/* ----------------------------------------------------------------------------------------------- colours --- */
typedef struct {
    uint16_t top, mid, bot;            /* the sky's gradient: top, the horizon, the ground / sea */
    uint16_t ink, acc, part, dark;     /* text, the world's accent, its particles, its silhouettes */
} wpal_t;

static const wpal_t WPAL[AI_WORLDS] = {
    { RGB(16, 26, 64), RGB(248, 166, 116), RGB(10, 40, 62), RGB(255, 236, 214), RGB(255, 188, 120), RGB(255, 222, 170), RGB(6, 22, 40) },
    { RGB(3, 3, 12), RGB(24, 20, 58), RGB(10, 8, 24), RGB(222, 224, 255), RGB(150, 136, 255), RGB(226, 230, 255), RGB(2, 2, 8) },
    { RGB(28, 42, 62), RGB(150, 190, 212), RGB(200, 222, 236), RGB(232, 246, 255), RGB(150, 226, 255), RGB(255, 255, 255), RGB(52, 70, 92) },
    { RGB(16, 26, 28), RGB(64, 86, 84), RGB(12, 30, 32), RGB(214, 236, 230), RGB(120, 222, 190), RGB(160, 200, 196), RGB(6, 16, 16) },
    { RGB(70, 16, 2), RGB(190, 70, 10), RGB(20, 2, 0), RGB(255, 236, 200), RGB(255, 196, 70), RGB(255, 170, 60), RGB(30, 6, 0) },
    { RGB(0, 0, 0), RGB(10, 0, 2), RGB(64, 2, 4), RGB(240, 210, 200), RGB(230, 50, 30), RGB(255, 110, 40), RGB(0, 0, 0) },
    { RGB(46, 22, 78), RGB(244, 124, 84), RGB(30, 16, 40), RGB(255, 232, 214), RGB(255, 176, 96), RGB(255, 240, 150), RGB(22, 12, 30) },
    { RGB(0, 0, 6), RGB(10, 10, 34), RGB(4, 4, 16), RGB(220, 230, 255), RGB(150, 182, 255), RGB(236, 240, 255), RGB(0, 0, 0) },
    { RGB(20, 0, 0), RGB(170, 36, 8), RGB(16, 2, 0), RGB(255, 222, 196), RGB(255, 84, 24), RGB(255, 160, 50), RGB(8, 0, 0) },
    { RGB(8, 8, 10), RGB(70, 58, 52), RGB(10, 9, 9), RGB(228, 222, 214), RGB(220, 170, 120), RGB(150, 144, 138), RGB(0, 0, 0) },
    { RGB(92, 138, 214), RGB(255, 226, 170), RGB(220, 196, 210), RGB(255, 252, 240), RGB(255, 214, 110), RGB(255, 248, 214), RGB(40, 48, 86) },
    { RGB(8, 0, 0), RGB(110, 8, 0), RGB(20, 0, 0), RGB(255, 210, 180), RGB(255, 60, 0), RGB(255, 180, 40), RGB(4, 0, 0) },
    { RGB(40, 140, 160), RGB(2, 22, 44), RGB(6, 70, 96), RGB(214, 248, 244), RGB(90, 230, 210), RGB(190, 250, 240), RGB(2, 16, 28) },
    { RGB(6, 8, 20), RGB(70, 30, 60), RGB(10, 10, 22), RGB(240, 230, 255), RGB(255, 120, 60), RGB(80, 220, 255), RGB(3, 4, 10) },
    { RGB(4, 6, 10), RGB(14, 24, 34), RGB(8, 14, 20), RGB(226, 236, 240), RGB(230, 190, 100), RGB(150, 210, 230), RGB(0, 0, 0) },
    { RGB(16, 10, 8), RGB(44, 26, 14), RGB(22, 14, 10), RGB(250, 232, 206), RGB(214, 130, 60), RGB(250, 196, 120), RGB(6, 4, 2) },
    { RGB(10, 4, 26), RGB(34, 16, 60), RGB(16, 8, 38), RGB(236, 226, 255), RGB(150, 110, 255), RGB(140, 240, 220), RGB(0, 0, 0) },
    { RGB(255, 190, 170), RGB(255, 236, 200), RGB(140, 190, 130), RGB(255, 252, 244), RGB(60, 140, 60), RGB(255, 225, 120), RGB(28, 60, 34) },
    { RGB(80, 30, 90), RGB(244, 150, 70), RGB(190, 120, 60), RGB(255, 240, 210), RGB(240, 180, 80), RGB(255, 225, 140), RGB(60, 30, 20) },
    { RGB(6, 40, 70), RGB(0, 4, 16), RGB(2, 14, 34), RGB(200, 230, 240), RGB(80, 150, 200), RGB(150, 220, 240), RGB(0, 2, 8) },
    { RGB(4, 8, 4), RGB(6, 16, 8), RGB(2, 6, 2), RGB(190, 255, 190), RGB(60, 230, 90), RGB(255, 220, 40), RGB(0, 0, 0) },
    { RGB(48, 28, 20), RGB(120, 76, 48), RGB(40, 22, 16), RGB(255, 236, 204), RGB(220, 150, 80), RGB(255, 210, 130), RGB(14, 10, 8) },
    { RGB(2, 0, 0), RGB(60, 4, 0), RGB(14, 0, 0), RGB(255, 220, 190), RGB(255, 70, 10), RGB(255, 190, 50), RGB(0, 0, 0) },
    { RGB(14, 6, 48), RGB(70, 30, 120), RGB(20, 12, 60), RGB(236, 224, 255), RGB(170, 120, 255), RGB(255, 230, 150), RGB(6, 2, 24) },
    { RGB(10, 60, 44), RGB(30, 110, 60), RGB(4, 30, 18), RGB(232, 255, 214), RGB(90, 200, 80), RGB(255, 214, 60), RGB(2, 14, 8) },
};

static inline uint16_t mix565(uint16_t a, uint16_t b, int32_t t)          /* a -> b, t 0..256 */
{
    int32_t ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31, br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
    if (t < 0) t = 0;
    if (t > 256) t = 256;
    return (uint16_t)(((ar + (((br - ar) * t) >> 8)) << 11) | ((ag + (((bg - ag) * t) >> 8)) << 5) |
                      (ab + (((bb - ab) * t) >> 8)));
}
static inline uint16_t add565(uint16_t a, uint16_t b, int32_t t)          /* a + b * t / 256, saturating */
{
    int32_t r = (a >> 11) + (((b >> 11) * t) >> 8), g = ((a >> 5) & 63) + ((((b >> 5) & 63) * t) >> 8);
    int32_t bl = (a & 31) + (((b & 31) * t) >> 8);
    return (uint16_t)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (bl > 31 ? 31 : bl));
}

/* ---------------------------------------------------------------------------------------- the strip's pixels --- */
static int32_t sy0, sy1;              /* the strip being drawn: screen rows sy0 .. sy1 - 1 */
static int32_t cy0 = SC0, cy1 = SC1;  /* the clip (the scene) */

static inline int in_clip(int32_t x, int32_t y)
{
    return (uint32_t)x < (uint32_t)W && y >= sy0 && y < sy1 && y >= cy0 && y < cy1;
}
static inline uint16_t *pix(int32_t x, int32_t y) { return &cv_px[(uint32_t)(y - sy0) * W + (uint32_t)x]; }
static inline void px_set(int32_t x, int32_t y, uint16_t c)
{
    if (in_clip(x, y))
        *pix(x, y) = swap16(c);
}
static inline void px_mix(int32_t x, int32_t y, uint16_t c, int32_t t)
{
    if (in_clip(x, y)) {
        uint16_t *p = pix(x, y);
        *p = swap16(mix565(swap16(*p), c, t));
    }
}
static inline void px_add(int32_t x, int32_t y, uint16_t c, int32_t t)
{
    if (in_clip(x, y) && t > 0) {
        uint16_t *p = pix(x, y);
        *p = swap16(add565(swap16(*p), c, t));
    }
}
/* a soft round glow, added: a (0..256) at the centre, nothing at r */
static void glow(int32_t cx, int32_t cy, int32_t r, uint16_t c, int32_t a)
{
    if (r < 1 || a <= 0 || cy + r < sy0 || cy - r >= sy1)
        return;
    int32_t r2 = r * r, inv = 65536 / r2;
    int32_t ya = cy - r < sy0 ? sy0 : cy - r, yb = cy + r >= sy1 ? sy1 - 1 : cy + r;
    for (int32_t y = ya; y <= yb; y++)
        for (int32_t x = cx - r; x <= cx + r; x++) {
            int32_t d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (d2 < r2) {
                int32_t f = ((r2 - d2) * inv) >> 8;            /* 0..256 */
                px_add(x, y, c, (a * ((f * f) >> 8)) >> 8);
            }
        }
}
/* a solid disc, its edge smoothed */
static void disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    if (cy + r < sy0 || cy - r >= sy1)
        return;
    int32_t r2 = r * r, ro = (r + 1) * (r + 1);
    for (int32_t y = cy - r - 1; y <= cy + r + 1; y++)
        for (int32_t x = cx - r - 1; x <= cx + r + 1; x++) {
            int32_t d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (d2 <= r2)
                px_set(x, y, c);
            else if (d2 < ro)
                px_mix(x, y, c, 256 - (d2 - r2) * 256 / (ro - r2));
        }
}
static void line_a(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c, int32_t a)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int32_t dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy, guard = 600;
    if ((y0 < sy0 && y1 < sy0) || (y0 >= sy1 && y1 >= sy1))
        return;
    while (guard--) {
        px_add(x0, y0, c, a);
        if (x0 == x1 && y0 == y1)
            break;
        int32_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void row_fill(int32_t y, uint16_t c)
{
    if (y >= sy0 && y < sy1 && y >= cy0 && y < cy1) {
        uint16_t s = swap16(c), *p = pix(0, y);
        for (int32_t x = 0; x < W; x++)
            p[x] = s;
    }
}
static inline int32_t isin(uint32_t ph) { return PD_SINE[ph >> 22]; }   /* Q15, coarse: enough for pictures */
static inline int32_t icos(uint32_t ph) { return PD_SINE[(ph + 0x40000000u) >> 22]; }

static uint32_t urs = 0x9E3779B9u;
static inline uint32_t urnd(void)
{
    urs ^= urs << 13;
    urs ^= urs >> 17;
    urs ^= urs << 5;
    return urs;
}
static inline int32_t urn(int32_t n) { return (int32_t)(((urnd() >> 16) * (uint32_t)n) >> 16); }
static inline uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

/* ------------------------------------------------------------------------------------------------ the motes --- */
/* a scene's particles: position and velocity in 1/256 px, a life in frames */
typedef struct {
    int32_t x, y, vx, vy;
    int16_t life, max;
    uint8_t kind, sz;
    int16_t aux;
} mote_t;
#define NMOTE 112
static mote_t mote[NMOTE];
enum { MK_NONE, MK_DOT, MK_STREAK, MK_RIPPLE, MK_FLARE, MK_EMBER, MK_FLY, MK_BIRD, MK_STAR3D, MK_SHOOT, MK_WAVE,
       MK_GLINT };

static mote_t *mote_new(uint8_t kind)
{
    for (unsigned i = 0; i < NMOTE; i++)
        if (mote[i].life <= 0) {
            mote_t *m = &mote[i];
            m->kind = kind;
            m->aux = 0;
            m->sz = 1;
            return m;
        }
    return 0;
}
static unsigned motes_of(uint8_t kind)
{
    unsigned n = 0;
    for (unsigned i = 0; i < NMOTE; i++)
        n += mote[i].life > 0 && mote[i].kind == kind;
    return n;
}

static struct {
    int8_t world;                      /* the scene shown (-1: none yet) */
    uint32_t t;                        /* its time: frames x 256, at the tape's speed (HOLD: still) */
    int32_t sp;                        /* the speed this frame, Q8 */
    uint32_t sparks, muts;
    int16_t hm[W], hm2[W];             /* silhouettes */
    uint16_t star[64];                 /* fixed stars: x | y << 8 */
    uint8_t star_b[64];
    int32_t fade;                      /* the scene's brightness, 0..256 (dips as the world changes) */
} scn = { -1, 0, 256, 0, 0, { 0 }, { 0 }, { 0 }, { 0 }, 256 };

/* the tape's speed, Q8, for semitones -12 .. +7 (2^(n/12)) */
static const uint16_t TAPE_SP[20] = { 128, 136, 144, 152, 161, 171, 181, 192, 203, 215, 228, 242, 256, 271, 287,
                                      304, 323, 342, 362, 384 };

static void hills(int16_t *h, int32_t base, int32_t amp, uint32_t seed)
{
    uint32_t a = hash32(seed), b = hash32(seed + 1u), c = hash32(seed + 2u);
    for (int32_t x = 0; x < W; x++) {
        int32_t v = isin((uint32_t)x * (a % 9000000u + 6000000u) + a) * 3 + isin((uint32_t)x * (b % 25000000u + 14000000u) + b) * 2 +
                    isin((uint32_t)x * (c % 60000000u + 40000000u) + c);
        h[x] = (int16_t)(base - (((v / 6) * amp) >> 15));       /* amp: pixels */
    }
}
static void peaks(int16_t *h, int32_t base, uint32_t seed)          /* mountains: a few triangles */
{
    for (int32_t x = 0; x < W; x++)
        h[x] = (int16_t)SC1;
    for (unsigned k = 0; k < 7; k++) {
        uint32_t r = hash32(seed * 7u + k);
        int32_t cx = (int32_t)(r % 280u) - 20, top = base - 20 - (int32_t)((r >> 9) % 56u), slope = 2 + (int32_t)((r >> 17) % 3u);
        for (int32_t x = 0; x < W; x++) {
            int32_t y = top + (x > cx ? x - cx : cx - x) * slope / 2;
            if (y < h[x])
                h[x] = (int16_t)y;
        }
    }
}

static void scene_start(unsigned w, uint32_t seed)
{
    scn.world = (int8_t)w;
    for (unsigned i = 0; i < NMOTE; i++)
        mote[i].life = 0;
    for (unsigned i = 0; i < 64; i++) {
        uint32_t r = hash32(seed * 131u + i);
        int32_t y = SC0 + 2 + (int32_t)((r >> 8) % (uint32_t)(w == 7 ? SC1 - SC0 - 4 : 110));
        scn.star[i] = (uint16_t)((r % 240u) | (uint32_t)y << 8);
        scn.star_b[i] = (uint8_t)(40 + (r >> 24) % 200u);
    }
    switch (w) {
    case 1: hills(scn.hm, SC1 - 16, 10, seed); break;
    case 2: peaks(scn.hm, 170, seed); break;
    case 6:
        hills(scn.hm2, 160, 12, seed + 9u);
        hills(scn.hm, 182, 14, seed);
        break;
    case 8:                                                 /* a broken skyline */
        for (int32_t x = 0; x < W; x++) {
            uint32_t r = hash32(seed + (uint32_t)(x / 14));
            scn.hm[x] = (int16_t)(148 + (int32_t)(r % 40u) + (int32_t)(hash32(seed * 3u + (uint32_t)x) % 5u));
        }
        break;
    case 9: hills(scn.hm, 180, 8, seed); break;
    case 10:                                                /* two banks of cloud */
        hills(scn.hm2, 158, 14, seed + 9u);
        hills(scn.hm, 180, 16, seed);
        break;
    case 11:                                                /* black teeth of rock */
        for (int32_t x = 0; x < W; x++) {
            int32_t u = (x + (int32_t)(hash32(seed + (uint32_t)(x / 24)) % 9u)) % 24;
            scn.hm[x] = (int16_t)(176 + (u < 12 ? 12 - u : u - 12) * 2);
        }
        break;
    case 12: hills(scn.hm, 188, 7, seed); break;            /* the sea floor */
    case 13:                                                /* towers */
        for (int32_t x = 0; x < W; x++)
            scn.hm[x] = (int16_t)(92 + (int32_t)(hash32(seed + (uint32_t)(x / 18)) % 90u) + (x % 18 > 14 ? 40 : 0));
        break;
    default: break;
    }
}

/* the step: once a frame, whatever is drawn */
typedef struct { int16_t x, y; uint32_t born; } ring_t;
static ring_t ring[8];
static unsigned ring_i;
/* a thin circle, added */
static void circle_a(int32_t cx, int32_t cy, int32_t r, uint16_t c, int32_t a)
{
    int32_t n = 24 + r * 5;
    for (int32_t i = 0; i < n; i++) {
        uint32_t ph = (uint32_t)i * (0xFFFFFFFFu / (uint32_t)n);
        px_add(cx + ((isin(ph + 0x40000000u) * r) >> 15), cy + ((isin(ph) * r) >> 15), c, a);
    }
}

/* the last notes struck, newest first: what the pictures of the four newest worlds are drawn from */
#define NHIT 16
static struct { int32_t x, y, age; } nhit[NHIT];

static int32_t nh_glow(int i, int32_t frames) { return nhit[i].age < frames ? 256 - nhit[i].age * 256 / frames : 0; }

static void halo(int32_t cx, int32_t cy, int32_t r, uint16_t c, int32_t a)
{
    for (int32_t k = 0, n = 24 + r; k < n; k++) {
        uint32_t an = (uint32_t)k * (0xFFFFFFFFu / (uint32_t)n);
        px_add(cx + ((isin(an + 0x40000000u) * r) >> 15), cy + ((isin(an) * r) >> 15), c, a);
    }
}

static void scene_step(const ai_state_t *s, const wpal_t *p)
{
    int32_t sp = scn.sp;
    uint32_t w = (uint32_t)scn.world;
    int new_spark = s->sparks != scn.sparks;
    int32_t gust = s->gust;
    scn.sparks = s->sparks;
    (void)p;
    for (int i = 0; i < NHIT; i++)
        if (nhit[i].age < 10000)
            nhit[i].age += sp > 0;
    if (new_spark) {
        for (int i = NHIT - 1; i > 0; i--)
            nhit[i] = nhit[i - 1];
        nhit[0].x = s->spark_x;
        nhit[0].y = s->spark_y;
        nhit[0].age = 0;
    }
    /* move */
    for (unsigned i = 0; i < NMOTE; i++) {
        mote_t *m = &mote[i];
        if (m->life <= 0)
            continue;
        m->x += (m->vx * sp) >> 8;
        m->y += (m->vy * sp) >> 8;
        if (sp)
            m->life--;
        if (m->kind == MK_STAR3D) {                       /* the stars come at you: z in aux */
            m->aux = (int16_t)(m->aux - ((3 * sp) >> 8));
            if (m->aux < 8)
                m->life = 0;
        }
        if (m->x < -60 * 256 || m->x > 300 * 256 || m->y > (SC1 + 40) * 256 || m->y < (SC0 - 60) * 256)
            m->life = 0;
    }
    if (!sp)
        return;
    /* spawn */
    switch (w) {
    case 0:                                                /* HALCYON: the sea's glints, slow swells */
        if (motes_of(MK_WAVE) < 26) {
            mote_t *m = mote_new(MK_WAVE);
            if (m) {
                m->x = urn(240) * 256;
                m->y = (134 + urn(SC1 - 136)) * 256;
                m->vx = (urn(2) ? 1 : -1) * (40 + urn(60));
                m->vy = 0;
                m->life = m->max = (int16_t)(60 + urn(120));
                m->sz = (uint8_t)(6 + urn(22));
            }
        }
        if (new_spark)
            for (int k = 0; k < 5; k++) {
                mote_t *m = mote_new(MK_GLINT);
                if (m) {
                    m->x = (96 + urn(48)) * 256;
                    m->y = (132 + urn(60)) * 256;
                    m->vx = m->vy = 0;
                    m->life = m->max = (int16_t)(10 + urn(20));
                }
            }
        break;
    case 1:                                                /* NYX: the wind's streaks */
        if ((int32_t)motes_of(MK_STREAK) < 6 + (gust >> 12) && urn(4) == 0) {
            mote_t *m = mote_new(MK_STREAK);
            if (m) {
                m->x = -40 * 256;
                m->y = (SC0 + 20 + urn(150)) * 256;
                m->vx = 300 + (gust >> 5) + urn(300);
                m->vy = urn(40) - 20;
                m->life = m->max = 200;
                m->sz = (uint8_t)(20 + urn(40));
            }
        }
        break;
    case 2:                                                /* BOREAS: snow */
        if (motes_of(MK_DOT) < 70) {
            mote_t *m = mote_new(MK_DOT);
            if (m) {
                m->x = (urn(300) - 60) * 256;
                m->y = (SC0 - 4) * 256;
                m->vx = 60 + (gust >> 6) + urn(120);
                m->vy = 90 + urn(160);
                m->life = m->max = 400;
                m->sz = (uint8_t)(1 + (urn(5) == 0));
            }
        }
        break;
    case 3:                                                /* LETHE: rain, and where it lands */
        for (int k = 0; k < 2; k++)
            if ((int32_t)motes_of(MK_STREAK) < 40 + (gust >> 11)) {
                mote_t *m = mote_new(MK_STREAK);
                if (m) {
                    m->x = (urn(260)) * 256;
                    m->y = (SC0 - 6) * 256;
                    m->vx = -120;
                    m->vy = 1400 + urn(500);
                    m->max = 0;
                    m->aux = (int16_t)(150 + urn(SC1 - 152));     /* where it meets the water */
                    m->life = 200;
                    m->sz = 7;
                }
            }
        for (unsigned i = 0; i < NMOTE; i++) {
            mote_t *m = &mote[i];
            if (m->life > 0 && m->kind == MK_STREAK && (m->y >> 8) >= m->aux) {
                m->kind = MK_RIPPLE;
                m->vx = m->vy = 0;
                m->life = m->max = (int16_t)(26 + urn(16));
                m->sz = 0;
            }
        }
        if (new_spark) {
            mote_t *m = mote_new(MK_RIPPLE);
            if (m) {
                m->x = (s->spark_x * 220 / 255 + 10) * 256;
                m->y = (154 + urn(44)) * 256;
                m->vx = m->vy = 0;
                m->life = m->max = 70;
                m->sz = 1;                                 /* a pluck: wider, in the accent */
            }
        }
        break;
    case 4:                                                /* HYPERION: flares from the sun, sparks of fire */
        if (new_spark)
            for (int k = 0; k < 6; k++) {
                mote_t *m = mote_new(MK_FLARE);
                if (m) {
                    uint32_t a = urnd();
                    m->x = (120 * 256) + (icos(a) >> 2) * 1;
                    m->y = (118 * 256) + (isin(a) >> 2) * 1;
                    m->vx = icos(a) >> 6;
                    m->vy = isin(a) >> 6;
                    m->life = m->max = (int16_t)(30 + urn(40));
                }
            }
        if (motes_of(MK_EMBER) < 14 && urn(3) == 0) {
            mote_t *m = mote_new(MK_EMBER);
            if (m) {
                m->x = urn(240) * 256;
                m->y = (SC1 + 2) * 256;
                m->vx = urn(80) - 40;
                m->vy = -(200 + urn(200) + (gust >> 6));
                m->life = m->max = (int16_t)(80 + urn(80));
            }
        }
        break;
    case 5:                                                /* TARTARUS: embers rising from below */
        if (motes_of(MK_EMBER) < 34 && urn(2) == 0) {
            mote_t *m = mote_new(MK_EMBER);
            if (m) {
                m->x = (20 + urn(200)) * 256;
                m->y = (SC1 + 2) * 256;
                m->vx = urn(60) - 30;
                m->vy = -(60 + urn(130));
                m->life = m->max = (int16_t)(160 + urn(200));
                m->aux = (int16_t)urn(1000);
            }
        }
        break;
    case 6:                                                /* HESPERIDES: fireflies, birds as they sing */
        if (motes_of(MK_FLY) < 16) {
            mote_t *m = mote_new(MK_FLY);
            if (m) {
                m->x = urn(240) * 256;
                m->y = (130 + urn(70)) * 256;
                m->vx = m->vy = 0;
                m->life = m->max = (int16_t)(300 + urn(400));
                m->aux = (int16_t)urn(30000);
            }
        }
        if (new_spark && s->weather == AI_W_BIRDS && motes_of(MK_BIRD) < 5) {
            mote_t *m = mote_new(MK_BIRD);
            if (m) {
                int right = s->spark_x > 127;
                m->x = (right ? 250 : -10) * 256;
                m->y = (SC0 + 20 + urn(70)) * 256;
                m->vx = right ? -(300 + urn(200)) : 300 + urn(200);
                m->vy = urn(60) - 30;
                m->life = m->max = 400;
                m->aux = (int16_t)urn(1000);
            }
        }
        break;
    case 7:                                                /* ASTERION: flying through the stars */
        for (int k = 0; k < 2; k++)
            if (motes_of(MK_STAR3D) < 70) {
                mote_t *m = mote_new(MK_STAR3D);
                if (m) {
                    m->x = (urn(512) - 256) * 256;
                    m->y = (urn(512) - 256) * 256;
                    m->vx = m->vy = 0;
                    m->aux = (int16_t)(200 + urn(56));
                    m->life = m->max = 1000;
                }
            }
        if (new_spark) {
            mote_t *m = mote_new(MK_SHOOT);
            if (m) {
                m->x = (s->spark_x * 200 / 255 + 20) * 256;
                m->y = (SC0 + 10 + urn(90)) * 256;
                m->vx = -(500 + urn(500));
                m->vy = 250 + urn(250);
                m->life = m->max = 24;
            }
        }
        break;
    case 8:                                                /* ARMAGEDDON: embers, and what falls */
        if (motes_of(MK_EMBER) < 30 && urn(2) == 0) {
            mote_t *m = mote_new(MK_EMBER);
            if (m) {
                m->x = urn(240) * 256;
                m->y = (SC1 - 20) * 256;
                m->vx = urn(120) - 60;
                m->vy = -(120 + urn(220));
                m->life = m->max = (int16_t)(90 + urn(120));
                m->aux = (int16_t)urn(1000);
            }
        }
        if (new_spark || urn(40) == 0) {
            mote_t *m = mote_new(MK_SHOOT);
            if (m) {
                m->x = (60 + urn(200)) * 256;
                m->y = (SC0 + urn(30)) * 256;
                m->vx = -(400 + urn(400));
                m->vy = 500 + urn(400);
                m->life = m->max = 36;
            }
        }
        break;
    case 9:                                                /* ESCHATON: ash coming down */
        if (motes_of(MK_DOT) < 60 && urn(2) == 0) {
            mote_t *m = mote_new(MK_DOT);
            if (m) {
                m->x = urn(240) * 256;
                m->y = (SC0 - 4) * 256;
                m->vx = urn(60) - 30;
                m->vy = 40 + urn(90);
                m->life = m->max = 800;
                m->sz = (uint8_t)(1 + (urn(6) == 0));
            }
        }
        break;
    case 10:                                               /* ELYSIUM: light rising, a glint a pluck */
        if (motes_of(MK_DOT) < 28 && urn(3) == 0) {
            mote_t *m = mote_new(MK_DOT);
            if (m) {
                m->x = urn(240) * 256;
                m->y = (SC1 - 10) * 256;
                m->vx = urn(40) - 20;
                m->vy = -(40 + urn(80));
                m->life = m->max = 500;
                m->sz = (uint8_t)(1 + (urn(5) == 0));
            }
        }
        if (new_spark) {
            mote_t *m = mote_new(MK_GLINT);
            if (m) {
                m->x = (s->spark_x * 220 / 255 + 10) * 256;
                m->y = (SC0 + 130 - s->spark_y * 100 / 255) * 256;
                m->vx = m->vy = 0;
                m->life = m->max = 40;
            }
        }
        break;
    case 11:                                               /* GEHENNA: sparks off the fire */
        if (motes_of(MK_EMBER) < 34 && urn(2) == 0) {
            mote_t *m = mote_new(MK_EMBER);
            if (m) {
                m->x = urn(240) * 256;
                m->y = (SC1 - 30) * 256;
                m->vx = urn(160) - 80;
                m->vy = -(180 + urn(260));
                m->life = m->max = (int16_t)(60 + urn(90));
                m->aux = (int16_t)urn(1000);
            }
        }
        break;
    case 12:                                               /* ATLANTIS: bubbles */
        if (motes_of(MK_DOT) < 24 && (new_spark || urn(6) == 0)) {
            mote_t *m = mote_new(MK_DOT);
            if (m) {
                m->x = urn(240) * 256;
                m->y = (SC1 - 14) * 256;
                m->vx = urn(50) - 25;
                m->vy = -(90 + urn(140));
                m->life = m->max = 360;
                m->sz = (uint8_t)(1 + (urn(4) == 0));
            }
        }
        break;
    case 13:                                               /* PROMETHEUS: rain */
        if (urn(2) == 0) {
            mote_t *m = mote_new(MK_DOT);
            if (m) {
                m->x = urn(260) * 256;
                m->y = SC0 * 256;
                m->vx = -200;
                m->vy = 1300 + urn(500);
                m->life = m->max = 36;
                m->sz = 1;
            }
        }
        break;
    case 15:                                               /* HEPHAESTUS: a ring a strike */
        if (new_spark) {
            ring[ring_i] = (ring_t){ (int16_t)(30 + s->spark_x * 180 / 255), (int16_t)(170 - s->spark_y * 100 / 255), scn.t };
            ring_i = (ring_i + 1u) % 8u;
        }
        break;
    case 17:                                               /* BLOOM: pollen */
        if (motes_of(MK_DOT) < 22 && (new_spark || urn(8) == 0)) {
            mote_t *m = mote_new(MK_DOT);
            if (m) {
                m->x = urn(240) * 256;
                m->y = (SC0 + 40 + urn(130)) * 256;
                m->vx = urn(120) - 60;
                m->vy = -(20 + urn(60));
                m->life = m->max = 260;
                m->sz = 1;
            }
        }
        break;
    default:
        break;
    }
}

/* the background of a row: the sky, the horizon, the ground */
static uint16_t sky(const wpal_t *p, int32_t y, int32_t hor)
{
    if (y < hor)
        return mix565(p->top, p->mid, (y - SC0) * 256 / (hor - SC0));
    return mix565(p->mid, p->bot, (y - hor) * 256 / (SC1 - hor + 1) * 3 / 2 + 40);
}

static void draw_motes(const ai_state_t *s, const wpal_t *p, int32_t fade)
{
    uint32_t t = scn.t;
    for (unsigned i = 0; i < NMOTE; i++) {
        mote_t *m = &mote[i];
        if (m->life <= 0)
            continue;
        int32_t x = m->x >> 8, y = m->y >> 8, age = m->max ? (m->max - m->life) * 256 / m->max : 0;
        if (y + 40 < sy0 || y - 40 >= sy1)
            continue;
        int32_t life_a = m->max ? (age < 40 ? age * 6 : (256 - age) * 256 / 216) : 256;  /* in, then out */
        life_a = (life_a * fade) >> 8;
        switch (m->kind) {
        case MK_DOT:
            px_add(x, y, p->part, 220 * fade >> 8);
            if (m->sz > 1) {
                px_add(x + 1, y, p->part, 160 * fade >> 8);
                px_add(x, y + 1, p->part, 160 * fade >> 8);
                px_add(x + 1, y + 1, p->part, 100 * fade >> 8);
            }
            break;
        case MK_STREAK:
            if (scn.world == 3)
                line_a(x, y, x + 1, y - m->sz, p->part, 70 * fade >> 8);
            else
                for (int32_t k = 0; k < m->sz; k++)
                    px_add(x - k, y, p->part, (life_a * (m->sz - k) / m->sz) * (30 + (s->gust >> 9)) >> 8);
            break;
        case MK_RIPPLE: {
            int32_t rx = 5 + age * (m->sz ? 26 : 14) / 256, ry = rx / 3 + 1;
            int32_t a = (age < 30 ? age * 8 : 256 - age) * (m->sz ? 170 : 80) / 256;
            for (uint32_t q = 0; q < 64; q++) {
                uint32_t ph = q * 67108864u;                       /* 2^32 / 64 */
                px_add(x + (icos(ph) * rx >> 15), y + (isin(ph) * ry >> 15), m->sz ? p->acc : p->part, a * fade >> 8);
            }
            break;
        }
        case MK_FLARE:
            glow(x, y, 4, p->acc, life_a);
            px_add(x, y, p->ink, life_a);
            break;
        case MK_EMBER: {
            int32_t wig = isin((uint32_t)(t * 40u + (uint32_t)m->aux * 4000000u)) >> 13;
            int32_t a = life_a * (scn.world == 5 ? 230 : 200) >> 8;
            px_add(x + wig, y, p->part, a);
            if (scn.world == 5)
                glow(x + wig, y, 3, p->acc, a >> 2);
            break;
        }
        case MK_FLY: {
            uint32_t ph = (uint32_t)m->aux * 140000u + t * 9000u;
            int32_t fx = x + (isin(ph) >> 11), fy = y + (icos(ph * 3u / 2u) >> 12);
            int32_t blink = (isin(ph * 5u) + 32768) >> 8;
            glow(fx, fy, 4, p->part, (blink * life_a) >> 9);
            px_add(fx, fy, p->part, (blink * life_a) >> 8);
            break;
        }
        case MK_BIRD: {
            int32_t flap = isin((uint32_t)(t * 600u + (uint32_t)m->aux * 3000000u)) >> 13;   /* -4..4 */
            uint16_t c = p->dark;
            int32_t dir = m->vx < 0 ? -1 : 1;
            for (int32_t k = 0; k < 6; k++) {
                int32_t yy = y - (flap * k) / 6 + k / 3;
                px_mix(x - k, yy, c, 230);
                px_mix(x + k, yy, c, 230);
            }
            px_mix(x + dir, y - 1, c, 230);
            break;
        }
        case MK_STAR3D: {
            int32_t z = m->aux;
            int32_t sx = 120 + (m->x >> 8) * 48 / z, sy = 118 + (m->y >> 8) * 48 / z;
            int32_t b = (256 - z) * fade >> 8;
            if (sx < 0 || sx >= W || sy < SC0 || sy >= SC1) {
                m->life = 0;
                break;
            }
            px_add(sx, sy, p->part, b);
            if (z < 70) {
                px_add(sx + 1, sy, p->part, b >> 1);
                px_add(sx, sy + 1, p->part, b >> 1);
            }
            break;
        }
        case MK_SHOOT:
            for (int32_t k = 0; k < 18; k++)                       /* the tail, behind it */
                px_add(x - m->vx * k / 600, y - m->vy * k / 600, p->part, life_a * (18 - k) / 18);
            break;
        case MK_WAVE: {
            int32_t a = (life_a * (40 + (s->gust >> 8))) >> 8;
            for (int32_t k = 0; k < m->sz; k++)
                px_add(x + k, y, p->part, a * (m->sz - (k > m->sz / 2 ? k : m->sz - k)) / m->sz);
            break;
        }
        case MK_GLINT:
            glow(x, y, 3, p->part, life_a);
            break;
        default:
            break;
        }
    }
}

/* ---------------- every note, seen: what the first seventeen worlds do when one is struck ------------------------ */
static void oval(int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint16_t c, int32_t a)
{
    for (int32_t k = 0, n = 24 + rx; k < n; k++) {
        uint32_t an = (uint32_t)k * (0xFFFFFFFFu / (uint32_t)n);
        int32_t x = cx + ((isin(an + 0x40000000u) * rx) >> 15), y = cy + ((isin(an) * ry) >> 15);
        px_add(x, y, c, a);
        px_add(x, y + 1, c, a);
    }
}

static void rays(int32_t cx, int32_t cy, int32_t n, int32_t r0, int32_t r1, uint32_t turn, uint16_t c, int32_t a)
{
    for (int32_t k = 0; k < n; k++) {
        uint32_t an = (uint32_t)k * (0xFFFFFFFFu / (uint32_t)n) + turn;
        line_a(cx + ((isin(an + 0x40000000u) * r0) >> 15), cy + ((isin(an) * r0) >> 15),
               cx + ((isin(an + 0x40000000u) * r1) >> 15), cy + ((isin(an) * r1) >> 15), c, a);
    }
}

static void react_draw(unsigned w, const wpal_t *p, int32_t fade, int32_t ya, int32_t yb)
{
    for (int i = 3; i >= 0; i--) {                       /* the last four, oldest underneath */
        int32_t age = nhit[i].age, life = 80;
        if (age >= life)
            continue;
        int32_t g = nh_glow(i, life), a = g * fade >> 8;
        int32_t nx = 16 + nhit[i].x * 208 / 255, ny = 170 - nhit[i].y * 120 / 255;
        uint32_t h = hash32((uint32_t)(nhit[i].x * 977 + nhit[i].y * 131) + 7u);
        switch (w) {
        case 0:                                          /* HALCYON: rings on the sea, the sun swells */
            for (int32_t k = 0; k < 3; k++)
                oval(nx, 150 + ny / 5, 4 + age - k * 9 > 0 ? 4 + age - k * 9 : 1, (4 + age - k * 9) / 4 + 1, p->ink, a);
            glow(120, 120, 34 + age / 2, p->part, a / 2);
            break;
        case 1:                                          /* NYX: a star is born, joined to the last */
            if (i < 3 && nhit[i + 1].age < 160)
                line_a(nx, ny, 16 + nhit[i + 1].x * 208 / 255, 170 - nhit[i + 1].y * 120 / 255, p->acc, a);
            glow(nx, ny, 18, p->part, a);
            rays(nx, ny, 4, 0, 6 + g / 14, 0, p->ink, a);
            disc(nx, ny, 2, mix565(0, p->ink, a));
            break;
        case 2:                                          /* BOREAS: an aurora curtain falls */
            for (int32_t k = -22; k <= 22; k += 2) {
                int32_t top = SC0 + 8 + (isin((uint32_t)(nx + k) * 90000000u + (uint32_t)age * 60000000u) >> 12);
                int32_t len = 50 + nhit[i].y / 5 - (k < 0 ? -k : k);
                uint16_t c = (h & 1u) ? RGB(80, 255, 170) : RGB(170, 110, 255);
                line_a(nx + k, top, nx + k + 6, top + len, c, a * 3 / 4);
                line_a(nx + k + 1, top, nx + k + 7, top + len, c, a / 2);
            }
            break;
        case 3:                                          /* LETHE: a lantern set on the water */
            for (int32_t k = 0; k < 3; k++)
                oval(nx, 172, 6 + age + k * 10, (6 + age + k * 10) / 5, p->acc, a * (3 - k) / 3);
            glow(nx, 168 - age / 4, 20, RGB(255, 190, 100), a);
            disc(nx, 168 - age / 4, 4, mix565(0, RGB(255, 220, 150), a));
            break;
        case 4:                                          /* HYPERION: the sun throws a shell of fire */
            halo(120, 100, 30 + age * 2, p->part, a);
            halo(120, 100, 27 + age * 2, p->acc, a);
            rays(120, 100, 9, 34 + age, 50 + age * 2, h, p->ink, a);
            break;
        case 5:                                          /* TARTARUS: the ground spouts */
            glow(nx, SC1 - 6, 44, p->acc, a);
            for (int32_t k = 0; k < 28; k++) {
                uint32_t q = hash32(h + (uint32_t)k);
                int32_t vx = (int32_t)(q % 21u) - 10, vy = 40 + (int32_t)((q >> 8) % 36u);
                int32_t px = nx + vx * age / 14, py = SC1 - 6 - vy * age / 12 + age * age / 24;
                disc(px, py, 1 + (k & 1), mix565(0, (k & 3) ? p->part : p->ink, a));
            }
            break;
        case 6:                                          /* HESPERIDES: a golden apple rises */
            glow(nx, 176 - age, 22, p->part, a);
            disc(nx, 176 - age, 5, mix565(0, RGB(255, 205, 60), a));
            disc(nx - 1, 175 - age, 2, mix565(0, RGB(255, 248, 200), a));
            line_a(nx, 171 - age, nx + 4, 167 - age, RGB(120, 200, 90), a);
            break;
        case 7:                                          /* ASTERION: a supernova */
            glow(nx, ny, 16 + age / 3, p->part, a);
            rays(nx, ny, 12, age / 3, 5 + age, h, p->ink, a);
            halo(nx, ny, 2 + age, p->acc, a);
            break;
        case 8:                                          /* ARMAGEDDON: lightning into the city */
            if (age < 24) {
                int32_t lx = nx, ly = SC0;
                for (int32_t k = 1; k <= 8; k++) {
                    int32_t qx = nx + (int32_t)(hash32(h + (uint32_t)k) % 29u) - 14, qy = SC0 + k * 16;
                    for (int32_t d = -1; d <= 1; d++)
                        line_a(lx + d, ly, qx + d, qy, d ? p->part : p->ink, (24 - age) * 10 * fade >> 8);
                    lx = qx;
                    ly = qy;
                }
            }
            glow(nx, 158, 20 + age / 2, p->part, a);
            break;
        case 9:                                          /* ESCHATON: the black sun flares and shakes the sky */
            glow(120, 100, 56 + age / 2, p->part, a);
            rays(120, 100, 11, 30, 60 + g / 3, h, p->part, a);
            rays(120, 100, 11, 30, 52 + g / 4, h + 40000000u, p->ink, a);
            halo(120, 100, 30 + age * 2, p->ink, a);
            disc(120, 100, 28, 0);
            break;
        case 10:                                         /* ELYSIUM: a shaft of light onto the clouds */
            for (int32_t k = -7; k <= 7; k++)
                line_a(120 + k / 3, 66, nx + k, 172, p->part, a * (8 - (k < 0 ? -k : k)) / 10);
            oval(nx, 170, 4 + age / 2, 2 + age / 8, p->ink, a);
            rays(nx, ny, 8, 3, 6 + g / 24, (uint32_t)age * 20000000u, p->ink, a);
            break;
        case 11: {                                       /* GEHENNA: a pillar of fire */
            int32_t top = 60 + age;
            for (int32_t k = -9; k <= 9; k++)
                line_a(nx + k, SC1 - 4, nx + k / 2 + (isin((uint32_t)(k + age) * 300000000u) >> 13), top + (k < 0 ? -k : k) * 4,
                       (k > -4 && k < 4) ? p->ink : p->part, a * (10 - (k < 0 ? -k : k)) / 10);
            glow(nx, top + 10, 26, p->part, a);
            break;
        }
        case 12:                                         /* ATLANTIS: the temple tolls, a great bubble rises */
            oval(99, 134, 10 + age * 2, 6 + age, p->acc, a);
            glow(nx, 180 - age * 3 / 2, 20, p->acc, a);
            halo(nx, 180 - age * 3 / 2, 9, p->ink, a);
            disc(nx - 3, 177 - age * 3 / 2, 2, mix565(0, p->ink, a));
            break;
        case 13:                                         /* PROMETHEUS: a searchlight from the roofs */
            for (int32_t k = -10; k <= 10; k++)
                line_a(nx, 176, nx + (int32_t)(h % 121u) - 60 + k, SC0, p->ink, a * (11 - (k < 0 ? -k : k)) / 22);
            glow(nx, 176, 18, p->part, a);
            break;
        case 14: {                                       /* CHRONOS: a wave through the orbits */
            uint32_t an = (uint32_t)nhit[i].y * 16843009u;
            int32_t r = 14 + nhit[i].y * 70 / 255;
            halo(120, 118, 6 + age * 2, p->ink, a);
            glow(120 + ((isin(an + 0x40000000u) * r) >> 15), 118 + ((isin(an) * r) >> 15), 20, p->part, a);
            disc(120 + ((isin(an + 0x40000000u) * r) >> 15), 118 + ((isin(an) * r) >> 15), 3 + g / 60, mix565(0, p->part, a));
            break;
        }
        case 16:                                         /* AETHER: a cloud bursts and spirals away */
            glow(nx, ny, 24, p->part, a);
            for (int32_t k = 0; k < 24; k++) {
                uint32_t an = (uint32_t)k * 178956970u + (uint32_t)age * 30000000u;
                int32_t r = 3 + age * (2 + k % 3) / 4;
                disc(nx + ((isin(an + 0x40000000u) * r) >> 15), ny + ((isin(an) * r) >> 15), 1, mix565(0, (k & 1) ? p->ink : p->acc, a));
            }
            break;
        case 17: {                                       /* BLOOM: a great flower opens where the note fell */
            static const uint16_t C[4] = { RGB(240, 60, 130), RGB(150, 80, 220), RGB(255, 130, 40), RGB(60, 150, 240) };
            int32_t r = age < 24 ? 2 + age / 2 : 14;
            if (age > 56)
                r = 14 * (80 - age) / 24;
            for (int32_t k = 0; k < 6; k++) {
                uint32_t an = (uint32_t)k * 715827882u + h + (uint32_t)age * 8000000u;
                disc(nx + ((isin(an + 0x40000000u) * r) >> 15), ny + ((isin(an) * r) >> 15), r / 2 + 1, mix565(0, C[h & 3u], fade));
            }
            disc(nx, ny, r / 3 + 1, mix565(0, RGB(255, 225, 90), fade));
            break;
        }
        default:
            break;                                       /* HEPHAESTUS and the newest have their own */
        }
    }
    (void)ya;
    (void)yb;
}

/* one strip of the scene */
static void draw_scene(const ai_state_t *s, int32_t fade)
{
    unsigned w = (unsigned)scn.world;
    const wpal_t *p = &WPAL[w];
    int32_t y, x;
    uint32_t t = scn.t;
    int32_t ya = sy0 > SC0 ? sy0 : SC0, yb = sy1 < SC1 ? sy1 : SC1;
    int32_t drone = s->drone, pads = s->pads;
    switch (w) {
    case 0: {                                                    /* HALCYON */
        int32_t hor = 132, rise = 12 + (isin(t * 2000u) >> 12);
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(p->dark, sky(p, y, hor), fade));
        cy1 = hor;
        glow(120, hor - rise, 58, p->acc, (70 + (pads >> 8)) * fade >> 8);
        disc(120, hor - rise, 18, mix565(p->dark, p->part, fade));
        cy1 = SC1;
        for (y = hor > ya ? hor : ya; y < yb; y++) {               /* the sun's path on the water */
            int32_t wd = 6 + (y - hor) / 3;
            for (x = 120 - wd; x <= 120 + wd; x++)
                if ((hash32((uint32_t)(x + y * 240) ^ (t >> 10)) & 7u) == 0u)
                    px_add(x, y, p->part, (150 - (y - hor)) * fade >> 8);
        }
        break;
    }
    case 1: {                                                    /* NYX */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, SC1 - 10), fade));
        for (unsigned i = 0; i < 64; i++) {
            int32_t sx = scn.star[i] & 255, syy = scn.star[i] >> 8;
            int32_t tw = (isin(t * (2000u + i * 97u) + i * 0x9E3779B9u) + 32768) >> 8;
            px_add(sx, syy, p->part, (scn.star_b[i] * (64 + (tw * 3 >> 2)) >> 8) * fade >> 8);
        }
        disc(184, 66, 15, mix565(p->top, RGB(236, 234, 212), fade));
        disc(191, 62, 14, mix565(0, sky(p, 62, SC1 - 10), fade));
        glow(184, 66, 30, p->acc, 30 * fade >> 8);
        for (y = ya; y < yb; y++)
            for (x = 0; x < W; x++)
                if (y >= scn.hm[x])
                    px_set(x, y, p->dark);
        break;
    }
    case 2: {                                                    /* BOREAS */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 150), fade));
        for (y = ya; y < yb; y++)
            for (x = 0; x < W; x++)
                if (y >= scn.hm[x]) {
                    int32_t d = y - scn.hm[x];
                    px_set(x, y, mix565(0, d < 6 ? mix565(p->part, p->dark, d * 40) : mix565(p->dark, p->top, d * 3), fade));
                }
        break;
    }
    case 3: {                                                    /* LETHE */
        for (y = ya; y < yb; y++) {
            uint16_t c = y < 148 ? sky(p, y, 148) : mix565(p->bot, p->dark, (y - 148) * 4);
            row_fill(y, mix565(0, c, fade));
        }
        for (y = ya > 148 ? ya : 148; y < yb; y++)                   /* the river's slow light */
            for (x = 0; x < W; x += 3)
                if ((hash32((uint32_t)(x * 7 + y * 977) ^ (t >> 12)) & 31u) == 0u)
                    px_add(x, y, p->acc, 40 * fade >> 8);
        break;
    }
    case 4: {                                                    /* HYPERION */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 118), fade));
        glow(120, 118, 84, p->acc, (90 + (drone >> 8)) * fade >> 8);
        for (unsigned r = 0; r < 16; r++) {
            uint32_t a = r * 0x10000000u + t * 1600u;
            int32_t len = 52 + (isin(a * 3u + t * 3000u) >> 11) + (pads >> 10);
            line_a(120 + (icos(a) * 30 >> 15), 118 + (isin(a) * 30 >> 15), 120 + (icos(a) * len >> 15),
                   118 + (isin(a) * len >> 15), p->part, 90 * fade >> 8);
        }
        disc(120, 118, 24, mix565(0, p->ink, fade));
        glow(120, 118, 34, p->part, 120 * fade >> 8);
        break;
    }
    case 5: {                                                    /* TARTARUS */
        int32_t pulse = (isin(t * 900u) + 32768) >> 8, lv = (drone >> 6) + 90;
        for (y = ya; y < yb; y++) {
            int32_t d = y - 120;
            int32_t k = d > 0 ? ((d * d / 40) * (lv + (pulse >> 2))) >> 8 : 0;
            row_fill(y, mix565(0, p->bot, (k > 256 ? 256 : k) * fade >> 8));
        }
        glow(120, SC1 + 30, 120, p->acc, (60 + (pulse >> 2) + (drone >> 8)) * fade >> 8);
        break;
    }
    case 6: {                                                    /* HESPERIDES */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 160), fade));
        glow(150, 152, 40, p->acc, 120 * fade >> 8);
        disc(150, 152, 13, mix565(0, p->ink, fade));
        for (y = ya; y < yb; y++)
            for (x = 0; x < W; x++) {
                if (y >= scn.hm[x])
                    px_set(x, y, mix565(0, p->dark, fade));
                else if (y >= scn.hm2[x])
                    px_set(x, y, mix565(0, mix565(p->dark, p->mid, 70), fade));
            }
        break;
    }
    case 8: {                                                    /* ARMAGEDDON */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 162), fade));
        glow(120, 182, 100, p->acc, (80 + (drone >> 8)) * fade >> 8);
        for (y = ya; y < yb; y++)
            for (x = 0; x < W; x++)
                if (y >= scn.hm[x])
                    px_set(x, y, mix565(0, p->dark, fade));
        break;
    }
    case 9: {                                                    /* ESCHATON: the black sun */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 168), fade));
        glow(120, 100, 64, p->acc, (110 + (drone >> 8) + (pads >> 9)) * fade >> 8);
        disc(120, 100, 28, 0);
        for (y = ya; y < yb; y++)
            for (x = 0; x < W; x++)
                if (y >= scn.hm[x])
                    px_set(x, y, p->dark);
        break;
    }
    case 10: {                                                   /* ELYSIUM */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 140), fade));
        glow(120, 66, 70, p->part, (90 + (pads >> 8)) * fade >> 8);
        for (int32_t r = -3; r <= 3; r++)                            /* rays from above */
            line_a(120 + r * 8, 70, 120 + r * 46 + (isin(t * 700u + (uint32_t)r * 600000000u) >> 12), SC1, p->part,
                   (24 + (pads >> 10)) * fade >> 8);
        disc(120, 66, 14, mix565(0, p->ink, fade));
        for (y = ya; y < yb; y++)
            for (x = 0; x < W; x++) {
                if (y >= scn.hm[x])
                    px_set(x, y, mix565(0, mix565(p->ink, p->bot, (y - scn.hm[x]) * 8), fade));
                else if (y >= scn.hm2[x])
                    px_set(x, y, mix565(0, mix565(p->ink, p->mid, 110 + (y - scn.hm2[x]) * 4), fade));
            }
        break;
    }
    case 11: {                                                   /* GEHENNA */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 180), fade));
        glow(120, 190, 110, p->acc, (90 + (drone >> 8)) * fade >> 8);
        for (x = 0; x < W; x++) {                                  /* tongues of flame */
            int32_t f = (isin((uint32_t)x * 190000000u + t * 500000u) >> 11) +
                        (isin((uint32_t)x * 410000000u - t * 830000u) >> 11) +
                        (isin((uint32_t)x * 73000000u + t * 230000u) >> 11);
            int32_t top = 140 - f - (pads >> 11);
            for (y = top > ya ? top : ya; y < yb; y++) {
                int32_t k = (y - top) * 6;
                px_add(x, y, mix565(p->acc, p->part, k > 256 ? 256 : k), (k > 200 ? 200 : k) * fade >> 8);
            }
            for (y = scn.hm[x] > ya ? scn.hm[x] : ya; y < yb; y++)
                px_set(x, y, mix565(0, p->dark, fade));
        }
        break;
    }
    case 12: {                                                   /* ATLANTIS */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 196), fade));
        for (int32_t r = 0; r < 5; r++) {                          /* light from the surface */
            int32_t tx = 20 + r * 52 + (isin(t * 5000u + (uint32_t)r * 900000000u) >> 11);
            for (int32_t k = 0; k < 6; k++)
                line_a(tx + k, SC0, tx - 34 + k * 3, 150, p->part, (18 + (pads >> 11)) * fade >> 8);
        }
        uint16_t stone = mix565(0, mix565(p->dark, p->mid, 110), fade);
        for (int32_t c = 0; c < 6; c++) {                          /* the temple: columns, one broken */
            int32_t cx = 66 + c * 22, top = c == 4 ? 166 : 136;
            for (y = top > ya ? top : ya; y < 196 && y < yb; y++)
                for (x = cx - 4; x <= cx + 4; x++)
                    px_set(x, y, stone);
        }
        for (y = 128 > ya ? 128 : ya; y < 136 && y < yb; y++)      /* its lintel */
            for (x = 60; x <= 138; x++)
                px_set(x, y, stone);
        for (int32_t i = 0; i < 24; i++)                           /* its gable */
            line_a(60 + i * 2, 127 - i / 2, 138 - i, 127 - i / 2, stone, 90);
        for (x = 0; x < W; x++)
            for (y = scn.hm[x] > ya ? scn.hm[x] : ya; y < yb; y++)
                px_set(x, y, mix565(0, p->dark, fade));
        for (int32_t k = 0; k < 10; k++) {                         /* weed, swaying */
            int32_t px = 6 + k * 25 + (k & 1) * 7, py = 196, n = 4 + (k * 5) % 4;
            if (px > 55 && px < 185)
                continue;
            for (int32_t j = 1; j <= n; j++) {
                int32_t nx = px + (isin(t * 60000u + (uint32_t)(k * 3 + j) * 500000000u) >> 12), ny = py - 9;
                line_a(px, py, nx, ny, p->acc, 100 * fade >> 8);
                line_a(px + 1, py, nx + 1, ny, p->acc, 60 * fade >> 8);
                px = nx;
                py = ny;
            }
        }
        static const uint16_t FISH[4] = { RGB(255, 150, 50), RGB(250, 220, 80), RGB(150, 210, 255), RGB(240, 110, 140) };
        for (int32_t i = 0; i < 9; i++) {
            uint32_t h = hash32((uint32_t)i + 77u);
            int32_t len = 5 + (int32_t)(h % 6u), dir = (h >> 8) & 1u ? 1 : -1;
            int32_t run = (int32_t)(((t >> 4) * (2u + (h >> 10) % 4u) / 64u + h % 300u) % 300u);
            int32_t fx = dir > 0 ? run - 30 : 270 - run;
            int32_t fy = 52 + (int32_t)((h >> 16) % 120u) + (isin(t * 40000u + h) >> 13);
            int32_t wag = isin(t * 700000u + h) >> 13;
            uint16_t c = mix565(0, FISH[i & 3], fade);
            for (int32_t dx = -len; dx <= len; dx++) {             /* the body */
                int32_t hh = (len * len - dx * dx) / (2 * len);
                for (int32_t dy = -hh; dy <= hh; dy++)
                    px_set(fx + dx, fy + dy, c);
            }
            for (int32_t j = 1; j <= len * 2 / 3 + 1; j++)         /* the tail */
                for (int32_t dy = -j; dy <= j; dy++)
                    px_set(fx - dir * (len + j - 1), fy + dy + wag * j / 6, c);
            px_set(fx + dir * (len - 2), fy - 1, 0);               /* the eye */
        }
        break;
    }
    case 13: {                                                   /* PROMETHEUS */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 190), fade));
        glow(176, 92, 60, p->acc, (80 + (pads >> 8)) * fade >> 8);
        for (y = ya; y < yb; y++)
            for (x = 0; x < W; x++)
                if (y >= scn.hm[x]) {
                    uint32_t h = hash32((uint32_t)(x / 5 + (y / 7) * 97));
                    int lit_w = x % 5 > 1 && y % 7 > 3 && (h & 7u) == 0u;
                    px_set(x, y, mix565(0, lit_w ? ((h >> 8) & 1u ? p->part : p->acc) : p->dark, fade));
                }
        break;
    }
    case 14: {                                                   /* CHRONOS: rings turning */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 140), fade));
        glow(120, 120, 40, p->acc, (60 + (drone >> 8)) * fade >> 8);
        for (int32_t k = 1; k <= 5; k++) {
            int32_t r = 14 + k * 15;
            circle_a(120, 120, r, p->part, 70 * fade >> 8);
            uint32_t ph = (k & 1 ? 1u : 0xFFFFFFFFu) * (t * (9000u + (uint32_t)(6 - k) * 5000u)) + (uint32_t)k * 700000000u;
            disc(120 + ((isin(ph + 0x40000000u) * r) >> 15), 120 + ((isin(ph) * r) >> 15), 2 + (k == 3), mix565(0, p->acc, fade));
        }
        uint32_t beat = s->sparks * (0xFFFFFFFFu / 32u);           /* the hand: a notch a step */
        line_a(120, 120, 120 + ((isin(beat) * 80) >> 15), 120 - ((isin(beat + 0x40000000u) * 80) >> 15), p->ink,
               200 * fade >> 8);
        break;
    }
    case 15: {                                                   /* HEPHAESTUS: the ringing */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 150), fade));
        for (unsigned i = 0; i < 8; i++) {
            uint32_t age = (t - ring[i].born) >> 9;                /* a pixel every other frame */
            if (!ring[i].born || age > 90)
                continue;
            int32_t a = (int32_t)(90 - age) * 3 * fade >> 8;
            circle_a(ring[i].x, ring[i].y, 4 + (int32_t)age, p->part, a);
            circle_a(ring[i].x, ring[i].y, 2 + (int32_t)age * 2 / 3, p->acc, a);
            glow(ring[i].x, ring[i].y, 12, p->part, a);
        }
        break;
    }
    case 16: {                                                   /* AETHER: a cloud of grains */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 130), fade));
        glow(120, 122, 80, p->acc, (50 + (pads >> 8)) * fade >> 8);
        for (uint32_t i = 0; i < 220; i++) {
            uint32_t h = hash32(i + 5u);
            int32_t r = 10 + (int32_t)(h % 92u);
            uint32_t ph = h * 2654435761u + t * (1500u + (h >> 12) % 9000u);
            int32_t px = 120 + ((isin(ph + 0x40000000u) * r) >> 15);
            int32_t py = 122 + ((isin(ph) * r * 3) >> 17);
            py += (isin(t * 4000u + h) * (r / 3)) >> 15;
            int32_t a = (60 + (int32_t)((h >> 20) % 180u)) * fade >> 8;
            px_add(px, py, i & 3u ? p->part : p->ink, a);
            if ((h & 15u) == 0u) {
                px_add(px + 1, py, p->part, a);
                px_add(px, py + 1, p->part, a);
            }
        }
        break;
    }
    case 17: {                                                   /* BLOOM: vines climb, their flowers open */
        static const uint16_t PETAL[5] = { RGB(240, 80, 130), RGB(255, 255, 250), RGB(170, 100, 220),
                                           RGB(255, 140, 60), RGB(240, 70, 70) };
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 150), fade));
        uint16_t stem = mix565(0, p->acc, fade), leaf = mix565(0, RGB(110, 180, 80), fade);
        for (int32_t v = 0; v < 7; v++) {
            uint32_t h = hash32((uint32_t)v + 311u);
            /* a life: grows, stays in flower, withers back, comes again */
            int32_t life = (int32_t)(((t >> 8) + h % 1400u) % 1400u);
            int32_t len = life < 600 ? life : life < 1150 ? 600 : (1400 - life) * 12 / 5;
            int32_t px = 14 + v * 35 + (int32_t)(h >> 8) % 9, py = SC1, n = 7 + (int32_t)(h >> 16) % 6;
            for (int32_t j = 0; j < n; j++) {
                int32_t at = j * 600 / n;
                if (len <= at)
                    break;
                int32_t part = (len - at) * 256 / (600 / n);
                if (part > 256)
                    part = 256;
                int32_t nx = px + (isin((uint32_t)(j * 560000000u) + h + t * 20000u) >> 11) * part / 256;
                int32_t ny = py - 13 * part / 256;
                for (int32_t q = 0; q <= 13; q++)                        /* a solid stem */
                    disc(px + (nx - px) * q / 13, py + (ny - py) * q / 13, 1, stem);
                if ((j & 1) && part == 256)                              /* a leaf */
                    for (int32_t q = 2; q <= 10; q++)
                        disc(nx + ((j & 2) ? q : -q), ny - q / 3, q < 7 ? 2 : 1, leaf);
                px = nx;
                py = ny;
                int32_t open = len - at - 90;                            /* the flower opens after the stem passes */
                if (open > 0 && (((j & 1) == 0 && j > 0) || j == n - 1)) {
                    int32_t r = open / 20 > (j == n - 1 ? 10 : 6) ? (j == n - 1 ? 10 : 6) : open / 20;
                    uint16_t c = mix565(0, PETAL[(h + (uint32_t)j) % 5u], fade);
                    for (int32_t k = 0; k < 5; k++) {
                        uint32_t an = (uint32_t)k * 858993459u + t * 4000u;
                        disc(nx + ((isin(an + 0x40000000u) * r) >> 15), ny + ((isin(an) * r) >> 15), r * 2 / 3 + 1, c);
                    }
                    disc(nx, ny, r / 3 + 1, mix565(0, p->part, fade));
                }
            }
        }
        break;
    }
    case 18: {                                                   /* ANUBIS: the flute writes on the sky */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 160), fade));
        int32_t beat = nh_glow(0, 14);
        glow(120, 108, 66 + beat / 16, p->part, (100 + (beat >> 2)) * fade >> 8);
        for (int32_t k = 0; k < 24; k++) {                           /* the sun's rays, turning */
            uint32_t an = (uint32_t)k * 178956970u + t * 2500u;
            int32_t r1 = 30, r2 = 46 + ((k & 1) ? 22 : 8) + beat / 12;
            line_a(120 + ((isin(an + 0x40000000u) * r1) >> 15), 108 + ((isin(an) * r1) >> 15),
                   120 + ((isin(an + 0x40000000u) * r2) >> 15), 108 + ((isin(an) * r2) >> 15), p->part, 90 * fade >> 8);
        }
        disc(120, 108, 25, mix565(0, p->part, fade));
        for (int i = 0; i < 7; i++) {                                /* the melody: a gold ribbon, new notes right */
            int32_t x1 = 236 - i * 34, y1 = 116 - nhit[i].y * 70 / 255;
            int32_t x0 = 236 - (i + 1) * 34, y0 = 116 - nhit[i + 1].y * 70 / 255;
            int32_t al = (240 - i * 30) * fade >> 8;
            for (int32_t q = 0; q <= 34; q++) {
                int32_t qx = x0 + (x1 - x0) * q / 34;
                int32_t qy = y0 + (y1 - y0) * q / 34 + (isin((uint32_t)qx * 60000000u + t * 400000u) >> 12);
                for (int32_t d = -1; d <= 1; d++)
                    px_add(qx, qy + d, p->ink, d ? al / 2 : al);
            }
            disc(x1, y1, 2 + nh_glow(i, 30) / 60, mix565(0, p->ink, fade));
        }
        for (int32_t i = 0; i < 2; i++)                              /* two pyramids, their eyes lit by the drum */
            for (y = 112 > ya ? 112 : ya; y < 176 && y < yb; y++) {
                int32_t cx = i ? 196 : 44, hw = (y - 112) * 7 / 8;
                for (x = cx - hw; x <= cx + hw; x++)
                    px_set(x, y, mix565(0, mix565(p->dark, p->bot, x < cx ? 140 : 40), fade));
            }
        for (int32_t i = 0; i < 2; i++) {
            int32_t cx = i ? 196 : 44;
            glow(cx, 134, 13, p->part, (60 + beat) * fade >> 8);
            halo(cx, 134, 6, p->ink, (120 + beat / 2) * fade >> 8);
            disc(cx, 134, 2 + beat / 100, p->ink);
        }
        for (x = 0; x < W; x++) {                                    /* the dunes, drifting */
            int32_t h = 176 + (isin((uint32_t)x * 23000000u + t * 30000u) >> 12);
            for (y = h > ya ? h : ya; y < yb; y++)
                px_set(x, y, mix565(0, mix565(p->bot, p->dark, (y - h) * 8), fade));
        }
        for (int32_t i = 0; i < 70; i++) {                           /* sand on the wind */
            uint32_t h = hash32((uint32_t)i + 55u);
            int32_t sx = (int32_t)(((t >> 7) * (1u + (h & 3u)) + h % 240u) % 240u);
            px_add(sx, 150 + (int32_t)((h >> 9) % 55u) + (isin(t * 200000u + h) >> 13), p->ink, 110 * fade >> 8);
        }
        break;
    }
    case 19: {                                                   /* LEVIATHAN: each call rings out */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 120), fade));
        for (int32_t r = 0; r < 4; r++) {                            /* light from far above */
            int32_t tx = 30 + r * 62 + (isin(t * 6000u + (uint32_t)r * 1100000000u) >> 11);
            for (int32_t k = 0; k < 10; k++)
                line_a(tx + k, SC0, tx - 30 + k * 4, 170, p->acc, 18 * fade >> 8);
        }
        int32_t wy = 118 + (isin(t * 14000u) >> 11), call = nh_glow(0, 90);
        uint16_t body = mix565(0, mix565(p->dark, p->acc, 150), fade);
        uint16_t belly = mix565(0, mix565(p->acc, p->ink, 90), fade);
        for (int32_t dx = -110; dx <= 70; dx++) {                    /* a whale that swims with its whole length */
            int32_t hh = dx > 10 ? (60 * 60 - (dx - 10) * (dx - 10)) / 100 : 36 * (dx + 122) / 132;
            int32_t cy = wy + (dx < 10 ? (isin((uint32_t)(dx + 110) * 22000000u - t * 70000u) >> 11) * (10 - dx) / 120 : 0);
            for (int32_t dy = -hh; dy <= hh; dy++) {
                uint16_t c = dy > hh / 3 ? ((dy & 4) && dx > -20 ? body : belly) : body;
                px_set(124 + dx, cy + dy, c);
            }
            if (dx == -110)
                for (int32_t j = 0; j <= 24; j++)                    /* the fluke */
                    for (int32_t k = -j; k <= j; k++)
                        if (k > j / 4 || k < -j / 4 || j < 10)
                            px_set(124 + dx - j, cy + k, body);
        }
        for (int32_t j = 0; j < 40; j++)                             /* the long fin */
            disc(140 - j, wy + 18 + j * 2 / 3 + (isin(t * 60000u) >> 12) * j / 40, 7 - j / 7, body);
        line_a(150, wy + 12, 191, wy + 3, p->dark, 220);
        disc(166, wy - 4, 3, p->ink);
        disc(167, wy - 4, 1, 0);
        for (int i = 0; i < 4; i++)                                  /* the song going out */
            if (nhit[i].age < 120)
                for (int32_t k = 0; k < 3; k++)
                    halo(192, wy + 4, 6 + nhit[i].age * 2 - k * 12 > 0 ? 6 + nhit[i].age * 2 - k * 12 : 1, p->part,
                         nh_glow(i, 120) * (3 - k) / 3 * fade >> 8);
        for (int32_t i = 0; i < 7; i++) {                            /* jellyfish, lit by the call */
            uint32_t h = hash32((uint32_t)i + 31u);
            int32_t jx = 16 + i * 35, jy = SC0 + 170 - (int32_t)(((t >> 10) + h % 170u) % 170u);
            int32_t br = 4 + (int32_t)(h % 4u), pu = isin(t * 90000u + h) >> 14;
            glow(jx, jy, br * 3, p->part, (40 + call / 2) * fade >> 8);
            for (int32_t dy = -br; dy <= 0; dy++)
                for (int32_t dx = -br - pu; dx <= br + pu; dx++)
                    if (dx * dx + dy * dy * 2 <= (br + pu) * (br + pu))
                        px_add(jx + dx, jy + dy, p->part, (120 + call / 2) * fade >> 8);
            for (int32_t q = 1; q < 14; q++)
                for (int32_t k = -1; k <= 1; k++)
                    px_add(jx + k * (br - 1) + (isin((uint32_t)q * 400000000u + t * 150000u) >> 14), jy + q, p->part,
                           (130 - q * 8) * fade >> 8);
        }
        break;
    }
    case 20: {                                                   /* DAEDALUS: a flight down the labyrinth */
        static const uint16_t NEON[4] = { RGB(60, 255, 110), RGB(255, 60, 200), RGB(60, 220, 255), RGB(255, 220, 40) };
        for (y = ya; y < yb; y++)
            row_fill(y, 0);
        int32_t cx = 120 + (isin(t * 13000u) >> 10), cy = 118 + (isin(t * 9000u) >> 11);
        int32_t fly = (int32_t)((t >> 5) % 256u), base = (int32_t)(t >> 13);
        for (int32_t d = 9; d >= 1; d--) {                           /* far to near */
            int32_t z = d * 256 - fly;                               /* the gate's distance */
            int32_t hw = 150 * 256 / (z + 40), hh = 120 * 256 / (z + 40);
            uint32_t h = hash32((uint32_t)(base + d));
            uint16_t c = mix565(0, NEON[(uint32_t)(base + d) & 3u], fade);
            int32_t lit_ = nh_glow(d > 8 ? 8 : d - 1, 20), al = 60 + (10 - d) * 18 + lit_ / 2;
            line_a(cx - hw, cy - hh, cx + hw, cy - hh, c, al);
            line_a(cx - hw, cy + hh, cx + hw, cy + hh, c, al);
            line_a(cx - hw, cy - hh, cx - hw, cy + hh, c, al);
            line_a(cx + hw, cy - hh, cx + hw, cy + hh, c, al);
            int32_t side = (h & 1u) ? 1 : -1;                        /* a wall that juts in: the turns */
            for (int32_t k = 0; k <= 8; k++)
                line_a(cx + side * hw, cy - hh + k * hh / 4, cx + side * hw * (int32_t)(1u + (h >> 1) % 3u) / 5,
                       cy - hh + k * hh / 4, c, (al * (lit_ ? 220 : 90)) >> 8);
        }
        for (int32_t k = -3; k <= 3; k++)                            /* the floor's lines */
            line_a(cx + k * 3, cy + 10, cx + k * 70, SC1, p->acc, 70 * fade >> 8);
        glow(cx, cy, 20 + nh_glow(0, 10) / 12, p->part, 160 * fade >> 8);
        for (int i = 0; i < 12; i++) {                               /* the notes: blocks, low to high */
            int32_t bh = 4 + nhit[i].y * 30 / 255, g_ = nh_glow(i, 60);
            if (g_)
                for (y = SC1 - 2 - bh; y < SC1 - 2; y++)
                    for (x = 6 + i * 19; x < 6 + i * 19 + 14; x++)
                        if ((y & 3) != 0)
                            px_add(x, y, NEON[i & 3], g_ * fade >> 8);
        }
        break;
    }
    case 21: {                                                   /* ORPHEUS: the music box, and its dancer */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 180), fade));
        int32_t note = nh_glow(0, 24);
        glow(120, 100, 80 + note / 10, p->acc, (80 + note / 3) * fade >> 8);
        for (int32_t i = 0; i < 40; i++) {                           /* stars that turn around her */
            uint32_t h = hash32((uint32_t)i + 808u), an = h + t * (1500u + (h % 2000u));
            int32_t r = 46 + (int32_t)((h >> 8) % 70u);
            px_add(120 + ((isin(an + 0x40000000u) * r) >> 15), 108 + ((isin(an) * r) >> 16), p->ink,
                   (80 + (isin(t * 100000u + h) >> 9)) * fade >> 8);
        }
        int32_t turn = isin(t * 260000u + 0x40000000u), tw = (turn < 0 ? -turn : turn) >> 10;  /* she pirouettes */
        uint16_t skirt = mix565(0, RGB(255, 150, 180), fade), skin = mix565(0, p->ink, fade);
        for (int32_t k = 0; k < 16; k++) {                           /* the skirt */
            y = 100 + k;
            if (y >= ya && y < yb) {
                int32_t hw = 4 + k * (14 + tw / 3) / 12 + ((k > 12) ? (isin((uint32_t)k * 900000000u + t * 500000u) >> 14) : 0);
                for (x = 120 - hw; x <= 120 + hw; x++)
                    px_set(x, y, ((x - 120) * 8 / (hw + 1) + (int32_t)(t >> 10)) & 1 ? skirt : mix565(skirt, skin, 110));
            }
        }
        for (int32_t k = -3; k <= 3; k++) {
            disc(120, 97 + k, 3, skirt);                             /* bodice */
        }
        disc(120, 84, 5, skin);                                      /* head and bun */
        disc(120 + (turn >> 13), 79, 3, mix565(0, p->acc, fade));
        for (int32_t a = -1; a <= 1; a += 2) {                       /* arms raised in an arc */
            int32_t ax = 120 + a * (6 + tw / 2);
            line_a(120 + a * 3, 95, ax, 88, skin, 256);
            line_a(ax, 88, 120 + a * 3, 72, skin, 256);
        }
        for (int32_t q = 116; q < 140; q++) {                        /* one leg down, on her toe */
            disc(120, q, 1, skin);
        }
        for (int32_t q = 0; q < 18; q++)
            disc(120 + q * tw / 22, 118 + q * 2 / 3, 1, skin);
        for (y = 140 > ya ? 140 : ya; y < 150 && y < yb; y++)        /* the turntable she stands on */
            for (x = 76; x <= 164; x++)
                px_set(x, y, mix565(0, mix565(p->acc, p->ink, ((x + (int32_t)(t >> 8)) & 15) < 3 ? 150 : 0), fade));
        for (y = 156 > ya ? 156 : ya; y < yb; y++)                   /* the box */
            row_fill(y, mix565(0, p->dark, fade));
        for (int32_t i = 0; i < 20; i++) {                           /* the comb: a tooth lights as it sounds */
            int32_t g_ = 0;
            for (int k = 0; k < 6; k++)
                if (nhit[k].y * 20 / 256 == i && nh_glow(k, 30) > g_)
                    g_ = nh_glow(k, 30);
            int32_t tx = 8 + i * 11, top = 162 + i * 3 / 4 - (g_ ? 3 : 0);
            for (y = top > ya ? top : ya; y < 192 && y < yb; y++)
                for (x = tx; x < tx + 8; x++)
                    px_set(x, y, mix565(0, mix565(mix565(p->acc, p->dark, 90), p->ink, g_ > 255 ? 255 : g_), fade));
        }
        for (int i = 0; i < 8; i++) {                                /* each note flies up from its tooth */
            if (nhit[i].age >= 70)
                continue;
            int32_t nx = 12 + nhit[i].y * 20 / 256 * 11 + (isin((uint32_t)nhit[i].age * 90000000u) >> 12);
            int32_t ny = 156 - nhit[i].age * 2, al = nh_glow(i, 70) * fade >> 8;
            glow(nx, ny, 11, p->part, al);
            disc(nx, ny, 3, mix565(0, p->part, al));
            line_a(nx + 3, ny, nx + 3, ny - 12, p->part, al);
            line_a(nx + 3, ny - 12, nx + 8, ny - 8, p->part, al);
        }
        break;
    }
    case 22: {                                                   /* INFERNO: the funnel, circle by circle */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 110), fade));
        int32_t at = nhit[0].y / 28, toll = nh_glow(0, 60);
        for (int32_t c = 0; c < 9; c++) {                            /* nine ledges, narrowing and sinking */
            int32_t rx = 118 - c * 12, cy = 62 + c * 13;
            uint16_t col = c == at ? mix565(p->part, p->ink, toll > 200 ? 200 : toll) : mix565(p->dark, p->acc, 60 + c * 22);
            for (int32_t k = 0; k < 150; k++) {
                uint32_t an = (uint32_t)k * 28633115u + ((c & 1) ? t * 900u : 0u - t * 900u);
                int32_t ex = 120 + ((isin(an + 0x40000000u) * rx) >> 15), ey = cy + ((isin(an) * rx) >> 17);
                for (int32_t d = 0; d < (c == at ? 4 : 2); d++)
                    px_set(ex, ey + d, mix565(0, col, fade));
                if (k % 10 == 0) {                                   /* a flame on the ledge */
                    int32_t fh = 5 + (isin(t * 900000u + (uint32_t)(k * 97 + c * 31) * 40000000u) >> 13) + (c == at ? toll / 24 : 0);
                    for (int32_t q = 0; q < fh; q++)
                        px_add(ex, ey - q, q < fh / 2 ? p->part : p->acc, (220 - q * 12 > 40 ? 220 - q * 12 : 40) * fade >> 8);
                }
            }
        }
        glow(120, 180, 44 + toll / 10, p->part, (130 + toll / 2) * fade >> 8);
        for (int32_t i = 0; i < 26; i++) {                           /* the lost, circling down */
            uint32_t h = hash32((uint32_t)i + 666u);
            int32_t life = (int32_t)(((t >> 9) + h % 300u) % 300u), rx = 110 - life / 3;
            uint32_t an = h + t * 5000u;
            int32_t sx = 120 + ((isin(an + 0x40000000u) * rx) >> 15), sy = 52 + life / 2 + ((isin(an) * rx) >> 17);
            for (int32_t q = 0; q < 6; q++)
                px_add(sx, sy - q, p->ink, (150 - q * 25) * fade >> 8);
        }
        break;
    }
    case 23: {                                                   /* AVALON: the circle of runes */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 140), fade));
        int32_t note = nh_glow(0, 20);
        glow(120, 116, 74 + note / 12, p->acc, (90 + note / 2) * fade >> 8);
        halo(120, 116, 76, p->ink, 150 * fade >> 8);
        halo(120, 116, 58, p->part, 150 * fade >> 8);
        for (int32_t k = 0; k < 12; k++) {                           /* runes, turning; the struck one shines */
            uint32_t an = (uint32_t)k * 357913941u + t * 2200u, h = hash32((uint32_t)k + 12u);
            int32_t rx = 120 + ((isin(an + 0x40000000u) * 67) >> 15), ry = 116 + ((isin(an) * 67) >> 15);
            int32_t g_ = 0;
            for (int i = 0; i < 6; i++)
                if (nhit[i].y * 12 / 256 == k && nh_glow(i, 40) > g_)
                    g_ = nh_glow(i, 40);
            uint16_t c = mix565(p->acc, p->part, g_ > 255 ? 255 : g_);
            if (g_)
                glow(rx, ry, 12, p->part, g_ * fade >> 8);
            for (int32_t q = 0; q < 3; q++)
                line_a(rx - 4 + (int32_t)((h >> (q * 4)) % 9u), ry - 5 + (int32_t)((h >> (q * 4 + 12)) % 5u),
                       rx - 4 + (int32_t)((h >> (q * 4 + 6)) % 9u), ry + (int32_t)((h >> (q * 4 + 18)) % 6u), c, 240 * fade >> 8);
        }
        for (int32_t k = 0; k < 6; k++) {                            /* the star inside */
            uint32_t a0 = (uint32_t)k * 715827882u - t * 3500u, a1 = a0 + 1431655765u;
            line_a(120 + ((isin(a0 + 0x40000000u) * 56) >> 15), 116 + ((isin(a0) * 56) >> 15),
                   120 + ((isin(a1 + 0x40000000u) * 56) >> 15), 116 + ((isin(a1) * 56) >> 15), p->ink, 90 * fade >> 8);
        }
        int32_t bob = isin(t * 30000u) >> 13;
        for (int32_t dy = -26; dy <= 26; dy++) {                     /* the crystal */
            int32_t hw = (26 - (dy < 0 ? -dy : dy)) / 2;
            for (x = 120 - hw; x <= 120 + hw; x++)
                px_set(x, 116 + bob + dy, mix565(0, mix565(x < 120 ? p->ink : p->acc, p->part, note > 255 ? 255 : note), fade));
        }
        for (int i = 0; i < 8; i++)                                  /* a burst of light a note */
            if (nhit[i].age < 45)
                for (int32_t k = 0; k < 8; k++) {
                    uint32_t an = (uint32_t)k * 536870912u + (uint32_t)nhit[i].y * 9000000u;
                    int32_t bx = 12 + nhit[i].x * 216 / 255, by = 190 - nhit[i].y * 140 / 255, rr = 3 + nhit[i].age / 3;
                    line_a(bx + ((isin(an + 0x40000000u) * rr) >> 15), by + ((isin(an) * rr) >> 15),
                           bx + ((isin(an + 0x40000000u) * (rr + 4)) >> 15), by + ((isin(an) * (rr + 4)) >> 15),
                           p->part, nh_glow(i, 45) * fade >> 8);
                }
        break;
    }
    case 24: {                                                   /* SYLVANUS: the canopy, drumming */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, 120), fade));
        int32_t beat = nh_glow(0, 12);
        glow(120, 96, 66 + beat / 14, p->part, (60 + beat / 4) * fade >> 8);
        for (int32_t i = 0; i < 5; i++) {                            /* far trunks */
            int32_t tx = 20 + i * 50 + (int32_t)(hash32((uint32_t)i) % 17u);
            for (y = ya; y < yb; y++)
                for (x = tx; x < tx + 5 + (i & 1) * 4; x++)
                    px_set(x, y, mix565(0, mix565(p->dark, p->mid, 90), fade));
        }
        for (int32_t i = 0; i < 30; i++) {                           /* big leaves around the edges, swaying */
            uint32_t h = hash32((uint32_t)i + 5150u);
            int32_t lx = (i & 1) ? (int32_t)(h % 240u) : ((i & 2) ? (int32_t)(h % 40u) : 200 + (int32_t)(h % 40u));
            int32_t ly = (i & 1) ? ((i & 2) ? SC0 + (int32_t)((h >> 8) % 24u) : SC1 - (int32_t)((h >> 8) % 34u))
                                 : SC0 + (int32_t)((h >> 8) % 170u);
            int32_t sw = isin(t * 40000u + h) >> 12, len = 13 + (int32_t)((h >> 16) % 13u), dir = (lx < 120) ? 1 : -1;
            uint16_t c = mix565(0, mix565(p->dark, p->acc, 70 + (int32_t)((h >> 20) % 180u)), fade);
            for (int32_t q = -len; q <= len; q++) {
                int32_t hh = (len * len - q * q) * 2 / (len * 5);
                for (int32_t d = -hh; d <= hh; d++)
                    px_set(lx + q, ly + d + q * dir / 3 + sw * (q * dir + len) / (2 * len), d == 0 ? p->dark : c);
            }
        }
        for (int i = 0; i < 6; i++)                                  /* a butterfly a marimba note */
            if (nhit[i].age < 90) {
                int32_t bx = 20 + nhit[i].x * 200 / 255 + (isin((uint32_t)nhit[i].age * 120000000u) >> 11);
                int32_t by = 178 - nhit[i].y * 100 / 255 - nhit[i].age / 2;
                int32_t wing = isin((uint32_t)nhit[i].age * 500000000u) >> 13;
                uint16_t c = mix565(0, (i & 1) ? RGB(60, 190, 255) : p->part, fade);
                for (int32_t a_ = -1; a_ <= 1; a_ += 2) {
                    disc(bx + a_ * (3 + (wing < 0 ? -wing : wing)), by - 2, 3, c);
                    disc(bx + a_ * (2 + (wing < 0 ? -wing : wing) / 2), by + 3, 2, c);
                }
                line_a(bx, by - 4, bx, by + 4, p->ink, 256);
            }
        for (int32_t i = 0; i < 4; i++) {                            /* eyes that watch, and blink */
            uint32_t h = hash32((uint32_t)i + 99u);
            if ((((t >> 10) + h) % 90u) > 6u) {
                int32_t ex = 38 + i * 52, ey = 150 + (int32_t)(h % 30u);
                disc(ex, ey, 2, p->part);
                disc(ex + 8, ey, 2, p->part);
            }
        }
        for (int32_t i = 0; i < 30; i++) {                           /* fireflies */
            uint32_t h = hash32((uint32_t)i + 3u);
            px_add((int32_t)(h % 240u) + (isin(t * 30000u + h) >> 12), SC0 + (int32_t)((h >> 9) % 170u) + (isin(t * 21000u + h * 3u) >> 12),
                   p->part, ((isin(t * 150000u + h) >> 8) + 130) * fade >> 8);
        }
        break;
    }
    default: {                                                   /* ASTERION */
        for (y = ya; y < yb; y++)
            row_fill(y, mix565(0, sky(p, y, SC1), fade));
        for (unsigned i = 0; i < 64; i++)
            px_add(scn.star[i] & 255, scn.star[i] >> 8, p->part, (scn.star_b[i] >> 1) * fade >> 8);
        for (unsigned i = 0; i < 6; i++) {                       /* a constellation */
            uint16_t a = scn.star[i * 3], b = scn.star[i * 3 + 3];
            line_a(a & 255, a >> 8, b & 255, b >> 8, p->acc, 26 * fade >> 8);
            glow(a & 255, a >> 8, 4, p->part, 150 * fade >> 8);
        }
        glow(120, 118, 60, p->acc, (pads >> 9) * fade >> 8);
        break;
    }
    }
    draw_motes(s, p, fade);
    if (s->held)                                               /* HOLD: the picture held under ice */
        for (y = ya; y < yb; y++)
            if (((y - SC0) & 3) == 0)
                for (x = 0; x < W; x += 2)
                    px_mix(x, y, RGB(200, 236, 255), 28);
    if (s->held)                                               /* the build, filling */
        for (y = SC0 > ya ? SC0 : ya; y < SC0 + 4 && y < yb; y++)
            for (x = 0; x < (s->rise * W) >> 15; x++)
                px_set(x, y, p->acc);
    react_draw(w, p, fade, ya, yb);
}

/* ------------------------------------------------------------------------------------- header, footer, overlays --- */
static char *put_int(char *d, int32_t v, int sign)
{
    char b[12];
    int n = 0;
    if (v < 0) {
        *d++ = '-';
        v = -v;
    } else if (sign && v > 0)
        *d++ = '+';
    do
        b[n++] = (char)('0' + v % 10);
    while ((v /= 10) && n < 11);
    while (n)
        *d++ = b[--n];
    *d = 0;
    return d;
}
static int32_t apct(int32_t v) { return (v * 100 + 16383) / 32767; }
static void put_value(char *b, unsigned id, int32_t v, int unit)
{
    char *e = put_int(b, id == AI_P_EVOLVE ? ai_evolve_secs(v) : apct(v), 0);
    if (id == AI_P_EVOLVE && unit) {
        e = b;
        while (*e)
            e++;
        e[0] = 's';
        e[1] = 0;
    }
}

static void draw_head(const aion_view_t *v, const wpal_t *p, uint32_t now)
{
    const ai_state_t *s = v->st;
    uint16_t bg = mix565(p->top, 0, 110), ink = mix565(p->ink, bg, 20);
    int32_t x;
    cv_rect(0, 0, W, AHEAD_H, bg);
    const char *name = ai_world_name(s->target);
    x = cv_text_on(10, (AHEAD_H - AF_M.h) / 2 + 1, &AF_M, name, ink, bg);
    cv_text_on(x + 6, (AHEAD_H - AF_S.h) / 2 + 2, &AF_S, ai_key_name(s->root), mix565(ink, bg, 110), bg);
    int32_t xr = W - 8;
    if (s->held) {
        int32_t tw = text_w(&AF_S, "HOLD");
        cv_rrect(xr - tw - 12, 6, tw + 12, AHEAD_H - 12, 5, RGB(196, 234, 255), bg);
        cv_text_on(xr - tw - 6, (AHEAD_H - AF_S.h) / 2 + 1, &AF_S, "HOLD", RGB(10, 30, 50), RGB(196, 234, 255));
        xr -= tw + 18;
    }
    if (s->tape) {
        char b[16] = "TAPE ";
        put_int(b + 5, s->tape, 1);
        int32_t tw = text_w(&AF_S, b);
        cv_text_on(xr - tw, (AHEAD_H - AF_S.h) / 2 + 1, &AF_S, b, p->acc, bg);
    }
    if (s->morph < 32767)                                        /* the morph's way across */
        cv_rect(0, AHEAD_H - 2, (int32_t)s->morph * W / 32767, 2, p->acc);
    (void)now;
}

static void abar(int32_t x, int32_t y, int32_t w, int32_t h, int32_t v, uint16_t fill, uint16_t track, uint16_t under)
{
    cv_rrect(x, y, w, h, -(h / 2), track, under);
    int32_t f = v * w / 32767;
    if (f > h)
        cv_rrect(x, y, f, h, -(h / 2), fill, track);
}

static void draw_foot(const aion_view_t *v, const wpal_t *p)
{
    const ai_state_t *s = v->st;
    uint16_t bg = mix565(p->dark, 0, 120), ink = mix565(p->ink, bg, 30);
    cv_rect(0, FOOT0, W, H - FOOT0, bg);
    cv_rect(0, FOOT0, W, 1, mix565(bg, p->acc, 50));
    char b[8];
    uint16_t lab = v->push_held ? p->acc : mix565(ink, bg, 60);
    cv_text_on(10, FOOT0 + 10, &AF_S, ai_param_name(v->sel), lab, bg);
    abar(84, FOOT0 + 15, 104, 6, s->params[v->sel], v->push_held ? p->acc : mix565(p->acc, bg, 70), mix565(bg, ink, 40), bg);
    put_value(b, v->sel, s->params[v->sel], 1);
    cv_text_r(W - 32, FOOT0 + 9, &AF_M, b, ink, bg);
    /* the input: a dot that lights with the guitar */
    int32_t g = s->guitar > 3000 ? 256 : s->guitar / 12;
    cv_rrect(W - 20, FOOT0 + 13, 9, 9, -4, mix565(mix565(bg, ink, 40), p->acc, g), bg);
}

static void apanel(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t fill)
{
    for (int32_t yy = y; yy < y + h; yy++)
        for (int32_t xx = x; xx < x + w; xx++)
            px_mix(xx, yy, fill, 200);
}

static void draw_overlay(const aion_view_t *v, const wpal_t *p)
{
    const ai_state_t *s = v->st;
    char b[16];
    uint16_t pf = mix565(p->dark, 0, 100);
    switch (v->overlay) {
    case AO_TAPE: {
        apanel(30, 80, 180, 78, pf);
        cv_text_on((W - text_w(&AF_S, "TAPE SPEED")) / 2, 86, &AF_S, "TAPE SPEED", mix565(p->ink, pf, 70), pf);
        put_int(b, s->tape, 1);
        cv_text_on((W - text_w(&AF_L, b)) / 2, 100, &AF_L, b, p->ink, pf);
        /* the scale: -12 .. +7, where it is set and where the tape has got to */
        int32_t x0 = 44, w = 152;
        cv_rect(x0, 144, w, 2, mix565(pf, p->ink, 60));
        cv_rect(x0 + 12 * w / 19 - 1, 140, 2, 10, mix565(pf, p->ink, 120));
        int32_t at = x0 + (s->tape - AI_TAPE_MIN) * w / 19, now = x0 + (s->tape_now / 256 - AI_TAPE_MIN) * w / 19;
        cv_rrect(now - 2, 139, 5, 12, -2, mix565(pf, p->acc, 140), pf);
        cv_rrect(at - 3, 138, 7, 14, -3, p->acc, pf);
        break;
    }
    case AO_PARAM: {
        apanel(30, 80, 180, 78, pf);
        const char *n = v->sel == AI_P_EVOLVE ? "EVOLVE, SECONDS" : ai_param_name(v->sel);
        cv_text_on((W - text_w(&AF_S, n)) / 2, 86, &AF_S, n, mix565(p->ink, pf, 70), pf);
        put_value(b, v->sel, s->params[v->sel], 0);
        cv_text_on((W - text_w(&AF_L, b)) / 2, 100, &AF_L, b, p->ink, pf);
        abar(44, 141, 152, 6, s->params[v->sel], p->acc, mix565(pf, p->ink, 50), pf);
        break;
    }
    case AO_WORLD: {
        const char *n = ai_world_name(s->target), *l = ai_world_line(s->target);
        apanel(0, 92, W, 58, pf);
        cv_text_on((W - text_w(&AF_L, n)) / 2, 96, &AF_L, n, p->ink, pf);
        cv_text_on((W - text_w(&AF_S, l)) / 2, 130, &AF_S, l, p->acc, pf);
        break;
    }
    case AO_WORD:
        if (v->word) {
            apanel(20, 96, 200, 46, pf);
            cv_text_on((W - text_w(&AF_L, v->word)) / 2, 101, &AF_L, v->word, p->ink, pf);
        }
        break;
    default:
        break;
    }
}

static void draw_values(const aion_view_t *v, const wpal_t *p)
{
    const ai_state_t *s = v->st;
    uint16_t bg = mix565(p->dark, 0, 60), ink = mix565(p->ink, bg, 20);
    char b[8];
    cv_rect(0, SC0, W, SC1 - SC0, bg);
    for (unsigned i = 0; i < AI_PARAMS; i++) {
        int32_t y = SC0 + 2 + (int32_t)i * ((SC1 - SC0 - 4) / AI_PARAMS);
        uint16_t rb = bg;
        if (i == v->sel) {
            rb = mix565(bg, p->acc, v->push_held ? 90 : 45);
            cv_rrect(6, y, W - 12, (SC1 - SC0 - 4) / AI_PARAMS - 1, 5, rb, bg);
        }
        cv_text_on(16, y + 1, &AF_S, ai_param_name(i), i == v->sel ? ink : mix565(ink, bg, 70), rb);
        abar(96, y + 5, 96, 5, s->params[i], i == v->sel ? p->acc : mix565(p->acc, rb, 110), mix565(rb, ink, 40), rb);
        put_value(b, i, s->params[i], 1);
        cv_text_r(W - 14, y + 1, &AF_S, b, mix565(ink, rb, 40), rb);
    }
}

/* ------------------------------------------------------------------------------------------------- a frame --- */
void aion_ui_draw(const aion_view_t *v, uint32_t now)
{
    const ai_state_t *s = v->st;
    /* the scene follows the world: it changes halfway through the morph, the picture dipping to black and back */
    unsigned want = s->morph >= 16384 ? s->target : s->world;
    if (scn.world != (int8_t)want || s->mutations != scn.muts) {
        scene_start(want, (uint32_t)want * 977u + s->mutations * 131u + 7u);
        scn.muts = s->mutations;
    }
    int32_t fade = 256;
    if (s->morph < 32767) {
        int32_t d = (int32_t)s->morph - 16384;
        d = d < 0 ? -d : d;
        fade = d > 8192 ? 256 : 40 + d * 216 / 8192;
    }
    scn.fade = fade;
    int32_t ts = s->tape_now / 256 - AI_TAPE_MIN;
    scn.sp = s->held ? 0 : TAPE_SP[ts < 0 ? 0 : ts > 19 ? 19 : ts];
    scn.t += (uint32_t)scn.sp;
    const wpal_t *p = &WPAL[scn.world];
    scene_step(s, p);
    for (uint32_t y = 0; y < H; y += STRIP) {
        cv_begin(W, STRIP, 0);
        cv_oy = -(int32_t)y;
        sy0 = (int32_t)y;
        sy1 = (int32_t)y + STRIP;
        if (sy0 < SC0)
            draw_head(v, p, now);
        if (sy1 > SC0 && sy0 < SC1) {
            cy0 = SC0;
            cy1 = SC1;
            if (v->page == AV_VALUES)
                draw_values(v, p);
            else
                draw_scene(s, fade);
            if (v->overlay && now < v->overlay_until)
                draw_overlay(v, p);
        }
        if (sy1 > FOOT0)
            draw_foot(v, p);
        cv_oy = 0;
        cv_blit(0, y);
    }
    lcd_sync();
}

/* the power-on screen: the name, the version, and where it comes from */
void ui_splash(const char *version)
{
    const wpal_t *p = &WPAL[0];
    for (uint32_t y = 0; y < H; y += STRIP) {
        cv_begin(W, STRIP, 0);
        cv_oy = -(int32_t)y;
        sy0 = (int32_t)y;
        sy1 = (int32_t)y + STRIP;
        cy0 = 0;
        cy1 = H;
        for (int32_t r = sy0; r < sy1; r++)
            row_fill(r, mix565(p->top, 0, 80 + (r * 120 / H)));
        glow(120, 110, 70, p->acc, 90);
        cv_text_on((W - text_w(&AF_L, "AION")) / 2, 86, &AF_L, "AION", p->ink, mix565(p->top, 0, 80 + (100 * 120 / H)));
        cv_text_on((W - text_w(&AF_S, version)) / 2, 128, &AF_S, version, p->acc, mix565(p->top, 0, 80 + (128 * 120 / H)));
        cv_text_on((W - text_w(&AF_S, "worlds for the Pocket AMP")) / 2, 184, &AF_S, "worlds for the Pocket AMP",
                   mix565(p->ink, 0, 120), mix565(p->top, 0, 80 + (184 * 120 / H)));
        cv_text_on((W - text_w(&AF_S, "on Pendel by H\xFCgelton")) / 2, 202, &AF_S, "on Pendel by H\xFCgelton",
                   mix565(p->ink, 0, 150), mix565(p->top, 0, 80 + (202 * 120 / H)));
        cy0 = SC0;
        cy1 = SC1;
        cv_oy = 0;
        cv_blit(0, y);
    }
    lcd_sync();
    (void)pendel_ui_splash;
}
