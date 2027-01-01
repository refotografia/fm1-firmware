/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* What the firmware ships with (app_test.c runs on test sounds and plain defaults): the recordings alone, and the
 * factory presets: sounds that exist, values in range, patterns inside their length, each one audible, none
 * distorting, all of them ending; an empty slot loads its own, a stored preset replaces it.
 *   cc -O1 -Ibuild/gen -Ifirmware/src -Ifirmware/app -Itests -o build/host/factory_test tests/factory_test.c -lm */
#include "host_platform.h"
#include <math.h>

static int failed;
static int32_t buf[2 * 44032];
static void check(const char *what, uint32_t i, int ok)
{
    char t[80];
    if (i)
        snprintf(t, sizeof t, "P%02u: %s", i, what);
    else
        snprintf(t, sizeof t, "%s", what);
    printf("%-60s %s\n", t, ok ? "ok" : "FAIL");
    failed += !ok;
}
static double level(uint32_t frames, int32_t *pk)
{
    double s = 0;
    uint32_t i;
    host_render(buf, frames);
    for (i = 0; i < 2u * frames; i++) {
        s += pow(buf[i], 2);
        *pk = abs(buf[i]) > *pk ? abs(buf[i]) : *pk;
    }
    return sqrt(s / (2 * frames));
}

/* the author's notes from playing it (2027-01-01), as the screen shows them: START LOOP FILTER CHORUS, TURING's STEP
 * CHANGE LENGTH SPAN, the LFO's RATE DEPTH SHAPE TARGET; what
 * the notes leave alone is 0.7's. (P01's STEP was noted as 30 %; the dial has 29 and 32.) */
static const struct { uint8_t n, on; const char *v[12]; } NOTES[] = {
    {1, 1, {"0%", "100%", "40%", "55%", "29%", "70%", "16", "3"}},
    {2, 1, {"0%", "100%", "33%", "25%", "118%", "100%", "5", "4"}},
    {3, 1, {"19%", "54%", "70%", "40%", "84%", "50%", "8", "4", "0.08", "30%", "RANDOM", "START"}},
    {4, 1, {"0%", "100%", "20%", "80%", "100%", "73%", "8", "3", "0.08", "25%", "SINE", "FILTER"}},
    {5, 1, {"0%", "100%", "65%", "35%", "38%", "37%", "16", "4"}},
    {6, 0, {"0%", "100%", "100%", "15%", "64%", "100%", "12", "4"}},
    {7, 1, {"0%", "100%", "60%", "45%", "25%", "10%", "11", "2"}},
    {8, 0, {"0%", "100%", "24%", "15%", "100%", "10%", "8", "2"}},
    {9, 1, {"0%", "100%", "48%", "40%", "100%", "10%", "8", "2", "0.32", "15%", "RANDOM", "PITCH"}},
    {10, 1, {"0%", "100%", "62%", "55%", "100%", "10%", "8", "2"}},
    {11, 1, {"20%", "80%", "60%", "80%", "64%", "50%", "16", "4"}},
    {12, 0, {"0%", "100%", "55%", "60%", "100%", "10%", "8", "2"}},
    {13, 1, {"0%", "100%", "77%", "55%", "32%", "60%", "8", "2"}},
    {14, 1, {"0%", "100%", "50%", "100%", "25%", "100%", "16", "4"}},
    {15, 1, {"0%", "100%", "100%", "80%", "100%", "10%", "8", "2"}},
    {16, 0, {"0%", "100%", "70%", "30%", "100%", "10%", "8", "2", "0.83", "100%", "TRI", "PITCH"}},
    {17, 1, {"0%", "100%", "100%", "20%", "100%", "10%", "8", "2"}},
    {18, 1, {"22%", "100%", "75%", "50%", "100%", "10%", "8", "2"}},
    {19, 1, {"0%", "100%", "65%", "60%", "100%", "10%", "8", "2", "0.32", "50%", "SINE", "FILTER"}},
    {20, 0, {"0%", "100%", "100%", "45%", "100%", "10%", "8", "2", "0.16", "12%", "SINE", "PITCH"}},
};
static void notes_kept(void)
{
    static const uint8_t V[12] = {V_START, V_LOOP, V_CUTOFF, V_CHORUS, X_TSTEP, X_TCHANGE, X_TLENGTH, X_TSPAN,
                                  V_LRATE, V_LDEPTH, V_LSHAPE, V_LTARGET};
    uint32_t i, k;
    for (i = 0; i < sizeof NOTES / sizeof NOTES[0]; i++) {
        int ok = 1;
        preset_load(NOTES[i].n - 1u);
        ok &= cur.x[X_TON] == NOTES[i].on;
        for (k = 0; k < 12u && NOTES[i].v[k]; k++) {
            char b[16];
            int x = k >= 4u && k < 8u;
            param_text(b, x ? &XPARAM[V[k]] : &PARAM[V[k]], x ? cur.x[V[k]] : cur.v[V[k]]);
            if (strcmp(b, NOTES[i].v[k])) {
                printf("  %s: %s, not %s\n", x ? XPARAM[V[k]].name : PARAM[V[k]].name, b, NOTES[i].v[k]);
                ok = 0;
            }
        }
        ok &= cur.x[X_PON] == (NOTES[i].n == 18u);      /* PLACES: in P18 alone */
        ok &= cur.x[X_SSPREAD] == (NOTES[i].n == 1u || NOTES[i].n == 18u ? 35 : 0);    /* SPREAD: in P01 and P18 */
        check("as noted on the unit", NOTES[i].n, ok);
    }
    {
        static const char *const P18[4] = {"1/16", "70%", "12", "100%"};
        int ok = 1;
        preset_load(17);
        for (k = 0; k < 4u; k++) {
            char b[16];
            param_text(b, &XPARAM[X_PSTEP + k], cur.x[X_PSTEP + k]);
            ok &= !strcmp(b, P18[k]);
        }
        check("its PLACES as noted", 18, ok);
    }
    preset_load(0);
}

