/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* What a preset and the settings are: the parameters (their ranges, defaults, how they read on the screen), the
 * 16-step pattern, and their records in flash. Main loop writes, the audio ISR only reads single values.
 * Stored formats are append-only: new parameters go at the end of the X_ enum (X_MAX leaves room), a sample is stored by
 * its id (tools/gen_samples.py), slots keep their meaning. The sounds: SMP, then the ones resampled into RAM. */
#define PRESETS 32u
#define SLOT_SETTINGS 32u                        /* slots 0..31: the presets; 33..35 free */
#define STEPS 16u
#define CHORD 4u
#define V_MAX 32u
#define X_MAX 32u                                /* the parameters since 0.5, behind the steps in the record */
#define PHRASE 16u                               /* TURING's places (turing.c) */

enum { V_START, V_LOOP, V_CUTOFF, V_CHORUS, V_CRATE, V_CDEPTH, V_WIDTH, V_ATT, V_DEC, V_SUS, V_REL, V_LRATE, V_LDEPTH,
       V_LSHAPE, V_LTARGET, V_TUNE, V_FINE, V_RESO, V_LEVEL, V_SCALE, V_ROOT, V_TEMPO, V_GATE, V_SWING, V_LENGTH,
       V_MODE, V_GSIZE, V_GSPREAD, V_GDENS, V_GSCAN, NV };
enum { X_TON, X_TSTEP, X_TCHANGE, X_TLENGTH, X_TSPAN, X_TSEED, X_DSPEED, X_DFILTER, X_DPLACE, X_DGRAIN,
       X_PON, X_PSTEP, X_PCHANGE, X_PLENGTH, X_PRANGE, X_PSEED,
       X_TSRC, X_TKEEP, X_TGRAV, X_TCHANCE, X_SSPREAD, NX };      /* T: TURING, D: TIDE, P: PLACES, S: STEREO */
enum { G_CHANNEL, G_PALETTE, G_LEDS, NG };
enum { MODE_FORWARD, MODE_PINGPONG, MODE_ONESHOT, MODE_GRAIN, NMODE };
enum { LEDS_OFF, LEDS_ON, LEDS_DIM, LEDS_ACTIVE, NLEDS };      /* the glow under the lit ones: ON, darker, none */
enum { ST_REST, ST_NOTE, ST_TIE, NSTEP };
enum { LT_START, LT_FILTER, LT_PITCH, LT_LEVEL, LT_SIZE, LT_DENS, LT_SPREAD, LT_SCAN, LT_PAN };      /* L_TARGET */
enum { F_INT, F_PCT, F_SIGN, F_CENT, F_ATT, F_REL, F_HZ, F_BPM, F_LIST, F_CHAN, F_DENS, F_SPCT, F_XPCT, F_TURN };
_Static_assert(NV <= V_MAX && NX <= X_MAX, "the parameters fit the stored array");

