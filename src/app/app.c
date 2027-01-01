/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Axo (AION) */
/* AION's application: the buttons, the knob and MIDI into the engine, the screen out of it.
 *
 *   the knob            TAPE: the whole world's speed, -12 .. +7 semitones (it glides there, like a tape)
 *   PUSH + turn         the value in the footer (DENSITY, EVOLVE, SPACE, ECHO, MOTION, WEATHER, GUITAR)
 *   PUSH (tap)          the next value
 *   LEFT / RIGHT (tap)  the previous / next world (a 5 s morph)
 *   LEFT held           HOLD while held          RIGHT held   MUTATE
 *   VOL+                HOLD on / off            VOL-         MUTATE
 *   HOME (tap)          the scene <-> all the values; held 1.5 s: every value back to the middle, the tape to 0
 *   the volume knob     the volume (the firmware's)
 *   MIDI                notes play a voice in the world's colour; CC 1 MOTION, CC 64 HOLD, CC 70..76 or 20..26 the
 *                       values, program change the world
 *
 * The engine runs in the audio interrupt; what the buttons and MIDI ask of it goes through two small queues it empties
 * at the start of each block, so nothing changes under it halfway through one. */
#include "app.h"

#include "aion.h"
#include "aion_ui.h"

#ifndef APP_POOL
#define APP_POOL __attribute__((section(".pool")))
#endif
#ifndef AION_FRAME_MS
#define AION_FRAME_MS 66u                  /* the scene's frame (15 a second); a button or the knob: at once */
#endif
#define POOL_BYTES (212u * 1024u)
static uint8_t pool[POOL_BYTES] APP_POOL __attribute__((aligned(8)));

#define HOLD_MS 450u
#define HOME_HOLD_MS 1500u
#define SHOW_MS 1300u
#define WORLD_SHOW_MS 2400u

/* ------------------------------------------------------------------------------------------------ the queues --- */
enum { OP_WORLD, OP_HOLD, OP_MUTATE, OP_TAPE, OP_PARAM, OP_ON, OP_OFF, OP_SEED };
typedef struct {
    uint8_t op;
    int32_t a, b;
} cmd_t;
#define NCMD 64u
typedef struct {
    cmd_t c[NCMD];
    volatile uint32_t w, r;
} queue_t;
static queue_t q_ui, q_midi;              /* one writer each: the main loop; the USB MIDI handler */

static void push(queue_t *q, uint8_t op, int32_t a, int32_t b)
{
    uint32_t w = q->w;
    if (w - q->r >= NCMD)
        return;                           /* full: dropped (a flood of MIDI) */
    q->c[w % NCMD].op = op;
    q->c[w % NCMD].a = a;
    q->c[w % NCMD].b = b;
    q->w = w + 1u;
}
static void drain(queue_t *q)
{
    while (q->r != q->w) {
        const cmd_t *c = &q->c[q->r % NCMD];
        switch (c->op) {
        case OP_WORLD: ai_world((unsigned)c->a); break;
        case OP_HOLD: ai_hold(c->a); break;
        case OP_MUTATE: ai_mutate(); break;
        case OP_TAPE: ai_tape(c->a); break;
        case OP_PARAM: ai_param((unsigned)c->a, c->b); break;
        case OP_ON: ai_note_on(c->a, c->b); break;
        case OP_OFF: ai_note_off(c->a); break;
        case OP_SEED: ai_seed((uint32_t)c->a); break;
        default: break;
        }
        q->r = q->r + 1u;
    }
}

/* ------------------------------------------------------------------------------------------------- the state --- */
static struct {
    int ok;
    uint8_t down;
    uint32_t t_down[8];
    uint8_t fired[8];
    uint8_t push_turned;
    int32_t params[AI_PARAMS];
    int32_t tape;
    unsigned world;
    uint8_t latch, held_btn, midi_hold;   /* HOLD: VOL+'s latch, LEFT held, the sustain pedal */
    uint32_t last_knob;
    uint32_t seed;
    unsigned seed_n;
    uint32_t last_draw;
    uint8_t dirty;
    aion_view_t v;
    ui_model_t mdl;
} A;

static unsigned bit_index(uint8_t b)
{
    unsigned i = 0;
    while (b && !(b & 1u)) {
        b >>= 1;
        i++;
    }
    return i;
}

static void show(uint8_t what, uint32_t now, uint32_t ms)
{
    A.v.overlay = what;
    A.v.overlay_until = now + ms;
    A.dirty = 1;
}
static void word(const char *w, uint32_t now)
{
    A.v.word = w;
    show(AO_WORD, now, SHOW_MS);
}

