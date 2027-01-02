/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Axo (AION) */
/* AION's engine. See aion.h. Conventions:
 *   samples   Q15 in int32 (32767 full scale); every delay line is int16, every write to one is saturated
 *   pitch     1/256 semitone from MIDI note 0
 *   levels    Q15; envelopes Q24 (1 << 24 = full)
 *   control   every CB samples (a "tick", ~1.4 kHz): envelopes, LFOs, the generators; the samples between ramp
 * Products stay in 32 bits: a signal (|x| < 2^16) times a Q15 coefficient, or mulbig() for wider values. */
#include "aion.h"

#include "pd_tables.h"          /* PD_FS, PD_SINE[1025], PD_NOTE_INC[128], PD_SVF_F[257] */

#define FS PD_FS
#define CB 32u                   /* samples a tick */
#define TPS (FS / CB)            /* ticks a second, ~1378 */
#define ENV_FULL (1 << 24)

/* --------------------------------------------------------------------------------------------------- helpers --- */
static inline int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int32_t sat16(int32_t v) { return clampi(v, -32768, 32767); }
static inline int32_t mul15(int32_t a, int32_t b) { return (a * b) >> 15; }        /* |a| < 2^16, |b| <= 2^15 */
/* h * g >> 15 for |h| < 2^23 and 0 <= g < 2^15, in 32 bits */
static inline int32_t mulbig(int32_t h, int32_t g) { return (((h >> 8) * g) >> 7) + (((h & 255) * g) >> 15); }
static inline int32_t sine(uint32_t ph)
{
    uint32_t i = ph >> 22;
    int32_t a = PD_SINE[i], b = PD_SINE[i + 1];
    return a + (((b - a) * (int32_t)((ph >> 7) & 0x7FFFu)) >> 15);
}
static inline int32_t ticks_ms(int32_t ms) { return ms * (int32_t)TPS / 1000; }
/* a one-pole coefficient (Q15) for a cutoff index 0..256 (20 Hz * 2^(10 k / 256)) */
static inline int32_t pole(int32_t idx) { return PD_SVF_F[clampi(idx, 0, 256)]; }
/* a decay a tick (the amount taken off, Q15 of the level) for a time constant in ms */
static int32_t decay_dk(int32_t ms)
{
    int32_t t = ticks_ms(ms);
    int32_t dk = t > 0 ? 32768 / t : 16384;
    return clampi(dk, 1, 16384);
}
static inline int32_t env_decay(int32_t lvl, int32_t dk) { return lvl - (((lvl >> 8) * dk) >> 7); }

static uint32_t rs = 0x2545F491u;
static inline uint32_t rnd(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs;
}
static inline uint32_t rnd_n(uint32_t n) { return ((rnd() >> 16) * n) >> 16; }       /* 0 .. n-1, n <= 65536 */
static inline int32_t rnd_range(int32_t lo, int32_t hi) { return lo + (int32_t)rnd_n((uint32_t)(hi - lo + 1)); }

static uint32_t pitch_inc(int32_t p)
{
    p = clampi(p, 0, 127 << 8);
    uint32_t n = (uint32_t)p >> 8, f = (uint32_t)p & 255u;
    if (n == 127)
        return PD_NOTE_INC[127];
    uint32_t a = PD_NOTE_INC[n], b = PD_NOTE_INC[n + 1];
    return a + ((b - a) >> 8) * f;
}

/* ------------------------------------------------------------------------------------------------ wavetables --- */
#define TLEN 1024u
enum { W_WARM, W_HOLLOW, W_ORGAN, W_SOFT, W_CHOIR, W_TABLES };
static int16_t *tbl[W_TABLES][2];             /* [the wave][0 full, 1 for high notes (fewer harmonics)] */
#define LITE_INC 82748000u                     /* above ~850 Hz: the lite table (no harmonic past Nyquist) */

static inline int32_t tread(const int16_t *t, uint32_t ph)
{
    uint32_t i = ph >> 22;
    int32_t a = t[i], b = t[i + 1];
    return a + (((b - a) * (int32_t)((ph >> 7) & 0x7FFFu)) >> 15);
}

/* sum of harmonics amp[k] (Q15, k = 1..nh), normalised to a peak of 30000; t has TLEN + 1 entries */
static void make_table(int16_t *t, const int16_t *amp, unsigned nh)
{
    int32_t peak = 1;
    for (unsigned i = 0; i < TLEN; i++) {
        int32_t s = 0;
        for (unsigned k = 1; k <= nh; k++)
            if (amp[k - 1])
                s += (PD_SINE[(i * k) & (TLEN - 1u)] * amp[k - 1]) >> 15;
        t[i] = (int16_t)(s >> 2);                         /* (held small until the peak is known) */
        int32_t a = s < 0 ? -s : s;
        if (a > peak)
            peak = a;
    }
    for (unsigned i = 0; i < TLEN; i++)
        t[i] = (int16_t)((int32_t)t[i] * 30000 / (peak >> 2 ? peak >> 2 : 1));
    t[TLEN] = t[0];
}

static void make_tables(void)
{
    int16_t a[24];
    unsigned k;
    /* WARM: a saw rounded off above the 8th harmonic */
    for (k = 1; k <= 24; k++)
        a[k - 1] = (int16_t)(k <= 8 ? 32767 / (int32_t)k : 32767 * (int32_t)(28 - k) / (20 * (int32_t)k));
    make_table(tbl[W_WARM][0], a, 24);
    make_table(tbl[W_WARM][1], a, 8);
    /* HOLLOW: odd harmonics */
    for (k = 1; k <= 24; k++)
        a[k - 1] = (int16_t)(k & 1u ? 32767 / (int32_t)k : 0);
    make_table(tbl[W_HOLLOW][0], a, 23);
    make_table(tbl[W_HOLLOW][1], a, 7);
    /* ORGAN: drawbars */
    for (k = 0; k < 24; k++)
        a[k] = 0;
    a[0] = 32767; a[1] = 19660; a[2] = 14745; a[3] = 9830; a[5] = 6553; a[7] = 5898; a[9] = 2621; a[11] = 1966;
    make_table(tbl[W_ORGAN][0], a, 12);
    make_table(tbl[W_ORGAN][1], a, 4);
    /* SOFT: nearly a sine */
    for (k = 0; k < 24; k++)
        a[k] = 0;
    a[0] = 32767; a[1] = 11468; a[2] = 5898; a[3] = 2621;
    make_table(tbl[W_SOFT][0], a, 4);
    make_table(tbl[W_SOFT][1], a, 4);
    /* CHOIR: an "ah", its formants as they fall around D4 .. D5 (harmonics 3-4 and 9-10) */
    {
        static const int16_t AH[12] = { 26000, 11000, 20000, 17000, 5000, 2000, 1500, 2500, 5500, 4500, 2000, 900 };
        make_table(tbl[W_CHOIR][0], AH, 12);
        make_table(tbl[W_CHOIR][1], AH, 5);
    }
}

/* -------------------------------------------------------------------------------------------------- worlds --- */
/* what morphs between worlds (linearly, over MORPH_MS) */
enum {
    F_DRONE_LVL, F_DRONE_CUT, F_PAD_LVL, F_PAD_CUT, F_SPARK_LVL, F_WEATHER_LVL, F_CHORUS, F_DLY_MS, F_DLY_FB,
    F_DLY_SEND, F_REV_SEND, F_REV_SPACE, F_SHIMMER, F_DAMP, F_GAIN, F_DETUNE, F_SPARK_MS, F_CHORD_MS, F_W1, F_W2, F_N
};
/* F_*_CUT and F_DAMP: a cutoff index (0..256) << 7; F_GAIN Q12; F_DETUNE in 1/256 semitone; F_W1 / F_W2: the
 * weather's own two values (WIND: the band's centre index << 7 and its sweep; RAIN / STARS: drops a second x 10 and
 * the drops' centre index << 7; SURF: the swell's period in ms and the foam; FIRE: crackles a second and the rumble;
 * VOID: the band's centre << 7 and its sweep; BIRDS: their rests' mean in ms and the breeze) */

typedef struct {
    const char *name, *line;
    uint8_t root;                     /* the drone's root, MIDI */
    uint8_t nscale;
    int8_t scale[7];
    uint8_t nprog;
    int8_t prog[6];                   /* the chords: scale degrees */
    uint8_t nstack;
    int8_t stack[5];                  /* a chord's tones, in scale steps above its degree */
    uint8_t drone_w, pad_w;
    int16_t drone_mix[3];             /* the sub (an octave down), the root, the fifth: Q15 */
    uint8_t pad_oct;                  /* the pads sit this many semitones above the root */
    uint16_t pad_att, pad_rel;        /* ms */
    uint8_t spark_kind;               /* 0 FM, 1 plucked string */
    uint16_t fm_ratio;                /* Q8 */
    uint16_t fm_index;                /* Q15 */
    uint16_t fm_idx_ms, spark_ms;     /* the brightness' and the level's time constants */
    uint8_t spark_lo, spark_hi;       /* the register, MIDI */
    uint8_t weather;
    int32_t f[F_N];
} world_t;

#define IDX(i) ((i) << 7)

