/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Axo (AION) */
/* AION's screens: each world's living scene, the values, the overlays. Drawn strip by strip with Pendel's canvas
 * (gfx.c), on the 240 x 240 panel. */
#ifndef AION_UI_H
#define AION_UI_H

#include <stdint.h>

#include "aion.h"

enum { AV_SCENE, AV_VALUES };                                   /* what the middle of the screen shows */
enum { AO_NONE, AO_TAPE, AO_PARAM, AO_WORLD, AO_WORD };         /* the overlay over it */

typedef struct {
    const ai_state_t *st;
    uint8_t page;              /* AV_* */
    uint8_t sel;               /* the value PUSH + turn sets (AI_P_*) */
    uint8_t overlay;           /* AO_*, shown until overlay_until */
    uint32_t overlay_until;
    const char *word;          /* AO_WORD: FREEZE, MUTATE, ... */
    uint8_t push_held;
    uint8_t batt;              /* 0..3, 4 USB power, 0xFF not known */
} aion_view_t;

void aion_ui_draw(const aion_view_t *v, uint32_t now_ms);

#endif
