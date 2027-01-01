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
    check("power-on: P01 is HD01, forward, FILTER 45, CHORUS 65", 0, !strcmp(SMP[cur_smp].name, "HD01") && set.preset == 0u &&
          cur.v[V_MODE] == MODE_FORWARD && cur.v[V_CUTOFF] == 45 && cur.v[V_CHORUS] == 65 && !dirty && !smp_missing);
    preset_load(1);
    check("P02 is HD03, ping-pong, FILTER 33, CHORUS 100", 0, !strcmp(SMP[cur_smp].name, "HD03") && cur.v[V_MODE] == MODE_PINGPONG &&
          cur.v[V_CUTOFF] == 33 && cur.v[V_CHORUS] == 100);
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
