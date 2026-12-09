/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments; AION: Copyright (C) 2026 Axo */
/* The application as the Pocket AMP's firmware (firmware/pa/main.c) and the browser simulator (sim/) call it:
 * Pendel's interface, kept as it is, with AION behind it.
 *
 *   app_init(palette)                 once
 *   app_audio(in, out_lr, frames)     the audio interrupt: mono 16-bit in (NULL: silence), stereo 16-bit out
 *   app_keys(down, now_ms)            every ~10 ms: which buttons are held (APP_K_* bits)
 *   app_master_step(dir)              a volume button press (the simulator's; the unit's volume is its knob)
 *   app_knob(detents, now_ms)         the PARAM knob's detents since the last call
 *   app_power(level, usb)             the battery, about once a second
 *   app_midi(status, d1, d2)          a MIDI message
 *   app_frame(now_ms)                 the main loop, ~30 times a second: draws the screen
 */
#ifndef PD_APP_H
#define PD_APP_H

#include <stdint.h>

#include "ui.h"

#ifndef PENDEL_VERSION
#define PENDEL_VERSION "dev"               /* a release build sets it: PENDEL_RELEASE=1.0.0 firmware/pa/build.sh */
#endif

/* the buttons (firmware/pa/main.c KEYMAP): the knob's push, HOME, VOL- (STOP), VOL+ (LOOP), LEFT (UP), RIGHT (DN) */
enum { APP_K_UP = 1, APP_K_DN = 2, APP_K_L = 4, APP_K_R = 8, APP_K_SEL = 16, APP_K_LOOP = 32, APP_K_HOME = 64,
       APP_K_STOP = 128 };

void app_init(uint32_t palette);
void app_audio(const int16_t *in, int16_t *out_lr, unsigned frames);
void app_keys(uint8_t down, uint32_t now_ms);
void app_midi(uint8_t status, uint8_t d1, uint8_t d2);
void app_master_step(int dir);
void app_knob(int32_t detents, uint32_t now_ms);
void app_power(int32_t level, int usb);
void app_frame(uint32_t now_ms);
/* Pendel's controller lights (the nanoKONTROL2's): AION lights none */
int app_led_next(uint8_t *cc, uint8_t *val);
void app_led_refresh(void);
const ui_model_t *app_model(void);         /* for the console's status line */

#endif
