/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* TURING (audio ISR): PLAY without a pattern. A phrase of LENGTH places goes round; at each one, CHANGE is the chance
 * that the place gets another note, and keeps it: 0 repeats the phrase, a little lets it wander, 100 never repeats.
 * (The idea of Tom Whitwell's Turing Machine; a place holds a whole note here, not a bit.) A step lasts as long as the
 * preset's envelope, times STEP: every note swells and fades in its own time, below 100 % over the one before.
 * A place is a byte, its height within SPAN octaves of the scale, so a phrase survives another scale or span. */
#define TUR_MIN 60u                              /* ms, the shortest step */

static struct {
    volatile uint8_t cell[PHRASE], pos;          /* ISR -> screen: the phrase as it is now, the place that plays */
    uint8_t go;                                  /* ISR: start over, at once */
    uint32_t left[NVOICE], age[NVOICE];          /* ISR: frames until the voice lets go of the note, and which note */
    uint32_t acc, rnd;                           /* ISR: frames since the step began; the random generator */
} tur;

static uint32_t tur_scale(void) { return cur.v[V_SCALE] ? (uint32_t)cur.v[V_SCALE] : 3u; }     /* CHROM: pentatonic */

static uint32_t tur_ms(uint32_t *gate)           /* a step; *gate: how long its note is held, attack and decay */
{
    uint32_t rel = exp8(5, (uint32_t)cur.v[V_REL]), t;
    *gate = exp8(2, (uint32_t)cur.v[V_ATT]) + (cur.v[V_SUS] < 100 ? exp8(2, (uint32_t)cur.v[V_DEC]) : 0u);
    t = *gate + rel;
    if (cur.v[V_MODE] == MODE_ONESHOT) {         /* at least the recording's own length */
        uint32_t l = smp(cur_smp)->len;
        l = (l - l / 100u * (uint32_t)cur.v[V_START]) / 100u * (uint32_t)cur.v[V_LOOP] * 20u / 441u;
        if (l > t) {
            *gate = l > rel && l - rel > *gate ? l - rel : *gate;
            t = l;
        }
    }
    t = t * exp8(25, (uint32_t)cur.x[X_TSTEP]) / 100u;
    return t < TUR_MIN ? TUR_MIN : t;
}

static uint32_t tur_note(uint32_t cell)          /* SPAN octaves around C4's root, moved by OCT */
{
    uint32_t m = SCALE[tur_scale()], n = 0, i, span = (uint32_t)cur.x[X_TSPAN], deg;
    int32_t root = cur.v[V_ROOT], note;
    for (i = 0; i < 12u; i++)
        n += (m >> i) & 1u;
    i = cell * (n * span + 1u) >> 8;
    note = 60 + (root > 6 ? root - 12 : root) + 12 * (snd.oct - (int32_t)(span / 2u) + (int32_t)(i / n));
    for (deg = i % n, i = 0; deg || !((m >> i) & 1u); i++)
        deg -= (m >> i) & 1u;
    note += (int32_t)i;
    while (note < 0)
        note += 12;
    while (note > 127)
        note -= 12;
    return (uint32_t)note;
}

static __attribute__((noinline)) void tur_load(void)     /* another phrase (data.c): it begins at once */
{
    uint32_t i;
    for (i = 0; i < PHRASE; i++)
        tur.cell[i] = cur.phrase[i];
    phrase_new = 0;
    tur.go = 1;
}

static void tur_start(void) { tur.go = 1; }      /* PLAY: from the phrase's first place */

static uint32_t tur_rnd(uint32_t n)
{
    tur.rnd = tur.rnd * 1664525u + 1013904223u;
    return (tur.rnd >> 16) * n >> 16;
}

static __attribute__((noinline)) void tur_tick(uint32_t n)       /* once a block */
{
    uint32_t gate, len = tur_ms(&gate) * (FS / 100u) / 10u, i;
    for (i = 0; i < NVOICE; i++) {               /* each note ends by its own count, whatever the steps do */
        voice_t *v = &snd.v[i];
        if (tur.left[i] && tur.left[i] <= n && v->age == tur.age[i])     /* (the voice may be another's by now) */
            v->down = v->latched = v->gate = 0;
        tur.left[i] = tur.left[i] > n ? tur.left[i] - n : 0u;
    }
    tur.acc += n;
    if (!tur.go && tur.acc < len)
        return;
    tur.acc = tur.go || tur.acc - len >= len ? 0u : tur.acc - len;
    if (tur.go) {
        tur.rnd ^= fm1_ms * 2654435761u;         /* never the same journey twice */
        tur.pos = 0;
    } else
        tur.pos = tur.pos + 1u >= (uint32_t)cur.x[X_TLENGTH] ? 0u : (uint8_t)(tur.pos + 1u);
    tur.go = 0;
    if (tur_rnd(100) < (uint32_t)cur.x[X_TCHANGE])
        tur.cell[tur.pos] = (uint8_t)tur_rnd(256);
    note_on(tur_note(tur.cell[tur.pos]), KEY_VEL, SRC_SEQ);
    i = snd.newest;
    tur.left[i] = gate * (FS / 100u) / 10u + 1u;
    tur.age[i] = snd.v[i].age;
}