static const world_t WORLDS[AI_WORLDS] = {
    { "HALCYON", "dawn over a calm sea", 38, 7, { 0, 2, 4, 5, 7, 9, 11 }, 4, { 0, 4, 5, 3 }, 5, { 0, 2, 4, 6, 8 },
      W_WARM, W_SOFT, { 12000, 16000, 9000 }, 24, 5200, 7000, 0, 512, 9000, 900, 2600, 74, 93, AI_W_SURF,
      { 14699, IDX(118), 16500, IDX(150), 9000, 15000, 16000, 520, 14500, 10000, 15000, 17500, 8000, IDX(170), 3870, 6, 2600, 15000, 9500, 12000 } },
    { "NYX", "night, and the wind outside", 33, 7, { 0, 2, 3, 5, 7, 8, 10 }, 4, { 0, 5, 3, 6 }, 4, { 0, 2, 4, 6 },
      W_HOLLOW, W_WARM, { 14000, 15000, 7000 }, 24, 6500, 9000, 0, 896, 7000, 600, 5200, 69, 86, AI_W_WIND,
      { 15399, IDX(100), 14500, IDX(128), 8500, 16000, 12000, 610, 16000, 9000, 17000, 22000, 3000, IDX(140), 4450, 5, 5200, 19000, IDX(92), 40 } },
    { "BOREAS", "ice and the north wind", 40, 7, { 0, 2, 3, 5, 7, 9, 10 }, 4, { 0, 1, 3, 4 }, 4, { 0, 3, 4, 8 },
      W_SOFT, W_HOLLOW, { 9000, 16000, 11000 }, 24, 4200, 6500, 0, 1792, 5000, 400, 2200, 81, 100, AI_W_WIND,
      { 13300, IDX(135), 14000, IDX(160), 8000, 13000, 14000, 430, 17500, 11000, 16000, 19500, 14000, IDX(190), 3420, 8, 2000, 14000, IDX(142), 52 } },
    { "LETHE", "a slow river, rain on it", 41, 5, { 0, 2, 4, 7, 9 }, 4, { 0, 3, 4, 1 }, 4, { 0, 2, 3, 6 }, W_SOFT,
      W_WARM, { 11000, 15000, 9000 }, 24, 3500, 6000, 1, 256, 0, 0, 3800, 60, 79, AI_W_RAIN,
      { 12600, IDX(112), 15000, IDX(138), 15000, 14000, 15000, 380, 13500, 14000, 14000, 16000, 5000, IDX(160), 4980, 6, 1500, 13000, 80, IDX(190) } },
    { "HYPERION", "the sun, and the light it throws", 36, 7, { 0, 2, 4, 6, 7, 9, 11 }, 4, { 0, 1, 4, 0 }, 5,
      { 0, 2, 4, 6, 8 }, W_WARM, W_ORGAN, { 10000, 16000, 12000 }, 24, 3800, 6500, 0, 1024, 7000, 500, 3000, 72, 91,
      AI_W_FIRE, { 13300, IDX(140), 14000, IDX(168), 9000, 9000, 18000, 470, 14000, 10000, 16000, 18500, 19000, IDX(200), 4540, 7, 2400, 12000, 18, 9000 } },
    { "TARTARUS", "the deep below the deep", 34, 7, { 0, 1, 3, 5, 7, 8, 10 }, 4, { 0, 1, 0, 6 }, 4, { 0, 2, 4, 7 },
      W_HOLLOW, W_HOLLOW, { 17000, 13000, 6000 }, 12, 8000, 11000, 0, 362, 9000, 700, 7000, 57, 72, AI_W_VOID,
      { 16800, IDX(92), 13500, IDX(112), 9000, 17000, 9000, 640, 12000, 8000, 19000, 25000, 0, IDX(120), 4100, 4, 7000, 22000, IDX(70), 14 } },
    { "HESPERIDES", "a garden at dusk, birds in it", 43, 7, { 0, 2, 4, 5, 7, 9, 10 }, 4, { 0, 6, 3, 0 }, 4,
      { 0, 2, 4, 8 }, W_SOFT, W_SOFT, { 9000, 15000, 10000 }, 24, 3000, 5500, 1, 256, 0, 0, 3200, 67, 86, AI_W_BIRDS,
      { 11900, IDX(120), 15000, IDX(150), 16000, 12500, 14000, 460, 11500, 12000, 13000, 15000, 4500, IDX(175), 4600, 5, 1800, 12000, 2400, 5000 } },
    { "ASTERION", "between the stars", 42, 7, { 0, 2, 3, 5, 7, 9, 10 }, 4, { 0, 4, 2, 5 }, 5, { 0, 2, 4, 6, 8 },
      W_SOFT, W_WARM, { 12000, 14000, 10000 }, 24, 5000, 8000, 0, 512, 5000, 300, 2800, 79, 98, AI_W_STARS,
      { 13300, IDX(115), 14000, IDX(145), 10500, 12000, 17000, 560, 18000, 12000, 16000, 21000, 15000, IDX(185), 4300, 9, 1300, 16000, 25, IDX(225) } },
    { "ARMAGEDDON", "the sky burns, the ground shakes", 31, 7, { 0, 1, 4, 5, 7, 8, 10 }, 4, { 0, 1, 0, 5 }, 4, { 0, 2, 4, 7 },
      W_WARM, W_HOLLOW, { 16000, 17000, 8000 }, 12, 7000, 9000, 0, 362, 12000, 1400, 6000, 55, 70, AI_W_FIRE,
      { 17500, IDX(104), 12500, IDX(108), 8000, 11000, 10000, 600, 13000, 8000, 18000, 23000, 0, IDX(118), 3900, 9, 6500, 17000, 24, 17000 } },
    { "ESCHATON", "the end of days", 29, 7, { 0, 1, 3, 5, 6, 8, 10 }, 4, { 0, 4, 1, 0 }, 4, { 0, 2, 4, 7 },
      W_WARM, W_WARM, { 13000, 18000, 9000 }, 12, 9000, 12000, 0, 723, 8000, 1800, 9000, 53, 68, AI_W_VOID,
      { 17500, IDX(96), 12000, IDX(100), 8000, 14000, 11000, 650, 14000, 8000, 19000, 26000, 0, IDX(110), 3900, 11, 11000, 26000, IDX(62), 20 } },
    { "ELYSIUM", "the fields above the clouds", 40, 7, { 0, 2, 4, 6, 7, 9, 11 }, 4, { 0, 1, 5, 4 }, 5, { 0, 2, 4, 6, 8 },
      W_SOFT, W_CHOIR, { 8000, 13000, 9000 }, 24, 3800, 7500, 1, 256, 0, 0, 4500, 66, 85, AI_W_STARS,
      { 9500, IDX(125), 17500, IDX(170), 11000, 6000, 20000, 520, 14000, 12000, 18000, 23000, 14000, IDX(195), 4300, 10, 1400, 14000, 10, IDX(205) } },
    { "GEHENNA", "the pit, burning", 30, 7, { 0, 1, 3, 4, 6, 8, 9 }, 4, { 0, 1, 0, 4 }, 4, { 0, 2, 4, 6 },
      W_WARM, W_CHOIR, { 15000, 17000, 10000 }, 12, 5000, 8000, 0, 362, 20000, 2600, 3800, 60, 78, AI_W_FIRE,
      { 17000, IDX(112), 13000, IDX(104), 8500, 15000, 14000, 380, 17000, 10000, 17000, 22000, 0, IDX(130), 3900, 14, 4500, 14000, 30, 20000 } },
    { "ATLANTIS", "the drowned city", 38, 7, { 0, 2, 3, 5, 7, 9, 10 }, 4, { 0, 3, 6, 4 }, 5, { 0, 2, 4, 6, 8 },
      W_SOFT, W_CHOIR, { 13000, 13000, 8000 }, 24, 6000, 9000, 0, 512, 5000, 400, 3500, 69, 86, AI_W_SURF,
      { 13000, IDX(100), 15500, IDX(118), 9500, 9000, 24000, 610, 18000, 13000, 19000, 25000, 5000, IDX(112), 4400, 10, 2800, 16000, 11000, 5000 } },
    { "PROMETHEUS", "neon rain, a city of brass", 31, 7, { 0, 2, 3, 5, 7, 8, 11 }, 4, { 0, 5, 3, 4 }, 4, { 0, 2, 4, 6 },
      W_WARM, W_WARM, { 12000, 11000, 6000 }, 24, 3500, 6000, 0, 256, 7000, 3000, 3500, 67, 84, AI_W_RAIN,
      { 8000, IDX(110), 19000, IDX(140), 9000, 5000, 20000, 480, 13000, 9000, 16000, 24000, 2000, IDX(150), 4200, 22, 5500, 14000, 300, IDX(190) } },
    { "CHRONOS", "the clock of the universe", 33, 7, { 0, 2, 3, 5, 7, 8, 10 }, 4, { 0, 5, 2, 6 }, 4, { 0, 2, 4, 6 },
      W_SOFT, W_HOLLOW, { 9000, 12000, 6000 }, 24, 3000, 4000, 0, 512, 6000, 1500, 550, 57, 88, AI_W_VOID,
      { 7000, IDX(100), 9000, IDX(130), 10500, 0, 12000, 600, 14000, 10000, 13000, 20000, 6000, IDX(160), 4100, 6, 3000, 12000, IDX(90), 10 } },
    { "HEPHAESTUS", "bronze, glass, the forge at rest", 36, 7, { 0, 1, 4, 5, 7, 8, 10 }, 4, { 0, 1, 3, 0 }, 4, { 0, 2, 4, 6 },
      W_SOFT, W_SOFT, { 6000, 5000, 2000 }, 24, 3000, 5000, 0, 512, 3000, 500, 3000, 60, 80, AI_W_VOID,
      { 4000, IDX(90), 0, IDX(110), 12000, 5000, 8000, 590, 13000, 9000, 18000, 25000, 5000, IDX(180), 4200, 4, 5000, 12000, IDX(96), 16 } },
    { "AETHER", "memory, scattered into light", 40, 7, { 0, 2, 4, 6, 7, 9, 11 }, 4, { 0, 1, 4, 5 }, 5, { 0, 2, 4, 6, 8 },
      W_SOFT, W_CHOIR, { 6000, 9000, 6000 }, 24, 2500, 5000, 1, 256, 0, 0, 2500, 64, 88, AI_W_STARS,
      { 6000, IDX(110), 7000, IDX(160), 10000, 3000, 18000, 430, 14000, 10000, 18000, 24000, 9000, IDX(180), 7000, 8, 1600, 12000, 12, IDX(200) } },
    { "BLOOM", "a garden opening", 41, 7, { 0, 2, 4, 6, 7, 9, 11 }, 4, { 0, 3, 1, 4 }, 5, { 0, 2, 4, 6, 8 },
      W_SOFT, W_CHOIR, { 7000, 12000, 9000 }, 24, 2800, 6000, 1, 256, 0, 0, 2600, 65, 89, AI_W_BIRDS,
      { 9000, IDX(122), 16000, IDX(168), 13500, 7000, 19000, 430, 17000, 14000, 17000, 22000, 7000, IDX(190), 4300, 10, 1200, 12000, 12000, 6000 } },
    { "ANUBIS", "the scales, in the desert", 38, 7, { 0, 1, 4, 5, 7, 8, 11 }, 4, { 0, 0, 1, 0 }, 3, { 0, 4, 7 },
      W_WARM, W_HOLLOW, { 9000, 16000, 12000 }, 12, 5000, 7000, 0, 256, 0, 0, 2000, 62, 81, AI_W_WIND,
      { 11000, IDX(125), 5000, IDX(105), 9000, 8000, 6000, 430, 12000, 9000, 11000, 19000, 0, IDX(165), 4200, 8, 2000, 14000, 9000, 9000 } },
    { "LEVIATHAN", "something vast, far below", 33, 7, { 0, 2, 3, 5, 7, 8, 10 }, 4, { 0, 5, 3, 0 }, 3, { 0, 4, 7 },
      W_SOFT, W_SOFT, { 14000, 11000, 5000 }, 12, 8000, 12000, 0, 256, 0, 0, 3000, 55, 74, AI_W_SURF,
      { 9000, IDX(95), 5000, IDX(95), 11000, 6000, 14000, 700, 19000, 16000, 22000, 27000, 0, IDX(105), 4200, 10, 3000, 18000, 7000, 3000 } },
    { "DAEDALUS", "eight bits in the labyrinth", 45, 7, { 0, 2, 3, 5, 7, 9, 10 }, 4, { 0, 3, 6, 4 }, 4, { 0, 2, 4, 6 },
      W_HOLLOW, W_HOLLOW, { 0, 0, 0 }, 24, 100, 500, 0, 256, 0, 0, 500, 60, 84, AI_W_STARS,
      { 0, IDX(90), 0, IDX(120), 12000, 1500, 0, 340, 11000, 9000, 4000, 9000, 0, IDX(210), 4300, 0, 500, 9000, 8, IDX(200) } },
    { "ORPHEUS", "a worn music box", 41, 7, { 0, 2, 4, 5, 7, 9, 11 }, 4, { 0, 5, 3, 4 }, 4, { 0, 2, 4, 6 },
      W_SOFT, W_SOFT, { 2500, 4000, 2000 }, 24, 3000, 5000, 0, 256, 0, 0, 1500, 72, 93, AI_W_RAIN,
      { 4000, IDX(100), 8000, IDX(110), 12000, 5000, 12000, 420, 13000, 10000, 13000, 20000, 0, IDX(130), 4300, 12, 1500, 12000, 250, IDX(140) } },
    { "INFERNO", "nine circles down", 36, 7, { 0, 1, 3, 5, 6, 8, 9 }, 4, { 0, 1, 0, 4 }, 3, { 0, 4, 7 },
      W_WARM, W_CHOIR, { 10000, 14000, 10000 }, 12, 5000, 9000, 0, 362, 0, 0, 3000, 55, 74, AI_W_FIRE,
      { 12000, IDX(105), 11000, IDX(108), 12000, 9000, 14000, 620, 16000, 12000, 20000, 26000, 0, IDX(120), 3900, 14, 4000, 16000, 20, 15000 } },
    { "AVALON", "the enchanted isle", 39, 7, { 0, 2, 4, 6, 7, 9, 11 }, 4, { 0, 1, 4, 3 }, 4, { 0, 2, 4, 6 },
      W_SOFT, W_CHOIR, { 6000, 9000, 7000 }, 24, 3500, 7000, 1, 256, 0, 0, 2000, 70, 94, AI_W_STARS,
      { 7000, IDX(125), 10000, IDX(160), 12000, 5000, 18000, 390, 18000, 15000, 18000, 24000, 13000, IDX(205), 4300, 9, 1200, 12000, 14, IDX(210) } },
    { "SYLVANUS", "deep in the green", 38, 5, { 0, 3, 5, 7, 10 }, 4, { 0, 2, 0, 3 }, 3, { 0, 2, 4 },
      W_SOFT, W_HOLLOW, { 7000, 10000, 5000 }, 12, 3000, 5000, 0, 256, 0, 0, 1500, 60, 80, AI_W_BIRDS,
      { 7000, IDX(110), 6000, IDX(115), 12000, 12000, 7000, 390, 12000, 8000, 10000, 18000, 0, IDX(170), 4300, 8, 1500, 14000, 12000, 9000 } },
};

static const char *const PARAM_NAMES[AI_PARAMS] = { "DENSITY", "EVOLVE", "SPACE", "ECHO", "MOTION", "WEATHER",
                                                    "GUITAR", "BRIGHT", "SHIMMER", "DRONE" };
