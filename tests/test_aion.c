/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Axo (AION) */
/* AION's engine on the computer: every world with several seeds at the controls' extremes, HOLD held for ten
 * minutes, the tape at both ends, MUTATE again and again, the guitar in; the levels each gives, and nothing that
 * clips, sticks or falls silent. With a folder: the WAVs (each world, and a tour through all of them).
 *   test_aion [OUTDIR] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "aion.h"
#include "wav.h"

#define FS 44118
static uint8_t pool[400 * 1024];
static int fails;

typedef struct {
    double sum2[2], peak, dc[2];
    long n, clip, still;
    int16_t last[2];
} meter_t;

static void meter(meter_t *m, const int16_t *b, unsigned n)
{
    for (unsigned i = 0; i < n; i++)
        for (unsigned c = 0; c < 2; c++) {
            int v = b[2 * i + c];
            m->sum2[c] += (double)v * v;
            m->dc[c] += v;
            if (abs(v) > m->peak)
                m->peak = abs(v);
            if (v >= 32767 || v <= -32768)
                m->clip++;
        }
    m->n += n;
}
static double db(double x) { return 20 * log10(x / 32768.0 + 1e-12); }
static double rms_db(const meter_t *m) { return db(sqrt((m->sum2[0] + m->sum2[1]) / (2.0 * m->n))); }

static int16_t gtr[64];
static double gtr_t;
/* a guitar-ish pluck every 2 s (for the input) */
static const int16_t *guitar(unsigned n, int on)
{
    if (!on)
        return NULL;
    for (unsigned i = 0; i < n; i++, gtr_t += 1.0 / FS) {
        double t = fmod(gtr_t, 2.0), f = 196.0 * (1 + (int)(gtr_t / 2.0) % 3 * 0.25);
        double v = 0;
        for (int h = 1; h < 6; h++)
            v += sin(2 * M_PI * f * h * t) / h * exp(-t * (1.5 + h));
        gtr[i] = (int16_t)(v * 9000);
    }
    return gtr;
}

static void run(unsigned seconds, meter_t *m, pd_wav *w, int gin)
{
    int16_t buf[128];
    unsigned blocks = seconds * FS / 64;
    for (unsigned b = 0; b < blocks; b++) {
        ai_process(guitar(64, gin), buf, 64);
        if (m)
            meter(m, buf, 64);
        if (w)
            pd_wav_write(w, buf, 64);
    }
}

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        fails++;
    }
}

