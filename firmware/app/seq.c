/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* The sequencer: the clock (audio ISR, counted in samples) and step entry (main loop). In this skeleton the clock
 * moves the playhead; the steps sound from milestone 5 on (docs/SPEC.md). */
static struct {
    volatile uint8_t run;                        /* main loop -> ISR */
    volatile uint8_t step;                       /* ISR -> screen: the step being played */
    uint8_t was;                                 /* ISR */
    uint32_t acc;                                /* ISR: samples * BPM since the step began */
} seq;
static struct { uint8_t on, cursor, n, note[CHORD]; } rec;   /* step entry: the chord being played in */

static void seq_tick(uint32_t n)                 /* audio ISR, once a block */
{
    uint32_t run = seq.run;
    if (run && !seq.was) {
        seq.acc = 0;
        seq.step = 0;
    }
    seq.was = (uint8_t)run;
    if (!run)
        return;
    seq.acc += n * (uint32_t)cur.v[V_TEMPO];     /* a sixteenth is FS * 60 / 4 / BPM samples: compared times BPM, exact */
    if (seq.acc >= FS * 15u) {
        seq.acc -= FS * 15u;
        seq.step = (uint8_t)(seq.step + 1u >= (uint32_t)cur.v[V_LENGTH] ? 0u : seq.step + 1u);
    }
}

static void step_type(uint32_t i, uint32_t type)
{
    step_t *s = &cur.step[i];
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
        rec.n = 0;
        rec.cursor = (uint8_t)(rec.cursor + 1u >= (uint32_t)cur.v[V_LENGTH] ? 0u : rec.cursor + 1u);
        dirty = 1;
    }
}
