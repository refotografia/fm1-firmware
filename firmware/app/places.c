/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* PLACES (audio ISR): TURING's twin for the recording. While PLAY runs a row of LENGTH places goes round, a step each
 * STEP of the tempo; CHANGE is the chance that one becomes another place, and stays it. A place lies between START and
 * the recording's end, RANGE how much of that they reach. Every sounding voice goes there: in GRAIN mode with its next
 * grains, in the others at once (declicked). It goes its own way under TURING, the pattern or held notes. After stop
 * the place stays while anything sounds. */
static struct {
    volatile uint8_t cell[PHRASE], pos;          /* ISR -> screen: the row as it is now, the place being read */
    uint8_t was, on, jump;                       /* ISR: running; a place is in force; a step began in this block */
    uint32_t acc, rnd;                           /* ISR: samples * BPM since the step began; the random generator */
} pl;

static int32_t pl_at(int32_t at)                 /* START (Q15 of the recording) moved to the place */
{
    return pl.on ? at + (32768 - at) / 256 * pl.cell[pl.pos] / 100 * cur.x[X_PRANGE] : at;
}

static uint32_t pl_rnd(uint32_t n)
{
    pl.rnd = pl.rnd * 1664525u + 1013904223u;
    return (pl.rnd >> 16) * n >> 16;
}

static __attribute__((noinline)) void pl_tick(uint32_t n)        /* once a block */
{
    uint32_t run = seq.run && cur.x[X_PON], i, len;
    if (place_new) {
        for (i = 0; i < PHRASE; i++)
            pl.cell[i] = cur.place[i];
        place_new = 0;
        pl.was = 0;                              /* from the first one */
    }
    pl.jump = 0;
    if (!run) {
        pl.was = 0;
        for (i = 0; i < NVOICE && !snd.v[i].on; i++)
            ;
        if (i == NVOICE)
            pl.on = 0;
        return;
    }
    len = FS * 15u * PL_STEP[cur.x[X_PSTEP]];    /* a sixteenth is FS * 15 / BPM samples (seq.c) */
    pl.acc += n * (uint32_t)cur.v[V_TEMPO];
    if (pl.was && pl.acc < len)
        return;
    if (pl.was) {
        pl.acc = pl.acc - len < len ? pl.acc - len : 0u;
        pl.pos = pl.pos + 1u >= (uint32_t)cur.x[X_PLENGTH] ? 0u : (uint8_t)(pl.pos + 1u);
    } else {
        pl.acc = 0;
        pl.rnd ^= fm1_ms * 2654435761u;
        pl.pos = 0;
    }
    pl.was = pl.on = pl.jump = 1;
    if (pl_rnd(100) < (uint32_t)cur.x[X_PCHANGE])
        pl.cell[pl.pos] = (uint8_t)pl_rnd(256);
}