static const char *const KEY_NAMES[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

/* --------------------------------------------------------------------------------------------------- state --- */
#define NPAD 8
#define NSPARK 6
#define NKEYS 4
#define KSLEN 1024u
#define CHO_LEN 2048u
#define DLY_LEN 28672u                         /* 650 ms at 44.1 kHz, each side */
#define SH_LEN 4096u
#define MORPH_MS 5000
#define MASTER 11600                           /* -9 dB: the worlds' F_GAIN at 4096 sit near -20 dB RMS */

static const uint16_t REV_LEN[8] = { 1423, 1747, 2011, 2333, 2663, 2999, 3323, 3671 };
static const uint16_t AP_LEN[4] = { 177, 133, 473, 347 };
/* the reverb's feedback (decay a loop x 1/sqrt 8, Q15) for SPACE 0..32: RT60 1.2 s .. 40 s */
static const int16_t REV_G[33] = { 8337, 8627, 8895, 9142, 9370, 9579, 9770, 9944, 10103, 10247, 10379, 10498,
                                   10606, 10704, 10792, 10872, 10944, 11008, 11067, 11120, 11167, 11210, 11248, 11283,
                                   11314, 11342, 11367, 11389, 11409, 11427, 11444, 11458, 11471 };
#define REV_G_HOLD 11584

enum { PS_IDLE, PS_WAIT, PS_ATT, PS_SUS, PS_REL };

typedef struct {
    uint32_t ph[2];
    int32_t pitch;                    /* the note, 1/256 semitone (the tape is added when the increments are made) */
    int32_t lvl, step, dk;            /* Q24; attack step a tick; release dk */
    int32_t wait, hold;               /* ticks */
    int32_t a0, a1;                   /* the amplitude at the tick's start and end, Q15 */
    int32_t lp1, lp2;
    int32_t gl, gr;
    int32_t cut;                      /* an offset to the pads' cutoff, index << 7 */
    uint8_t st, w;
} pad_t;

typedef struct {
    uint8_t kind, on, gate;
    int32_t vel, note;
    uint32_t cph, mph, cinc, minc;
    int32_t pitch;
    uint16_t ratio;
    int32_t idx, idx_dk;              /* FM index Q15 and its decay */
    int32_t lvl, step, dk, sus;       /* Q24 */
    int32_t a0, a1;
    int32_t gl, gr;
    int16_t *ks;
    int32_t ks_len;                   /* Q8 */
    uint32_t ks_w;
    int32_t ks_prev, ks_damp, ks_fb;
} spark_t;

typedef struct {
    uint8_t type;
    int32_t s[12];                    /* filter states */
    int32_t g[2], gt[2], gc[2];       /* the gust (or swell) a side: now, its target, ticks to a new target */
    int32_t env[2], bp[2][2], f[2];   /* drops: their envelope, their band-pass states, its coefficient */
    uint32_t ph[2], inc[2], sph[2], sinc[2];
    int32_t dinc[2], amp[2], cnt[2], len[2], left[2];
} weather_t;

/* the last four worlds have engines of their own; the rest share the first */
enum { EN_CLASSIC, EN_ANALOG, EN_PULSE, EN_GLASS, EN_GRAIN, EN_FLUTE, EN_WHALE, EN_CHIP, EN_BOX, EN_INFERNO, EN_MAGIC, EN_JUNGLE };
#define NSOLO 4
enum { SO_FLUTE, SO_WHALE, SO_SQUARE, SO_NOISE, SO_BOX };
typedef struct { uint32_t ph; int32_t kind, pitch, target, glide, lvl, top, step, dk, a0, a1, gl, gr; } solo_t;
#define NMODE 20
#define NGRAIN 12
typedef struct { uint32_t ph, inc; int32_t lvl, step, dk, top, gl, gr, a0, a1; } mode_t_;
typedef struct { int32_t t, len, rate, winc, gl, gr; uint32_t start; } grain_t;
typedef struct { uint32_t ph; int32_t pitch, low, lvl, dk, a0, a1; } boom_t;

static struct {
    ai_state_t st;
    mode_t_ mode[NMODE];
    grain_t grain[NGRAIN];
    boom_t boom;
    solo_t solo[NSOLO];               /* the four newest engines' voices */
    int32_t solo_left, solo_n, solo_deg, beat_n, drum_left;
    uint32_t solo_vib;
    int32_t ch[6];                    /* the chord sounding, for the sequencer and the strikes */
    unsigned nch;
    int32_t seq_left, seq_n, strike_left, grain_left, dr_mute;
    uint32_t cap_w;
    uint32_t seed;
    int32_t p[AI_PARAMS];
    /* the world and the morph */
    unsigned world, next;
    int32_t morph;                    /* Q15; 32767: done */
    int32_t from[F_N], tgt[F_N], lv[F_N];
    int8_t key;                       /* MUTATE's transposition, semitones */
    uint8_t order[6];                 /* the progression's order (MUTATE shuffles it) */
    unsigned prog_i;
    int32_t chord_left;               /* ticks */
    int32_t spark_left, phrase_left, phrase_gap, spark_deg;
    int32_t spark_shift;              /* MUTATE: the sparks' register, semitones */
    /* the tape */
    int32_t tape_set, tape_now, tape_pitch, wow_ph;   /* the tape set, where it has glided to, and that with its wow */
    /* slow drifts: 4 smooth random walks, Q15 -32768..32767 */
    int32_t drift[4], drift_t[4], drift_c[4];
    /* drone */
    uint32_t dph[3][2];
    int32_t dpitch[3];
    int32_t drlp[4];
    int32_t d_a0, d_a1;
    unsigned dw_from, dw_to;
    /* parts */
    pad_t pad[NPAD];
    spark_t spark[NSPARK + NKEYS];
    weather_t wx[2];                  /* [0] the world's, [1] the next world's during a morph */
    /* FX */
    int16_t *cho, *dl, *dr, *rev[8], *ap[4], *sh;
    uint32_t cho_w, dly_w, rev_w[8], ap_w[4], sh_w;
    uint32_t cho_ph;
    uint32_t vib_ph;                  /* the choir's vibrato */
    int32_t dly_t;                    /* Q8 samples, slewing to F_DLY_MS */
    int32_t dlp[4];
    int32_t rlp[8];
    int32_t sh_d, sh_lp, sh_fb;
    uint32_t rmod_ph;
    int32_t rin_gain;                 /* Q15: the reverb's input (HOLD takes it away) */
    int8_t hold, one_chord;           /* one_chord: a new world or key still gets its chord under HOLD */
    int32_t rise, beat_left;          /* HOLD's build (Q15) and its heartbeat */
    uint32_t riser[2];
    int32_t riser_a;
    int32_t wx_gain;                  /* Q15: the weather's fade (HOLD: to 0) */
    /* the guitar */
    int32_t g_hp, g_env, g_gate;
    /* the output */
    int32_t hp[2];
    int32_t pk[2];
    /* levels for the screen */
    int32_t m_drone, m_pads, m_wx, m_gtr;
    /* the tick */
    unsigned tick_left;
} E;

/* ---------------------------------------------------------------------------------------------- the scale --- */
static const world_t *WN(void) { return &WORLDS[E.next]; }
static inline int eng(void)
{
    return E.next >= 18u ? (int)E.next - 13 : E.next >= 13u && E.next <= 16u ? (int)E.next - 12 : EN_CLASSIC;
}
static int32_t root_now(void) { return (int32_t)WN()->root + E.key; }

/* a scale degree of world w (any integer) to a semitone offset from its root */
static int32_t degree(const world_t *w, int32_t d)
{
    int32_t n = w->nscale, o = d >= 0 ? d / n : -((-d + n - 1) / n);
    return 12 * o + w->scale[d - o * n];
}

/* ------------------------------------------------------------------------------------------------ the pads --- */
static void pan_gains(int32_t pan, int32_t *gl, int32_t *gr)  /* pan 0 .. 32767, equal power */
{
    uint32_t q = (uint32_t)clampi(pan, 0, 32767) << 14;         /* 0 .. a quarter cycle (2^30) */
    *gl = sine(q + 0x40000000u);                                /* cos */
    *gr = sine(q);
}

static pad_t *pad_free(void)
{
    pad_t *best = &E.pad[0];
    int32_t bl = 0x7FFFFFFF;
    for (unsigned i = 0; i < NPAD; i++) {
        pad_t *v = &E.pad[i];
        if (v->st == PS_IDLE)
            return v;
        int32_t l = v->st == PS_REL ? v->lvl : v->lvl + ENV_FULL;      /* the quietest release first */
        if (l < bl) {
            bl = l;
            best = v;
        }
    }
    return best;
}

static int32_t density_scale(void)            /* Q8: 1.4x at DENSITY 0 .. 1x .. 0.7x at the top (times: shorter) */
{
    int32_t d = E.p[AI_P_DENSITY];
    return d < 16384 ? 358 - ((d * 102) >> 14) : 256 - (((d - 16384) * 77) >> 14);
}

int32_t ai_evolve_secs(int32_t v) { return 5 + (clampi(v, 0, 32767) * 25 + 16383) / 32767; }
static int32_t evolve_ms(void) { return 5000 + E.p[AI_P_EVOLVE] * 25000 / 32767; }

static void boom_hit(int32_t note, int32_t amp, int32_t ms)
{
    E.boom.low = note << 8;
    E.boom.pitch = (note + 22) << 8;                   /* it falls to its note */
    E.boom.lvl = amp << 9;
    E.boom.dk = decay_dk(ms);
}

static void chord_next(void)
{
    const world_t *w = WN();
    E.prog_i = (E.prog_i + 1u) % w->nprog;
    int32_t c = w->prog[E.order[E.prog_i] % w->nprog];
    int32_t np = 2 + ((E.p[AI_P_DENSITY] * 5) >> 15);                 /* 2 .. 6 voices a chord */
    int32_t T = evolve_ms();                           /* the pads must swell and fade inside it */
    int32_t att = w->pad_att < T / 3 ? w->pad_att : T / 3;
    int32_t rel = w->pad_rel < T * 2 / 3 ? w->pad_rel : T * 2 / 3;
    for (unsigned i = 0; i < NPAD; i++)
        if (E.pad[i].st == PS_ATT || E.pad[i].st == PS_SUS || E.pad[i].st == PS_WAIT) {
            if (E.pad[i].st == PS_WAIT)
                E.pad[i].st = PS_IDLE;
            else {
                E.pad[i].st = PS_REL;
                E.pad[i].dk = decay_dk(rel / 3);
            }
        }
    int32_t base = root_now() + w->pad_oct;
    int32_t first = (int32_t)rnd_n(w->nstack);
    for (int32_t j = 0; j < np; j++) {
        pad_t *v = pad_free();
        int32_t k = (first + j) % w->nstack, oct = (first + j) / w->nstack;
        int32_t semi = degree(w, c + w->stack[k]) + 12 * oct;
        int32_t note = base + semi;
        while (note > base + 22)
            note -= 12;
        if (j == 0 && (rnd() & 3u) == 0u)
            note -= 12;                                                 /* now and then a low tone under it */
        v->pitch = note << 8;
        v->st = PS_WAIT;
        v->wait = ticks_ms((int32_t)rnd_n((uint32_t)(att * 2 / 3 + 1)));
        v->lvl = 0;
        int32_t a = att / 2 + (int32_t)rnd_n((uint32_t)att + 1u);
        v->step = ENV_FULL / clampi(ticks_ms(a), 1, 1 << 20);
        v->hold = 0x7FFFFFFF;
        v->dk = decay_dk(rel / 3);
        v->w = w->pad_w;
        v->cut = (int32_t)rnd_n(IDX(16)) - IDX(8);
        pan_gains(6000 + (int32_t)rnd_n(20768), &v->gl, &v->gr);
        v->ph[0] = rnd();
        v->ph[1] = rnd();
    }
    for (int32_t j = 0; j < np && j < 6; j++)
        E.ch[j] = base + degree(w, c + w->stack[(first + j) % w->nstack]) + 12 * ((first + j) / w->nstack);
    E.nch = (unsigned)(np < 6 ? np : 6);
    E.seq_n = 0;
    if (eng() == EN_ANALOG)
        boom_hit(root_now() - 12, 26000, 2600);
    E.chord_left = ticks_ms(T) * (29 + (int32_t)rnd_n(7)) >> 5;       /* EVOLVE, about +-10% */
    E.st.chord++;
}

static void pads_tick(void)
{
    for (unsigned i = 0; i < NPAD; i++) {
        pad_t *v = &E.pad[i];
        v->a0 = v->a1;
        switch (v->st) {
        case PS_WAIT:
            if (--v->wait <= 0)
                v->st = PS_ATT;
            break;
        case PS_ATT:
            v->lvl += v->step;
            if (v->lvl >= ENV_FULL) {
                v->lvl = ENV_FULL;
                v->st = PS_SUS;
            }
            break;
        case PS_SUS:
            break;
        case PS_REL:
            v->lvl = env_decay(v->lvl, v->dk);
            if (v->lvl < (1 << 12)) {
                v->lvl = 0;
                v->st = PS_IDLE;
            }
            break;
        default:
            break;
        }
        v->a1 = v->lvl >> 9;
    }
}

static void pads_render(int32_t *L, int32_t *R, unsigned o, unsigned n)
{
    int32_t cut0 = (E.lv[F_PAD_CUT] + mul15(E.drift[1], IDX(10)) + ((E.p[AI_P_BRIGHT] - 16384) >> 2)) >> 7;
    int32_t det = E.lv[F_DETUNE] * (8192 + (E.p[AI_P_MOTION] >> 1)) >> 14;
    int32_t lvl = E.lv[F_PAD_LVL];
    int32_t meter = 0;
    for (unsigned i = 0; i < NPAD; i++) {
        pad_t *v = &E.pad[i];
        if (v->st == PS_IDLE || v->st == PS_WAIT)
            continue;
        int32_t p = v->pitch + E.tape_pitch;
        if (v->w == W_CHOIR)                                /* each singer's own vibrato: ~5 Hz, +-12 cents */
            p += (sine(E.vib_ph + i * 0x2D000000u) * 30) >> 15;
        int brass = eng() == EN_ANALOG;
        if (brass)
            p -= (32767 - v->a1) >> 9;                      /* up to the note as it swells */
        uint32_t i0 = pitch_inc(p - det), i1 = pitch_inc(p + det + 2);
        const int16_t *t = tbl[v->w][i1 > LITE_INC];
        int32_t a = pole(cut0 + (v->cut >> 7) + ((v->pitch >> 8) - 60) / 3 +
                         (brass ? ((v->a1 * 100) >> 15) - 55 : 0));
        int32_t q = brass ? 24000 : 0;
        int32_t a0 = mul15(v->a0, lvl), a1 = mul15(v->a1, lvl);
        int32_t lp1 = v->lp1, lp2 = v->lp2, gl = v->gl, gr = v->gr;
        uint32_t ph0 = v->ph[0], ph1 = v->ph[1];
        for (unsigned k = 0; k < n; k++) {
            int32_t x = (tread(t, ph0) + tread(t, ph1)) >> 1;
            ph0 += i0;
            ph1 += i1;
            x += mul15(clampi(lp1 - lp2, -40000, 40000), q);
            lp1 += ((x - lp1) * a) >> 15;
            lp2 += ((lp1 - lp2) * a) >> 15;
            int32_t amp = a0 + (((a1 - a0) * (int32_t)(o + k)) >> 5);
            int32_t y = mul15(lp2, amp);
            L[k] += mul15(y, gl);
            R[k] += mul15(y, gr);
        }
        v->lp1 = lp1;
        v->lp2 = lp2;
        v->ph[0] = ph0;
        v->ph[1] = ph1;
        meter += a1;
    }
    E.m_pads = mul15(clampi(meter, 0, 32767), lvl);
}

/* ---------------------------------------------------------------------------------------------- the drone --- */
static void drone_render(int32_t *L, int32_t *R, unsigned o, unsigned n)
{
    const world_t *wa = &WORLDS[E.dw_from], *wb = &WORLDS[E.dw_to];
    int32_t xf = E.dw_from == E.dw_to ? 0 : E.morph;            /* the waves cross as the world morphs */
    int32_t mix[3];
    for (unsigned j = 0; j < 3; j++)
        mix[j] = wa->drone_mix[j] + (((wb->drone_mix[j] - wa->drone_mix[j]) * xf) >> 15);
    int32_t det = E.lv[F_DETUNE] * (4096 + (E.p[AI_P_MOTION] >> 1)) >> 13;
    int32_t a0 = E.d_a0, a1 = E.d_a1;
    int32_t c = (E.lv[F_DRONE_CUT] + mul15(E.drift[0], IDX(14)) + ((E.p[AI_P_BRIGHT] - 16384) >> 2) + (E.rise >> 2)) >> 7;   /* the build opens it */
    int32_t ka = pole(c), kb = pole(c + 6);
    for (unsigned j = 0; j < 3; j++) {
        int32_t p = E.dpitch[j] + E.tape_pitch;
        uint32_t ia = pitch_inc(p - det - (j == 2 ? 3 : 0)), ib = pitch_inc(p + det);
        const int16_t *ta = tbl[wa->drone_w][ia > LITE_INC], *tb = tbl[wb->drone_w][ia > LITE_INC];
        uint32_t pa = E.dph[j][0], pb = E.dph[j][1];
        int32_t m = mix[j];
        for (unsigned k = 0; k < n; k++) {
            int32_t sa = tread(ta, pa), sb = tread(ta, pb);
            if (xf) {
                sa += ((tread(tb, pa) - sa) * xf) >> 15;
                sb += ((tread(tb, pb) - sb) * xf) >> 15;
            }
            pa += ia;
            pb += ib;
            L[k] += mul15(sa, m);
            R[k] += mul15(sb, m);
        }
        E.dph[j][0] = pa;
        E.dph[j][1] = pb;
    }
    int32_t l1 = E.drlp[0], l2 = E.drlp[1], r1 = E.drlp[2], r2 = E.drlp[3];
    for (unsigned k = 0; k < n; k++) {
        int32_t amp = a0 + (((a1 - a0) * (int32_t)(o + k)) >> 5);
        l1 += ((L[k] - l1) * ka) >> 15;
        l2 += ((l1 - l2) * kb) >> 15;
        r1 += ((R[k] - r1) * ka) >> 15;
        r2 += ((r1 - r2) * kb) >> 15;
        L[k] = mul15(l2, amp);
        R[k] = mul15(r2, amp);
    }
    E.drlp[0] = l1;
    E.drlp[1] = l2;
    E.drlp[2] = r1;
    E.drlp[3] = r2;
}

static void drone_tick(void)
{
    const world_t *w = WN();
    static const int32_t OFS[3] = { -12, 0, 7 };
    for (unsigned j = 0; j < 3; j++) {
        int32_t t = (root_now() + OFS[j]) << 8, d = t - E.dpitch[j];
        if (d) {                                         /* a glide of a few seconds, a little faster at the end */
            int32_t s = d / 600;
            E.dpitch[j] += s ? s : d > 0 ? 1 : -1;
        }
    }
    E.d_a0 = E.d_a1;
    /* the drone breathes: MOTION deepens it */
    int32_t br = mul15(E.drift[2], 4000 + (E.p[AI_P_MOTION] >> 2));
    E.d_a1 = clampi(mul15(E.lv[F_DRONE_LVL], 26000 + br), 0, 32767);
    E.d_a1 = clampi((E.d_a1 * E.p[AI_P_DRONE]) >> 14, 0, 32767);         /* DRONE: 0 .. twice */
    E.m_drone = E.d_a1;
    (void)w;
}

/* -------------------------------------------------------------------------------------- sparks and the keys --- */
static spark_t *spark_free(unsigned from, unsigned to)
{
    spark_t *best = &E.spark[from];
    int32_t bl = 0x7FFFFFFF;
    for (unsigned i = from; i < to; i++) {
        spark_t *v = &E.spark[i];
        if (!v->on)
            return v;
        if (v->lvl < bl && !v->gate) {
            bl = v->lvl;
            best = v;
        }
    }
    return best;
}

static void spark_strike(spark_t *v, const world_t *w, int32_t note, int32_t vel, int32_t pan, int keys)
{
    v->on = 1;
    v->gate = (uint8_t)keys;
    v->kind = keys ? 0 : w->spark_kind;
    v->pitch = note << 8;
    v->ratio = keys ? (w->spark_kind ? 512 : w->fm_ratio) : w->fm_ratio;
    v->idx = keys ? (w->spark_kind ? 9000 : w->fm_index >> 1) : mul15(w->fm_index, 16384 + (vel >> 1));
    v->idx_dk = decay_dk(keys ? 900 : w->fm_idx_ms ? w->fm_idx_ms : 1);
    v->lvl = 0;
    v->step = ENV_FULL / ticks_ms(keys ? 6 : 3);
    v->dk = decay_dk(keys ? 2200 : w->spark_ms);
    v->sus = keys ? ENV_FULL / 3 : 0;
    v->a1 = 0;
    v->cph = 0;
    v->mph = 0;
    pan_gains(pan, &v->gl, &v->gr);
    v->a0 = 0;
    if (!keys && eng() == EN_ANALOG)
        v->step = ENV_FULL / ticks_ms(450);               /* a lead that swells */
    v->vel = vel;
    v->note = note;
    if (v->kind == 1) {                                   /* a plucked string: the line filled with a noise burst */
        uint32_t inc = pitch_inc((note << 8) + E.tape_pitch);
        uint32_t len = 0xFFFFFFFFu / (inc >> 8 ? inc >> 8 : 1u);
        if (len > (KSLEN - 2u) << 8)
            len = (KSLEN - 2u) << 8;
        if (len < (8u << 8))
            len = 8u << 8;
        v->ks_len = (int32_t)len - 128;
        int32_t bright = 5000 + (vel >> 1), lp = 0, n = (int32_t)(len >> 8) + 2;   /* a softer pick when quieter */
        for (int32_t i = 0; i < (int32_t)KSLEN; i++)
            v->ks[i] = 0;
        for (int32_t i = 0; i < n; i++) {
            int32_t x = (int32_t)rnd() >> 17;
            lp += ((x - lp) * bright) >> 15;
            v->ks[i] = (int16_t)sat16(mul15(lp, vel) * 5);
        }
        v->ks_w = (uint32_t)n;
        v->ks_prev = 0;
        v->ks_damp = 4000 + (int32_t)rnd_n(5000);
        v->ks_fb = 32740 - (note > 76 ? (note - 76) * 4 : 0);
        v->step = ENV_FULL;                               /* the string's own decay shapes it */
        v->vel = 32767;                                   /* (the burst holds the velocity) */
        v->dk = decay_dk(w->spark_ms);
    }
}

static void sparks_tick(void)
{
    const world_t *w = WN();
    /* the generator: phrases of 1..4 notes, a random walk over the scale */
    if (E.hold || eng() == EN_PULSE || eng() == EN_GLASS || eng() >= EN_FLUTE) {
        E.phrase_left = 0;                      /* HOLD: no new sparks; those sounding ring out */
    } else if (E.phrase_left > 0) {
        if (--E.phrase_gap <= 0) {
            E.phrase_left--;
            int32_t step = (int32_t)rnd_n(5) - 2;
            if (!step)
                step = (rnd() & 1u) ? 1 : -1;
            E.spark_deg += step;
            int32_t r = root_now(), lo = w->spark_lo + E.spark_shift, hi = w->spark_hi + E.spark_shift;
            int32_t note = r + degree(w, E.spark_deg);
            for (int g = 0; g < 8 && note > hi; g++)
                note = r + degree(w, E.spark_deg -= 2);
            for (int g = 0; g < 8 && note < lo; g++)
                note = r + degree(w, E.spark_deg += 2);
            int32_t vel = 11000 + (int32_t)rnd_n(21000);
            int32_t pan = 3000 + (int32_t)rnd_n(26768);
            spark_strike(spark_free(0, NSPARK), w, note, vel, pan, 0);
            E.st.sparks++;
            E.st.spark_x = (uint8_t)(pan >> 7);
            E.st.spark_y = (uint8_t)clampi((note - lo) * 255 / (hi - lo > 0 ? hi - lo : 1), 0, 255);
            E.phrase_gap = ticks_ms(140 + (int32_t)rnd_n(420));
        }
    } else if (--E.spark_left <= 0) {
        uint32_t r = rnd_n(100);
        E.phrase_left = r < 55 ? 1 : r < 80 ? 2 : r < 93 ? 3 : 4;
        E.phrase_gap = 0;
        int32_t mean = (E.lv[F_SPARK_MS] * density_scale()) >> 8;
        mean = (mean * density_scale()) >> 8;                  /* (twice: the sparks follow DENSITY more) */
        E.spark_left = ticks_ms(mean * 2 / 5 + (int32_t)rnd_n((uint32_t)mean * 6 / 5 + 1u));
    }
    for (unsigned i = 0; i < NSPARK + NKEYS; i++) {
        spark_t *v = &E.spark[i];
        if (!v->on)
            continue;
        v->a0 = v->a1;
        if (v->step) {
            v->lvl += v->step;
            if (v->lvl >= ENV_FULL) {
                v->lvl = ENV_FULL;
                v->step = 0;
            }
        } else if (v->gate) {
            if (v->lvl > v->sus)
                v->lvl = env_decay(v->lvl, v->dk >> 1) - 1;
        } else {
            v->lvl = env_decay(v->lvl, v->dk);
            if (v->lvl < (1 << 11)) {
                v->lvl = 0;
                v->on = 0;
            }
        }
        v->idx = env_decay(v->idx << 8, v->idx_dk) >> 8;
        v->a1 = mul15(v->lvl >> 9, v->vel);
        uint32_t ci = pitch_inc(v->pitch + E.tape_pitch);
        v->cinc = ci;
        v->minc = (ci >> 8) * v->ratio;
    }
}

static void sparks_render(int32_t *L, int32_t *R, unsigned o, unsigned n, int32_t lvl, int32_t klvl)
{
    for (unsigned i = 0; i < NSPARK + NKEYS; i++) {
        spark_t *v = &E.spark[i];
        if (!v->on)
            continue;
        int32_t g = i < NSPARK ? lvl : klvl;
        int32_t a0 = mul15(v->a0, g), a1 = mul15(v->a1, g), gl = v->gl, gr = v->gr;
        if (v->kind == 1) {
            int16_t *ks = v->ks;
            uint32_t w = v->ks_w;
            int32_t li = v->ks_len >> 8, lf = v->ks_len & 255, prev = v->ks_prev, dmp = v->ks_damp, fb = v->ks_fb;
            for (unsigned k = 0; k < n; k++) {
                int32_t r0 = ks[(w - (uint32_t)li) & (KSLEN - 1u)], r1 = ks[(w - (uint32_t)li - 1u) & (KSLEN - 1u)];
                int32_t y = r0 + (((r1 - r0) * lf) >> 8);
                int32_t f = y + (((prev - y) * dmp) >> 15);
                prev = y;
                ks[w & (KSLEN - 1u)] = (int16_t)sat16(mul15(f, fb));
                w++;
                int32_t amp = a0 + (((a1 - a0) * (int32_t)(o + k)) >> 5);
                int32_t s = mul15(y * 2, amp);
                L[k] += mul15(s, gl);
                R[k] += mul15(s, gr);
            }
            v->ks_w = w;
            v->ks_prev = prev;
        } else {
            uint32_t cp = v->cph, mp = v->mph, ci = v->cinc, mi = v->minc;
            int32_t idx = v->idx;
            for (unsigned k = 0; k < n; k++) {
                int32_t m = sine(mp);
                int32_t s = sine(cp + ((uint32_t)(m * idx) << 3));
                mp += mi;
                cp += ci;
                int32_t amp = a0 + (((a1 - a0) * (int32_t)(o + k)) >> 5);
                s = mul15(s, amp);
                L[k] += mul15(s, gl);
                R[k] += mul15(s, gr);
            }
            v->cph = cp;
            v->mph = mp;
        }
    }
}

/* ---------------------------------------------------------------------------------------------- the weather --- */
static void weather_start(weather_t *x, unsigned type)
{
    for (unsigned i = 0; i < sizeof *x; i++)
        ((uint8_t *)x)[i] = 0;
    x->type = (uint8_t)type;
    for (unsigned c = 0; c < 2; c++) {
        x->g[c] = 12000;
        x->gt[c] = 16000;
        x->sph[c] = c ? 0x60000000u : 0u;
        x->sinc[c] = 97352000u / 9000u;                   /* a 9 s swell */
        x->cnt[c] = ticks_ms(600 + 900 * (int32_t)c);
    }
}

/* a side's gust: a smooth random walk, a new target every 1..4 s */
static void gust_tick(weather_t *x, unsigned c, int32_t lo)
{
    if (--x->gc[c] <= 0) {
        x->gt[c] = lo + (int32_t)rnd_n((uint32_t)(32767 - lo));
        x->gc[c] = ticks_ms(1000 + (int32_t)rnd_n(3000));
    }
    x->g[c] += (x->gt[c] - x->g[c]) >> 10;
}

static void weather_tick(weather_t *x, int32_t w1, int32_t w2)
{
    unsigned c;
    switch (x->type) {
    case AI_W_WIND:
    case AI_W_VOID:
        for (c = 0; c < 2; c++) {
            gust_tick(x, c, x->type == AI_W_VOID ? 8000 : 3000);
            x->f[c] = PD_SVF_F[clampi((w1 >> 7) + (((x->g[c] - 16384) * w2) >> 15), 10, 218)];
        }
        break;
    case AI_W_RAIN:
    case AI_W_STARS:
        for (c = 0; c < 2; c++) {
            gust_tick(x, c, 6000);
            /* drops: w1 / 10 a second on each side, more in a gust */
            int32_t p16 = ((w1 * 6553 / (int32_t)TPS) * (16384 + (x->g[c] >> 1))) >> 15;   /* a tick, Q16 */
            if ((int32_t)(rnd() >> 16) < p16) {
                int32_t lo = (w2 >> 7) - 14, hi = (w2 >> 7) + 14;
                x->env[c] = 6000 + (int32_t)rnd_n(26000);
                x->env[c] = mul15(x->env[c], x->env[c]) + 2000;       /* most drops small */
                x->f[c] = PD_SVF_F[clampi(rnd_range(lo, hi), 60, 218)];
                E.st.sparks += x->type == AI_W_STARS;
                if (x->type == AI_W_STARS) {
                    E.st.spark_x = (uint8_t)(c ? 128 + rnd_n(127) : rnd_n(127));
                    E.st.spark_y = (uint8_t)(160 + rnd_n(95));
                }
            }
        }
        break;
    case AI_W_SURF:
        for (c = 0; c < 2; c++) {
            uint32_t was = x->sph[c];
            x->sph[c] += x->sinc[c] * CB;
            if (x->sph[c] < was)                                /* a new wave: its own length */
                x->sinc[c] = 97352000u / (uint32_t)clampi(w1 * 3 / 4 + (int32_t)rnd_n((uint32_t)w1 / 2u), 2000, 30000);
            int32_t s = (sine(x->sph[c]) + 32768) >> 1;
            x->g[c] = mul15(s, s);
        }
        break;
    case AI_W_FIRE:
        for (c = 0; c < 2; c++)
            gust_tick(x, c, 9000);
        break;
    case AI_W_BIRDS:
        for (c = 0; c < 2; c++) {
            gust_tick(x, c, 4000);
            if (x->len[c] > 0) {                                /* a chirp sounding: its arch */
                x->left[c]--;
                uint32_t pos = (uint32_t)(x->len[c] - x->left[c]) * (0x80000000u / (uint32_t)x->len[c]);
                x->amp[c] = mul15(sine(pos), x->g[c] >> 1);
                if (x->left[c] <= 0) {
                    x->len[c] = 0;
                    x->amp[c] = 0;
                    x->cnt[c] = x->ph[0] & 1u ? ticks_ms(50 + (int32_t)rnd_n(120))
                                              : ticks_ms(70 + (int32_t)rnd_n(200));
                    if (--x->bp[c][1] <= 0)                     /* the phrase is over: a rest */
                        x->cnt[c] = ticks_ms(w1 / 3 + (int32_t)rnd_n((uint32_t)w1 * 4 / 3));
                }
            } else if (--x->cnt[c] <= 0) {
                if (x->bp[c][1] <= 0) {                         /* a new phrase: its voice and length */
                    x->bp[c][1] = 2 + (int32_t)rnd_n(6);
                    x->bp[c][0] = 2300 + (int32_t)rnd_n(2400);
                }
                int32_t f0 = x->bp[c][0] + (int32_t)rnd_n(500) - 250;
                int32_t f1 = f0 + (int32_t)rnd_n(2200) - 900;
                int32_t len = ticks_ms(35 + (int32_t)rnd_n(90));
                x->len[c] = x->left[c] = len;
                x->inc[c] = (uint32_t)f0 * 97352u;
                x->dinc[c] = (f1 - f0) * 97352 / (len * (int32_t)CB);
                E.st.sparks++;
                E.st.spark_x = (uint8_t)(c ? 150 + rnd_n(100) : 5 + rnd_n(100));
                E.st.spark_y = (uint8_t)(140 + rnd_n(100));
            }
        }
        break;
    default:
        break;
    }
    E.st.gust = (uint16_t)((x->g[0] + x->g[1]) >> 1);
}

/* the block's buffers: static, not on the interrupt's stack (the Pocket AMP's is under 8 KiB) */
static int32_t dL[CB], dR[CB], pL[CB], pR[CB], sL[CB], sR[CB], wL[CB], wR[CB], g[CB], eL[CB], eR[CB], rL[CB], rR[CB];
static int32_t tl[CB], tr[CB];

/* each weather's own loudness (x 1/16), so that F_WEATHER_LVL means the same in every world */
static const uint16_t WX_BOOST[AI_WEATHERS] = { 224, 90, 113, 448, 128, 101, 400 };

static void weather_part(weather_t *x, int32_t *L, int32_t *R, unsigned n, int32_t lvl, int32_t w2);
static void weather_render(weather_t *x, int32_t *L, int32_t *R, unsigned n, int32_t lvl, int32_t w2)
{
    unsigned k;
    if (lvl <= 0)
        return;
    for (k = 0; k < n; k++)
        tl[k] = tr[k] = 0;
    weather_part(x, tl, tr, n, lvl, w2);
    int32_t b = WX_BOOST[x->type];
    for (k = 0; k < n; k++) {
        L[k] += (clampi(tl[k], -0x7FFFF, 0x7FFFF) * b) >> 4;
        R[k] += (clampi(tr[k], -0x7FFFF, 0x7FFFF) * b) >> 4;
    }
}

static void weather_part(weather_t *x, int32_t *L, int32_t *R, unsigned n, int32_t lvl, int32_t w2)
{
    int32_t *s = x->s;
    unsigned k, c;
    switch (x->type) {
    case AI_W_WIND:
        for (c = 0; c < 2; c++) {
            int32_t *o = c ? R : L, f = x->f[c], lo = s[2 * c], bd = s[2 * c + 1], q = 9000, lp = s[4 + c];
            int32_t amp = mul15(x->g[c], lvl), body = pole(70);
            for (k = 0; k < n; k++) {
                int32_t nz = (int32_t)rnd() >> 18;
                lo += (f * bd) >> 15;
                int32_t hi = nz - lo - ((q * bd) >> 15);
                hi = clampi(hi, -65535, 65535);
                bd = clampi(bd + ((f * hi) >> 15), -60000, 60000);
                lo = clampi(lo, -60000, 60000);
                lp += ((nz - lp) * body) >> 15;
                o[k] += mul15((bd >> 1) + lp, amp);
            }
            s[2 * c] = lo;
            s[2 * c + 1] = bd;
            s[4 + c] = lp;
        }
        break;
    case AI_W_VOID:
        for (c = 0; c < 2; c++) {
            int32_t *o = c ? R : L, f = x->f[c], lo = s[2 * c], bd = s[2 * c + 1], q = 7000;
            int32_t l1 = s[4 + c], l2 = s[6 + c], a = pole(52);
            int32_t amp = mul15(x->g[c], lvl);
            for (k = 0; k < n; k++) {
                int32_t nz = (int32_t)rnd() >> 17;
                lo += (f * bd) >> 15;
                int32_t hi = nz - lo - ((q * bd) >> 15);
                hi = clampi(hi, -65535, 65535);
                bd = clampi(bd + ((f * hi) >> 15), -60000, 60000);
                lo = clampi(lo, -60000, 60000);
                l1 += ((nz - l1) * a) >> 15;
                l2 += ((l1 - l2) * a) >> 15;
                o[k] += mul15((bd >> 2) + l2 * 3, amp);
            }
            s[2 * c] = lo;
            s[2 * c + 1] = bd;
            s[4 + c] = l1;
            s[6 + c] = l2;
        }
        break;
    case AI_W_RAIN:
    case AI_W_STARS: {
        int32_t hiss = x->type == AI_W_RAIN ? mul15(lvl, 9000) : 0, q = x->type == AI_W_RAIN ? 2600 : 700;
        int32_t ah = pole(200), al = pole(110);
        for (c = 0; c < 2; c++) {
            int32_t *o = c ? R : L, f = x->f[c], env = x->env[c], lo = x->bp[c][0], bd = x->bp[c][1];
            int32_t h1 = s[2 * c], h2 = s[2 * c + 1];
            int32_t dl = mul15(lvl, x->type == AI_W_RAIN ? 26000 : 20000);
            for (k = 0; k < n; k++) {
                int32_t nz = (int32_t)rnd() >> 17;
                int32_t e = mul15(nz, env);
                env -= env >> 6;
                lo += (f * bd) >> 15;
                int32_t hi = e - lo - ((q * bd) >> 15);
                hi = clampi(hi, -65535, 65535);
                bd = clampi(bd + ((f * hi) >> 15), -60000, 60000);
                lo = clampi(lo, -60000, 60000);
                h1 += ((nz - h1) * ah) >> 15;
                h2 += ((h1 - h2) * al) >> 15;
                o[k] += mul15(bd >> 1, dl) + mul15(h1 - h2, hiss);
            }
            x->env[c] = env;
            x->bp[c][0] = lo;
            x->bp[c][1] = bd;
            s[2 * c] = h1;
            s[2 * c + 1] = h2;
        }
        break;
    }
    case AI_W_SURF:
        for (c = 0; c < 2; c++) {
            int32_t *o = c ? R : L, sw = x->g[c];
            int32_t a = pole(62 + ((sw * 110) >> 15)), l1 = s[2 * c], l2 = s[2 * c + 1], hp = s[4 + c];
            int32_t amp = mul15(lvl, 6000 + mul15(sw, 26000));
            int32_t foam = mul15(mul15(mul15(sw, sw), sw), mul15(lvl, w2));
            int32_t ahp = pole(185);
            for (k = 0; k < n; k++) {
                int32_t nz = (int32_t)rnd() >> 17;
                l1 += ((nz - l1) * a) >> 15;
                l2 += ((l1 - l2) * a) >> 15;
                hp += ((nz - hp) * ahp) >> 15;
                o[k] += mul15(l2, amp) + mul15((nz - hp) >> 1, foam);
            }
            s[2 * c] = l1;
            s[2 * c + 1] = l2;
            s[4 + c] = hp;
        }
        break;
    case AI_W_FIRE: {
        for (c = 0; c < 2; c++) {
            int32_t *o = c ? R : L, l1 = s[2 * c], l2 = s[2 * c + 1], hp = s[4 + c], lo = x->bp[c][0], bd = x->bp[c][1];
            int32_t ar = pole(62), ah = pole(150), f = PD_SVF_F[170 + (int32_t)(c * 12)];
            int32_t amp = mul15(lvl, 8000 + mul15(x->g[c], 24000));
            uint32_t thr = 1u + (uint32_t)((x->g[c] * 3) >> 15);     /* crackles: ~11 .. 43 a second */
            int32_t rumble = mul15(lvl, w2);
            for (k = 0; k < n; k++) {
                uint32_t r = rnd();
                int32_t nz = (int32_t)r >> 17;
                int32_t cr = 0;
                if ((r & 0xFFFu) < thr) {
                    int32_t m = (int32_t)((r >> 12) & 0x7FFFu);
                    cr = mul15(m, m) * ((r >> 27) & 1u ? 2 : -2);
                }
                hp += ((cr - hp) * ah) >> 15;
                int32_t c1 = cr - hp;
                lo += (f * bd) >> 15;
                int32_t hi = c1 - lo - ((10000 * bd) >> 15);
                hi = clampi(hi, -65535, 65535);
                bd = clampi(bd + ((f * hi) >> 15), -60000, 60000);
                lo = clampi(lo, -60000, 60000);
                l1 += ((nz - l1) * ar) >> 15;
                l2 += ((l1 - l2) * ar) >> 15;
                o[k] += (mul15(clampi(c1 + bd, -65535, 65535), amp) >> 2) + mul15(l2 * 2, rumble);
            }
            s[2 * c] = l1;
            s[2 * c + 1] = l2;
            s[4 + c] = hp;
            x->bp[c][0] = lo;
            x->bp[c][1] = bd;
        }
        break;
    }
    case AI_W_BIRDS: {
        int32_t breeze = mul15(lvl, w2), a = pole(150);
        for (c = 0; c < 2; c++) {
            int32_t *o = c ? R : L, l1 = s[2 * c], l2 = s[2 * c + 1];
            uint32_t ph = x->ph[c], inc = x->inc[c];
            int32_t di = x->dinc[c], amp = mul15(x->amp[c], lvl), b = mul15(breeze, x->g[c]);
            for (k = 0; k < n; k++) {
                int32_t nz = (int32_t)rnd() >> 17;
                l1 += ((nz - l1) * a) >> 15;
                l2 += ((l1 - l2) * (a >> 1)) >> 15;
                o[k] += mul15(sine(ph), amp) + mul15(l1 - l2, b);
                ph += inc;
                inc += (uint32_t)di;
            }
            x->ph[c] = ph;
            x->inc[c] = inc;
            s[2 * c] = l1;
            s[2 * c + 1] = l2;
        }
        break;
    }
    default:
        break;
    }
}

/* ------------------------------------------------------------------------------------------------- the FX --- */
static inline int32_t dread(const int16_t *b, uint32_t len, uint32_t w, int32_t tq8)
{
    uint32_t i = (uint32_t)tq8 >> 8;
    int32_t f = tq8 & 255;
    uint32_t p0 = w >= i ? w - i : w + len - i;
    uint32_t p1 = p0 ? p0 - 1u : len - 1u;
    int32_t a = b[p0], c = b[p1];
    return a + (((c - a) * f) >> 8);
}

/* --------------------------------------------------------------------------------------------- the control --- */
static void drift_tick(void)
{
    for (unsigned i = 0; i < 4; i++) {
        if (--E.drift_c[i] <= 0) {
            E.drift_t[i] = (int32_t)(rnd() >> 16) - 32768;
            E.drift_c[i] = ticks_ms(evolve_ms() * (8 + (int32_t)rnd_n(17)) >> 4);   /* 0.5 .. 1.5 of EVOLVE */
        }
        E.drift[i] += (E.drift_t[i] - E.drift[i]) >> 12;
    }
}

static void live_tick(void)
{
    const world_t *b = WN();
    int32_t m = E.morph;
    if (m < 32767) {
        m += 32767 / (MORPH_MS * (int32_t)TPS / 1000);
        if (m >= 32767) {
            m = 32767;
            E.world = E.next;
            E.dw_from = E.dw_to;
            E.wx[0] = E.wx[1];
        }
        E.morph = m;
    }
    for (unsigned i = 0; i < F_N; i++)
        E.tgt[i] = E.from[i] + mulbig(b->f[i] - E.from[i], m);
    for (unsigned i = 0; i < F_N; i++) {
        int32_t d = E.tgt[i] - E.lv[i];
        E.lv[i] += d >> 6 ? d >> 6 : d;
    }
}

/* ------------------------------------------------------------------------------- the engines' own players --- */
static void lit(int32_t pan, int32_t y)                 /* tell the screen */
{
    E.st.sparks++;
    E.st.spark_x = (uint8_t)(pan >> 7);
    E.st.spark_y = (uint8_t)clampi(y, 0, 255);
}

static void pulse_tick(void)
{
    if (E.hold || !E.nch || --E.seq_left > 0)
        return;
    E.seq_left = ticks_ms(260 - ((E.p[AI_P_DENSITY] * 110) >> 15));
    int32_t n = E.seq_n++, per = (int32_t)E.nch * 2 - 2, i = per > 0 ? n % per : 0;
    if (i >= (int32_t)E.nch)
        i = per - i;                                       /* up and down the chord */
    int32_t note = E.ch[i] + 12 + ((n / 16) & 1) * 12;
    int32_t vel = clampi(8000 + n * 450, 8000, 26000);     /* it builds until the chord moves */
    int32_t pan = (n & 1) ? 10000 : 22000;
    spark_strike(spark_free(0, NSPARK), WN(), note, vel, pan, 0);
    lit(pan, i * 50);
    if ((n & 7) == 0)
        boom_hit(root_now() - 12, 24000, 260);             /* lub */
    else if ((n & 7) == 1)
        boom_hit(root_now() - 12, 13000, 200);             /* dub */
}

static void glass_strike(void)
{
    static const uint16_t RATIO[3][5] = { { 256, 706, 1382, 2286, 258 },    /* a bowl */
                                          { 256, 379, 535, 655, 861 },      /* a gong */
                                          { 256, 593, 1035, 1590, 257 } };  /* bowed glass */
    static const int16_t AMP[5] = { 12000, 7000, 4500, 2800, 9000 };
    uint32_t kind = rnd_n(3);
    int32_t note = E.ch[rnd_n(E.nch)] + (kind == 1 ? -12 : kind == 2 ? 12 : 0);
    int32_t pan = 4000 + (int32_t)rnd_n(24768);
    uint32_t base = pitch_inc((note << 8) + E.tape_pitch);
    for (unsigned j = 0; j < 5; j++) {
        mode_t_ *m = &E.mode[0];
        for (unsigned i = 1; i < NMODE; i++)
            if (E.mode[i].lvl < m->lvl)
                m = &E.mode[i];
        uint32_t inc = (base >> 8) * RATIO[kind][j];
        m->inc = inc < 0x60000000u ? inc : 0;
        m->top = AMP[j] << 9;
        m->step = m->top / ticks_ms(kind == 2 ? 2500 : 5) + 1;
        m->dk = decay_dk((kind == 1 ? 5000 : 7000) / (int32_t)(j == 4 ? 1 : j + 1));
        pan_gains(pan, &m->gl, &m->gr);
    }
    lit(pan, (note - 40) * 5);
}

static solo_t *solo_play(unsigned i, int kind, int32_t note, int32_t amp, int32_t att_ms, int32_t rel_ms, int32_t pan)
{
    solo_t *v = &E.solo[i];
    int32_t t = ticks_ms(att_ms);
    if (!v->lvl)
        v->pitch = note << 8;
    v->kind = kind;
    v->target = note << 8;
    v->glide = 32767;                                  /* at once, unless the caller says otherwise */
    v->top = amp << 9;
    v->step = t > 1 ? v->top / t : v->top;
    v->dk = decay_dk(rel_ms);
    pan_gains(pan, &v->gl, &v->gr);
    return v;
}

static void solo_tick(int en)
{
    const world_t *w = WN();
    int32_t dens = E.p[AI_P_DENSITY], r = root_now();
    E.solo_vib += 16500000u;                           /* ~5 Hz */
    if (E.hold || !E.nch)
        return;
    if (en == EN_FLUTE) {                              /* a reed flute that slides, over a frame drum */
        if (--E.solo_left <= 0) {
            E.solo_deg = clampi(E.solo_deg + (int32_t)rnd_n(5) - 2, 0, 11);
            int32_t rest = rnd_n(5) == 0;
            if (!rest) {
                solo_play(0, SO_FLUTE, r + 24 + degree(w, E.solo_deg), 9000, 130, 900, 14000)->glide = 900;
                lit(14000, E.solo_deg * 20);
            }
            E.solo_left = ticks_ms(300 + (int32_t)rnd_n(1100) + (rest ? 1200 : 0));
        }
        if (--E.drum_left <= 0) {
            static const uint8_t PAT[8] = { 1, 2, 0, 2, 1, 0, 2, 0 };
            int32_t hit = PAT[E.beat_n++ & 7];
            if (hit == 1)
                boom_hit(r - 12, 17000, 180);
            else if (hit == 2)
                solo_play(1, SO_NOISE, 60, 5000, 0, 35, 22000);
            E.drum_left = ticks_ms(290 - ((dens * 110) >> 15));
        }
    } else if (en == EN_WHALE) {                       /* long calls that bend across the dark */
        if (--E.solo_left <= 0) {
            unsigned i = (unsigned)(E.solo_n++ & 1);
            int32_t note = E.ch[rnd_n(E.nch)] + (int32_t)rnd_n(2) * 12;
            int32_t pan = 5000 + (int32_t)rnd_n(22000);
            solo_t *v = solo_play(i, SO_WHALE, note, 17000, 1200, 2600, pan);
            v->pitch = (note + (int32_t)rnd_n(15) - 7) << 8;
            v->glide = 60 + (int32_t)rnd_n(120);
            lit(pan, 80);
            int32_t mean = (evolve_ms() / 3 * density_scale()) >> 8;
            E.solo_left = ticks_ms(mean / 2 + (int32_t)rnd_n((uint32_t)mean + 1u));
        }
    } else if (en == EN_CHIP) {                        /* 8-bit: arpeggio, bass, noise hat */
        if (--E.solo_left <= 0) {
            int32_t n = E.solo_n++;
            int32_t note = E.ch[(unsigned)n % E.nch] + 12 + ((n >> 3) & 1) * 12;
            solo_play(0, SO_SQUARE, note, 8000, 0, 90, (n & 1) ? 11000 : 21000);
            if (!(n & 3))
                solo_play(1, SO_SQUARE, r - 12 + ((n & 12) == 12 ? 7 : 0), 8500, 0, 240, 16384);
            if ((n & 3) == 2)
                solo_play(2, SO_NOISE, 60, 6000, 0, 25, 19000);
            if (!(n & 7))
                boom_hit(r - 12, 22000, 90);
            if (!(n & 1))
                lit(16384, clampi((note - 55) * 7, 0, 255));
            E.solo_left = ticks_ms(170 - ((dens * 90) >> 15));
        }
    } else if (en == EN_BOX) {                         /* a music box: the same eight notes until the chord moves */
        if (--E.solo_left <= 0) {
            int32_t n = E.solo_n++;
            uint32_t h = ((uint32_t)E.ch[0] * 2654435761u) >> 3;
            if (((h >> (n & 15)) & 3u) != 0u) {
                int32_t note = E.ch[(h >> ((n & 7) * 3)) % E.nch] + 24;
                int32_t pan = 9000 + (int32_t)rnd_n(15000);
                solo_play((unsigned)n & 3u, SO_BOX, note, 14000, 0, 900, pan);
                lit(pan, (note % 24) * 10 + 8);
            }
            E.solo_left = ticks_ms(420 - ((dens * 220) >> 15));
        }
    } else if (en == EN_INFERNO) {                     /* nine tolls, each a circle lower; wailing that falls */
        if (--E.solo_left <= 0) {
            int32_t c = E.solo_n++ % 9;
            int32_t low = r + 12 - c;                  /* a semitone down a circle */
            boom_hit(low - 12, 20000, 1600);
            solo_play(0, SO_BOX, low + 24, 11000, 0, 3800, 10000);
            solo_play(1, SO_BOX, low + 30, 6500, 0, 3000, 23000);          /* the tritone */
            lit(16384, c * 28 + 4);                    /* the screen: which circle */
            E.solo_left = ticks_ms(4600 - ((dens * 2600) >> 15));
        }
        if (--E.drum_left <= 0) {
            unsigned i = 2u + (unsigned)(E.beat_n++ & 1);
            int32_t note = E.ch[rnd_n(E.nch)] + 24;
            solo_t *v = solo_play(i, SO_WHALE, note - 9, 7000, 700, 1800, 4000 + (int32_t)rnd_n(25000));
            v->pitch = (note + 3) << 8;
            v->glide = 50;
            E.drum_left = ticks_ms(1800 + (int32_t)rnd_n(3600));
        }
    } else if (en == EN_MAGIC) {                       /* harp runs up and down, then chimes in the quiet */
        if (--E.solo_left <= 0) {
            int32_t n = E.solo_n++ % 20;               /* 14 of the run, 6 of chimes */
            int32_t up = (E.beat_n & 1) ? 13 - n : n;
            int32_t deg = n < 14 ? up : 10 + (int32_t)rnd_n(6);
            int32_t note = r + 24 + degree(w, deg);
            int32_t pan = n < 14 ? 5000 + up * 1700 : 4000 + (int32_t)rnd_n(25000);
            solo_play((unsigned)n & 3u, SO_BOX, note, n < 14 ? 9000 : 7000, 0, n < 14 ? 900 : 2200, pan);
            lit(pan, (note % 24) * 10 + 8);
            if (n == 19)
                E.beat_n++;
            E.solo_left = ticks_ms(n < 13 ? 105 - ((dens * 50) >> 15)
                                   : n == 13 ? 700 : n < 19 ? 260 + (int32_t)rnd_n(300) : 1600 - ((dens * 1000) >> 15));
        }
    } else if (en == EN_JUNGLE) {                      /* three against two on skins and wood, birds over it */
        if (--E.drum_left <= 0) {
            static const uint8_t PAT[16] = { 1, 0, 3, 2, 0, 3, 1, 0, 3, 0, 2, 3, 1, 3, 2, 0 };
            int32_t n = E.beat_n++, hit = PAT[n & 15];
            if (hit == 1)
                boom_hit(r - 5, 18000, 160);
            else if (hit == 2)
                boom_hit(r + 7, 11000, 110);
            else if (hit == 3)
                solo_play(1, SO_NOISE, 60, 3800, 0, 30, 23000);
            if ((n % 3) == 0) {                        /* the marimba */
                int32_t note = E.ch[(unsigned)(n / 3) % E.nch] + 12;
                solo_play((n & 1) ? 0u : 3u, SO_BOX, note, 10000, 0, 260, 9000 + (n & 7) * 1800);
                lit(9000 + (n & 7) * 1800, (note % 24) * 10 + 8);
            }
            E.drum_left = ticks_ms(190 - ((dens * 80) >> 15));
        }
        if (--E.solo_left <= 0) {                      /* a call: quick chirps, upward */
            int32_t note = r + 48 + (int32_t)rnd_n(12);
            solo_t *v = solo_play(2, SO_FLUTE, note + 7, 5000, 8, 140, 3000 + (int32_t)rnd_n(27000));
            v->pitch = note << 8;
            v->glide = 2500;
            E.solo_left = ticks_ms((E.solo_n++ % 4) < 3 ? 190 : 2500 + (int32_t)rnd_n(5000));
        }
    }
}

static void solo_env(void)
{
    for (unsigned i = 0; i < NSOLO; i++) {
        solo_t *v = &E.solo[i];
        v->a0 = v->a1;
        v->pitch += ((v->target - v->pitch) * (v->glide >> 5)) >> 10;
        if (v->step) {
            v->lvl += v->step;
            if (v->lvl >= v->top) {
                v->lvl = v->top;
                v->step = 0;
            }
        } else if (v->lvl) {
            v->lvl = env_decay(v->lvl, v->dk);
            if (v->lvl < (1 << 11))
                v->lvl = 0;
        }
        v->a1 = v->lvl >> 9;
    }
}

static void solo_render(int32_t *L, int32_t *R, unsigned o, unsigned n)
{
    for (unsigned i = 0; i < NSOLO; i++) {
        solo_t *v = &E.solo[i];
        if (!v->a0 && !v->a1)
            continue;
        int32_t p = v->pitch + E.tape_pitch;
        if (v->kind == SO_FLUTE || v->kind == SO_WHALE)
            p += (sine(E.solo_vib) * 60) >> 15;
        else if (v->kind == SO_BOX)
            p += (sine(E.solo_vib >> 3) * 25) >> 15;   /* the worn spring */
        uint32_t inc = pitch_inc(p);
        for (unsigned k = 0; k < n; k++) {
            int32_t amp = v->a0 + (((v->a1 - v->a0) * (int32_t)(o + k)) >> 5), y;
            v->ph += inc;
            switch (v->kind) {
            case SO_FLUTE: y = ((sine(v->ph) * 3 + sine(v->ph * 2u)) >> 2) + ((int32_t)(rnd() >> 19) - 4096); break;
            case SO_WHALE: y = (sine(v->ph + (uint32_t)(sine(v->ph) * 16384)) * 3 + sine(v->ph * 3u)) >> 2; break;
            case SO_SQUARE: y = v->ph < 0x60000000u ? 24000 : -14400; break;
            case SO_NOISE: y = (int32_t)(rnd() >> 16) - 32768; break;
            default: y = (sine(v->ph) * 3 + sine(v->ph * 3u)) >> 2; break;
            }
            y = mul15(y, amp);
            L[k] += mul15(y, v->gl);
            R[k] += mul15(y, v->gr);
        }
    }
    if (eng() == EN_BOX)                               /* dust on the record */
        for (unsigned k = 0; k < n; k++)
            if ((rnd() & 2047u) == 0u) {
                int32_t c = (int32_t)(rnd() >> 20) - 2048;
                L[k] += c;
                R[k] += c;
            }
}

static void engines_tick(void)
{
    int en = eng();
    if (en == EN_PULSE)
        pulse_tick();
    if (en >= EN_FLUTE)
        solo_tick(en);
    solo_env();
    if (en == EN_GLASS && !E.hold && E.nch && --E.strike_left <= 0) {
        glass_strike();
        int32_t mean = (evolve_ms() / 5 * density_scale()) >> 8;
        E.strike_left = ticks_ms(mean / 2 + (int32_t)rnd_n((uint32_t)mean + 1u));
    }
    for (unsigned i = 0; i < NMODE; i++) {
        mode_t_ *m = &E.mode[i];
        m->a0 = m->a1;
        if (m->step) {
            m->lvl += m->step;
            if (m->lvl >= m->top) {
                m->lvl = m->top;
                m->step = 0;
            }
        } else if (m->lvl) {
            m->lvl = env_decay(m->lvl, m->dk);
            if (m->lvl < (1 << 11))
                m->lvl = 0;
        }
        m->a1 = m->lvl >> 9;
    }
    boom_t *b = &E.boom;
    b->a0 = b->a1;
    if (b->lvl) {
        b->pitch -= (b->pitch - b->low) >> 5;
        b->lvl = env_decay(b->lvl, b->dk);
        if (b->lvl < (1 << 11))
            b->lvl = 0;
    }
    b->a1 = b->lvl >> 9;
}

static void modes_render(int32_t *L, int32_t *R, int32_t *bL, int32_t *bR, unsigned o, unsigned n)
{
    for (unsigned i = 0; i < NMODE; i++) {
        mode_t_ *m = &E.mode[i];
        if (!m->a0 && !m->a1)
            continue;
        for (unsigned k = 0; k < n; k++) {
            int32_t amp = m->a0 + (((m->a1 - m->a0) * (int32_t)(o + k)) >> 5);
            int32_t y = mul15(sine(m->ph), amp);
            m->ph += m->inc;
            L[k] += mul15(y, m->gl);
            R[k] += mul15(y, m->gr);
        }
    }
    boom_t *b = &E.boom;
    if (b->a0 || b->a1) {
        uint32_t inc = pitch_inc(b->pitch + E.tape_pitch);
        for (unsigned k = 0; k < n; k++) {
            int32_t amp = b->a0 + (((b->a1 - b->a0) * (int32_t)(o + k)) >> 5);
            int32_t y = mul15(sine(b->ph), amp);
            b->ph += inc;
            bL[k] += y;
            bR[k] += y;
        }
    }
}

/* grains of what has just sounded, from the right echo line (the echo runs mono meanwhile). HOLD stops the
 * recording: the cloud goes on over what it holds */
static void grains_render(unsigned n)
{
    int16_t *buf = E.dr;
    for (unsigned k = 0; k < n; k++) {
        int32_t in = ((pL[k] + pR[k]) >> 1) + ((dL[k] + dR[k]) >> 3) + ((sL[k] + sR[k]) >> 1) + g[k];
        if (!E.hold) {
            buf[E.cap_w] = (int16_t)sat16(in);
            E.cap_w = E.cap_w + 1u == DLY_LEN ? 0u : E.cap_w + 1u;
        }
        if (--E.grain_left <= 0) {
            E.grain_left = 2600 - ((E.p[AI_P_DENSITY] * 1900) >> 15) + (int32_t)rnd_n(700);
            for (unsigned i = 0; i < NGRAIN; i++) {
                grain_t *v = &E.grain[i];
                if (v->t < v->len)
                    continue;
                static const int16_t RATE[6] = { 128, 256, 256, 384, 512, -256 };
                v->rate = RATE[rnd_n(6)];
                v->len = 2500 + (int32_t)rnd_n(4500);
                v->t = 0;
                v->winc = (32767 << 8) / v->len;        /* one division a grain, none a sample */
                int32_t back = v->len * 2 + 64 + (int32_t)rnd_n((uint32_t)((int32_t)DLY_LEN - v->len * 4 - 128));
                v->start = (E.cap_w + DLY_LEN - (uint32_t)back) % DLY_LEN;
                int32_t pan = (int32_t)rnd_n(32768);
                pan_gains(pan, &v->gl, &v->gr);
                lit(pan, (v->rate < 0 ? -v->rate : v->rate) / 2);
                break;
            }
        }
        for (unsigned i = 0; i < NGRAIN; i++) {
            grain_t *v = &E.grain[i];
            if (v->t >= v->len)
                continue;
            int32_t x = (v->t * v->winc) >> 8;
            int32_t win = x < 16384 ? 2 * x : 2 * (32767 - x);
            uint32_t at = (uint32_t)((int32_t)v->start + ((v->t * v->rate) >> 8) + (int32_t)DLY_LEN) % DLY_LEN;
            int32_t s0 = buf[at], s1 = buf[at + 1u == DLY_LEN ? 0u : at + 1u];
            s0 += ((s1 - s0) * ((v->t * v->rate) & 255)) >> 8;       /* between the samples */
            int32_t y = mul15(s0, clampi(win, 0, 32767));
            sL[k] += mul15(y, v->gl);
            sR[k] += mul15(y, v->gr);
            v->t++;
        }
    }
}

/* HOLD builds: over ~8 s a tone climbs two octaves, the drone opens, a heartbeat quickens. Letting go after
 * more than a second drops it: a hit, and the next chord at once. */
static void hold_tick(void)
{
    if (E.hold) {
        E.rise = clampi(E.rise + 3, 0, 32767);                           /* 32767 / 3 / 1378 = ~8 s */
        if (--E.beat_left <= 0) {
            boom_hit(root_now() - 12, 7000 + (E.rise >> 2), 180);
            E.beat_left = ticks_ms(800 - ((E.rise * 660) >> 15));
        }
    } else if (E.rise) {
        if (E.rise > 4000) {
            boom_hit(root_now() - 12, 16000 + (E.rise >> 2), 3500);
            E.chord_left = 1;
        }
        E.rise = 0;
        E.beat_left = 0;
    }
}

static void riser_render(int32_t *L, int32_t *R, unsigned n)
{
    int32_t want = (E.rise * 3600) >> 15;
    int32_t a = E.riser_a;
    if (!a && !want)
        return;
    int32_t p = ((root_now() + 12) << 8) + ((E.rise * (24 * 256 >> 3)) >> 12);
    uint32_t i0 = pitch_inc(p), i1 = pitch_inc(p + 7 * 256 + 20);
    for (unsigned k = 0; k < n; k++) {
        a += want > a ? 4 : want < a ? -4 : 0;
        if (a < 4 && !want)
            a = 0;
        E.riser[0] += i0;
        E.riser[1] += i1;
        L[k] += mul15(sine(E.riser[0]), a);
        R[k] += mul15(sine(E.riser[1]), a);
    }
    E.riser_a = a;
}

static void control(void)
{
    drift_tick();
    live_tick();
    E.vib_ph += 15600000u;
    /* the tape: a glide to the speed set, and its wow (MOTION) */
    int32_t t = E.tape_set * 256, d = t - E.tape_now;
    int32_t glide = clampi(d >> 6, -6, 6);
    if (!glide && d)
        glide = d > 0 ? 1 : -1;
    E.tape_now += glide;
    E.wow_ph += 1300 + (E.drift[3] >> 6);
    E.tape_pitch = E.tape_now + mul15(sine((uint32_t)E.wow_ph << 14), E.p[AI_P_MOTION] >> 11);
    drone_tick();
    if ((!E.hold || E.one_chord) && --E.chord_left <= 0) {
        chord_next();
        E.one_chord = 0;
    }
    pads_tick();
    sparks_tick();
    engines_tick();
    hold_tick();
    E.wx_gain += clampi((E.hold ? 0 : 32767) - E.wx_gain, -24, 24);     /* ~1 s */
    if (E.wx_gain > 0) {
        weather_tick(&E.wx[0], WORLDS[E.world].f[F_W1], WORLDS[E.world].f[F_W2]);
        if (E.morph < 32767)
            weather_tick(&E.wx[1], WN()->f[F_W1], WN()->f[F_W2]);
    }
    /* HOLD takes the reverb's input away over ~80 ms, and gives it back */
    int32_t want = E.hold ? 0 : 32767;
    E.rin_gain += clampi(want - E.rin_gain, -300, 300);
}

/* --------------------------------------------------------------------------------------------- the render --- */
static void render(const int16_t *in, int16_t *out, unsigned o, unsigned n)
{
    unsigned k;
    for (k = 0; k < n; k++)
        dL[k] = dR[k] = pL[k] = pR[k] = sL[k] = sR[k] = wL[k] = wR[k] = 0;
    drone_render(dL, dR, o, n);
    riser_render(dL, dR, n);
    pads_render(pL, pR, o, n);
    int32_t spk = E.lv[F_SPARK_LVL];
    sparks_render(sL, sR, o, n, spk, 20000);
    modes_render(sL, sR, dL, dR, o, n);
    solo_render(sL, sR, o, n);
    /* the weather: the world's, and during a morph the next one's, crossing */
    int32_t wl = mul15(E.lv[F_WEATHER_LVL], E.p[AI_P_WEATHER] >> 1) * 2;
    wl = mul15(wl, E.wx_gain);
    if (E.morph < 32767 && E.wx[1].type != E.wx[0].type) {
        int32_t m = E.morph;
        weather_render(&E.wx[0], wL, wR, n, mul15(wl, 32767 - m), WORLDS[E.world].f[F_W2]);
        weather_render(&E.wx[1], wL, wR, n, mul15(wl, m), WN()->f[F_W2]);
    } else
        weather_render(&E.wx[E.morph < 32767 ? 1 : 0], wL, wR, n, wl, WN()->f[F_W2]);
    E.m_wx = wl;
    /* the guitar: a high-pass, a soft gate (a long reverb would keep the hiss of an empty input) */
    int32_t gl = E.p[AI_P_GUITAR];
    int32_t ge = E.g_env, gh = E.g_hp, gg = E.g_gate, gpk = 0;
    for (k = 0; k < n; k++) {
        int32_t x = in ? in[k] : 0;
        gh += ((x - gh) * 400) >> 15;
        int32_t y = x - gh;
        int32_t a = y < 0 ? -y : y;
        ge += a > ge ? (a - ge) >> 4 : (a - ge) >> 11;
        if (a > gpk)
            gpk = a;
        g[k] = mul15(mul15(y, gg), gl) * 2;
    }
    int32_t open = ge > 90 ? 32767 : ge < 40 ? 0 : (ge - 40) * 655;
    gg += (open - gg) >> 5;
    E.g_env = ge;
    E.g_hp = gh;
    E.g_gate = gg;
    E.m_gtr = mul15(clampi(gpk, 0, 32767), gg);

    int grain = eng() == EN_GRAIN;
    if (grain) {
        grains_render(n);
        E.dr_mute = (int32_t)DLY_LEN;                 /* leaving: don't echo what was recorded */
    }

    /* the chorus on the pads */
    int32_t cdep = mul15(E.lv[F_CHORUS], 8192 + (E.p[AI_P_MOTION] >> 1)) * 2;
    {
        int16_t *b = E.cho;
        uint32_t w = E.cho_w, ph = E.cho_ph;
        uint32_t inc = 97352u * 3u / 10u;                         /* 0.3 Hz */
        for (k = 0; k < n; k++) {
            int32_t mono = (pL[k] + pR[k]) >> 1;
            b[w] = (int16_t)sat16(mono);
            int32_t s1 = sine(ph), s2 = sine(ph + 0x40000000u);
            int32_t t1 = (400 << 8) + s1, t2 = (530 << 8) + s2;           /* 9 / 12 ms, +-3 ms */
            int32_t c1 = dread(b, CHO_LEN, w, t1), c2 = dread(b, CHO_LEN, w, t2);
            pL[k] = mul15(pL[k], 26000) + mul15(c1, cdep);
            pR[k] = mul15(pR[k], 26000) + mul15(c2, cdep);
            w = (w + 1u) & (CHO_LEN - 1u);
            ph += inc;
        }
        E.cho_w = w;
        E.cho_ph = ph;
    }

    /* the echo: ping-pong, a tape's: its time slews, its repeats darken */
    int32_t echo = E.p[AI_P_ECHO];
    int32_t send = mul15(E.lv[F_DLY_SEND], echo) * 2;
    int32_t fb = clampi(E.lv[F_DLY_FB] + ((echo - 16384) >> 1), 0, 27500);
    int32_t ttgt = (int32_t)((uint32_t)E.lv[F_DLY_MS] * (FS / 10u) / 100u) << 8;
    ttgt = clampi(ttgt, 2000 << 8, (int32_t)(DLY_LEN - 4u) << 8);
    int32_t dt = E.dly_t;
    {
        int16_t *bl = E.dl, *br = E.dr;
        uint32_t w = E.dly_w;
        int32_t l1 = E.dlp[0], l2 = E.dlp[1], h1 = E.dlp[2], h2 = E.dlp[3];
        int32_t at = pole(178), ah = pole(52);
        for (k = 0; k < n; k++) {
            if (dt != ttgt)
                dt += clampi(ttgt - dt, -24, 24);
            int32_t rl = dread(bl, DLY_LEN, w, dt), rr = grain ? rl : dread(br, DLY_LEN, w, dt);
            if (!grain && E.dr_mute) {
                E.dr_mute--;
                rr = 0;
            }
            l1 += ((rl - l1) * at) >> 15;
            l2 += ((rr - l2) * at) >> 15;
            h1 += ((l1 - h1) * ah) >> 15;
            h2 += ((l2 - h2) * ah) >> 15;
            int32_t ins = mul15((sL[k] + sR[k]) >> 1, send) + mul15((pL[k] + pR[k]) >> 2, send >> 1) +
                          mul15(g[k], send);
            bl[w] = (int16_t)sat16(ins + mul15(grain ? l1 - h1 : l2 - h2, fb));
            if (!grain)
                br[w] = (int16_t)sat16(mul15(l1 - h1, fb));
            eL[k] = rl;
            eR[k] = rr;
            w = w + 1u == DLY_LEN ? 0u : w + 1u;
        }
        E.dly_w = w;
        E.dlp[0] = l1;
        E.dlp[1] = l2;
        E.dlp[2] = h1;
        E.dlp[3] = h2;
        E.dly_t = dt;
    }

    /* the reverb: two diffusers into an 8-line feedback network (Hadamard), its lines damped, two of them
     * moving; the shimmer (an octave up, from its output) back into it */
    int32_t sp = clampi(E.lv[F_REV_SPACE] + E.p[AI_P_SPACE] - 16384, 0, 32767);
    int32_t gfb = E.hold ? REV_G_HOLD : REV_G[sp >> 10] + (((REV_G[(sp >> 10) + (sp >> 10 < 32)] - REV_G[sp >> 10]) * (sp & 1023)) >> 10);
    int32_t rsend = mul15(E.lv[F_REV_SEND], 8192 + (E.p[AI_P_SPACE] >> 1)) * 2;
    rsend = mul15(rsend, E.rin_gain);
    int32_t damp = E.hold ? 32767 : pole((E.lv[F_DAMP]) >> 7);
    int32_t shim = E.lv[F_SHIMMER], sk = E.p[AI_P_SHIMMER] - 16384;     /* SHIMMER: none .. the world's .. a lot */
    shim = sk < 0 ? (shim * E.p[AI_P_SHIMMER]) >> 14 : shim < 16000 ? shim + (((16000 - shim) * sk) >> 14) : shim;
    if (E.hold)
        shim = 0;
    {
        int32_t x[8];
        uint32_t mph = E.rmod_ph;
        for (k = 0; k < n; k++) {
            /* the input */
            int32_t il = (dL[k] >> 1) + pL[k] + sL[k] + (wL[k] >> 1) + (eL[k] >> 1) + g[k];
            int32_t ir = (dR[k] >> 1) + pR[k] + sR[k] + (wR[k] >> 1) + (eR[k] >> 1) + g[k];
            int32_t shv = 0;
            {   /* the shimmer: two taps reading at twice the speed, crossfaded */
                int32_t d1 = E.sh_d, d2 = d1 + 1850 >= 3900 ? d1 + 1850 - 3700 : d1 + 1850;
                int32_t x1 = clampi((d1 - 200) * 9, 0, 32767), x2 = clampi((d2 - 200) * 9, 0, 32767);
                int32_t w1 = x1 < 16384 ? 2 * x1 : 2 * (32767 - x1), w2 = x2 < 16384 ? 2 * x2 : 2 * (32767 - x2);
                int32_t a = E.sh[(E.sh_w - (uint32_t)d1) & (SH_LEN - 1u)], b = E.sh[(E.sh_w - (uint32_t)d2) & (SH_LEN - 1u)];
                shv = mul15(a, clampi(w1, 0, 32767)) + mul15(b, clampi(w2, 0, 32767));
                E.sh_d = d1 <= 200 ? 3900 : d1 - 1;
                E.sh_lp += ((shv - E.sh_lp) * 12000) >> 15;
            }
            int32_t inj = mul15(E.sh_lp, shim);
            il = mul15(clampi(il, -65535, 65535), rsend) + inj;
            ir = mul15(clampi(ir, -65535, 65535), rsend) + inj;
            /* diffusion: two all-passes a side */
            for (unsigned a = 0; a < 4; a++) {
                int32_t *v = a < 2 ? &il : &ir;
                int16_t *b = E.ap[a];
                uint32_t p = E.ap_w[a];
                int32_t dd = b[p];
                int32_t u = *v - mul15(dd, 19661);
                b[p] = (int16_t)sat16(u);
                *v = dd + mul15(clampi(u, -65535, 65535), 19661);
                E.ap_w[a] = p + 1u == AP_LEN[a] ? 0u : p + 1u;
            }
            /* the lines */
            for (unsigned i = 0; i < 8; i++) {
                int32_t r;
                if (i == 1 || i == 6) {
                    /* 16 .. 40 samples short of the line's length, moving */
                    int32_t mo = (int32_t)(REV_LEN[i] - 28u) * 256 + ((sine(i == 1 ? mph : mph + 0x55555555u) * 3) >> 5);
                    r = dread(E.rev[i], REV_LEN[i], E.rev_w[i], mo);
                } else
                    r = E.rev[i][E.rev_w[i]];
                if (damp < 32767)
                    E.rlp[i] += ((r - E.rlp[i]) * damp) >> 15;
                else
                    E.rlp[i] = r;
                x[i] = E.rlp[i];
            }
            mph += 97352u / 5u;                                         /* 0.2 Hz */
            int32_t a0 = x[0] + x[1], a1 = x[0] - x[1], a2 = x[2] + x[3], a3 = x[2] - x[3];
            int32_t a4 = x[4] + x[5], a5 = x[4] - x[5], a6 = x[6] + x[7], a7 = x[6] - x[7];
            int32_t b0 = a0 + a2, b1 = a1 + a3, b2 = a0 - a2, b3 = a1 - a3;
            int32_t b4 = a4 + a6, b5 = a5 + a7, b6 = a4 - a6, b7 = a5 - a7;
            int32_t h[8] = { b0 + b4, b1 + b5, b2 + b6, b3 + b7, b0 - b4, b1 - b5, b2 - b6, b3 - b7 };
            for (unsigned i = 0; i < 8; i++) {
                int32_t v = mulbig(h[i], gfb) + ((i & 1u) ? (i < 4 ? ir : -ir) : (i < 4 ? il : -il)) / 2;
                E.rev[i][E.rev_w[i]] = (int16_t)sat16(v);
                E.rev_w[i] = E.rev_w[i] + 1u == REV_LEN[i] ? 0u : E.rev_w[i] + 1u;
            }
            rL[k] = (x[0] + x[2] + x[4] + x[6]) >> 1;
            rR[k] = (x[1] + x[3] + x[5] + x[7]) >> 1;
            E.sh[E.sh_w & (SH_LEN - 1u)] = (int16_t)sat16((rL[k] + rR[k]) >> 1);
            E.sh_w++;
        }
        E.rmod_ph = mph;
    }

#ifdef AION_TEST
    {   /* the tests' part switches: 1 drone, 2 pads, 4 sparks, 8 weather, 16 echo, 32 reverb */
        extern unsigned ai_test_mute;
        for (k = 0; k < n; k++) {
            if (ai_test_mute & 1u) dL[k] = dR[k] = 0;
            if (ai_test_mute & 2u) pL[k] = pR[k] = 0;
            if (ai_test_mute & 4u) sL[k] = sR[k] = 0;
            if (ai_test_mute & 8u) wL[k] = wR[k] = 0;
            if (ai_test_mute & 16u) eL[k] = eR[k] = 0;
            if (ai_test_mute & 32u) rL[k] = rR[k] = 0;
        }
    }
#endif
    /* the mix */
    int32_t wetd = 26000 + (echo >> 2), wetr = 20000;
    int32_t gain = E.lv[F_GAIN];
    int32_t pk0 = E.pk[0], pk1 = E.pk[1];
    for (k = 0; k < n; k++) {
        int32_t l = dL[k] + pL[k] + sL[k] + wL[k] + mul15(g[k], 26000) + mul15(eL[k], wetd) * 2 + mul15(rL[k], wetr);
        int32_t r = dR[k] + pR[k] + sR[k] + wR[k] + mul15(g[k], 26000) + mul15(eR[k], wetd) * 2 + mul15(rR[k], wetr);
        l = clampi(l, -0x3FFFFF, 0x3FFFFF);
        r = clampi(r, -0x3FFFFF, 0x3FFFFF);
        l = mulbig(((l >> 4) * gain) >> 8, MASTER);
        r = mulbig(((r >> 4) * gain) >> 8, MASTER);
        E.hp[0] += l - (E.hp[0] >> 11);                              /* DC out (~3 Hz; the state Q11) */
        E.hp[1] += r - (E.hp[1] >> 11);
        l -= E.hp[0] >> 11;
        r -= E.hp[1] >> 11;
        /* a soft knee from 20000, a hard limit at full scale */
        for (unsigned c = 0; c < 2; c++) {
            int32_t *v = c ? &r : &l, a = *v < 0 ? -*v : *v, s = *v < 0 ? -1 : 1;
            if (a > 20000)
                a = a < 36000 ? 20000 + ((a - 20000) >> 1) : 28000 + ((a - 36000) >> 3);
            *v = s * (a > 32767 ? 32767 : a);
        }
        out[2 * k] = (int16_t)l;
        out[2 * k + 1] = (int16_t)r;
        int32_t al = l < 0 ? -l : l, ar = r < 0 ? -r : r;
        if (al > pk0)
            pk0 = al;
        if (ar > pk1)
            pk1 = ar;
    }
    E.pk[0] = pk0 - (pk0 >> 9);
    E.pk[1] = pk1 - (pk1 >> 9);
}

/* -------------------------------------------------------------------------------------------------- the API --- */
static uint8_t *carve(uint8_t **p, size_t n)
{
    uint8_t *r = *p;
    *p += (n + 7u) & ~(size_t)7u;
    return r;
}

static size_t mem_need(void)
{
    size_t n = 0;
    unsigned i;
    n += W_TABLES * 2u * (((TLEN + 1u) * 2u + 7u) & ~7u);
    n += (NSPARK + NKEYS) * KSLEN * 2u;
    n += CHO_LEN * 2u + 2u * DLY_LEN * 2u + SH_LEN * 2u;
    for (i = 0; i < 8; i++)
        n += ((REV_LEN[i] * 2u) + 7u) & ~7u;
    for (i = 0; i < 4; i++)
        n += ((AP_LEN[i] * 2u) + 7u) & ~7u;
    return n + 64u;
}

size_t ai_mem_size(void) { return mem_need(); }

static void reset_world(unsigned w)
{
    E.world = E.next = w;
    E.morph = 32767;
    E.dw_from = E.dw_to = w;
    for (unsigned i = 0; i < F_N; i++)
        E.from[i] = E.tgt[i] = E.lv[i] = WORLDS[w].f[i];
    weather_start(&E.wx[0], WORLDS[w].weather);
    E.wx[1] = E.wx[0];
}

int ai_init(void *mem, size_t size, uint32_t seed)
{
    if (!mem || size < mem_need())
        return -1;
    uint8_t *z = (uint8_t *)&E;
    for (unsigned i = 0; i < sizeof E; i++)
        z[i] = 0;
    uint8_t *p = (uint8_t *)(((uintptr_t)mem + 7u) & ~(uintptr_t)7u);
    for (size_t i = 0; i < mem_need() - 64u; i++)
        p[i] = 0;
    unsigned i;
    for (i = 0; i < W_TABLES; i++) {
        tbl[i][0] = (int16_t *)carve(&p, (TLEN + 1u) * 2u);
        tbl[i][1] = (int16_t *)carve(&p, (TLEN + 1u) * 2u);
    }
    for (i = 0; i < NSPARK + NKEYS; i++)
        E.spark[i].ks = (int16_t *)carve(&p, KSLEN * 2u);
    E.cho = (int16_t *)carve(&p, CHO_LEN * 2u);
    E.dl = (int16_t *)carve(&p, DLY_LEN * 2u);
    E.dr = (int16_t *)carve(&p, DLY_LEN * 2u);
    E.sh = (int16_t *)carve(&p, SH_LEN * 2u);
    for (i = 0; i < 8; i++)
        E.rev[i] = (int16_t *)carve(&p, REV_LEN[i] * 2u);
    for (i = 0; i < 4; i++)
        E.ap[i] = (int16_t *)carve(&p, AP_LEN[i] * 2u);
    make_tables();
    E.seed = seed ? seed : 0x2545F491u;
    rs = E.seed;
    for (i = 0; i < AI_PARAMS; i++)
        E.p[i] = 16384;
    for (i = 0; i < 6; i++)
        E.order[i] = (uint8_t)i;
    reset_world(0);
    for (i = 0; i < 3; i++)
        E.dpitch[i] = (WORLDS[0].root + (i == 0 ? -12 : i == 2 ? 7 : 0)) << 8;
    E.rin_gain = 32767;
    E.wx_gain = 32767;
    E.sh_d = 3900;
    E.dly_t = 20000 << 8;
    E.p[AI_P_EVOLVE] = 13107;                /* 15 s */
    E.chord_left = ticks_ms(300);
    E.spark_left = ticks_ms(2500);
    E.spark_deg = 14;
    for (i = 0; i < 4; i++)
        E.drift_c[i] = 1;
    E.tick_left = 0;
    return 0;
}

void ai_process(const int16_t *in, int16_t *out, unsigned frames)
{
    while (frames) {
        if (!E.tick_left) {
            control();
            E.tick_left = CB;
        }
        unsigned n = frames < E.tick_left ? frames : E.tick_left;
        render(in, out, CB - E.tick_left, n);
        if (in)
            in += n;
        out += 2u * n;
        frames -= n;
        E.tick_left -= n;
    }
}

void ai_world(unsigned w)
{
    w %= AI_WORLDS;
    if (w == E.next)
        return;
    if (E.morph < 32767) {                           /* a morph under way: finish its weather first */
        E.wx[0] = E.wx[1];
        E.world = E.next;
        E.dw_from = E.dw_to;
    }
    for (unsigned i = 0; i < F_N; i++)
        E.from[i] = E.lv[i];
    E.next = w;
    E.dw_to = w;
    E.morph = 0;
    E.key = 0;
    E.spark_shift = 0;
    weather_start(&E.wx[1], WORLDS[w].weather);
    if (E.wx[1].type == E.wx[0].type)
        E.wx[1] = E.wx[0];
    E.chord_left = ticks_ms(1200);
    E.one_chord = 1;
    E.spark_deg = (int32_t)WORLDS[w].nscale * ((WORLDS[w].spark_lo + WORLDS[w].spark_hi) / 2 - WORLDS[w].root) / 12;
}

void ai_hold(int on) { E.hold = (int8_t)(on != 0); }

void ai_seed(uint32_t s)
{
    rs ^= s * 2654435761u;
    if (!rs)
        rs = 1;
}

void ai_mutate(void)
{
    static const int8_t MOVES[8] = { 5, -5, 7, -7, 2, -2, 3, -3 };
    int32_t k;
    do
        k = E.key + MOVES[rnd_n(8)];
    while (k < -6 || k > 6);
    E.key = (int8_t)k;
    unsigned n = WN()->nprog;
    for (unsigned i = n - 1u; i > 0; i--) {          /* the progression shuffled */
        unsigned j = rnd_n(i + 1u);
        uint8_t t = E.order[i];
        E.order[i] = E.order[j];
        E.order[j] = t;
    }
    E.spark_shift = (int32_t)rnd_n(3) * 5 - 5;
    for (unsigned i = 0; i < 4; i++)
        E.drift_c[i] = 1;
    E.chord_left = ticks_ms(400);
    E.one_chord = 1;
    E.st.mutations++;
}

void ai_tape(int32_t semis) { E.tape_set = clampi(semis, AI_TAPE_MIN, AI_TAPE_MAX); }

void ai_param(unsigned id, int32_t v)
{
    if (id < AI_PARAMS)
        E.p[id] = clampi(v, 0, 32767);
    if (id == AI_P_EVOLVE && E.chord_left > ticks_ms(evolve_ms()))
        E.chord_left = ticks_ms(evolve_ms());   /* turned faster: don't wait out the old time */
}

void ai_note_on(int note, int vel)
{
    if (vel <= 0) {
        ai_note_off(note);
        return;
    }
    spark_t *v = spark_free(NSPARK, NSPARK + NKEYS);
    spark_strike(v, WN(), clampi(note, 12, 115), 8000 + vel * 190, 10000 + (int32_t)rnd_n(12768), 1);
    E.st.sparks++;
    E.st.spark_x = (uint8_t)(64 + rnd_n(128));
    E.st.spark_y = (uint8_t)clampi((note - 36) * 4, 0, 255);
}

void ai_note_off(int note)
{
    for (unsigned i = NSPARK; i < NSPARK + NKEYS; i++)
        if (E.spark[i].on && E.spark[i].gate && E.spark[i].note == note) {
            E.spark[i].gate = 0;
            E.spark[i].dk = decay_dk(700);
        }
}

const ai_state_t *ai_state(void)
{
    ai_state_t *s = &E.st;
    s->world = (uint8_t)E.world;
    s->target = (uint8_t)E.next;
    s->morph = (uint16_t)E.morph;
    s->held = (uint8_t)E.hold;
    s->rise = (uint16_t)E.rise;
    s->tape = (int8_t)E.tape_set;
    s->tape_now = (int16_t)E.tape_now;
    s->weather = WORLDS[E.next].weather;
    s->peak_l = (uint16_t)clampi(E.pk[0], 0, 32767);
    s->peak_r = (uint16_t)clampi(E.pk[1], 0, 32767);
    s->drone = (uint16_t)clampi(E.m_drone, 0, 32767);
    s->pads = (uint16_t)clampi(E.m_pads, 0, 32767);
    s->weather_lvl = (uint16_t)clampi(E.m_wx, 0, 32767);
    s->guitar = (uint16_t)clampi(E.m_gtr, 0, 32767);
    s->root = (uint8_t)root_now();
    for (unsigned i = 0; i < AI_PARAMS; i++)
        s->params[i] = E.p[i];
    return s;
}

const char *ai_world_name(unsigned w) { return WORLDS[w % AI_WORLDS].name; }
const char *ai_world_line(unsigned w) { return WORLDS[w % AI_WORLDS].line; }
unsigned ai_world_weather(unsigned w) { return WORLDS[w % AI_WORLDS].weather; }
const char *ai_param_name(unsigned id) { return id < AI_PARAMS ? PARAM_NAMES[id] : ""; }
const char *ai_key_name(unsigned note) { return KEY_NAMES[note % 12u]; }
