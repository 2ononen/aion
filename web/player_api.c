/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Axo (AION) */
/* The browser player's side of the app (after Pendel's sim/sim_api.c): the very code the firmware runs, the panel as
 * RGBA for a canvas, buffers the page fills and reads. Built freestanding to WebAssembly (make player). */
#include <stddef.h>
#include <stdint.h>

#include "aion.h"
#include "app.h"

#define EXPORT(n) __attribute__((export_name(n)))

/* (no libc here: what the compiler may call) */
void *memset(void *d, int c, size_t n)
{
    uint8_t *p = (uint8_t *)d;
    while (n--)
        *p++ = (uint8_t)c;
    return d;
}
void *memcpy(void *d, const void *s, size_t n)
{
    uint8_t *p = (uint8_t *)d;
    const uint8_t *q = (const uint8_t *)s;
    while (n--)
        *p++ = *q++;
    return d;
}
void *memmove(void *d, const void *s, size_t n)
{
    uint8_t *p = (uint8_t *)d;
    const uint8_t *q = (const uint8_t *)s;
    if (p < q)
        while (n--)
            *p++ = *q++;
    else
        while (n--)
            p[n] = q[n];
    return d;
}

static uint8_t rgba[240 * 240 * 4];
static int16_t in_buf[1024], out_buf[2048];
static uint32_t dirty;

void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    for (uint32_t r = 0; r < h && y + r < 240; r++)
        for (uint32_t c = 0; c < w && x + c < 240; c++) {
            uint16_t v = px[r * w + c];
            uint16_t p = (uint16_t)(v >> 8 | v << 8);
            uint8_t *d = &rgba[((y + r) * 240 + x + c) * 4];
            d[0] = (uint8_t)((p >> 11) * 255 / 31);
            d[1] = (uint8_t)(((p >> 5) & 63) * 255 / 63);
            d[2] = (uint8_t)((p & 31) * 255 / 31);
            d[3] = 255;
        }
    dirty = 1;
}
void lcd_sync(void) {}

EXPORT("player_init") void player_init(void) { app_init(0); }
EXPORT("player_splash") void player_splash(void) { ui_splash("player"); }
EXPORT("player_in") int16_t *player_in(void) { return in_buf; }
EXPORT("player_out") int16_t *player_out(void) { return out_buf; }
EXPORT("player_screen") uint8_t *player_screen(void) { return rgba; }
EXPORT("player_audio") void player_audio(uint32_t frames, uint32_t with_in)
{
    app_audio(with_in ? in_buf : 0, out_buf, frames > 1024u ? 1024u : frames);
}
EXPORT("player_keys") void player_keys(uint32_t down, uint32_t now) { app_keys((uint8_t)down, now); }
EXPORT("player_knob") void player_knob(int32_t detents, uint32_t now) { app_knob(detents, now); }
EXPORT("player_midi") void player_midi(uint32_t st, uint32_t d1, uint32_t d2) { app_midi((uint8_t)st, (uint8_t)d1, (uint8_t)d2); }
EXPORT("player_param") int32_t player_param(uint32_t i) { return i < AI_PARAMS ? ai_state()->params[i] : 0; }
EXPORT("player_world") uint32_t player_world(void) { return ai_state()->target; }
EXPORT("player_frame") uint32_t player_frame(uint32_t now)
{
    dirty = 0;
    app_frame(now);
    return dirty;
}