static void set_all(int32_t v)
{
    for (unsigned i = 0; i < AI_PARAMS; i++)
        ai_param(i, i == AI_P_GUITAR ? 16384 : v);
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : NULL;
    char path[512];
    printf("memory: %zu bytes\n", ai_mem_size());
    check(ai_mem_size() <= 240 * 1024, "the engine's memory fits beside the screen's (240 KiB)");

    /* 1. every world, four seeds, the defaults: levels */
    printf("\n%-11s %8s %8s %8s %6s\n", "world", "rms dB", "peak dB", "min rms", "clips");
    double lo_rms = 0, hi_rms = -100;
    for (unsigned w = 0; w < AI_WORLDS; w++) {
        double mn = 0, mx = -200, pk = 0;
        long clips = 0;
        for (unsigned s = 0; s < 4; s++) {
            meter_t m = { 0 };
            ai_init(pool, sizeof pool, 0x1234567u * (s + 1) + w);
            ai_world(w);
            run(12, NULL, NULL, 0);
            run(30, &m, NULL, 0);
            double r = rms_db(&m);
            if (r < mn) mn = r;
            if (r > mx) mx = r;
            if (m.peak > pk) pk = m.peak;
            clips += m.clip;
            check(fabs(m.dc[0] / m.n) < 300 && fabs(m.dc[1] / m.n) < 300, "no DC");
        }
        printf("%-11s %8.1f %8.1f %8.1f %6ld\n", ai_world_name(w), mx, db(pk), mn, clips);
        check(mn > -32, "every world sounds (rms above -32 dB)");
        check(mx < -10, "every world leaves headroom (rms below -10 dB)");
        check(clips == 0, "no clipping at the defaults");
        if (mx > hi_rms) hi_rms = mx;
        if (mn < lo_rms) lo_rms = mn;
    }
    printf("spread of loudness across worlds and seeds: %.1f dB\n", hi_rms - lo_rms);

    /* 2. the extremes: every value at 0 and at the top, the tape at both ends */
    {
        static const int32_t V[3] = { 0, 32767, 16384 };
        static const int T[3] = { AI_TAPE_MIN, AI_TAPE_MAX, 0 };
        long clips = 0;
        double pk = 0, mn = 0;
        for (unsigned w = 0; w < AI_WORLDS; w++)
            for (unsigned v = 0; v < 3; v++)
                for (unsigned t = 0; t < 3; t++) {
                    meter_t m = { 0 };
                    ai_init(pool, sizeof pool, 99 + w * 7 + v * 3 + t);
                    ai_world(w);
                    set_all(V[v]);
                    ai_tape(T[t]);
                    run(8, NULL, NULL, 0);
                    run(16, &m, NULL, v == 1);
                    clips += m.clip;
                    if (m.peak > pk) pk = m.peak;
                    if (rms_db(&m) < mn) mn = rms_db(&m);
                }
        printf("\nextremes: peak %.1f dB, quietest %.1f dB, %ld samples at full scale\n", db(pk), mn, clips);
        check(clips < FS / 10, "extremes: the limiter holds (under 0.1 s at full scale in 72 runs)");
        check(mn > -45, "extremes: nothing falls silent");
    }

    /* 3. HOLD held ten minutes: no growth, no collapse */
    {
        ai_init(pool, sizeof pool, 4242);
        ai_world(4);
        ai_param(AI_P_SPACE, 32767);
        run(20, NULL, NULL, 0);
        ai_hold(1);
        double first = 0, last = 0;
        for (unsigned minute = 0; minute < 10; minute++) {
            meter_t m = { 0 };
            run(60, &m, NULL, 0);
            if (!minute) first = rms_db(&m);
            last = rms_db(&m);
            check(m.clip == 0, "hold: no clipping");
        }
        ai_hold(0);
        meter_t m = { 0 };
        run(30, &m, NULL, 0);
        printf("\nhold: first minute %.1f dB, tenth %.1f dB, after %.1f dB\n", first, last, rms_db(&m));
        check(fabs(last - first) < 6, "hold holds steady");
        check(m.clip == 0, "after hold: no clipping");
    }

    /* HOLD: no new sparks, chords stand still; a new world still gets its chord */
    {
        ai_init(pool, sizeof pool, 11);
        run(15, NULL, NULL, 0);
        ai_hold(1);
        run(2, NULL, NULL, 0);
        uint32_t sp = ai_state()->sparks;
        uint8_t ch = ai_state()->chord;
        run(60, NULL, NULL, 0);
        check(ai_state()->sparks == sp && ai_state()->chord == ch, "hold: chords and sparks stop");
        ai_world(8);
        run(30, NULL, NULL, 0);
        check(ai_state()->chord == (uint8_t)(ch + 1), "hold: one chord for a new world");
        ai_hold(0);
        run(60, NULL, NULL, 0);
        check(ai_state()->sparks > sp, "release: sparks return");
    }

    /* EVOLVE: 5 .. 30 s a chord */
    for (int end = 0; end < 2; end++) {
        ai_init(pool, sizeof pool, 5);
        ai_param(AI_P_EVOLVE, end ? 32767 : 0);
        run(2, NULL, NULL, 0);
        uint8_t c0 = ai_state()->chord;
        run(120, NULL, NULL, 0);
        int n = (uint8_t)(ai_state()->chord - c0);
        check(end ? n >= 3 && n <= 5 : n >= 21 && n <= 27, end ? "evolve: 30 s a chord" : "evolve: 5 s a chord");
    }

    /* the engines: each plays its own notes, and they stop under HOLD */
    for (unsigned w = 14; w <= 15; w++) {
        ai_init(pool, sizeof pool, 9);
        ai_world(w);
        run(20, NULL, NULL, 0);
        uint32_t a = ai_state()->sparks;
        run(20, NULL, NULL, 0);
        check(ai_state()->sparks > a, "engine: plays");
        ai_hold(1);
        run(2, NULL, NULL, 0);
        a = ai_state()->sparks;
        run(20, NULL, NULL, 0);
        check(ai_state()->sparks == a, "engine: holds");
    }

    /* HOLD builds; letting go drops into a new chord */
    {
        ai_init(pool, sizeof pool, 9);
        run(6, NULL, NULL, 0);
        ai_hold(1);
        run(10, NULL, NULL, 0);
        check(ai_state()->rise == 32767, "hold: the build reaches the top");
        uint8_t c0 = ai_state()->chord;
        ai_hold(0);
        run(1, NULL, NULL, 0);
        check(ai_state()->rise == 0 && ai_state()->chord == (uint8_t)(c0 + 1), "release: the drop brings a chord");
    }

    /* 4. MUTATE fifty times, worlds changed mid-morph, the guitar in */
    {
        meter_t m = { 0 };
        ai_init(pool, sizeof pool, 777);
        for (unsigned i = 0; i < 50; i++) {
            if (i % 3 == 0) ai_world(i * 5 % AI_WORLDS);
            ai_mutate();
            ai_tape((int)(i % 20) - 12);
            run(3, &m, NULL, (int)(i & 1));
        }
        printf("mutate x50: rms %.1f dB, peak %.1f dB, clips %ld\n", rms_db(&m), db(m.peak), m.clip);
        check(m.clip < FS / 20, "mutating: no clipping");
        const ai_state_t *s = ai_state();
        check(s->mutations == 50, "mutations counted");
        check(s->sparks > 50, "sparks strike");
    }

    /* 5. the keys */
    {
        meter_t m = { 0 };
        ai_init(pool, sizeof pool, 5);
        run(5, NULL, NULL, 0);
        for (int i = 0; i < 40; i++) {
            ai_note_on(48 + (i * 7) % 36, 30 + (i * 13) % 97);
            run(1, &m, NULL, 0);
            if (i % 3 == 0) ai_note_off(48 + (i * 7) % 36);
        }
        for (int n = 0; n < 128; n++)
            ai_note_off(n);
        printf("keys: peak %.1f dB clips %ld\n", db(m.peak), m.clip);
        check(m.clip == 0, "keys: no clipping");
    }

    /* 6. the time a block takes (on this computer: compare with Pendel's own chain the same way) */
    {
        int16_t buf[128];
        ai_init(pool, sizeof pool, 1);
        ai_world(3);
        run(10, NULL, NULL, 0);
        ai_world(5);                      /* mid-morph: both weathers, both drone waves */
        clock_t t0 = clock();
        unsigned blocks = 30 * FS / 64;
        for (unsigned b = 0; b < blocks; b++)
            ai_process(guitar(64, 1), buf, 64);
        double sec = (double)(clock() - t0) / CLOCKS_PER_SEC;
        printf("\ntime: %.1f ns a sample (%.2f%% of real time on this machine)\n", sec * 1e9 / (blocks * 64.0),
               100.0 * sec / 30.0);
    }

    /* 7. the WAVs */
    if (out) {
        pd_wav tour;
        snprintf(path, sizeof path, "%s/0_TOUR.wav", out);
        pd_wav_open(&tour, path, FS, 2);
        ai_init(pool, sizeof pool, 2026);
        for (unsigned w = 0; w < AI_WORLDS; w++) {
            ai_world(w);
            run(28, NULL, &tour, 0);
            if (w == 1) { ai_hold(1); run(8, NULL, &tour, 0); ai_hold(0); }
            if (w == 2) { ai_tape(-5); run(8, NULL, &tour, 0); ai_tape(0); }
            if (w == 4) { ai_mutate(); run(8, NULL, &tour, 0); }
            if (w == 6) { ai_param(AI_P_GUITAR, 20000); run(8, NULL, &tour, 1); }
        }
        run(6, NULL, &tour, 0);
        pd_wav_close(&tour);
        for (unsigned w = 0; w < AI_WORLDS; w++) {
            pd_wav f;
            snprintf(path, sizeof path, "%s/%u_%s.wav", out, w + 1, ai_world_name(w));
            pd_wav_open(&f, path, FS, 2);
            ai_init(pool, sizeof pool, 31 + w);
            ai_world(w);
            run(6, NULL, NULL, 0);
            run(60, NULL, &f, 0);
            pd_wav_close(&f);
        }
        printf("WAVs in %s\n", out);
    }
    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails != 0;
}