static void hold_now(void) { push(&q_ui, OP_HOLD, A.latch || A.held_btn || A.midi_hold, 0); }

static void world_to(unsigned w, uint32_t now)
{
    A.world = w % AI_WORLDS;
    push(&q_ui, OP_WORLD, (int32_t)A.world, 0);
    A.tape = 0;                           /* (the engine keeps the tape: the knob's readout follows it) */
    push(&q_ui, OP_TAPE, 0, 0);
    show(AO_WORLD, now, WORLD_SHOW_MS);
}

void app_init(uint32_t palette)
{
    uint8_t *z = (uint8_t *)&A;
    for (unsigned i = 0; i < sizeof A; i++)
        z[i] = 0;
    A.ok = ai_init(pool, sizeof pool, 0xA1017u) == 0;
    ui_init(palette);
    for (unsigned i = 0; i < AI_PARAMS; i++)
        A.params[i] = i == AI_P_EVOLVE ? 13107 : 16384;   /* EVOLVE: 15 s */
    A.v.sel = AI_P_DENSITY;
    A.v.page = AV_SCENE;
    A.v.batt = 0xFF;
    A.v.st = ai_state();
    A.dirty = 1;
    show(AO_WORLD, 0, WORLD_SHOW_MS + 800u);
}

void app_audio(const int16_t *in, int16_t *out, unsigned frames)
{
    if (!A.ok) {
        for (unsigned i = 0; i < 2u * frames; i++)
            out[i] = 0;
        return;
    }
    if (A.seed_n < 4096u && in) {         /* the input's noise at power-on: each boot its own dice */
        for (unsigned i = 0; i < frames; i++)
            A.seed = A.seed * 31u + (uint32_t)(uint16_t)in[i];
        A.seed_n += frames;
        if (A.seed_n >= 4096u)
            ai_seed(A.seed);
    }
    drain(&q_ui);
    drain(&q_midi);
    ai_process(in, out, frames);
}

/* ---------------------------------------------------------------------------------------------- the controls --- */
void app_keys(uint8_t down, uint32_t now)
{
    uint8_t press = (uint8_t)(down & ~A.down), rel = (uint8_t)(A.down & ~down);
    for (uint8_t b = press; b; b &= (uint8_t)(b - 1u)) {
        unsigned i = bit_index(b);
        A.t_down[i] = now;
        A.fired[i] = 0;
    }
    if (press & APP_K_SEL)
        A.push_turned = 0;
    if (press & APP_K_LOOP) {             /* VOL+: HOLD on / off */
        A.latch ^= 1u;
        hold_now();
        word(A.latch ? "HOLD" : "RELEASE", now);
    }
    if (press & APP_K_STOP) {             /* VOL-: MUTATE */
        push(&q_ui, OP_MUTATE, 0, 0);
        word("MUTATE", now);
    }
    /* holds */
    unsigned il = bit_index(APP_K_UP), ir = bit_index(APP_K_DN), ih = bit_index(APP_K_HOME);
    if ((down & APP_K_UP) && !A.fired[il] && now - A.t_down[il] >= HOLD_MS) {
        A.fired[il] = 1;
        A.held_btn = 1;
        hold_now();
        word("HOLD", now);
    }
    if ((down & APP_K_DN) && !A.fired[ir] && now - A.t_down[ir] >= HOLD_MS) {
        A.fired[ir] = 1;
        push(&q_ui, OP_MUTATE, 0, 0);
        word("MUTATE", now);
    }
    if ((down & APP_K_HOME) && !A.fired[ih] && now - A.t_down[ih] >= HOME_HOLD_MS) {
        A.fired[ih] = 1;
        for (unsigned i = 0; i < AI_PARAMS; i++) {
            A.params[i] = i == AI_P_EVOLVE ? 13107 : 16384;   /* EVOLVE: 15 s */
            push(&q_ui, OP_PARAM, (int32_t)i, A.params[i]);
        }
        A.tape = 0;
        push(&q_ui, OP_TAPE, 0, 0);
        word("RESET", now);
    }
    /* releases */
    if (rel & APP_K_UP) {
        if (A.fired[il]) {
            A.held_btn = 0;
            hold_now();
            A.dirty = 1;
        } else
            world_to(A.world + AI_WORLDS - 1u, now);
    }
    if ((rel & APP_K_DN) && !A.fired[ir])
        world_to(A.world + 1u, now);
    if ((rel & APP_K_SEL) && !A.push_turned) {
        A.v.sel = (uint8_t)((A.v.sel + 1u) % AI_PARAMS);
        show(AO_PARAM, now, SHOW_MS);
    }
    if ((rel & APP_K_HOME) && !A.fired[ih]) {
        A.v.page = A.v.page == AV_SCENE ? AV_VALUES : AV_SCENE;
        A.v.overlay = AO_NONE;
        A.dirty = 1;
    }
    if ((press | rel) & APP_K_SEL)
        A.dirty = 1;
    A.down = down;
    A.v.push_held = (uint8_t)((down & APP_K_SEL) != 0);
}

