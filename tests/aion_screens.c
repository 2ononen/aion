/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Axo (AION) */
/* AION's screens on the computer: the app as the firmware runs it (audio, buttons, frames), the panel captured.
 * Writes OUT/<name>.ppm stills and OUT/anim_<world>_<nn>.ppm frames for each world's scene.
 *   aion_screens OUTDIR */
#include <stdio.h>
#include <string.h>

#include "app.h"

static uint8_t fb[240 * 240 * 3];
static long blits, pixels;

void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    blits++;
    for (uint32_t r = 0; r < h; r++)
        for (uint32_t c = 0; c < w; c++) {
            if (x + c >= 240 || y + r >= 240) {
                fprintf(stderr, "blit outside the panel: %u %u\n", x + c, y + r);
                continue;
            }
            uint16_t v = px[r * w + c], p = (uint16_t)(v >> 8 | v << 8);
            uint8_t *d = &fb[((y + r) * 240 + x + c) * 3];
            d[0] = (uint8_t)((p >> 11) * 255 / 31);
            d[1] = (uint8_t)(((p >> 5) & 63) * 255 / 63);
            d[2] = (uint8_t)((p & 31) * 255 / 31);
            pixels++;
        }
}
void lcd_sync(void) {}

static const char *out;
static void save(const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", out, name);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "P6 240 240 255\n");
    fwrite(fb, 1, sizeof fb, f);
    fclose(f);
}

static uint32_t now;
static uint8_t keys;
/* time passes: audio in 64-frame blocks, the buttons every 10 ms, a frame every 33 ms */
static void run(uint32_t ms)
{
    int16_t in[64] = { 0 }, o[128];
    static uint32_t acc;
    for (uint32_t t = 0; t < ms; t++) {
        acc += 44118;
        while (acc >= 64000) {
            acc -= 64000;
            app_audio(in, o, 64);
        }
        now++;
        if (now % 10 == 0)
            app_keys(keys, now);
        if (now % 33 == 0)
            app_frame(now);
    }
}
static void tap(uint8_t k, uint32_t hold)
{
    keys |= k;
    run(hold);
    keys &= (uint8_t)~k;
    run(40);
}

int main(int argc, char **argv)
{
    char name[64];
    out = argc > 1 ? argv[1] : ".";
    ui_splash("v1.0.0");
    save("00_splash");
    app_init(0);
    run(3000);
    save("01_halcyon_title");
    run(4000);
    for (unsigned w = 0; w < 8; w++) {
        if (w)
            tap(APP_K_DN, 60), run(9000);
        for (unsigned f = 0; f < 24; f++) {
            run(200);
            snprintf(name, sizeof name, "anim_%u_%02u", w, f);
            save(name);
        }
        snprintf(name, sizeof name, "w%u", w);
        save(name);
    }
    /* the controls */
    app_knob(-3, now);
    run(200);
    save("10_tape");
    keys = APP_K_SEL;
    run(100);
    app_knob(4, now);
    run(200);
    save("11_param");
    keys = 0;
    run(1500);
    tap(APP_K_LOOP, 60);
    run(300);
    save("12_freeze_word");
    run(1500);
    save("13_frozen");
    tap(APP_K_LOOP, 60);
    tap(APP_K_HOME, 60);
    run(300);
    save("14_values");
    tap(APP_K_HOME, 60);
    tap(APP_K_STOP, 60);
    run(200);
    save("15_mutate");
    tap(APP_K_DN, 60);
    run(2300);
    save("16_morph_mid");
    printf("%ld blits, %ld pixels\n", blits, pixels);
    return 0;
}
