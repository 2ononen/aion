/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Axo (AION) */
/* AION: generative ambient worlds for the M-VAVE Pocket AMP.
 *
 * Every world plays itself: a drone, slow chord pads, sparks (bells, glass, plucks), a weather texture (wind, rain,
 * surf, fire, the void, birds, stars), through a chorus, a ping-pong tape echo and a shimmer reverb. HOLD stops the world's movement and sustains it.
 * The guitar input goes into the same echo and reverb, so you can play into the world.
 *
 * Fixed point throughout (Q15 samples in int32), no floating point, no 64-bit multiplies (felucca-bsp docs/CPU.md),
 * no allocation after ai_init: the buffers come from one block the caller gives (the BSP's .pool). */
#ifndef AION_H
#define AION_H

#include <stddef.h>
#include <stdint.h>

#define AI_WORLDS 22

/* the player's values, 0 .. 32767; 16384 is each world as designed */
enum { AI_P_DENSITY, AI_P_EVOLVE, AI_P_SPACE, AI_P_ECHO, AI_P_MOTION, AI_P_WEATHER, AI_P_GUITAR, AI_P_BRIGHT, AI_P_SHIMMER, AI_P_DRONE, AI_PARAMS };

/* the weathers (a world has one) and the scenes the screen draws for them */
enum { AI_W_WIND, AI_W_RAIN, AI_W_SURF, AI_W_FIRE, AI_W_VOID, AI_W_BIRDS, AI_W_STARS, AI_WEATHERS };

/* TAPE: the whole world's speed, in semitones */
#define AI_TAPE_MIN (-12)
#define AI_TAPE_MAX 7

size_t ai_mem_size(void);                      /* bytes ai_init needs */
int ai_init(void *mem, size_t size, uint32_t seed);   /* 0, or -1 if size is short */

/* one block: mono 16-bit in (NULL: none), interleaved stereo 16-bit out, any number of frames */
void ai_process(const int16_t *in, int16_t *out_lr, unsigned frames);

void ai_world(unsigned w);                     /* morphs to world w over about 5 s */
void ai_hold(int on);                          /* chords, sparks, weather stop; drone, pads sustain; reverb holds */
void ai_mutate(void);                          /* a new key, new chords, new drift */
void ai_seed(uint32_t s);                      /* stirs the dice (the input's noise at power-on) */
void ai_tape(int32_t semis);                   /* AI_TAPE_MIN .. AI_TAPE_MAX; it glides there like a tape changing speed */
int32_t ai_evolve_secs(int32_t v);             /* EVOLVE's value as seconds a chord: 5 .. 30 */
void ai_param(unsigned id, int32_t v);         /* AI_P_*, 0 .. 32767 */
void ai_note_on(int note, int vel);            /* the keys (USB MIDI): a soft voice in the world's colour */
void ai_note_off(int note);

/* what the screen reads */
typedef struct {
    uint8_t world, target;                     /* the world playing, the one it is morphing to */
    uint16_t morph;                            /* 0 .. 32767 across the morph (32767: arrived) */
    uint8_t held;
    uint16_t rise;                             /* HOLD's build, 0 .. 32767 */
    int8_t tape;                               /* semitones set */
    int16_t tape_now;                          /* where the tape is, 1/256 semitone */
    uint8_t weather;                           /* AI_W_* of the world playing */
    uint16_t peak_l, peak_r;                   /* the output, 0 .. 32767, decaying */
    uint16_t drone, pads, weather_lvl, guitar; /* each part's level now, 0 .. 32767 */
    uint16_t gust;                             /* the weather's own motion (wind gust, surf swell, fire flicker), 0 .. 32767 */
    uint32_t sparks;                           /* counts every spark (bell, pluck, drop) as it strikes */
    uint8_t spark_x, spark_y;                  /* the last one: its pan and its pitch, 0 .. 255 */
    uint8_t chord;                             /* counts chord changes */
    uint8_t root;                              /* the key now (MIDI note) */
    uint32_t mutations;
    int32_t params[AI_PARAMS];
} ai_state_t;
const ai_state_t *ai_state(void);

const char *ai_world_name(unsigned w);
const char *ai_world_line(unsigned w);         /* a few words about it */
unsigned ai_world_weather(unsigned w);
const char *ai_param_name(unsigned id);
const char *ai_key_name(unsigned note);        /* "D", "F#" */

#endif
