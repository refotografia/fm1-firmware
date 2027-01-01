/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* The presets the unit comes with: what an empty slot loads (data.c preset_default). Only what differs from the
 * defaults is listed; a stored preset takes a slot over for good. Notes: 60 = C4, where a recording plays as made. */
#ifdef TEST_BARE                                 /* tests/app_test.c: plain defaults everywhere */
#define FACTORY_N 0u
#endif
#define TIE 255u
typedef struct {
    uint8_t smp_id;
    int16_t v[16][2];                            /* V_*, value; ends at {0, 0} */
    uint8_t step[STEPS][CHORD];                  /* notes, 0: none; {TIE}; {0}: a rest */
    uint8_t turing[4];                           /* STEP (25 % * 2^(n / 8)), CHANGE, LENGTH, SPAN; {0}: the defaults */
    uint8_t places[4];                           /* the same of PLACES, STEP in PL_STEP; with a LENGTH it is on */
    uint8_t spread;                              /* STEREO */
} factory_t;
static const factory_t FACTORY[] = {
    /* 1: HD01 */
    {11, {{V_LEVEL, 100}, {V_CUTOFF, 40}, {V_CHORUS, 55}}, {{0}}, {2, 70, 16, 3}, {0}, 35},
    /* 2: HD03, back and forth */
    {13, {{V_LEVEL, 100}, {V_MODE, MODE_PINGPONG}, {V_CUTOFF, 33}, {V_CHORUS, 25}}, {{0}}, {18, 100, 5, 4}},
    /* 3: HD09 held, the place drifting */
    {19, {{V_LEVEL, 45}, {V_MODE, MODE_GRAIN}, {V_START, 19}, {V_LOOP, 54}, {V_GSIZE, 44}, {V_GSPREAD, 8}, {V_GDENS, 32}, {V_GSCAN, 0},
          {V_CUTOFF, 70}, {V_CHORUS, 40}, {V_ATT, 72}, {V_REL, 80}, {V_LSHAPE, 2}, {V_LRATE, 16}, {V_LDEPTH, 30},
          {V_LTARGET, LT_START}}, {{0}}, {14, 50, 8, 4}},
    /* 4: MG01 two octaves down, the filter breathing */
    {21, {{V_TUNE, -24}, {V_CUTOFF, 20}, {V_CHORUS, 80}, {V_ATT, 76}, {V_REL, 80}, {V_LRATE, 16}, {V_LDEPTH, 25}}, {{0}},
     {16, 73, 8, 3}},
    /* 5: HD08, a cloud walking through it */
    {18, {{V_LEVEL, 55}, {V_MODE, MODE_GRAIN}, {V_GSIZE, 38}, {V_GSPREAD, 20}, {V_GSCAN, 25}, {V_CUTOFF, 65}, {V_CHORUS, 35},
          {V_REL, 72}}, {{0}}, {5, 37, 16, 4}},
    /* 6: HD01 failing: crumbs, now many, now few; with a pattern (TURING waits, off) */
    {11, {{V_LEVEL, 100}, {V_MODE, MODE_GRAIN}, {V_GSIZE, 10}, {V_GSPREAD, 100}, {V_GDENS, 14}, {V_CHORUS, 15}, {V_ATT, 0}, {V_REL, 40},
          {V_LSHAPE, 2}, {V_LRATE, 40}, {V_LDEPTH, 60}, {V_LTARGET, LT_DENS}, {V_TEMPO, 84}, {V_LENGTH, 7}},
     {{60}, {0}, {60, 67}, {TIE}, {48}, {0}, {72}}, {11, 100, 12, 4}},
    /* 7: MG08 as steam, an octave down */
    {28, {{V_MODE, MODE_GRAIN}, {V_TUNE, -12}, {V_GSIZE, 40}, {V_GSPREAD, 60}, {V_GDENS, 32}, {V_CUTOFF, 60}, {V_RESO, 30},
          {V_CHORUS, 45}, {V_ATT, 80}, {V_REL, 84}, {V_LSHAPE, 1}, {V_LRATE, 8}, {V_LDEPTH, 40}}, {{0}}, {0, 10, 11, 2}},
    /* 8: HD04 struck, a pattern of sixteen */
    {14, {{V_MODE, MODE_ONESHOT}, {V_CUTOFF, 24}, {V_CHORUS, 15}, {V_ATT, 0}, {V_REL, 40}, {V_TEMPO, 108}, {V_SWING, 58}},
     {{48}, {0}, {60}, {0}, {55}, {72}, {0}, {60}, {48}, {0}, {60, 67}, {0}, {55}, {0}, {72}, {74}}},
    /* 9: HD05, the motor below, slightly unsteady */
    {15, {{V_MODE, MODE_PINGPONG}, {V_TUNE, -24}, {V_CUTOFF, 48}, {V_RESO, 25}, {V_CHORUS, 40}, {V_ATT, 64}, {V_REL, 72},
          {V_LSHAPE, 2}, {V_LRATE, 32}, {V_LDEPTH, 15}, {V_LTARGET, LT_PITCH}}, {{0}}},
    /* 10: MG03, pulsing */
    {23, {{V_LEVEL, 100}, {V_TUNE, -12}, {V_CUTOFF, 62}, {V_CHORUS, 55}, {V_REL, 68}, {V_LRATE, 56}, {V_LDEPTH, 80},
          {V_LTARGET, LT_LEVEL}}, {{0}}},
    /* 11: MG04 backwards, five notes to the octave */
    {24, {{V_LEVEL, 100}, {V_MODE, MODE_GRAIN}, {V_GSIZE, 48}, {V_GSPREAD, 30}, {V_GDENS, 24}, {V_GSCAN, -20}, {V_START, 20}, {V_LOOP, 80}, {V_CUTOFF, 60},
          {V_CHORUS, 80}, {V_ATT, 60}, {V_REL, 76}, {V_SCALE, 3}}, {{0}}, {11, 50, 16, 4}},
    /* 12: HD09 as two long chords: PLAY */
    {19, {{V_LEVEL, 45}, {V_CUTOFF, 55}, {V_RESO, 20}, {V_CHORUS, 60}, {V_ATT, 76}, {V_REL, 80}, {V_LRATE, 20}, {V_LDEPTH, 25}, {V_TEMPO, 50},
          {V_GATE, 100}},
     {{36, 48, 55}, {TIE}, {TIE}, {TIE}, {TIE}, {TIE}, {TIE}, {TIE}, {34, 46, 53, 62}, {TIE}, {TIE}, {TIE}, {TIE}, {TIE}, {TIE}, {TIE}}},
    /* 13: MG07 once (the grain values and the LFO wait for GRAIN mode) */
    {27, {{V_MODE, MODE_ONESHOT}, {V_GSIZE, 26}, {V_GSPREAD, 40}, {V_GDENS, 26}, {V_GSCAN, 5}, {V_CUTOFF, 77}, {V_CHORUS, 55}, {V_ATT, 0},
          {V_REL, 72}, {V_LSHAPE, 1}, {V_LRATE, 12}, {V_LDEPTH, 90}, {V_LTARGET, LT_SIZE}}, {{0}}, {3, 60, 8, 2}},
    /* 14: HD10 going round, minor */
    {20, {{V_MODE, MODE_FORWARD}, {V_CUTOFF, 50}, {V_CHORUS, 100}, {V_ATT, 48}, {V_REL, 68},
          {V_SCALE, 2}, {V_ROOT, 9}}, {{0}}, {0, 100, 16, 4}},
    /* 15: MG06 as rain */
    {26, {{V_LEVEL, 100}, {V_MODE, MODE_GRAIN}, {V_GSIZE, 14}, {V_GSPREAD, 100}, {V_GDENS, 10}, {V_CHORUS, 80}, {V_ATT, 64}, {V_REL, 80},
          {V_LSHAPE, 2}, {V_LRATE, 24}, {V_LDEPTH, 40}, {V_LTARGET, LT_DENS}}, {{0}}},
    /* 16: MG10, quick, whole tones, the pitch swaying an octave each way */
    {30, {{V_LEVEL, 100}, {V_CUTOFF, 70}, {V_RESO, 45}, {V_CHORUS, 30}, {V_ATT, 0}, {V_DEC, 56}, {V_SUS, 0}, {V_REL, 48}, {V_SCALE, 4},
          {V_LSHAPE, 1}, {V_LRATE, 43}, {V_LDEPTH, 100}, {V_LTARGET, LT_PITCH}, {V_TEMPO, 126}, {V_LENGTH, 12}},
     {{48}, {60}, {0}, {54}, {0}, {64}, {48}, {0}, {58}, {66}, {0}, {52}}},
    /* 17: SINOS1, the church */
    {31, {{V_MODE, MODE_ONESHOT}, {V_CHORUS, 20}, {V_ATT, 0}, {V_REL, 88}}, {{0}}},
    /* 18: SINOS2, the bell held in the air, PLACES hopping through it */
    {32, {{V_MODE, MODE_GRAIN}, {V_START, 22}, {V_GSIZE, 48}, {V_GSPREAD, 12}, {V_GDENS, 32}, {V_GSCAN, 0}, {V_CUTOFF, 75},
          {V_CHORUS, 50}, {V_ATT, 72}, {V_REL, 84}, {V_LRATE, 12}, {V_LDEPTH, 20}}, {{0}}, {0}, {0, 70, 12, 100}, 35},
    /* 19: SINOS3 an octave down, rising out of nothing */
    {33, {{V_TUNE, -12}, {V_CUTOFF, 65}, {V_CHORUS, 60}, {V_ATT, 32}, {V_REL, 84}, {V_LRATE, 32}, {V_LDEPTH, 50}}, {{0}}},
    /* 20: SINOS4, one swell after the other: PLAY */
    {34, {{V_MODE, MODE_ONESHOT}, {V_CHORUS, 45}, {V_ATT, 0}, {V_REL, 72}, {V_LRATE, 24}, {V_LDEPTH, 12}, {V_LTARGET, LT_PITCH},
          {V_TEMPO, 50}, {V_GATE, 100}},
     {{60}, {TIE}, {TIE}, {TIE}, {TIE}, {TIE}, {TIE}, {TIE}, {53, 65}, {TIE}, {TIE}, {TIE}, {TIE}, {55, 67}, {TIE}, {TIE}}},
};
#ifndef FACTORY_N
#define FACTORY_N ((uint32_t)(sizeof FACTORY / sizeof FACTORY[0]))
#endif