int main(void)
{
    uint32_t i, k, n;
    int ok;
    preset_t d;
    host_nor_erase();
    host_boot();
    for (i = 0; i < 70u; i++)
        host_frame();
    for (ok = SMP_N <= 24u, i = 0; i < SMP_N; i++)
        ok &= SMP[i].id > 10u && SMP[i].id < RAM_ID;
    check("the recordings alone, no test sounds", 0, ok);
    check("power-on: P01 is HD01, forward, FILTER 40, CHORUS 55", 0, !strcmp(SMP[cur_smp].name, "HD01") && set.preset == 0u &&
          cur.v[V_MODE] == MODE_FORWARD && cur.v[V_CUTOFF] == 40 && cur.v[V_CHORUS] == 55 && !dirty && !smp_missing);
    preset_load(1);
    check("P02 is HD03, ping-pong, FILTER 33, CHORUS 25", 0, !strcmp(SMP[cur_smp].name, "HD03") && cur.v[V_MODE] == MODE_PINGPONG &&
          cur.v[V_CUTOFF] == 33 && cur.v[V_CHORUS] == 25);
    notes_kept();
    check("twenty of them", 0, FACTORY_N == 20u && sizeof FACTORY / sizeof FACTORY[0] == 20u);
    for (i = 0; i < FACTORY_N; i++) {
        const factory_t *f = &FACTORY[i];
        double note, loud = 1e9;
        uint32_t want = 0;
        int32_t pk = 0;
        uint32_t seen = 0, notes = 0;
        for (ok = 1, k = 0; k < 16u && (f->v[k][0] || f->v[k][1]); k++) {
            const param_t *p = &PARAM[f->v[k][0]];
            ok &= f->v[k][0] < (int16_t)NV && !((seen >> f->v[k][0]) & 1u) && f->v[k][1] >= p->lo && f->v[k][1] <= p->hi;
            seen |= 1u << f->v[k][0];
        }
        check("its values: known, once each, in range", i + 1u, ok);
        memset(&snd, 0, sizeof snd);
        memset(cho_line, 0, sizeof cho_line);
        preset_load(i);
        snd.master = 1024;
        for (n = k = 0; k < STEPS; k++) {
            n += k >= (uint32_t)cur.v[V_LENGTH] && cur.step[k].type != ST_REST;
            notes += cur.step[k].type == ST_NOTE;
            want += f->step[k][0] && f->step[k][0] != TIE;
        }
        check("its sound exists; no step beyond LENGTH", i + 1u, !smp_missing && !n && notes == want);
        fm1_in.notes = 1u << 7;                         /* C4 */
        for (note = 0, k = 0; k < 4u; k++) {            /* (the backwards bells take seconds to rise) */
            double l = level(44032, &pk);
            note = l > note ? l : note;
        }
        fm1_in.notes = 0;
        host_render(buf, 44032);
        fm1_in.notes = 1u << 7 | 1u << 11 | 1u << 14 | 1u << 19;
        for (k = 0; k < 6u; k++)
            level(44032, &pk);
        check("a note is heard; a chord of four does not distort", i + 1u, note > 60 && pk < 24000);
        check(notes ? "its pattern is what PLAY plays" : "no pattern: TURING is", i + 1u, cur.x[X_TON] == !notes);
        {
            uint32_t secs = notes ? 5u : 24u;
            fm1_in.notes = 0;
            snd.off_req = 1;
            for (k = 0; k < 12u; k++)
                host_render(buf, 44032);
            seq.run = 1;
            pk = 0;
            for (k = 0; k < secs; k++) {
                note = level(44032, &pk);
                loud = notes ? note < loud ? note : loud : !k || note > loud ? note : loud;
            }
            if (getenv("FFT_LOUD"))
                printf("  P%02u loudest second %.0f, peak %d\n", i + 1u, loud, pk);
            check("... it sounds, and does not distort", i + 1u, loud > 60 && pk < 24000);
            seq.run = 0;
        }
        fm1_in.notes = 0;
        for (k = 0; k < 12u; k++)
            host_render(buf, 44032);
        pk = 0;
        level(44032, &pk);
        check("let go: it ends in silence", i + 1u, pk == 0);
    }
    /* a sound longer than 65 536 samples: SINOS1 once, at its own pitch and speed, to its last sample */
    preset_load(16);
    memset(&snd, 0, sizeof snd);
    snd.master = 1024;
    cur.v[V_CHORUS] = 0;
    cur.v[V_SUS] = 100;
    fm1_in.notes = 1u << 7;
    for (ok = SMP[cur_smp].len > 65536u, k = 0; k < 40u; k++) {         /* 0.1 s each: 4.04 s of it */
        int32_t p = 0;
        level(4416, &p);
        ok &= p > 0;
    }
    {
        int32_t p = 0;
        level(4416, &p);
        p = 0;
        level(4416, &p);
        check("the longest sound plays to its end, then stops", 0, ok && !p);
    }
    fm1_in.notes = 0;
    cur.v[V_MODE] = MODE_GRAIN;
    cur.v[V_START] = 95;
    cur.v[V_GSCAN] = 0;
    cur.v[V_GSPREAD] = 0;
    host_render(buf, 4416);
    fm1_in.notes = 1u << 7;
    host_render(buf, 4416);
    for (ok = 0, k = 0; k < NVOICE; k++)
        ok |= snd.v[k].on && snd.v[k].pos > 80000 && snd.v[k].end <= SMP[cur_smp].len;
    check("... and START reaches its last part", 0, ok);
    fm1_in.notes = 0;
    host_render(buf, 44032);
    preset_load(FACTORY_N);
    for (ok = cur.smp_id == SMP[0].id, k = 0; k < NV; k++)
        ok &= cur.v[k] == PARAM[k].def;
    check("the slots after them: plain", 0, ok);
    ui.slot = 2;
    preset_load(2);
    cur.v[V_CUTOFF] = 12;
    d = cur;
    preset_save(2);
    preset_load(0);
    preset_load(2);
    check("saved over one: the saved one from then on", 0, !memcmp(&cur, &d, sizeof d));
    host_press(B_SAVE, 1);
    host_frame();
    host_press(B_SAVE, 0);
    host_turn(EN_PRESET, 1);
    host_frame();
    check("SAVE: the layout with a factory slot", 0, ui.slot == 3u && !ui.slot_used && host_clipped == 0u);
    host_png("build/shots/save_factory.png");
    printf(failed ? "FACTORY TEST FAILED\n" : "factory test passed\n");
    return failed != 0;
}