void app_knob(int32_t detents, uint32_t now)
{
    if (!detents)
        return;
    int fast = now - A.last_knob < 45u || detents > 1 || detents < -1;
    A.last_knob = now;
    if (A.down & APP_K_SEL) {             /* PUSH + turn: the value in the footer */
        unsigned i = A.v.sel;
        int32_t v = A.params[i] + detents * (fast ? 1536 : 512);
        v = v < 0 ? 0 : v > 32767 ? 32767 : v;
        if (i != AI_P_EVOLVE && v > 16100 && v < 16700 && (A.params[i] < 16100 || A.params[i] > 16700))
            v = 16384;                    /* the middle (each world as designed) catches the knob */
        A.params[i] = v;
        A.push_turned = 1;
        push(&q_ui, OP_PARAM, (int32_t)i, v);
        show(A.v.page == AV_VALUES ? AO_NONE : AO_PARAM, now, SHOW_MS);
    } else {                              /* the knob alone: TAPE */
        int32_t t = A.tape + detents;
        A.tape = t < AI_TAPE_MIN ? AI_TAPE_MIN : t > AI_TAPE_MAX ? AI_TAPE_MAX : t;
        push(&q_ui, OP_TAPE, A.tape, 0);
        show(AO_TAPE, now, SHOW_MS);
    }
}

void app_master_step(int dir) { (void)dir; }        /* (the volume is the unit's knob) */
void app_power(int32_t level, int usb) { A.v.batt = (uint8_t)(usb ? 4 : level < 0 ? 0xFF : level > 3 ? 3 : level); }

void app_midi(uint8_t st, uint8_t d1, uint8_t d2)
{
    uint8_t t = st & 0xF0u;
    if (t == 0x90u && d2)
        push(&q_midi, OP_ON, d1, d2);
    else if (t == 0x80u || t == 0x90u)
        push(&q_midi, OP_OFF, d1, 0);
    else if (t == 0xB0u) {
        int p = d1 == 1 ? AI_P_MOTION : d1 >= 70 && d1 <= 76 ? d1 - 70 : d1 >= 20 && d1 <= 26 ? d1 - 20 : -1;
        if (p >= 0) {
            A.params[p] = d2 * 258 > 32767 ? 32767 : d2 * 258;
            push(&q_midi, OP_PARAM, p, A.params[p]);
            A.dirty = 1;
        } else if (d1 == 64) {
            A.midi_hold = d2 >= 64;
            push(&q_midi, OP_HOLD, A.latch || A.held_btn || A.midi_hold, 0);
        } else if (d1 == 123)
            for (int n = 0; n < 128; n++)
                push(&q_midi, OP_OFF, n, 0);
    } else if (t == 0xC0u) {
        A.world = d1 % AI_WORLDS;
        push(&q_midi, OP_WORLD, (int32_t)A.world, 0);
        A.v.overlay = AO_WORLD;
        A.v.overlay_until = 0;            /* (shown by the frame: the time is not known here) */
        A.dirty = 2;
    }
}

int app_led_next(uint8_t *cc, uint8_t *val)
{
    (void)cc;
    (void)val;
    return 0;
}
void app_led_refresh(void) {}

/* ------------------------------------------------------------------------------------------------ the frame --- */
void app_frame(uint32_t now)
{
    if (A.dirty == 2)                     /* a program change: its world's name, for as long as a button's */
        show(AO_WORLD, now, WORLD_SHOW_MS);
    app_keys(A.down, now);                /* (the holds: their time passes between key changes) */
    if (!A.dirty && now - A.last_draw < AION_FRAME_MS)
        return;
    if (A.v.overlay && now >= A.v.overlay_until)
        A.v.overlay = AO_NONE;
    A.last_draw = now;
    A.dirty = 0;
    A.v.st = ai_state();
    aion_ui_draw(&A.v, now);
    /* the console's status line (firmware/pa/main.c 'p') */
    A.mdl.page = A.v.page;
    A.mdl.focus = A.v.sel;
    A.mdl.in_level = A.v.st->guitar;
    A.mdl.out_level = A.v.st->peak_l > A.v.st->peak_r ? A.v.st->peak_l : A.v.st->peak_r;
    A.mdl.title = ai_world_name(A.v.st->target);
}

const ui_model_t *app_model(void) { return &A.mdl; }
