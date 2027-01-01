/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* TURING (audio ISR): PLAY without a pattern. A phrase of LENGTH places goes round; at each one, CHANGE is the chance
 * that the place gets another note, and keeps it: 0 repeats the phrase, a little lets it wander, 100 never repeats.
 * (The idea of Tom Whitwell's Turing Machine; a place holds a whole note here, not a bit.) A step lasts as long as the
 * preset's envelope, times STEP: every note swells and fades in its own time, below 100 % over the one before.
 * STEP TEMPO: the sequence's sixteenths, GATE and SWING instead. CHANCE: how likely a step sounds at all.
 * A place is a byte, its height within SPAN octaves of the scale, so a phrase survives another scale or span. */
#define TUR_MIN 60u                              /* ms, the shortest step */

static struct {
    volatile uint8_t cell[PHRASE], pos;          /* ISR -> screen: the phrase as it is now, the place that plays */
    volatile uint8_t alt[PHRASE];                /* SOURCE: what a changed step became; which are, which of them sound */
    volatile uint16_t changed, hit;
    uint8_t go;                                  /* ISR: start over, at once */
    uint32_t left[NVOICE], age[NVOICE];          /* ISR: frames until the voice lets go of the note, and which note */
    uint32_t acc, rnd;                           /* ISR: frames since the step began; the random generator */
} tur;

static uint32_t tur_scale(void) { return cur.v[V_SCALE] ? (uint32_t)cur.v[V_SCALE] : 3u; }     /* CHROM: pentatonic */

static uint32_t tur_ms(uint32_t *gate)           /* a step; *gate: how long its note is held, attack and decay */
{
    uint32_t rel = exp8(5, (uint32_t)cur.v[V_REL]), t;
    *gate = exp8(2, (uint32_t)cur.v[V_ATT]) + (cur.v[V_SUS] < 100 ? exp8(2, (uint32_t)cur.v[V_DEC]) : 0u);
    if (cur.x[X_TSTEP] >= STEP_TEMPO)            /* (on the sequence's clock: seq.c) */
        return 15000u / (uint32_t)cur.v[V_TEMPO];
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
    tur.changed = 0;
}

static uint32_t tur_rnd(uint32_t n)
{
    tur.rnd = tur.rnd * 1664525u + 1013904223u;
    return (tur.rnd >> 16) * n >> 16;
}

/* SOURCE STEPS: the phrase is the written sequence's first LENGTH steps, chords and ties too, as written at PLAY. CHANGE is
 * then the chance that a step becomes something else: KEEP RHYTHM its notes, PITCH whether it sounds, FREE both; the new
 * notes are others of the written ones, over SPAN octaves. GRAVITY is the chance that it is as written again. (SOURCE,
 * KEEP and GRAVITY: the ideas of Tessera Synth.) */
static uint32_t src_pool(uint8_t *pool)          /* the notes written within LENGTH; 0: SOURCE has nothing to say */
{
    uint32_t i, k, n = 0;
    for (i = 0; cur.x[X_TSRC] && i < (uint32_t)cur.x[X_TLENGTH]; i++)
        for (k = 0; cur.step[i].type == ST_NOTE && k < cur.step[i].n; k++)
            pool[n++] = cur.step[i].note[k];
    return n;
}

static uint8_t src_octave(int32_t note)          /* moved by OCT, on the keyboard */
{
    note += 12 * snd.oct;
    while (note > 127)
        note -= 12;
    while (note < 0)
        note += 12;
    return (uint8_t)note;
}

static __attribute__((noinline)) void tur_get(uint32_t i, step_t *s)     /* place i as it is now, as a step */
{
    uint8_t pool[STEPS * CHORD];
    uint32_t n = src_pool(pool), k, changed = tur.changed >> i & 1u, hit = tur.hit >> i & 1u, len = (uint32_t)cur.x[X_TLENGTH];
    int32_t by = 0;
    *s = cur.step[i];
    if (!n) {
        s->type = ST_NOTE;
        s->n = 1;
        s->note[0] = (uint8_t)tur_note(tur.cell[i]);
        return;
    }
    if (changed && cur.x[X_TKEEP] != KEEP_RHYTHM) {
        for (k = i; hit && cur.step[k].type != ST_NOTE; k = k ? k - 1u : len - 1u)
            ;
        if (hit)                                 /* (a rest that sounds: the notes written before it) */
            *s = cur.step[k];
        else
            s->type = ST_REST;
    }
    if (s->type != ST_NOTE)
        return;
    if (changed && cur.x[X_TKEEP] != KEEP_PITCH) {       /* the whole chord moves */
        k = tur.alt[i] * (n * (uint32_t)cur.x[X_TSPAN]) >> 8;
        by = pool[k % n] + 12 * (int32_t)(k / n) - s->note[0];
    }
    for (k = 0; k < s->n && k < CHORD; k++)
        s->note[k] = src_octave(s->note[k] + by);
}

static int tur_mute(void) { return tur_rnd(100) >= (uint32_t)cur.x[X_TCHANCE]; }

static void tur_start(void)                      /* PLAY: from the first place, SOURCE as written */
{
    tur.go = 1;
    tur.changed = 0;
    tur.rnd ^= fm1_ms * 2654435761u;             /* never the same journey twice */
}

static int tur_go(void) { uint32_t go = tur.go; tur.go = 0; return (int)go; }

static __attribute__((noinline)) void tur_change(uint32_t i)     /* place i is about to play */
{
    uint8_t pool[STEPS * CHORD];
    uint32_t bit = 1u << i, hit;
    tur.pos = (uint8_t)i;
    if (!src_pool(pool)) {
        if (tur_rnd(100) < (uint32_t)cur.x[X_TCHANGE])
            tur.cell[i] = (uint8_t)tur_rnd(256);
        return;
    }
    if (tur_rnd(100) < (uint32_t)cur.x[X_TGRAV])
        tur.changed &= ~bit;
    else if (tur_rnd(100) < (uint32_t)cur.x[X_TCHANGE]) {
        hit = tur.changed & bit ? tur.hit & bit : cur.step[i].type == ST_NOTE;
        hit = cur.x[X_TKEEP] == KEEP_PITCH ? !hit : tur_rnd(4) != 0u;
        tur.hit = hit ? tur.hit | bit : tur.hit & ~bit;
        tur.alt[i] = (uint8_t)tur_rnd(256);
        tur.changed |= bit;
    }
}

static __attribute__((noinline)) void tur_tick(uint32_t n)       /* once a block: STEP by the envelope */
{
    uint32_t gate, len = tur_ms(&gate) * (FS / 100u) / 10u, i, k, last = (uint32_t)cur.x[X_TLENGTH];
    step_t s, t;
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
    i = tur.go || tur.pos + 1u >= last ? 0u : tur.pos + 1u;
    tur.go = 0;
    tur_change(i);
    tur_get(i, &s);
    if (s.type != ST_NOTE || tur_mute())
        return;
    gate = gate * (FS / 100u) / 10u + 1u;
    for (k = 1; k < last; k++) {                 /* ties after it: held that much longer */
        tur_get((i + k) % last, &t);
        if (t.type != ST_TIE)
            break;
        gate += len;
    }
    for (k = 0; k < s.n; k++) {
        note_on(s.note[k], KEY_VEL, SRC_SEQ);
        i = snd.newest;
        tur.left[i] = gate;
        tur.age[i] = snd.v[i].age;
    }
}
