/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* The sequencer: the clock and the steps' notes (audio ISR, counted in samples) and step entry (main loop). A note
 * step plays its chord for GATE of its length; when the next step is a TIE the chord goes on through it, so a chain
 * of ties holds a drone. The sequencer's notes never latch with HOLD and never end a latched one. */
enum { SRC_KEY, SRC_MIDI, SRC_SEQ };             /* who plays a voice (sound.c) */
#define KEY_VEL 100u
static void note_on(uint32_t note, uint32_t vel, uint32_t src);
static void release_all(uint32_t srcs);
static void tur_load(void);                      /* turing.c */
static void tur_tick(uint32_t n);
static void tur_start(void);

static struct {
    volatile uint8_t run;                        /* main loop -> ISR */
    volatile uint8_t step;                       /* ISR -> screen: the step being played */
    uint8_t was, off, late;                      /* ISR: what runs (1: the pattern, 2: TURING); this step's gate is over; the pair's second step */
    uint32_t acc;                                /* ISR: samples * BPM since the step began */
} seq;
static struct { uint8_t on, cursor, n, note[CHORD]; } rec;   /* step entry: the chord being played in */

static int seq_on(uint32_t i) { return seq.run && !cur.x[X_TON] && seq.step == i; }   /* the pattern plays step i */
static uint32_t seq_next(void) { return seq.step + 1u >= (uint32_t)cur.v[V_LENGTH] ? 0u : seq.step + 1u; }

static __attribute__((noinline)) void seq_step(void)     /* a step begins */
{
    const step_t *s = &cur.step[seq.step];
    uint32_t i, type = s->type;
    seq.off = type == ST_REST;
    if (type != ST_TIE)
        release_all(1u << SRC_SEQ);
    if (type == ST_NOTE)
        for (i = 0; i < s->n && i < CHORD; i++)
            note_on(s->note[i] & 127u, KEY_VEL, SRC_SEQ);
}

static void seq_tick(uint32_t n)                 /* audio ISR, once a block */
{
    uint32_t run = seq.run ? 1u + (uint32_t)cur.x[X_TON] : 0u, len;
    if (phrase_new)
        tur_load();
    if (run != seq.was) {
        seq.was = (uint8_t)run;
        release_all(1u << SRC_SEQ);
        if (run == 2u)
            tur_start();
        else if (run) {
            seq.acc = 0;
            seq.step = seq.late = 0;
            seq_step();
        }
    }
    if (run == 2u)
        tur_tick(n);
    if (run != 1u)
        return;
    /* a sixteenth is FS * 60 / 4 / BPM samples: compared times BPM, exact. SWING is the first one's share of a pair
     * (counted from PLAY, not by the step's number: a pattern of odd length keeps the tempo) */
    len = FS * 15u / 50u * (uint32_t)(seq.late ? 100 - cur.v[V_SWING] : cur.v[V_SWING]);
    seq.acc += n * (uint32_t)cur.v[V_TEMPO];
    if (seq.acc >= len) {
        seq.acc -= len;
        if (seq.acc >= len)                      /* (SWING turned at the step's end: no two steps in a block) */
            seq.acc = 0;
        seq.late ^= 1u;
        seq.step = (uint8_t)seq_next();
        seq_step();
    } else if (!seq.off && seq.acc >= len / 100u * (uint32_t)cur.v[V_GATE] && cur.step[seq_next()].type != ST_TIE) {
        seq.off = 1;
        release_all(1u << SRC_SEQ);
    }
}

static void step_type(uint32_t i, uint32_t type)
{
    step_t *s = &cur.step[i];
    cur.x[X_TON] = 0;                            /* who writes a step wants to hear the steps */
    if (type == ST_NOTE && !s->n) {              /* a note step has a note: middle C until one is played in */
        s->n = 1;
        s->note[0] = 60;
    }
    s->type = (uint8_t)type;
    dirty = 1;
}

static void rec_reset(void) { rec.n = 0; }

static void rec_keys(uint32_t pressed, uint32_t held, int32_t base)   /* main loop: the chord ends when all are up */
{
    uint32_t k, j;
    for (k = 0; k < 27u; k++) {
        int32_t note = scale_note(base + (int32_t)k);
        if (!((pressed >> k) & 1u) || rec.n >= CHORD || note < 0 || note > 127)
            continue;
        for (j = 0; j < rec.n && rec.note[j] != note; j++)
            ;
        if (j == rec.n)
            rec.note[rec.n++] = (uint8_t)note;
    }
    if (rec.n && !held) {
        step_t *s = &cur.step[rec.cursor];
        memcpy(s->note, rec.note, CHORD);
        s->n = rec.n;
        s->type = ST_NOTE;
        cur.x[X_TON] = 0;
        rec.n = 0;
        rec.cursor = (uint8_t)(rec.cursor + 1u >= (uint32_t)cur.v[V_LENGTH] ? 0u : rec.cursor + 1u);
        dirty = 1;
    }
}