typedef struct { const char *name; int16_t lo, hi, def; uint8_t fmt; const char *const *list; } param_t;
static const char *const L_SHAPE[] = {"SINE", "TRI", "RANDOM"};
static const char *const L_TARGET[] = {"START", "FILTER", "PITCH", "LEVEL", "SIZE", "DENSITY", "SPREAD", "SCAN", "PAN"};
static const char *const L_SCALE[] = {"CHROM", "MAJOR", "MINOR", "PENTA", "WHOLE"};
static const char *const L_NOTE[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const L_MODE[] = {"FORWARD", "PING-PONG", "ONE SHOT", "GRAIN"};
static const char *const L_LEDS[] = {"OFF", "ON", "DIM", "ACTIVE"};    /* (stored: append only) */
static const char *const L_STEP[] = {"REST", "NOTE", "TIE"};
static const param_t PARAM[NV] = {
    [V_START] = {"START", 0, 99, 0, F_PCT, 0},       [V_LOOP] = {"LOOP", 1, 100, 100, F_PCT, 0},
    [V_CUTOFF] = {"FILTER", 0, 100, 100, F_PCT, 0},  [V_CHORUS] = {"CHORUS", 0, 100, 30, F_PCT, 0},
    [V_CRATE] = {"RATE", 0, 72, 34, F_HZ, 0},        [V_CDEPTH] = {"DEPTH", 0, 100, 50, F_PCT, 0},
    [V_WIDTH] = {"WIDTH", 0, 100, 100, F_PCT, 0},    [V_ATT] = {"ATTACK", 0, 98, 40, F_ATT, 0},
    [V_DEC] = {"DECAY", 0, 98, 64, F_ATT, 0},        [V_SUS] = {"SUSTAIN", 0, 100, 100, F_PCT, 0},
    [V_REL] = {"RELEASE", 0, 96, 56, F_REL, 0},      [V_LRATE] = {"RATE", 0, 72, 24, F_HZ, 0},
    [V_LDEPTH] = {"DEPTH", 0, 100, 0, F_PCT, 0},     [V_LSHAPE] = {"SHAPE", 0, 2, 0, F_LIST, L_SHAPE},
    [V_LTARGET] = {"TARGET", 0, LT_PAN, 1, F_LIST, L_TARGET}, [V_TUNE] = {"TUNE", -24, 24, 0, F_SIGN, 0},
    [V_FINE] = {"FINE", -50, 50, 0, F_CENT, 0},      [V_RESO] = {"RESO", 0, 100, 0, F_PCT, 0},
    [V_LEVEL] = {"LEVEL", 0, 100, 80, F_PCT, 0},     [V_SCALE] = {"SCALE", 0, 4, 0, F_LIST, L_SCALE},
    [V_ROOT] = {"ROOT", 0, 11, 0, F_LIST, L_NOTE},   [V_TEMPO] = {"TEMPO", 30, 240, 90, F_BPM, 0},
    [V_GATE] = {"GATE", 5, 100, 80, F_PCT, 0},       [V_SWING] = {"SWING", 50, 75, 50, F_PCT, 0},
    [V_LENGTH] = {"LENGTH", 1, 16, 16, F_INT, 0},    [V_MODE] = {"MODE", 0, 3, 0, F_LIST, L_MODE},
    [V_GSIZE] = {"SIZE", 0, 52, 36, F_REL, 0},       [V_GSPREAD] = {"SPREAD", 0, 100, 15, F_PCT, 0},
    [V_GDENS] = {"DENSITY", 0, 32, 28, F_DENS, 0},   [V_GSCAN] = {"SCAN", -100, 100, 10, F_SPCT, 0},
};
static const char *const L_BEAT[] = {"1/16", "1/8", "1/8.", "1/4", "1/4.", "1/2", "1/2.", "1 BAR", "2 BARS", "4 BARS"};
static const char *const L_SOURCE[] = {"OFF", "STEPS"};
static const char *const L_KEEP[] = {"FREE", "RHYTHM", "PITCH"};
enum { KEEP_FREE, KEEP_RHYTHM, KEEP_PITCH };
#define STEP_TEMPO 33                            /* X_TSTEP past 400 %: the sequence's clock */
static const uint8_t PL_STEP[] = {1, 2, 3, 4, 6, 8, 12, 16, 32, 64};       /* ... in sixteenths */
static const param_t XPARAM[NX] = {
    [X_TON] = {"TURING", 0, 1, 0, F_INT, 0},         [X_TSTEP] = {"STEP", 0, STEP_TEMPO, 16, F_XPCT, 0},
    [X_TCHANGE] = {"CHANGE", 0, 100, 10, F_PCT, 0},  [X_TLENGTH] = {"LENGTH", 1, PHRASE, 8, F_INT, 0},
    [X_TSPAN] = {"SPAN", 1, 4, 2, F_INT, 0},         [X_TSEED] = {"PHRASE", 0, 9999, 0, F_INT, 0},
    [X_DSPEED] = {"SPEED", 0, 56, 29, F_TURN, 0},    [X_DFILTER] = {"FILTER", 0, 100, 0, F_PCT, 0},
    [X_DPLACE] = {"PLACE", 0, 100, 0, F_PCT, 0},     [X_DGRAIN] = {"GRAINS", 0, 100, 0, F_PCT, 0},
    [X_PON] = {"PLACES", 0, 1, 0, F_INT, 0},         [X_PSTEP] = {"STEP", 0, 9, 3, F_LIST, L_BEAT},
    [X_PCHANGE] = {"CHANGE", 0, 100, 10, F_PCT, 0},  [X_PLENGTH] = {"LENGTH", 1, PHRASE, 5, F_INT, 0},
    [X_PRANGE] = {"RANGE", 0, 100, 50, F_PCT, 0},    [X_PSEED] = {"PLACES", 0, 9999, 0, F_INT, 0},
    [X_TSRC] = {"SOURCE", 0, 1, 0, F_LIST, L_SOURCE}, [X_TKEEP] = {"KEEP", 0, 2, 0, F_LIST, L_KEEP},
    [X_TGRAV] = {"GRAVITY", 0, 100, 0, F_PCT, 0},    [X_TCHANCE] = {"CHANCE", 0, 100, 100, F_PCT, 0},
    [X_SSPREAD] = {"SPREAD", 0, 100, 0, F_PCT, 0},        /* (1.1: 0 as in what older ones stored, no new version) */
};
static const param_t GLOBAL[NG] = {
    [G_CHANNEL] = {"MIDI CH", 0, 16, 0, F_CHAN, 0},
    [G_PALETTE] = {"COLOUR", 0, NPALETTES - 1, 2, F_INT, 0},
    [G_LEDS] = {"LEDS", 0, NLEDS - 1, LEDS_ON, F_LIST, L_LEDS},
};

typedef struct { uint8_t type, n, note[CHORD], spare[2]; } step_t;
typedef struct {
    uint16_t version;
    uint8_t smp_id, spare;
    int16_t v[V_MAX];
    step_t step[STEPS];
    int16_t x[X_MAX];                            /* version 3 */
    uint8_t phrase[PHRASE];
    uint8_t place[PHRASE];                       /* version 4 */
} preset_t;
typedef struct { uint16_t version; uint8_t preset, spare; int16_t g[8]; } settings_t;

static preset_t cur;                             /* what plays and what the pages edit */
static settings_t set;
static uint8_t cur_smp;                          /* cur's sound: smp()'s index */
static uint8_t dirty;                            /* edits not saved */
static volatile uint8_t phrase_new;              /* main loop -> ISR: cur.phrase is another one */
static volatile uint8_t place_new;               /* ... and cur.place */
static uint8_t smp_missing;                      /* the preset's sample is not in this build: the first one plays */

#define RAM_N 10u                                /* resampled sounds (resample.c); 1 s each at most */
#define RAM_MAX 22050u
#define RAM_ID 128u                              /* their ids: 128 .. 255, never a built-in sound's */
typedef struct { smp_t s; uint32_t num; char name[16]; uint8_t ov[SMP_OV_N]; } ram_t;    /* num 0: empty */
static ram_t ram[RAM_N];
static int8_t ram_d[RAM_N][RAM_MAX] __attribute__((section(".pool")));

static const smp_t *smp(uint32_t i) { return i < SMP_N ? &SMP[i] : &ram[i - SMP_N].s; }

static void smp_choose(uint32_t i)
{
    cur_smp = (uint8_t)i;
    cur.smp_id = smp(i)->id;
    smp_missing = 0;
    dirty = 1;
}

/* the sound after or before i, round and round: the built-in ones, then the resampled ones by their number */
static uint32_t smp_next(uint32_t i, int up)
{
    uint32_t at = i < SMP_N ? 0u : ram[i - SMP_N].num, k, best = RAM_N;
    if (i < SMP_N && (up ? i + 1u < SMP_N : i > 0u))
        return up ? i + 1u : i - 1u;
    for (k = 0; k < RAM_N; k++) {
        uint32_t n = ram[k].num;
        if (n && (up ? n > at : !at || n < at) && (best == RAM_N || (up ? n < ram[best].num : n > ram[best].num)))
            best = k;
    }
    return best < RAM_N ? SMP_N + best : up ? 0u : SMP_N - 1u;
}

static const uint16_t SCALE[5] = {0xFFF, 0xAB5, 0x5AD, 0x295, 0x555};   /* bit n = n semitones above the root */

static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* a key's note in the preset's scale: itself, or the next scale note below (none below 0: above) */
static int32_t scale_note(int32_t note)
{
    uint32_t m = SCALE[cur.v[V_SCALE]];
    int32_t up = 12 - cur.v[V_ROOT], n = note;
    if (note < 0 || note > 127)
        return note;                             /* (off the keyboard: the caller drops it) */
    while (n >= 0 && !((m >> ((uint32_t)(n + up) % 12u)) & 1u))
        n--;
    if (n < 0)
        for (n = note; !((m >> ((uint32_t)(n + up) % 12u)) & 1u); n++)
            ;
    return n;
}

#define PRESET_VERSION 5u                        /* 2: the GRAIN parameters; 3: x and the phrase; 4: PLACES; 5: SOURCE */
#include "factory.c"

static int pattern_empty(const preset_t *p)
{
    uint32_t i;
    for (i = 0; i < STEPS && p->step[i].type == ST_REST; i++)
        ;
    return i == STEPS;
}

static void row_make(uint8_t row[PHRASE], uint32_t seed)         /* the same one from the same number */
{
    uint32_t i, s;
    for (i = 0; i < PHRASE; i++) {
        s = (seed * PHRASE + i + 1u) * 2654435761u;
        s = (s ^ s >> 15) * 2246822519u;
        row[i] = (uint8_t)(s >> 24);
    }
}
static void phrase_make(preset_t *p, uint32_t seed)
{
    p->x[X_TSEED] = (int16_t)seed;
    row_make(p->phrase, seed);
}
static void place_make(preset_t *p, uint32_t seed)
{
    p->x[X_PSEED] = (int16_t)seed;
    row_make(p->place, seed + 20000u);           /* (never a phrase's) */
}

static void preset_places(preset_t *p, uint32_t slot)    /* what version 4 added: off */
{
    uint32_t i;
    for (i = X_PON; i <= X_PSEED; i++)
        p->x[i] = XPARAM[i].def;
    place_make(p, slot + 1u);
}

static void preset_x(preset_t *p, uint32_t slot)         /* what version 3 added: without a pattern TURING plays */
{
    uint32_t i;
    for (i = 0; i <= X_DGRAIN; i++)
        p->x[i] = XPARAM[i].def;
    p->x[X_TON] = (int16_t)pattern_empty(p);
    phrase_make(p, slot + 1u);
}

static void preset_source(preset_t *p)                   /* what version 5 added: off, every step played */
{
    uint32_t i;
    for (i = X_TSRC; i <= X_TCHANCE; i++)
        p->x[i] = XPARAM[i].def;
}

static void preset_default(preset_t *p, uint32_t slot)
{
    uint32_t i;
    memset(p, 0, sizeof *p);
    p->version = PRESET_VERSION;
    p->smp_id = smp(0)->id;
    for (i = 0; i < NV; i++)
        p->v[i] = PARAM[i].def;
    if (slot < FACTORY_N)
        factory_load(p, slot);
    preset_x(p, slot);
    preset_places(p, slot);
    if (slot < FACTORY_N) {
        factory_turing(p, slot);
        factory_places(p, slot);
        p->x[X_SSPREAD] = FACTORY[slot].spread;
    }
    preset_source(p);
}

static void preset_check(preset_t *p, uint32_t slot)     /* never trust what was stored */
{
    uint32_t i, k, was = p->version;
    if (p->version < 2u) {
        for (i = V_GSIZE; i <= V_GSCAN; i++)
            p->v[i] = PARAM[i].def;
    }
    for (i = 0; i < NV; i++)
        p->v[i] = (int16_t)clampi(p->v[i], PARAM[i].lo, PARAM[i].hi);
    for (i = 0; i < STEPS; i++) {
        step_t *s = &p->step[i];
        if (s->type >= NSTEP || s->n > CHORD || (s->type == ST_NOTE && !s->n))
            memset(s, 0, sizeof *s);
        for (k = 0; k < CHORD; k++)
            s->note[k] &= 127u;
    }
    if (was < 3u)                                /* (after its steps are sound) */
        preset_x(p, slot);
    if (was < 4u)
        preset_places(p, slot);
    if (was < 5u)
        preset_source(p);
    for (i = 0; i < NX; i++)
        p->x[i] = (int16_t)clampi(p->x[i], XPARAM[i].lo, XPARAM[i].hi);
    p->version = PRESET_VERSION;
}

static void preset_load(uint32_t i)              /* an empty slot gives its factory preset, or the defaults */
{
    static preset_t p;                           /* (whole before the ISR sees it; off the stack) */
    uint32_t k;
    preset_default(&p, i);
    store_load(i, APP_ID, &p, sizeof p);
    preset_check(&p, i);
    smp_missing = 1;
    for (k = 0; k < SMP_N + RAM_N; k++)
        if (smp(k)->id == p.smp_id && smp(k)->len) {
            cur_smp = (uint8_t)k;
            smp_missing = 0;
        }
    if (smp_missing)
        cur_smp = 0;
    cur = p;
    phrase_new = place_new = 1;
    set.preset = (uint8_t)i;
    dirty = 0;
}

static int preset_used(uint32_t i)
{
    preset_t p;
    return store_load(i, APP_ID, &p, sizeof p) >= 0;
}

static int preset_save(uint32_t i)               /* the preset and the settings; 0 = both stored */
{
    int r = store_save(i, APP_ID, &cur, sizeof cur);
    if (r)
        return r;
    set.preset = (uint8_t)i;
    dirty = 0;
    return store_save(SLOT_SETTINGS, APP_ID, &set, sizeof set);
}

static void data_init(void)
{
    uint32_t i;
    memset(&set, 0, sizeof set);
    set.version = 1;
    for (i = 0; i < NG; i++)
        set.g[i] = GLOBAL[i].def;
    store_load(SLOT_SETTINGS, APP_ID, &set, sizeof set);
    for (i = 0; i < NG; i++)
        set.g[i] = (int16_t)clampi(set.g[i], GLOBAL[i].lo, GLOBAL[i].hi);
    preset_load(set.preset < PRESETS ? set.preset : 0u);
}

/* ---------------------------------------------------------- values as text --- */
static const uint16_t EXP8[8] = {1024, 1117, 1218, 1328, 1448, 1579, 1722, 1878};   /* 1024 * 2^(i/8) */
static uint32_t exp8(uint32_t base, uint32_t x) { return (base << (x >> 3)) * EXP8[x & 7u] >> 10; }   /* base * 2^(x/8) */

static void add(char *b, const char *s, uint32_t n)
{
    uint32_t l = str_len(b);
    str_cpy(b + l, s, n - l);
}

static void fmt_time(char *b, uint32_t ms)
{
    if (ms < 1000u) {
        fmt_int(b, (int32_t)ms);
        add(b, "ms", 12);
    } else {
        fmt_fix(b, (int32_t)(ms / 100u), 1);
        add(b, "s", 12);
    }
}

static void param_text(char *b, const param_t *p, int32_t v)     /* b: 12 bytes */
{
    switch (p->fmt) {
    case F_LIST: str_cpy(b, p->list[v], 12); return;
    case F_ATT: fmt_time(b, exp8(2, (uint32_t)v)); return;       /* 2 ms .. 9.7 s */
    case F_REL: fmt_time(b, exp8(5, (uint32_t)v)); return;       /* 5 ms .. 20 s */
    case F_HZ:                                   /* 0.02 .. 10.24 Hz (fmt_fix leaves the 0 before the point out) */
        b[0] = '0';
        fmt_fix(exp8(2, (uint32_t)v) < 100u ? b + 1 : b, (int32_t)exp8(2, (uint32_t)v), 2);
        return;
    case F_DENS:                                 /* 0.25 .. 4 grains at a time */
        b[0] = '0';
        fmt_fix(exp8(25, (uint32_t)v) < 100u ? b + 1 : b, (int32_t)exp8(25, (uint32_t)v), 2);
        return;
    case F_XPCT:                                 /* 25 .. 400 %, TEMPO */
        if (v >= STEP_TEMPO) {
            str_cpy(b, "TEMPO", 12);
            return;
        }
        fmt_int(b, (int32_t)exp8(25, (uint32_t)v));
        add(b, "%", 12);
        return;
    case F_TURN:                                 /* 15 s .. 32 min */
        v = (int32_t)exp8(15, (uint32_t)v);
        if (v < 100)
            fmt_int(b, v);
        else
            fmt_fix(b, v / 6, 1);
        add(b, v < 100 ? "s" : "min", 12);
        return;
    case F_CHAN:
        if (!v) {
            str_cpy(b, "ALL", 12);
            return;
        }
        break;
    case F_SIGN: case F_CENT: case F_SPCT:
        b[0] = '+';
        fmt_int(v > 0 ? b + 1 : b, v);
        if (p->fmt == F_SPCT)
            add(b, "%", 12);
        return;
    }
    fmt_int(b, v);
    if (p->fmt == F_PCT)
        add(b, "%", 12);
}

static void note_text(char *b, uint32_t n)       /* 60 = C4; b: 12 bytes */
{
    str_cpy(b, L_NOTE[n % 12u], 12);
    fmt_int(b + str_len(b), (int32_t)(n / 12u) - 1);
}