static void factory_load(preset_t *p, uint32_t i)        /* over the defaults */
{
    const factory_t *f = &FACTORY[i];
    uint32_t k, n;
    p->smp_id = f->smp_id;
    for (k = 0; k < 16u && (f->v[k][0] || f->v[k][1]); k++)
        p->v[f->v[k][0]] = f->v[k][1];
    for (k = 0; k < STEPS; k++) {
        step_t *s = &p->step[k];
        if (f->step[k][0] == TIE)
            s->type = ST_TIE;
        else if (f->step[k][0]) {
            s->type = ST_NOTE;
            for (n = 0; n < CHORD && f->step[k][n]; n++)
                s->note[n] = f->step[k][n];
            s->n = (uint8_t)n;
        }
    }
}

static void factory_turing(preset_t *p, uint32_t i)      /* ... and over TURING's, whether it is on stays */
{
    const uint8_t *t = FACTORY[i].turing;
    uint32_t k;
    for (k = 0; t[2] && k < 4u; k++)
        p->x[X_TSTEP + k] = t[k];
}

static void factory_places(preset_t *p, uint32_t i)
{
    const uint8_t *t = FACTORY[i].places;
    uint32_t k;
    for (k = 0; t[2] && k < 4u; k++) {
        p->x[X_PSTEP + k] = t[k];
        p->x[X_PON] = 1;
    }
}
