/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 M-Vave-OP1 contributors
 * Copyright (C) 2026 Guilherme Maranhão */
/* Host test of the app (firmware/app/) on the host platform (tests/host_platform.h): every screen (drawn, lazy, the
 * layout lint at the widest values), the controls of docs/SPEC.md, step entry, the presets and settings in flash
 * (SAVE, power-on, another app's data, damaged values, an unknown sample, no flash) and the sound (pitch, regions, loop
 * modes, grains, resampling, HOLD, eight voices and stealing, note offs, a lost MIDI stream, app_audio_stop, no clicks). Screens in
 * build/shots/. Prove each new check can fail (break the code once, watch it go red).
 *   cc -O1 -Ibuild/gen -Ifirmware/src -Ifirmware/app -Itests -o build/host/app_test tests/app_test.c -lm
 *   build/host/app_test */
#define TEST_BARE                                       /* the made test sounds first, no factory presets (tests/factory_test.c) */
#include "host_platform.h"
#include <math.h>

static int failed;
static void check(const char *what, int ok)
{
    printf("%-60s %s\n", what, ok ? "ok" : "FAIL");
    failed += !ok;
}

/* ---------------------------------------------------------------- screen --- */
static uint32_t ink_rows(uint32_t y0, uint32_t y1)   /* rows in y0..y1 with anything but the background */
{
    uint32_t x, y, n = 0;
    for (y = y0; y < y1; y++)
        for (x = 0; x < 240u; x++)
            if (host_fb[y * 240u + x] != T_BG) {
                n++;
                break;
            }
    return n;
}


static void press(uint32_t b)                           /* a button down and up again */
{
    host_press(b, 1);
    host_frame();
    host_press(b, 0);
    host_frame();
}
static void go(uint32_t page)                           /* to a page by its button, as often as it takes */
{
    uint32_t i;
    for (i = 0; i < 5u && ui.page != page; i++)
        press(PAGE[page].btn);
}
static void turn(uint32_t role, int32_t n)
{
    host_turn(role, n);
    host_frame();
}
static void key(uint32_t k)                             /* a note key tapped, the ISR running */
{
    static int32_t b[2 * 1024];
    fm1_in.notes = 1u << k;
    host_render(b, 1024);
    host_frame();
    fm1_in.notes = 0;
    host_render(b, 1024);
    host_frame();
}
static void shot(const char *name)
{
    char p[64];
    snprintf(p, sizeof p, "build/shots/%s.png", name);
    host_png(p);
}
static void fresh(void)                                 /* a unit straight from the box, past the splash */
{
    host_nor_erase();
    memset(&snd, 0, sizeof snd);
    memset(&seq, 0, sizeof seq);
    memset(&rec, 0, sizeof rec);
    memset(&tur, 0, sizeof tur);
    memset(&tide, 0, sizeof tide);
    memset(&pl, 0, sizeof pl);
    memset(&ui, 0, sizeof ui);
    memset(&rs, 0, sizeof rs);
    memset(ram, 0, sizeof ram);
    fm1_in.notes = fm1_in.buttons = 0;
    host_boot();
    fm1_ms += 1100u;
    host_frame();
}
static void snappy(void)                                /* a plain envelope, for tests of other things */
{
    cur.v[V_ATT] = cur.v[V_DEC] = cur.v[V_REL] = 0;
    cur.v[V_CHORUS] = 0;
}
static void power_cycle(void)                           /* the app's RAM gone, the flash kept */
{
    memset(&snd, 0, sizeof snd);
    memset(&ui, 0, sizeof ui);
    memset(&rs, 0, sizeof rs);
    memset(ram, 0, sizeof ram);
    memset(&cur, 0, sizeof cur);
    memset(&set, 0, sizeof set);
    dirty = 0;
    host_boot();
    fm1_ms += 1100u;
    host_frame();
}

/* ---------------------------------------------------------------- screens --- */
static void screen(void)
{
    static const uint8_t PG[13] = {PG_HOME, PG_FX, PG_ENV, PG_LFO, PG_EDIT, PG_SCL, PG_GLO, PG_SEQ, PG_TURING, PG_TIDE, PG_PLACES, PG_SOURCE, PG_STEREO};
    static const char *const PN[13] = {"home", "fx", "env", "lfo", "edit", "scl", "glo", "seq", "turing", "tide", "places", "source", "stereo"};
    uint32_t i, k;
    int all = 1;
    const char *c = APP_NAME APP_VERSION;
    host_boot();
    host_frame();
    check("boot: the name drawn", ink_rows(58, 127) > 35u && ink_rows(142, 177) > 15u && ink_rows(0, 58) == 0u);
    for (; *c; c++)
        all &= glyph_at(&AF_L, (uint8_t)*c) >= 0;
    check("boot: every character of the name and the version is in the large font", all);
    check("... and the name fits the screen", text_w(&AF_L, APP_LINE1) <= 232 && text_w(&AF_L, APP_LINE2) <= 232 && !strcmp(APP_NAME, APP_LINE1 APP_LINE2));
    shot("boot");
    for (i = 0; i < 70u; i++)
        host_frame();
    check("after a second: HOME", !ui.splash && ink_rows(28, 148) > 40u);
    host_frame();
    check("lazy: nothing changed, nothing sent to the panel", host_blits == 0u);
    memset(host_fb, 0, sizeof host_fb);                 /* the platform drew over the screen */
    app_redraw = 1;
    host_frame();
    check("app_redraw: every strip drawn again", ink_rows(0, 26) > 5u && ink_rows(28, 148) > 40u && ink_rows(164, 234) > 40u);

    for (i = 0; i < 13u; i++) {
        if (i)
            go(PG[i]);
        check(PN[i], ui.page == PG[i] && ink_rows(28, 148) > 10u && host_led[panel.btn[PAGE[PG[i]].btn]]);
        shot(PN[i]);
        for (k = 0; k < 4u; k++) {                      /* each knob of the page changes the screen */
            int16_t *v, was;
            const param_t *p = knob_param(k, &v);
            if (!p)
                continue;
            was = *v;
            host_turn(EN_K1 + k, was == p->hi ? -1 : 1);
            host_frame();
            if (*v == was || !host_blits) {
                printf("  %s KNOB %u\n", PN[i], k + 1u);
                all = 0;
            }
            *v = was;                                   /* (LEDS off would hide the next page's) */
            palette_set((uint32_t)set.g[G_PALETTE]);
            app_redraw = 1;
        }
    }
    check("every knob of every page: its value and the screen change", all);
    press(B_HOME);
    press(B_SEQ);
    k = ui.page == PG_TURING;
    press(B_SEQ);
    k &= ui.page == PG_PLACES;
    press(B_SEQ);
    k &= ui.page == PG_SEQ;
    press(B_SEQ);
    k &= ui.page == PG_SOURCE;
    press(B_SEQ);
    check("SEQ: TURING, PLACES, SEQUENCE, SOURCE, HOME", k && ui.page == PG_HOME);
    press(B_LFO);
    k = ui.page == PG_LFO;
    press(B_LFO);
    k &= ui.page == PG_TIDE;
    press(B_LFO);
    check("LFO: LFO, TIDE, HOME", k && ui.page == PG_HOME);
    press(B_FX);
    k = ui.page == PG_FX;
    press(B_FX);
    k &= ui.page == PG_STEREO;
    press(B_FX);
    check("FX: CHORUS, STEREO, HOME", k && ui.page == PG_HOME);
    go(PG_SEQ);
    press(B_LFO);
    press(B_SEQ);
    check("from another page: the first one again", ui.page == PG_TURING);
    press(B_HOME);

    for (i = 0; i < 13u; i++) {                          /* the widest values: every list entry, both ends */
        int32_t e;
        ui.page = PG_HOME;
        if (i)
            go(PG[i]);
        for (e = -4; e <= 12; e++) {
            for (k = 0; k < 4u; k++) {
                int16_t *v;
                const param_t *p = knob_param(k, &v);
                if (p)
                    *v = (int16_t)(e < 0 ? p->lo - e - 1 > p->hi ? p->hi : p->lo - e - 1 : e == 12 ? p->hi : clampi(p->lo + e * (p->hi - p->lo) / 12, p->lo, p->hi));
            }
            snd.hold = seq.run = rec.on = dirty = 1;
            for (k = 0; k < STEPS; k++) {
                cur.step[k].type = ST_NOTE;
                cur.step[k].n = 4;
                memset(cur.step[k].note, 121, 4);
            }
            cur_smp = (uint8_t)((uint32_t)(e + 4) % SMP_N);
            cur.v[V_MODE] = MODE_PINGPONG;
            host_frame();
        }
        if (host_clipped) {
            printf("  %s: %u, the last: %s\n", PN[i], host_clipped, host_clip_what);
            break;
        }
    }
    check("layout: nothing cut or outside its canvas", host_clipped == 0u);
    fresh();
}

/* ---------------------------------------------------------------- controls --- */
static void controls(void)
{
    uint32_t i, k;
    fresh();
    turn(EN_SELECT, 1);
    check("SELECT: the next sample, its id in the preset, unsaved", cur_smp == 1u && cur.smp_id == SMP[1].id && dirty);
    turn(EN_SELECT, -2);
    check("SELECT wraps", cur_smp == SMP_N - 1u);
    turn(EN_ALGO, 1);
    check("ALGORITHM: ping-pong", cur.v[V_MODE] == MODE_PINGPONG);
    turn(EN_K1, 7);
    check("KNOB 1 on HOME: the start", cur.v[V_START] == 7);
    turn(EN_K1, 500);
    check("a knob stops at its range", cur.v[V_START] == 99);
    turn(EN_PRESET, 3);
    check("PRESETS: preset 4, a default one", set.preset == 3u && cur.v[V_START] == 0 && cur_smp == 0u && !dirty);
    turn(EN_PRESET, -4);
    check("PRESETS wraps to 32", set.preset == 31u);
    press(B_ARP);
    check("ARP: HOLD on, its LED lit", snd.hold && host_led[panel.btn[B_ARP]]);
    press(B_ARP);
    for (i = 0; i < 9u; i++)
        press(B_OCTUP);
    check("OCT+: three octaves at most", snd.oct == 3);
    for (i = 0; i < 9u; i++)
        press(B_OCTDN);
    check("OCT-: three octaves at most", snd.oct == -3);
    snd.oct = -3;                                       /* (at the end of the range the two would not cancel) */
    host_press(B_OCTDN, 1);
    host_press(B_OCTUP, 1);
    host_frame();
    fm1_in.buttons = 0;
    host_frame();
    check("OCT- and OCT+ together: left to the platform", snd.oct == -3);
    snd.oct = 0;

    press(B_GLO);
    turn(EN_K2, 1);
    check("GLO: another palette, not a preset edit", set.g[G_PALETTE] == 3 && T_BG == UI_PALETTES[3].bg && !dirty);
    fm1_in.notes = 1u;
    host_frame();
    check("a held key lights", host_led[14]);
    for (i = 0, k = 0; i < 41u; i++)
        k += host_dim[i];
    check("LEDS ON: every button and key glows", set.g[G_LEDS] == LEDS_ON && k == 41u && !host_dim_lo);
    turn(EN_K3, 1);
    for (i = 0, k = 0; i < 41u; i++)
        k += host_dim[i];
    check("LEDS DIM: a darker glow, a held key still lit", k == 41u && host_dim_lo && host_led[14]);
    turn(EN_K3, 1);
    for (i = 0, k = 0; i < 41u; i++)
        k += host_dim[i];
    check("LEDS ACTIVE: no glow, what is on is lit", !k && host_led[14] && host_led[panel.btn[B_GLO]] && !host_led[15]);
    turn(EN_K3, -3);
    for (i = 0, k = 0; i < 41u; i++)
        k += host_dim[i] + host_led[i];
    check("LEDS OFF: all dark", set.g[G_LEDS] == LEDS_OFF && !k);
    fm1_in.notes = 0;
    turn(EN_K3, 1);
    press(B_HOME);
    check("the octave where it was: OCT LEDs only glow", !snd.oct && !host_led[panel.btn[B_OCTUP]] && !host_led[panel.btn[B_OCTDN]]);
    press(B_OCTUP);
    check("an octave up: OCT+ stays lit, OCT- not", snd.oct == 1 && host_led[panel.btn[B_OCTUP]] && !host_led[panel.btn[B_OCTDN]]);
    press(B_OCTDN);
    press(B_OCTDN);
    check("an octave down: OCT- stays lit, OCT+ not", snd.oct == -1 && !host_led[panel.btn[B_OCTUP]] && host_led[panel.btn[B_OCTDN]]);
    snd.oct = 0;
    go(PG_SEQ);
    turn(EN_K4, -4);
    for (i = 0, k = 0; i < 27u; i++)
        k |= (uint32_t)host_dim[14u + i] << i;
    check("SEQ: the pattern's 12 steps glow, the other keys are dark", cur.v[V_LENGTH] == 12 && k == 0xd5ad5u);

    fresh();                                            /* the sequencer page */
    go(PG_SEQ);
    key(WHITE_KEY[4]);
    check("SEQ: a white key selects its step and is silent", rec.cursor == 4u && !snd.v[0].on);
    turn(EN_SELECT, 1);
    check("SEQ: SELECT moves the cursor", rec.cursor == 5u && cur_smp == 0u);
    turn(EN_ALGO, 2);
    check("SEQ: ALGORITHM makes a tie", cur.step[5].type == ST_TIE);
    turn(EN_ALGO, -1);
    check("SEQ: a note step made by hand has a note", cur.step[5].type == ST_NOTE && cur.step[5].n == 1u);
    rec.cursor = 15;
    press(B_REC);
    check("REC: on, its LED lit", rec.on && host_led[panel.btn[B_REC]]);
    fm1_in.notes = 1u | 1u << 4;                        /* a chord built up over frames */
    host_frame();
    fm1_in.notes |= 1u << 7;
    host_frame();
    fm1_in.notes = 1u << 7;
    host_frame();
    check("REC: nothing stored while a key is held", cur.step[15].type == ST_REST);
    shot("rec");
    fm1_in.notes = 0;
    host_frame();
    check("REC: the chord stored, on to the next step (wrapping)",
          cur.step[15].n == 3u && cur.step[15].note[0] == 53u && cur.step[15].note[1] == 57u &&
              cur.step[15].note[2] == 60u && rec.cursor == 0u && dirty);
    fm1_in.notes = 63u;
    host_frame();
    fm1_in.notes = 0;
    host_frame();
    check("REC: four notes a step at most", cur.step[0].n == 4u);
    press(B_REC);
    turn(EN_K4, -10);
    rec.cursor = 5;
    turn(EN_SELECT, 1);
    check("SEQ: the cursor stays inside the length", cur.v[V_LENGTH] == 6 && rec.cursor == 0u);
    press(B_REC);
    press(B_HOME);
    check("leaving SEQ ends step entry", !rec.on);
}

/* ---------------------------------------------------------------- flash --- */
static void persistence(void)
{
    preset_t p;
    fresh();
    turn(EN_K1, 5);
    power_cycle();
    check("not saved: power-on gives the default", cur.v[V_START] == 0);
    turn(EN_K1, 5);
    turn(EN_SELECT, 6);
    cur.step[2].type = ST_TIE;
    press(B_SAVE);
    check("SAVE asks first: nothing written", ui.page == PG_SAVE && host_erases == 0u && !ui.slot_used);
    shot("save");
    press(B_HOME);
    check("HOME cancels", ui.page == PG_HOME && host_erases == 0u && dirty);
    press(B_SAVE);
    turn(EN_PRESET, 9);
    press(B_SAVE);
    check("SAVE again: stored in the slot chosen", ui.result == 1 && set.preset == 9u && !dirty && ui.slot_used);
    shot("saved");
    press(B_HOME);
    power_cycle();
    check("power-on: the last saved preset, its values, sample and pattern",
          set.preset == 9u && cur.v[V_START] == 5 && cur_smp == 6u && cur.step[2].type == ST_TIE);
    turn(EN_PRESET, -9);
    check("the other slots stay empty", cur.v[V_START] == 0 && set.preset == 0u);

    preset_default(&p, 0);                                 /* damaged values, from a bug or another version */
    for (uint32_t i = 0; i < V_MAX; i++)
        p.v[i] = i & 1u ? 32767 : -32768;
    memset(p.step, 255, sizeof p.step);
    for (uint32_t i = 0; i < X_MAX; i++)
        p.x[i] = i & 1u ? 32767 : -32768;
    store_save(1, APP_ID, &p, sizeof p);
    turn(EN_PRESET, 1);
    {
        int ok = 1;
        for (uint32_t i = 0; i < NV; i++)
            ok &= cur.v[i] >= PARAM[i].lo && cur.v[i] <= PARAM[i].hi;
        for (uint32_t i = 0; i < NX; i++)
            ok &= cur.x[i] >= XPARAM[i].lo && cur.x[i] <= XPARAM[i].hi;
        for (uint32_t i = 0; i < STEPS; i++)
            ok &= cur.step[i].type < NSTEP && cur.step[i].n <= CHORD && cur.step[i].note[3] < 128u;
        check("damaged values: every one back in its range", ok);
    }
    preset_default(&p, 0);
    p.smp_id = 250;
    store_save(1, APP_ID, &p, sizeof p);
    turn(EN_PRESET, 1);
    turn(EN_PRESET, -1);
    check("a sample this build lacks: the first one, and said so", cur_smp == 0u && smp_missing);
    shot("missing");
    p.smp_id = SMP[2].id;
    p.v[V_START] = 44;
    store_save(1, APP_ID, &p, 4u + 2u);                 /* an older, shorter record: version, id, one value */
    turn(EN_PRESET, 1);
    turn(EN_PRESET, -1);
    check("a shorter record: the rest stays at the defaults", cur_smp == 2u && cur.v[V_START] == 44 && cur.v[V_LEVEL] == 80);
    store_save(1, 0x12345678u, &p, sizeof p);           /* the unit ran another firmware since */
    store_save(1, 0x12345678u, &p, sizeof p);
    turn(EN_PRESET, 1);
    turn(EN_PRESET, -1);
    check("another app's record: read as empty", cur_smp == 0u && cur.v[V_START] == 0);
    flash_ok = 0;
    press(B_SAVE);
    press(B_SAVE);
    check("no flash: SAVE fails visibly", ui.result == -1);
    shot("save_failed");
    flash_ok = 1;
}

/* ---------------------------------------------------------------- sound --- */
#define SECS 1u
static int32_t buf[2u * FS * SECS];

static double pitch(const int32_t *b, uint32_t frames)   /* rising zero crossings per second, left channel */
{
    uint32_t i, n = 0, first = 0, last = 0;
    for (i = 1; i < frames; i++)
        if (b[2u * (i - 1u)] < 0 && b[2u * i] >= 0) {
            if (!n)
                first = i;
            last = i;
            n++;
        }
    return n > 1u ? (double)(n - 1u) * FS / (double)(last - first) : 0.0;
}

static int32_t peak(const int32_t *b, uint32_t frames)
{
    int32_t m = 0;
    uint32_t i;
    for (i = 0; i < 2u * frames; i++)
        m = abs(b[i]) > m ? abs(b[i]) : m;
    return m;
}

static int32_t max_step(const int32_t *b, uint32_t frames)   /* the largest jump between two samples: a click */
{
    int32_t m = 0;
    uint32_t i;
    for (i = 1; i < frames; i++)
        m = abs(b[2u * i] - b[2u * (i - 1u)]) > m ? abs(b[2u * i] - b[2u * (i - 1u)]) : m;
    return m;
}

static uint32_t gates(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += snd.v[i].on && snd.v[i].gate;
    return n;
}
static void quiet(void)                                 /* everything off and faded */
{
    fm1_in.notes = 0;
    snd.hold = 0;
    snd.off_req = 1;
    host_render(buf, 2048);
}

static double rms(const int32_t *b, uint32_t frames)
{
    double s = 0;
    uint32_t i;
    for (i = 0; i < frames; i++)
        s += (double)b[2u * i] * b[2u * i];
    return sqrt(s / frames);
}

/* the level of a sine near f in b (Goertzel), as a peak value */
static double tone_at(const int32_t *b, uint32_t frames, double f)
{
    double w = 2 * M_PI * f / FS, c = 2 * cos(w), s0, s1 = 0, s2 = 0;
    uint32_t i;
    for (i = 0; i < frames; i++) {
        s0 = b[2u * i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return 2 * sqrt(s1 * s1 + s2 * s2 - c * s1 * s2) / frames;
}

/* render until the level over 5 ms first passes lim (up: rises above, else falls below): seconds */
static double when(double lim, int up, double most)
{
    uint32_t t;
    for (t = 0; t < most * FS; t += 256u) {
        host_render(buf, 256);
        if (up ? rms(buf, 256) > lim : rms(buf, 256) < lim)
            return (double)t / FS;
    }
    return most;
}

static void envelope(void)
{
    double full, t;
    uint32_t i;
    int ok = 1;
    fresh();                                            /* HUM, 131 Hz: 5 ms hold most of a period */
    snappy();
    host_midi(0x90, 72, 100);
    host_render(buf, 8192);
    full = rms(buf + 2u * 4096u, 4096);
    quiet();
    cur.v[V_ATT] = 72;                                  /* 2 ms * 2^9 = 1.02 s; squared: half the level at 0.71 of it */
    host_midi(0x90, 72, 100);
    t = when(full / 2, 1, 3);
    check("ATTACK 1.0 s: half the level after ~0.72 s", fabs(t - 0.72) < 0.06);
    t += when(full * 0.93, 1, 3);
    check("... and all of it after ~1 s", t > 0.9 && t < 1.1);
    cur.v[V_SUS] = 50;                                  /* now below: the decay */
    cur.v[V_DEC] = 72;
    t = when(full * 0.27, 0, 3);
    check("DECAY 1.0 s to SUSTAIN 50 %: a quarter of the level after ~0.5 s", fabs(t - 0.5) < 0.06);
    host_render(buf, 44032);
    check("SUSTAIN holds", fabs(rms(buf, 44032) / full - 0.25) < 0.02);
    cur.v[V_SUS] = 100;
    host_render(buf, 44032);
    check("SUSTAIN turned up under the note: it follows", rms(buf + 2u * 40000u, 4000) > full * 0.95);
    cur.v[V_REL] = 64;                                  /* 5 ms * 2^8 = 1.28 s */
    host_midi(0x80, 72, 0);
    t = when(1, 0, 3);
    check("RELEASE 1.3 s: silent after ~1.25 s, not at once", t > 1.1 && t < 1.35);
    host_render(buf, 16384);                            /* (the squared tail's last bit) */
    check("... then exactly silent, the voice free", peak(buf + 2u * 14336u, 2048) == 0 && !snd.v[0].on);
    cur.v[V_ATT] = 98;                                  /* let go in the middle of a long attack */
    cur.v[V_REL] = 0;
    host_midi(0x90, 72, 100);
    host_render(buf, 44032);
    host_midi(0x80, 72, 0);
    host_render(buf, 2048);
    check("released in the attack: ends at once too", peak(buf + 2u * 1024u, 1024) == 0);
    for (i = 0; i <= 98u; i += 7u) {                    /* the longest times keep moving */
        uint32_t e;
        cur.v[V_ATT] = (int16_t)i;
        host_midi(0x90, 72, 100);
        host_render(buf, 64);
        e = snd.v[snd.newest].env;
        host_render(buf, 64);
        ok &= snd.v[snd.newest].env > e || snd.v[snd.newest].env == ENV_MAX;
        quiet();
    }
    check("every ATTACK moves", ok);
}

static void filter(void)
{
    static const int16_t C[5] = {0, 25, 50, 75, 100};
    double open, lvl[5], hz;
    uint32_t i, r;
    int ok = 1;
    fresh();
    snappy();
    cur_smp = 1;                                        /* NOISE */
    host_midi(0x90, 60, 127);
    for (i = 0; i < 5u; i++) {
        cur.v[V_CUTOFF] = C[i];
        host_render(buf, 4096);
        host_render(buf, 44032);
        lvl[i] = rms(buf, 44032);
        ok &= !i || lvl[i] > lvl[i - 1u] * 1.1;
    }
    check("FILTER: noise gets louder with every quarter turn", ok && lvl[0] < lvl[4] / 8);
    quiet();
    cur_smp = 0;                                        /* HUM at its own pitch: 130.8 Hz and overtones */
    cur.v[V_CUTOFF] = 100;
    host_midi(0x90, 48, 127);
    host_render(buf, 4096);
    host_render(buf, 44032);
    open = tone_at(buf, 44032, 130.81);
    cur.v[V_CUTOFF] = 13;                               /* 60 Hz * 2^(13/12) = 127 Hz: about the fundamental */
    host_render(buf, 8192);
    host_render(buf, 44032);
    hz = tone_at(buf, 44032, 130.81) / open;
    check("the corner where the dial says: -3 dB there", hz > 0.64 && hz < 0.74);
    check("... and the third harmonic 12 dB an octave down",
          tone_at(buf, 44032, 392.4) / open < 0.16 * 0.14 && tone_at(buf, 44032, 392.4) > 0);
    cur.v[V_RESO] = 100;
    host_render(buf, 8192);
    host_render(buf, 44032);
    check("RESO: a peak at the corner", tone_at(buf, 44032, 130.81) / open > 2.0);
    quiet();
    snd.hold = 1;                                       /* eight loud voices through every setting: bounded, and silent after */
    cur_smp = 1;
    for (i = 0; i < NVOICE; i++)
        host_midi(0x90, 48 + 5 * i, 127);
    for (r = 0; r <= 100u; r += 50u)
        for (i = 0; i <= 100u; i += 4u) {
            uint32_t k;
            cur.v[V_RESO] = (int16_t)r;
            cur.v[V_CUTOFF] = (int16_t)(i & 4u ? 100u - i : i);
            host_render(buf, 1024);
            for (k = 0; k < NVOICE; k++)
                ok &= abs(snd.v[k].last) < 65536 && abs(snd.v[k].ic1) < 1 << 29 && abs(snd.v[k].ic2) < 1 << 29;
        }
    check("the filter stays bounded at every setting, however fast it is turned", ok);
    quiet();
    check("... and ends in exact silence", peak(buf + 2u * 1024u, 1024) == 0);
}

static void loops(void)
{
    int32_t whole, worst = 0, w2 = 0;
    uint32_t i;
    fresh();
    snappy();
    fm1_in.notes = 1u;                                  /* HUM, a smooth wave: any seam shows as a step */
    host_render(buf, 1024);
    host_render(buf, 88064 / 2);
    whole = max_step(buf, 44032);
    for (i = 3; i < 100u; i += 6u) {
        int32_t m;
        cur.v[V_LOOP] = (int16_t)i;
        host_render(buf, 1024);
        host_render(buf, 44032);
        m = max_step(buf, 44032);
        worst = m > worst ? m : worst;
    }
    check("a loop of any length: no click at its seam", worst < whole * 3 / 2);
    for (i = 0; i < 60u; i++) {                         /* START and LOOP turned under the note */
        int32_t m;
        cur.v[V_START] = (int16_t)(i * 37u % 100u);
        cur.v[V_LOOP] = (int16_t)(1u + i * 53u % 100u);
        host_render(buf, 1024);
        m = max_step(buf, 1024);
        w2 = m > w2 ? m : w2;
    }
    /* a jump of up to twice the peak (~200 times whole) is spread over ~1.5 ms: a slope, not a step */
    check("START and LOOP turned under a note: no click", w2 < whole * 4);
    w2 = 0;
    cur.v[V_START] = 0;
    for (i = 0; i < 1500u; i++) {                       /* LOOP alone: the voice often lands inside a new fade */
        int32_t m;
        cur.v[V_LOOP] = (int16_t)(4u + i * 7u % 13u);
        host_render(buf, 320);
        m = max_step(buf, 320);
        w2 = m > w2 ? m : w2;
    }
    check("LOOP turned while its seam plays: no click", w2 < whole * 4);
    quiet();
}

static double pitch_lo, pitch_hi;                       /* the range of the pitch over s seconds, in cents of f */
static void pitch_range(double f, double s)
{
    double t, c;
    pitch_lo = 1e9;
    pitch_hi = -1e9;
    for (t = 0; t < s; t += 2048.0 / FS) {
        host_render(buf, 2048);
        c = 1200 * log2(pitch(buf, 2048) / f);
        pitch_lo = c < pitch_lo ? c : pitch_lo;
        pitch_hi = c > pitch_hi ? c : pitch_hi;
    }
}
static double lvl_lo, lvl_hi;                           /* the range of the level over s seconds */
static void level_range(double s)
{
    double t, r;
    lvl_lo = 1e9;
    lvl_hi = 0;
    for (t = 0; t < s; t += 1024.0 / FS) {
        host_render(buf, 1024);
        r = rms(buf, 1024);
        lvl_lo = r < lvl_lo ? r : lvl_lo;
        lvl_hi = r > lvl_hi ? r : lvl_hi;
    }
}

static void lfo(void)
{
    int32_t base;
    uint32_t i, k, n, lo, hi;
    fresh();
    snappy();                                           /* HUM an octave up: 261.63 Hz */
    cur.v[V_LRATE] = 40;                                /* 0.02 Hz * 2^5 = 0.64 Hz */
    cur.v[V_LTARGET] = LT_PITCH;
    host_midi(0x90, 60, 100);
    host_render(buf, 4096);
    pitch_range(261.63, 2);
    check("LFO DEPTH 0: the pitch stands", pitch_hi - pitch_lo < 8);
    base = max_step(buf, 2048);
    cur.v[V_LDEPTH] = 50;                               /* a quarter of an octave each way */
    pitch_range(261.63, 4);
    check("LFO to PITCH, 50 %: 300 cents each way", fabs(pitch_hi - 300) < 20 && fabs(pitch_lo + 300) < 20);
    for (n = i = 0, k = snd.lfo_ph; i < FS * 10u / CTL; i++) {
        host_render(buf, CTL);
        n += snd.lfo_ph < k;
        k = snd.lfo_ph;
    }
    check("RATE: 0.64 Hz, six or seven periods in 10 s", n == 6u || n == 7u);
    cur.v[V_LTARGET] = LT_LEVEL;
    cur.v[V_LDEPTH] = 0;
    host_render(buf, 4096);
    level_range(2);
    check("LFO to LEVEL, 0 %: steady", lvl_lo > lvl_hi * 0.9);
    cur.v[V_LDEPTH] = 100;
    level_range(2);
    check("LFO to LEVEL, 100 %: down to silence and back", lvl_lo < lvl_hi * 0.05);
    cur.v[V_LTARGET] = LT_FILTER;
    cur.v[V_CUTOFF] = 30;
    level_range(4);
    check("LFO to FILTER: the hum opens and closes", lvl_lo < lvl_hi * 0.4);
    quiet();
    for (k = 0; k < 3u; k++) {                          /* every shape: its range, and no jump (saw-toothed code would) */
        int32_t last, st = 0, mn = 0, mx = 0;
        cur.v[V_LSHAPE] = (int16_t)k;
        cur.v[V_LRATE] = 48;                            /* 1.28 Hz: a full swing in 0.39 s, 540 blocks: ~190 a block */
        host_render(buf, CTL);
        last = snd.lfo;
        for (i = 0; i < 30u * FS / CTL; i++) {
            host_render(buf, CTL);
            st = abs(snd.lfo - last) > st ? abs(snd.lfo - last) : st;
            last = snd.lfo;
            mn = last < mn ? last : mn;
            mx = last > mx ? last : mx;
        }
        check(L_SHAPE[k], st < 260 && mn < -26000 && mx > 26000 && mn >= -32768 && mx <= 32767);
    }
    cur.v[V_LSHAPE] = 0;                                /* START: the region moves, the sound does not click */
    cur.v[V_CUTOFF] = 100;
    cur.v[V_LTARGET] = LT_START;
    cur.v[V_LRATE] = 72;
    cur.v[V_START] = 50;
    cur.v[V_LOOP] = 20;
    for (k = 0; k < 2u; k++) {
        int32_t m = 0;
        cur.v[V_MODE] = (int16_t)k;
        host_midi(0x90, 60, 100);
        lo = ~0u;
        hi = 0;
        for (i = 0; i < 400u; i++) {
            const voice_t *v = &snd.v[snd.newest];
            int32_t s;
            host_render(buf, 512);
            s = max_step(buf, 512);
            m = s > m ? s : m;
            lo = v->start < lo ? v->start : lo;
            hi = v->start > hi ? v->start : hi;
        }
        check(k ? "LFO to START, ping-pong: over the sample, no click" : "LFO to START, forward: over the sample, no click",
              lo < SMP[0].len / 10u && hi > SMP[0].len * 85u / 100u && m < base * 4);
        quiet();
    }
}

static double side_rms(uint32_t frames)                 /* left minus right */
{
    double s = 0;
    uint32_t i;
    for (i = 0; i < frames; i++)
        s += pow(buf[2u * i] - buf[2u * i + 1u], 2);
    return sqrt(s / frames);
}

static void chorus_test(void)
{
    double dry;
    int32_t st, m = 0;
    uint32_t i;
    fresh();
    snappy();
    cur_smp = 1;                                        /* NOISE */
    host_midi(0x90, 60, 100);
    host_render(buf, 4096);
    host_render(buf, 44032);
    dry = rms(buf, 44032);
    check("CHORUS 0: mono", side_rms(44032) == 0);
    cur.v[V_CHORUS] = 100;
    host_render(buf, 8192);
    host_render(buf, 44032);
    check("CHORUS 100: stereo", side_rms(44032) > dry * 0.3);
    check("... about as loud as without", rms(buf, 44032) > dry * 0.5 && rms(buf, 44032) < dry * 1.1);
    cur.v[V_WIDTH] = 0;
    host_render(buf, 8192);
    host_render(buf, 44032);
    check("WIDTH 0: mono again", side_rms(44032) <= 1.0);
    quiet();
    cur_smp = 0;                                        /* HUM: what is turned must not click */
    cur.v[V_WIDTH] = 100;
    cur.v[V_CHORUS] = 0;
    host_midi(0x90, 60, 100);
    host_render(buf, 8192);
    st = max_step(buf, 8192);
    for (i = 0; i < 300u; i++) {
        int32_t s;
        cur.v[V_CHORUS] = (int16_t)(i * 37u % 101u);
        cur.v[V_CRATE] = (int16_t)(i * 29u % 73u);
        cur.v[V_CDEPTH] = (int16_t)(i * 53u % 101u);
        cur.v[V_WIDTH] = (int16_t)(i * 71u % 101u);
        host_render(buf, 512);
        s = max_step(buf, 512);
        m = s > m ? s : m;
    }
    check("the chorus's knobs turned under a note: no click", m < st * 2);
    cur.v[V_CHORUS] = 100;                              /* fast and deep: the detuning stays small */
    cur.v[V_CRATE] = 72;
    cur.v[V_CDEPTH] = 100;
    {
        int32_t prev, most = 0;
        host_render(buf, 8192);
        for (i = 0, prev = snd.cho_dl; i < 2000u; i++) {
            host_render(buf, CTL);
            most = abs(snd.cho_dl - prev) > most ? abs(snd.cho_dl - prev) : most;
            prev = snd.cho_dl;
        }
        check("RATE and DEPTH at their most: 2..3.3 % of detuning", most > 0.02 * 256 * CTL && most < 0.033 * 256 * CTL);
    }
    fm1_in.notes = 0;
    host_midi(0x80, 60, 0);
    host_render(buf, 2048);
    host_render(buf, 1024);
    check("released: the chorus ends in exact silence", peak(buf, 1024) == 0);
    host_midi(0x90, 60, 100);
    host_render(buf, 4096);
    app_audio_stop();
    host_render(buf, 1024);
    check("app_audio_stop: the chorus silent at once too", peak(buf, 1024) == 0);
}

static void scales(void)
{
    static const uint8_t MAJ[7] = {0, 2, 4, 5, 7, 9, 11};
    uint32_t s, r, i, j;
    int ok = 1;
    int32_t n;
    fresh();
    snappy();
    for (s = 0; s < 5u; s++)
        for (r = 0; r < 12u; r++)
            for (n = 0; n < 128; n++) {
                int32_t q;
                cur.v[V_SCALE] = (int16_t)s;
                cur.v[V_ROOT] = (int16_t)r;
                q = scale_note(n);
                ok &= q >= 0 && ((SCALE[s] >> ((uint32_t)(q + 12 - (int32_t)r) % 12u)) & 1u) && (q <= n ? n - q < 3 : n < 3);
                ok &= s || q == n;
            }
    check("every scale and root: a key gives a scale note at or just below it", ok);
    cur.v[V_SCALE] = 1;                                 /* D major */
    cur.v[V_ROOT] = 2;
    ok = 1;
    for (i = 0; i < 27u; i++) {
        uint32_t in = 0;
        fm1_in.notes = 1u << i;
        host_render(buf, 1024);
        for (j = 0; j < 7u; j++)
            in |= (snd.v[snd.newest].note + 10u) % 12u == MAJ[j];
        ok &= in && gates() == 1u;
        fm1_in.notes = 0;
        host_render(buf, 1024);
        ok &= gates() == 0u;
    }
    check("D major on the keys: only its notes, each one ends", ok);
    fm1_in.notes = 1u << 1;                             /* F# and G: 54, 55; G# (56) gives G too */
    host_render(buf, 64);
    fm1_in.notes = 1u << 2;
    host_render(buf, 64);
    fm1_in.notes = 1u << 2 | 1u << 3;
    host_render(buf, 1024);
    check("two keys on one note: one voice", gates() == 1u && snd.v[snd.newest].note == 55u);
    fm1_in.notes = 1u << 3;
    host_render(buf, 1024);
    check("... that goes on until the last one is up", gates() == 1u);
    fm1_in.notes = 0;
    host_render(buf, 1024);
    check("... and ends then", gates() == 0u);
    host_midi(0x90, 56, 100);
    host_render(buf, 64);
    check("MIDI notes play as sent", snd.v[snd.newest].note == 56u);
    host_midi(0x80, 56, 0);
    go(PG_SEQ);
    press(B_REC);
    key(3);
    check("step entry stores what sounded", cur.step[0].n == 1u && cur.step[0].note[0] == 55u);
}

/* run the sequencer s seconds a block at a time and note when its number of gated voices changes */
#define EV_MAX 200u
static struct { double t; uint32_t n, id; } ev[EV_MAX];
static uint32_t evs;
static void watch(double s)
{
    uint32_t i, b, last_n = ~0u, last_id = 0;
    evs = 0;
    for (b = 0; b < s * FS / CTL; b++) {
        uint32_t n = 0, id = 0;                         /* id: the youngest of them (a new note on the same count) */
        host_render(buf, CTL);
        for (i = 0; i < NVOICE; i++)
            if (snd.v[i].on && snd.v[i].gate && snd.v[i].src == SRC_SEQ) {
                n++;
                id = snd.v[i].age > id ? snd.v[i].age : id;
            }
        if ((n != last_n || id != last_id) && evs < EV_MAX) {
            ev[evs].t = (double)b * CTL / FS;
            ev[evs].n = n;
            ev[evs++].id = id;
        }
        last_n = n;
        last_id = id;
    }
}
static int at(uint32_t i, double t, uint32_t n) { return i < evs && fabs(ev[i].t - t) < 0.0016 && ev[i].n == n; }

static void put(uint32_t i, uint32_t type, uint32_t n)   /* a step: n notes from C4 */
{
    static const uint8_t C[4] = {60, 64, 67, 71};
    cur.step[i].type = (uint8_t)type;
    cur.step[i].n = (uint8_t)n;
    memcpy(cur.step[i].note, C, 4);
}
static void pattern(uint32_t len)                       /* an empty one: 120 BPM (0.125 s a step), gate 50, no swing */
{
    fresh();
    snappy();
    cur.v[V_TEMPO] = 120;
    cur.v[V_GATE] = 50;
    cur.v[V_LENGTH] = (int16_t)len;
    cur.x[X_TON] = 0;
}

static void sequencer(void)
{
    uint32_t i, k;
    int ok;
    pattern(16);
    put(0, ST_NOTE, 1);
    put(2, ST_NOTE, 4);
    put(3, ST_NOTE, 2);
    press(B_PLAY);
    watch(2.2);
    check("PLAY: step 1 at once, off after its gate", at(0, 0, 1) && at(1, 0.0625, 0));
    check("a chord of four on step 3, two notes on step 4", at(2, 0.25, 4) && at(3, 0.3125, 0) && at(4, 0.375, 2));
    check("rests stay silent until the pattern comes round", at(6, 2.0, 1));
    press(B_PLAY);
    host_render(buf, 2048);
    check("stop: its notes end, silence", gates() == 0u && peak(buf + 2u * 1024u, 1024) == 0);

    pattern(4);                                         /* ties */
    put(0, ST_NOTE, 3);
    put(1, ST_TIE, 0);
    put(2, ST_TIE, 0);
    press(B_PLAY);
    watch(0.6);
    check("ties: one chord held through two more steps, off at the last one's gate", at(0, 0, 3) && at(1, 0.3125, 0) && at(2, 0.5, 3));
    pattern(2);
    put(0, ST_NOTE, 2);
    put(1, ST_TIE, 0);
    press(B_PLAY);
    watch(0.15);                                        /* (the tie's gate ends at 0.19 s) */
    i = gates();
    press(B_PLAY);
    host_render(buf, 2048);
    check("stop in the middle of a tie: silence", i == 2u && gates() == 0u && peak(buf + 2u * 1024u, 1024) == 0);
    pattern(2);
    put(0, ST_TIE, 0);
    put(1, ST_NOTE, 1);
    press(B_PLAY);
    watch(0.6);
    check("a tie first: silent, then held over the pattern's end", at(0, 0, 0) && at(1, 0.125, 1) && at(2, 0.3125, 0) && at(3, 0.375, 1));
    pattern(3);
    put(0, ST_TIE, 0);
    put(1, ST_REST, 0);
    put(2, ST_TIE, 0);
    press(B_PLAY);
    watch(1);
    check("ties with nothing to hold: silent", evs == 1u && at(0, 0, 0));

    pattern(1);                                         /* gate */
    put(0, ST_NOTE, 1);
    cur.v[V_GATE] = 100;
    press(B_PLAY);
    watch(0.95);
    for (ok = evs == 8u, i = 0; i < evs; i++)
        ok &= at(i, i * 0.125, 1);
    check("GATE 100: a new note every step, no gap", ok);
    cur.v[V_GATE] = 5;
    press(B_PLAY);
    host_render(buf, CTL);
    press(B_PLAY);
    watch(0.2);
    check("GATE 5: short notes", at(0, 0, 1) && at(1, 0.00625, 0) && at(2, 0.125, 1));

    for (k = 0; k < 2u; k++) {                          /* swing, also with an odd length */
        pattern(k ? 3 : 16);
        for (i = 0; i < 16u; i++)
            put(i, ST_NOTE, 1);
        cur.v[V_GATE] = 100;
        cur.v[V_SWING] = 66;
        press(B_PLAY);
        watch(3.95);
        for (ok = evs == 32u, i = 0; i < evs; i++)
            ok &= at(i, (i / 2u) * 0.25 + (i & 1u) * 0.165, 1);
        check(k ? "SWING 66 with three steps: the pairs keep the tempo" : "SWING 66: every second step late, the pairs in time", ok);
    }
    pattern(16);
    for (i = 0; i < 16u; i++)
        put(i, ST_NOTE, 1);
    cur.v[V_TEMPO] = 97;
    cur.v[V_GATE] = 100;
    press(B_PLAY);
    watch(20);
    check("97 BPM: no drift after 20 s", evs == 130u && at(129, 129 * 15.0 / 97, 1));

    pattern(4);                                         /* with the keys and HOLD */
    put(0, ST_NOTE, 1);
    snd.hold = 1;
    fm1_in.notes = 1u << 7;                             /* C4, the step's own note */
    host_render(buf, 1024);
    fm1_in.notes = 0;
    host_render(buf, 1024);
    press(B_PLAY);
    watch(1.2);
    check("a step on a latched note: both sound", at(0, 0, 1) && gates() >= 1u);
    host_render(buf, FS / 8u / CTL * CTL);
    for (k = i = 0; i < NVOICE; i++)
        k += snd.v[i].on && snd.v[i].latched && snd.v[i].src == SRC_KEY;
    check("... HOLD keeps the key's note and never the step's", k == 1u && gates() <= 2u);
    fm1_in.notes = 1u << 3;
    host_render(buf, 1024);
    press(B_PLAY);
    host_render(buf, 1024);
    check("stop leaves the played notes alone", gates() == 2u);
    fm1_in.notes = 0;

    pattern(16);                                        /* the main loop's side */
    for (i = 0; i < 16u; i++)
        put(i, ST_NOTE, 4);
    press(B_PLAY);
    watch(1.5);
    turn(EN_PRESET, 1);
    host_render(buf, CTL);
    check("another preset while it plays: this one has no pattern, TURING goes on", seq.run && cur.x[X_TON] && gates() == 1u);
    cur.x[X_TON] = 0;
    host_render(buf, 32768);
    check("... TURING off: its empty pattern, silent", seq.run && gates() == 0u);
    pattern(16);
    for (i = 0; i < 16u; i++)
        put(i, ST_NOTE, 4);
    press(B_PLAY);
    watch(1.6);
    cur.v[V_LENGTH] = 2;
    watch(0.5);
    check("LENGTH turned down past the playhead: back inside", seq.step < 2u);
    app_audio_stop();
    host_render(buf, FS / CTL * CTL);
    check("app_audio_stop: the sequencer stops too", !seq.run && peak(buf, FS / CTL * CTL) == 0);

    fresh();                                            /* played in and played back, through the panel alone */
    snappy();
    go(PG_SEQ);
    press(B_REC);
    key(7);
    key(11);
    press(B_REC);
    press(B_SAVE);
    press(B_SAVE);
    power_cycle();
    press(B_PLAY);
    watch(0.3);
    check("played in, saved, power-cycled, played back", ev[0].n == 1u && cur.step[0].note[0] == 60u && cur.step[1].note[0] == 64u && evs >= 3u);
    press(B_SEQ);
    shot("seq_notes");
}

static void load(void)                                  /* more work than the chip can do (sound.c load_guard) */
{
    uint32_t i, n;
    int32_t st, m = 0;
    fresh();
    snappy();
    for (i = 0; i < 8u; i++)
        host_midi(0x90, 48 + (int)i, 100);
    host_render(buf, 8192);
    st = max_step(buf, 8192);
    audio_cpu_q8 = 215;                                 /* 84 % */
    host_render(buf, 32768);
    check("load at 84 %: every voice stays", gates() == 8u && snd.shed == 0u);
    audio_cpu_q8 = 225;                                 /* 88 % */
    for (i = 0; i < 16u; i++) {
        int32_t s;
        host_render(buf, 256);                          /* 5.8 ms */
        s = max_step(buf, 256);
        m = s > m ? s : m;
    }
    check("load at 88 %: voices go one by one, no click", gates() == 6u && snd.shed == 2u && m < st * 2);
    for (i = n = 0; i < NVOICE; i++)
        n |= snd.v[i].on ? 1u << (snd.v[i].note - 48u) : 0u;
    check("... the oldest first", n == 0xFCu);
    press(B_GLO);
    fm1_ms += 600u;
    host_frame();
    check("GLOBAL shows load, voices and cuts", (ui.load & 255u) == 87u && (ui.load >> 8 & 255u) == 6u && ui.load >> 16 == 2u);
    shot("glo_load");
    host_render(buf, 32768);
    check("... down to none if it must: silence, no crash", gates() == 0u && snd.shed == 8u);
    audio_cpu_q8 = 40;
    host_midi(0x90, 60, 100);
    host_render(buf, 8192);
    check("the load gone: notes play again", gates() == 1u && snd.shed == 8u);
    audio_cpu_q8 = 0;
}

/* GRAIN: HUM (130.81 Hz at C3, smooth) unless a check needs noise; 80 ms, two at a time, no spread, standing still */
static void cloud(void)
{
    fresh();
    snappy();
    cur.v[V_MODE] = MODE_GRAIN;
    cur.v[V_GSIZE] = 32;
    cur.v[V_GDENS] = 24;
    cur.v[V_GSPREAD] = 0;
    cur.v[V_GSCAN] = 0;
}
static uint32_t grains_on(const voice_t *v)
{
    uint32_t i, n = 0;
    for (i = 0; i < NGRAIN; i++)
        n += v->g[i].left != 0;
    return n;
}

static void grains(void)
{
    static int32_t plain[2 * 44032];
    const voice_t *v = &snd.v[0];
    double err = 0, sum = 0, t0, r;
    int32_t st, m = 0, lo, hi, p0;
    uint32_t i, k, most;
    int ok;
    fresh();                                            /* two overlapping windows add up to one: at the root and SCAN 100 */
    snappy();                                           /* the grains rebuild the sample itself */
    host_midi(0x90, 48, 100);
    host_render(plain, 44032);
    st = max_step(plain, 44032);
    cloud();
    cur.v[V_GSCAN] = 100;
    host_midi(0x90, 48, 100);
    host_render(buf, 44032);
    for (i = 2 * 8192; i < 2 * 36000; i++) {           /* (before the end of HUM: grains there lie inside it) */
        err += pow(buf[i] - plain[i], 2);
        sum += pow(plain[i], 2);
    }
    check("two at a time, SCAN 100, at the root: the sample itself", sqrt(err / sum) < 0.003);

    for (k = 0, ok = 1; k < 3u; k++) {                  /* the pitch from the note, the way through the sample not */
        static const uint8_t NOTE[3] = {36, 60, 72};
        double f = 130.81 * pow(2, ((int)NOTE[k] - 48) / 12.0);
        cloud();
        cur.v[V_GSCAN] = 50;
        cur.v[V_GSIZE] = 44;
        host_midi(0x90, NOTE[k], 100);
        host_render(buf, 4096);
        p0 = v->pos;
        host_render(buf, 22048);
        ok &= abs(v->pos - p0 - 22048 / 4) < 40;
        ok &= tone_at(buf, 22048, f) > 3 * tone_at(buf, 22048, f * 1.26) && tone_at(buf, 22048, f) > 3 * tone_at(buf, 22048, f / 1.26);
    }
    check("three octaves: each its pitch, all at SCAN's speed", ok);

    cloud();
    cur.v[V_START] = 40;
    host_midi(0x90, 60, 100);
    host_render(buf, 88064 / 2);
    check("SCAN 0: it stands at START", v->pos == (int32_t)v->start && v->start > 0u && rms(buf + 2 * 40000, 4000) > 100);
    cur.v[V_START] = 70;
    host_render(buf, CTL);
    check("... and goes with START", v->pos == (int32_t)v->start && v->start > SMP[0].len * 69u / 100u);
    cur.v[V_GSCAN] = -100;
    cur.v[V_LOOP] = 50;
    lo = 1 << 30;
    hi = 0;
    for (i = 0; i < 4000u; i++) {
        host_render(buf, CTL);
        lo = v->pos < lo ? v->pos : lo;
        hi = v->pos > hi ? v->pos : hi;
    }
    check("SCAN -100: backwards, round and round in the region",
          lo >= (int32_t)v->start && lo < (int32_t)v->start + 40 && hi < (int32_t)v->end && hi > (int32_t)v->end - 40);

    cloud();                                            /* DENSITY */
    cur.v[V_GDENS] = 0;                                 /* a quarter: 80 ms of every 320 */
    host_midi(0x90, 60, 100);
    host_render(buf, 1024);
    for (i = k = 0; i < 2000u; i++) {
        host_render(buf, CTL);
        k += grains_on(v) != 0u;
    }
    check("DENSITY 0.25: sounding a quarter of the time", k > 420u && k < 580u);
    cur.v[V_GDENS] = 32;
    host_render(buf, 32768);
    for (i = k = most = 0; i < 2000u; i++) {
        host_render(buf, CTL);
        k += grains_on(v);
        most = grains_on(v) > most ? grains_on(v) : most;
    }
    check("DENSITY 4: four at a time", k > 7600u && k < 8400u && most <= NGRAIN);

    cloud();                                            /* SPREAD: where they begin, and when */
    cur.v[V_START] = 50;
    cur.v[V_LOOP] = 1;
    for (k = 0; k < 2u; k++) {
        cur.v[V_GSPREAD] = k ? 100 : 0;
        host_midi(0x90, 48, 100);
        host_render(buf, 8192);
        lo = 1 << 30;
        hi = 0;
        for (i = 0; i < 6000u; i++) {
            host_render(buf, CTL);
            for (m = 0; m < (int32_t)NGRAIN; m++)
                if (v->g[m].left) {
                    p0 = (int32_t)(v->g[m].d - SMP[0].d);
                    lo = p0 < lo ? p0 : lo;
                    hi = p0 > hi ? p0 : hi;
                }
        }
        if (!k)
            check("SPREAD 0: all at one place", hi - lo < 2000);
        quiet();
    }
    for (k = 0; k < 2u; k++) {                          /* v->next jumps up by the gap when a grain begins */
        cloud();
        cur.v[V_GSPREAD] = k ? 100 : 0;
        host_midi(0x90, 48, 100);
        host_render(buf, 4096);
        for (p0 = v->next, m = 1 << 30, st = 0, i = 0; i < 4000u; i++) {
            host_render(buf, CTL);
            if (v->next > p0) {
                m = v->next < m ? v->next : m;
                st = v->next > st ? v->next : st;
            }
            p0 = v->next;
        }
        check(k ? "... and uneven in time" : "SPREAD 0: evenly in time", k ? st > 2 * m : st - m <= (int32_t)CTL);
    }
    st = max_step(plain, 44032);
    check("SPREAD 100: over the whole sample", lo < (int32_t)SMP[0].len / 10 && hi > (int32_t)SMP[0].len * 9 / 10);

    cloud();                                            /* what is turned must not click; nor modes and notes */
    host_midi(0x90, 48, 100);
    host_render(buf, 8192);
    for (m = 0, i = 0; i < 600u; i++) {
        int32_t s;
        cur.v[V_GSIZE] = (int16_t)(20u + i * 37u % 33u);
        cur.v[V_GDENS] = (int16_t)(i * 29u % 33u);
        cur.v[V_GSPREAD] = (int16_t)(i * 53u % 101u);
        cur.v[V_GSCAN] = (int16_t)(i * 71u % 201u) - 100;
        cur.v[V_START] = (int16_t)(i * 31u % 100u);
        cur.v[V_LOOP] = (int16_t)(1u + i * 43u % 100u);
        host_render(buf, 512);
        s = max_step(buf, 512);
        m = s > m ? s : m;
    }
    check("every grain knob turned under a note: no click", m < st * 3);
    for (m = 0, i = 0; i < 100u; i++) {
        int32_t s;
        cur.v[V_MODE] = i & 1u ? MODE_GRAIN : (int16_t)(i / 2u % 2u);
        host_render(buf, 1024);
        s = max_step(buf, 1024);
        m = s > m ? s : m;
    }
    check("into GRAIN and out under a note: no click", m < st * 4);
    cur.v[V_MODE] = MODE_GRAIN;
    host_midi(0x80, 48, 0);
    host_render(buf, 2048);
    host_render(buf, 1024);
    check("released: exact silence", peak(buf, 1024) == 0);

    for (k = 0, ok = 1; k < SMP_N; k++)                 /* every sample, the ends of size, pitch, density (ASan watches) */
        for (i = 0; i < 24u; i++) {
            static const uint8_t NOTE[3] = {0, 60, 127};
            cur_smp = (uint8_t)k;
            cur.v[V_GSIZE] = i & 1u ? 52 : 0;
            cur.v[V_GDENS] = i & 2u ? 32 : 8;
            cur.v[V_START] = i & 4u ? 99 : 0;
            cur.v[V_LOOP] = 100;
            cur.v[V_GSPREAD] = 100;
            cur.v[V_GSCAN] = i & 1u ? -100 : 100;
            host_midi(0x90, NOTE[i / 8u], 127);
            host_render(buf, 24000);
            ok &= rms(buf, 24000) > 1.0;
            host_midi(0x80, NOTE[i / 8u], 0);
            host_render(buf, 2048);
            for (m = 0; m < (int32_t)NVOICE; m++)
                ok &= !snd.v[m].on;
        }
    check("every sample at every extreme: sounds, ends", ok);

    cloud();
    cur_smp = 4;                                        /* the first recording, short: grains longer than it */
    cur.v[V_GSIZE] = 52;
    host_midi(0x90, 60, 100);
    host_render(buf, 1024);
    cur.v[V_START] = 99;
    host_render(buf, 8192);
    for (lo = 1 << 30, hi = 0, i = 0; i < 500u; i++) {
        host_render(buf, CTL);
        for (k = 0; k < NGRAIN; k++)
            if (v->g[k].left) {
                p0 = (int32_t)(v->g[k].d - SMP[4].d);
                lo = p0 < lo ? p0 : lo;
                hi = p0 > hi ? p0 : hi;
            }
    }
    check("a short recording: START moves its grains, all inside it", lo >= (int32_t)SMP[4].len / 2 - 8 && hi < (int32_t)SMP[4].len);
    quiet();

    cloud();                                            /* louder clouds are not much louder */
    cur.v[V_GSPREAD] = 60;
    cur_smp = 1;
    host_midi(0x90, 60, 100);
    host_render(buf, 44032);
    t0 = rms(buf + 2 * 8192, 32768);
    cur.v[V_GDENS] = 32;
    host_render(buf, 44032);
    r = rms(buf + 2 * 8192, 32768) / t0;
    check("DENSITY 2 to 4: about as loud", r > 0.8 && r < 1.3);

    fresh();                                            /* the page */
    press(B_HOME);
    check("HOME again in another mode: HOME", ui.page == PG_HOME);
    turn(EN_ALGO, -1);
    check("ALGORITHM: GRAIN", cur.v[V_MODE] == MODE_GRAIN);
    press(B_HOME);
    check("HOME again: the grains", ui.page == PG_GRAIN && ink_rows(28, 148) > 40u);
    for (i = 0, ok = 1; i < 4u; i++) {
        int16_t was = cur.v[V_GSIZE + i];
        host_blits = 0;
        turn(EN_K1 + i, 1);
        ok &= cur.v[V_GSIZE + i] == was + 1 && host_blits;
    }
    check("... its four knobs", ok);
    fm1_in.notes = 1u << 7;
    cur.v[V_GDENS] = 32;
    cur.v[V_START] = 40;
    cur.v[V_LOOP] = 20;
    host_render(buf, 32768);
    fm1_ms += 100u;
    host_frame();
    check("... the grains under the waveform", ink_rows(148, 156) == 8u);
    shot("grain");
    fm1_in.notes = 0;
    for (i = 0; i < 4u; i++)
        for (k = 0; k <= 200u; k++) {                   /* (the layout lint: every value) */
            const param_t *p = &PARAM[V_GSIZE + i];
            cur.v[V_GSIZE + i] = (int16_t)clampi(p->lo + (int32_t)k, p->lo, p->hi);
            host_frame();
        }
    check("... laid out at every value", host_clipped == 0u);
    press(B_SAVE);
    press(B_HOME);
    check("SAVE cancelled: back to the grains", ui.page == PG_GRAIN);
    press(B_HOME);
    check("HOME: back", ui.page == PG_HOME);
    press(B_HOME);
    turn(EN_ALGO, 1);
    check("another mode: the page closes", ui.page == PG_HOME && cur.v[V_MODE] == MODE_FORWARD);

    fresh();                                            /* a preset from before the grains */
    cur.version = 1;
    cur.v[V_GSIZE] = cur.v[V_GSPREAD] = cur.v[V_GDENS] = cur.v[V_GSCAN] = 0;
    cur.v[V_CUTOFF] = 33;
    preset_save(3);
    preset_load(3);
    check("an older preset: its values kept, the grains at their defaults",
          cur.v[V_CUTOFF] == 33 && cur.v[V_GSIZE] == 36 && cur.v[V_GDENS] == 28 && cur.v[V_GSPREAD] == 15 && cur.v[V_GSCAN] == 10);
    cur.v[V_GSCAN] = -40;
    preset_save(3);
    preset_load(3);
    check("... and stored from then on", cur.v[V_GSCAN] == -40);
}

static uint32_t crossings(void)                         /* of the LFO drawing with the middle of the screen */
{
    uint32_t x, y, n = 0;
    int was = 0;
    for (x = 6; x < 232u; x++) {
        int up = 0, down = 0;
        for (y = 48; y < 144u; y++)
            if (host_fb[y * 240u + x] == T_THEME) {
                up |= y < 90u;
                down |= y > 106u;
            }
        if (up != down) {
            n += was && was != (up ? 1 : 2);
            was = up ? 1 : 2;
        }
    }
    return n;
}

static void lfo_curve(void)
{
    static uint16_t last[240 * 240];
    uint32_t n[3], i, r;
    int ok = 1;
    fresh();
    cur.v[V_LDEPTH] = 100;
    press(B_LFO);
    for (r = 0; r <= 72u; r++) {
        cur.v[V_LRATE] = (int16_t)r;
        host_frame();
        ok &= !r || memcmp(last + 28 * 240, host_fb + 28 * 240, 120 * 240 * 2) != 0;
        memcpy(last, host_fb, sizeof last);
    }
    check("LFO: every step of RATE changes the curve", ok);
    for (i = 0; i < 3u; i++) {
        cur.v[V_LRATE] = (int16_t)(i * 36u);
        host_frame();
        n[i] = crossings();
        shot(i == 0 ? "lfo_slow" : i == 1 ? "lfo_mid" : "lfo_fast");
    }
    check("... slow: half a wave; fast: twelve", n[0] <= 1u && n[1] >= 5u && n[1] <= 11u && n[2] >= 22u && n[2] <= 25u);
}

static double side_db(uint32_t frames)                  /* how much louder the right side is than the left */
{
    double l = 1e-9, r = 1e-9;
    uint32_t i;
    for (i = 0; i < frames; i++) {
        l += pow(buf[2u * i], 2);
        r += pow(buf[2u * i + 1u], 2);
    }
    return 10 * log10(r / l);
}

static void tap(uint32_t note)                          /* one note, heard alone; buf holds it */
{
    quiet();
    host_midi(0x90, note, 100);
    host_render(buf, 2048);
    host_render(buf, 8192);
    host_midi(0x80, note, 0);
}

static int32_t side_step(const int32_t *b, uint32_t frames)      /* max_step of right minus left */
{
    int32_t m = 0, d;
    uint32_t i;
    for (i = 1; i < frames; i++) {
        d = abs(b[2u * i + 1u] - b[2u * i] - b[2u * i - 1u] + b[2u * i - 2u]);
        m = d > m ? d : m;
    }
    return m;
}

static void stereo(void)
{
    static int32_t was[2 * 44032];
    static const int16_t SP[3] = {30, 50, 100};
    static const double DB[3] = {3.7, 6.3, 15.1};
    double d, far, near, last, low;
    int32_t base, m = 0, lo, hi, a, b;
    uint32_t i, k;
    int ok, both;
    fresh();
    snappy();
    for (i = 0; i < 3u; i++) {                          /* 24 notes one by one */
        cur.x[X_SSPREAD] = SP[i];
        for (far = 0, near = 99, last = 0, ok = 1, k = 0; k < 24u; k++) {
            tap(60);
            d = side_db(8192);
            ok &= last * d <= 0;                        /* the sides in turn */
            last = d;
            far = fabs(d) > far ? fabs(d) : far;
            near = fabs(d) < near ? fabs(d) : near;
        }
        printf("  SPREAD %d: %.1f .. %.1f dB\n", SP[i], near, far);
        check("SPREAD: note by note the other side, near and far, as far as it says", ok && far > DB[i] * 0.8 && far < DB[i] + 0.2 && near > DB[i] * 0.25 && near < DB[i] * 0.6);
    }
    for (low = 0, k = 0; k < 12u; k++) {
        tap(24);
        low = fabs(side_db(8192)) > low ? fabs(side_db(8192)) : low;
    }
    check("low notes stay near the middle", low > 1 && low < 4);
    for (k = 0; k < 2u; k++) {                          /* the two sides together: the same, whatever SPREAD (and chorus) */
        fresh();
        snappy();
        cur.v[V_CHORUS] = 60;
        cur.x[X_SSPREAD] = k ? 100 : 0;
        app_audio_stop();                               /* (the chorus's line empty both times) */
        host_render(buf, CTL);
        for (i = 0; i < 4u; i++)
            host_midi(0x90, 48 + 7 * i, 100);
        host_render(k ? buf : was, 44032);
    }
    for (a = 0, i = 0; i < 44032u; i++) {
        b = abs(buf[2u * i] + buf[2u * i + 1u] - was[2u * i] - was[2u * i + 1u]);
        a = b > a ? b : a;
    }
    printf("  in mono: %d of 32767 off at most, peak %d\n", a, peak(was, 44032));
    check("in mono it is what it was", a <= 4 && side_rms(44032) > 50);
    quiet();
    cur.v[V_CHORUS] = 0;
    for (k = 0; k < 8u; k++)
        host_midi(0x90, 48 + k, 100);
    host_render(buf, CTL);
    for (a = b = 0, ok = 1, k = 0; k < NVOICE; k++) {
        a += snd.v[k].pan > 0;
        b += snd.v[k].pan;
        ok &= snd.v[k].pan != 0;
    }
    check("a chord of eight: four on each side", ok && a == 4 && abs(b) < PAN_MOST * 3 / 2);
    /* the LFO's PAN */
    fresh();
    snappy();
    cur.v[V_LTARGET] = LT_PAN;
    cur.v[V_LRATE] = 48;
    cur.v[V_LDEPTH] = 100;
    host_midi(0x90, 60, 100);
    host_midi(0x90, 64, 100);
    for (lo = hi = 0, both = 1, i = 0; i < 2u * FS / CTL; i++) {
        host_render(buf, CTL);
        a = snd.v[0].pan;
        b = snd.v[1].pan;
        lo = a < lo ? a : lo;
        hi = a > hi ? a : hi;
        both &= a == -b;
    }
    check("LFO to PAN: from side to side, two notes against each other", lo < -PAN_MOST * 9 / 10 && hi > PAN_MOST * 9 / 10 && lo >= -PAN_MOST && hi <= PAN_MOST && both);
    cur.v[V_LDEPTH] = 10;
    cur.x[X_SSPREAD] = 30;
    fm1_in.notes = 0;
    quiet();
    host_midi(0x90, 60, 100);
    for (lo = 99999, hi = -99999, i = 0; i < 2u * FS / CTL; i++) {
        host_render(buf, CTL);
        a = snd.v[snd.newest].pan;
        lo = a < lo ? a : lo;
        hi = a > hi ? a : hi;
    }
    check("... with SPREAD: a little, around the note's own place", hi - lo > PAN_MOST / 6 && hi - lo < PAN_MOST / 4 && lo + hi != 0 && abs(lo + hi) > PAN_MOST / 10);
    /* nothing clicks: a low hum (65 Hz), of which only what differs between the sides is looked at */
    fresh();
    snappy();
    cur.v[V_LTARGET] = LT_PAN;
    cur.x[X_SSPREAD] = 100;
    host_midi(0x90, 36, 127);
    host_midi(0x90, 36, 127);
    host_render(buf, 8192);
    base = side_step(buf, 8192);
    for (i = 0; i < 300u; i++) {
        cur.x[X_SSPREAD] = (int16_t)(i & 1u ? 100 : 0);
        host_render(buf, 544 + 32 * (i % 7u));
        a = side_step(buf, 544 + 32 * (i % 7u));
        m = a > m ? a : m;
    }
    printf("  SPREAD all the way: steps of %d, %d standing\n", m, base);
    check("SPREAD from end to end under a note: no click", m < base * 3 / 2);
    cur.x[X_SSPREAD] = 100;
    for (i = 0; i < 16u; i++) {                         /* (nine notes held in turn: the ninth always takes one) */
        host_midi(0x90, 28 + i % 9u, i % 9u ? 1 : 127);
        host_render(buf, 1504);
    }
    for (m = 0, i = 0; i < 90u; i++) {                  /* stolen at many places of its wave, left and right */
        host_render(buf, 64);
        host_midi(0x90, 28 + (16u + i) % 9u, (16u + i) % 9u ? 1 : 127);      /* (one loud among quiet ones) */
        host_render(buf + 128, 1504);
        a = side_step(buf, 1568);
        m = a > m ? a : m;
    }
    printf("  stolen: steps of %d\n", m);
    check("a stolen voice: no click between the sides", m < base * 3);
    quiet();
    cur.v[V_MODE] = MODE_ONESHOT;
    for (m = 0, i = 0; i < 12u; i++) {                  /* a one shot cut by LOOP in the middle of its wave */
        cur.v[V_LOOP] = (int16_t)(20 + i);
        host_midi(0x90, 36, 127);
        for (k = 0; k < 60u && snd.v[snd.newest].on; k++) {
            host_render(buf, 2048);
            a = side_step(buf, 2048);
            m = a > m ? a : m;
        }
        host_render(buf, 2048);
    }
    printf("  one shots: steps of %d\n", m);
    check("the end of a one shot: no click between the sides", m < base * 3 && k < 60u);
    cur.v[V_LOOP] = 100;
    cur.v[V_MODE] = MODE_FORWARD;
    host_midi(0x90, 36, 127);
    host_render(buf, 2048);
    quiet();
    host_render(buf, 8192);
    check("let go: both sides end in exact silence", peak(buf + 8192, 4096) == 0 && !snd.declick_s);
    cur.v[V_MODE] = MODE_ONESHOT;
    host_midi(0x90, 72, 100);
    for (i = 0; i < 20u; i++)
        host_render(buf, 44032);
    check("a one shot, too", peak(buf, 44032) == 0 && !snd.declick_s);
    host_midi(0x90, 60, 100);
    host_render(buf, 1024);
    app_audio_stop();
    host_render(buf, 1024);
    check("app_audio_stop: silent at once", peak(buf, 1024) == 0);
    /* the page */
    fresh();
    turn(EN_ALGO, 0);
    go(PG_STEREO);
    turn(EN_K1, 60);
    check("STEREO: KNOB 1 is SPREAD", cur.x[X_SSPREAD] == 60 && dirty);
    for (i = 0; i < 5u; i++)
        host_midi(0x90, 55 + 4 * i, 100);
    for (i = k = 0; i < 125u; i++) {
        host_render(buf, 704);
        host_frame();
        k += host_blits != 0u;
    }
    check("... voices that stand still: nothing drawn again", k <= 2u);
    shot("stereo");
    cur.v[V_LTARGET] = LT_PAN;
    cur.v[V_LDEPTH] = 60;
    cur.v[V_LRATE] = 32;
    for (i = k = 0; i < 125u; i++) {
        host_render(buf, 704);
        host_frame();
        k += host_blits != 0u;
    }
    check("... moved by the LFO: a few times a second", k >= 8u && k <= 20u);
    shot("stereo_lfo");
    go(PG_LFO);
    check("LFO page: PAN needs no GRAIN mode", ink_rows(28, 40) > 0u && cur.v[V_MODE] != MODE_GRAIN);
    shot("lfo_pan");
    ui.slot = 4;
    cur.x[X_SSPREAD] = 47;
    preset_save(4);
    power_cycle();
    preset_load(4);
    check("saved and there after power-on", cur.x[X_SSPREAD] == 47 && cur.v[V_LTARGET] == LT_PAN);
    {
        preset_t p;                                     /* one stored by 1.0: nothing where SPREAD is */
        preset_default(&p, 0);
        p.x[X_TCHANCE] = 64;
        for (i = X_SSPREAD; i < X_MAX; i++)
            p.x[i] = 0;
        store_save(5, APP_ID, &p, sizeof p);
        preset_load(5);
        check("a preset saved by 1.0: in the middle, the rest kept", !cur.x[X_SSPREAD] && cur.x[X_TCHANCE] == 64);
    }
    fresh();
}

static void grain_lfo(void)
{
    static const uint8_t V[4] = {V_GSIZE, V_GDENS, V_GSPREAD, V_GSCAN};
    static int32_t still[2 * 44032];
    uint32_t k, i;
    for (k = 0; k < 4u; k++) {
        const param_t *p = &PARAM[V[k]];
        int32_t lo = 1000, hi = -1000, x;
        double d = 0;
        int in = 1;
        cloud();
        cur.v[V[k]] = (int16_t)((p->lo + p->hi) / 2);
        cur.v[V_LRATE] = 48;                            /* 1.28 Hz */
        cur.v[V_LTARGET] = (int16_t)(LT_SIZE + k);
        host_midi(0x90, 60, 100);
        host_render(still, 44032);
        cloud();
        cur.v[V[k]] = (int16_t)((p->lo + p->hi) / 2);
        cur.v[V_LRATE] = 48;
        cur.v[V_LTARGET] = (int16_t)(LT_SIZE + k);
        cur.v[V_LDEPTH] = 100;
        host_midi(0x90, 60, 100);
        for (i = 0; i < 44032u / CTL; i++) {
            host_render(buf + 2u * CTL * i, CTL);
            x = grain_val(V[k], LT_SIZE + (int32_t)k);
            lo = x < lo ? x : lo;
            hi = x > hi ? x : hi;
        }
        for (i = 0; i < 2u * 44032u; i++)
            d += pow(buf[i] - still[i], 2);
        in &= lo <= p->lo + 1 && hi >= p->hi - 1 && lo >= p->lo && hi <= p->hi;
        check(L_TARGET[LT_SIZE + k], in && sqrt(d / (2 * 44032)) > rms(still, 44032) * 0.2);
    }
    fresh();
    press(B_LFO);
    turn(EN_K4, 3);
    check("LFO: TARGET SIZE outside GRAIN mode says so", cur.v[V_LTARGET] == LT_SIZE && ink_rows(28, 40) > 5u);
    shot("lfo_size");
}

static uint32_t rec_blocks;                             /* what the last one took, in blocks after the first sound */
static void resample_one(int32_t len)                   /* through the panel: the page, LENGTH, REC, until it is there */
{
    uint32_t i, was = rs.count;
    press(B_REC);
    turn(EN_K1, -2);
    turn(EN_K1, len);
    press(B_REC);
    for (i = 0; i < 4000u && rs.state != RS_DONE; i++)
        host_render(buf, CTL);
    rec_blocks = i;
    host_frame();
    failed += rs.count != was + 1u;
}

static void resample(void)
{
    const char *name;
    double a, b, h0[4];
    uint32_t i, k, hold;
    int ok;
    fresh();
    snappy();
    press(B_REC);
    check("REC on HOME: the RESAMPLE page, nothing recorded yet",
          ui.page == PG_RSMP && rs.state == RS_IDLE && !rec.on && host_led[panel.btn[B_REC]] && RS_LEN.def == rs.len);
    shot("rsmp");
    turn(EN_K1, 1);
    check("KNOB 1: 0.5 s, no edit of the preset", rs.len == 1 && !dirty);
    turn(EN_K1, 5);
    check("... 1 s at most", rs.len == 2);
    turn(EN_K1, -5);
    press(B_REC);
    host_render(buf, 8192);
    host_frame();
    check("REC again in silence: waits for a note", rs.state == RS_ARM && rs.n == 0u);
    shot("rsmp_arm");
    press(B_REC);
    check("REC once more: called off", rs.state == RS_IDLE && ui.page == PG_RSMP);
    press(B_REC);
    press(B_HOME);
    host_render(buf, 1024);
    check("another page: called off", rs.state == RS_IDLE && !rs.count);

    host_midi(0x90, 48, 100);                           /* HUM as recorded: 130.81 Hz */
    host_render(buf, 8192);
    host_render(buf, 22016);
    for (i = 0; i < 4u; i++)
        h0[i] = tone_at(buf, 22016, 130.81 * (i + 1)) / rms(buf, 22016);
    resample_one(0);
    check("0.25 s of it, chosen, on HOME", rec_blocks == (5512u * 2u + CTL - 1u) / CTL && smp(cur_smp)->len == 5512u && ui.page == PG_HOME &&
          cur_smp >= SMP_N && cur.smp_id == smp(cur_smp)->id && dirty);
    name = smp(cur_smp)->name;
    check("its name: fft-1", !strcmp(name, "fft-1"));
    resample_one(1);
    ok = smp(cur_smp)->len == 11024u && !strcmp(smp(cur_smp)->name, "fft-2");
    resample_one(2);
    check("0.5 s: fft-2; 1 s: fft-3", ok && smp(cur_smp)->len == 22048u && !strcmp(smp(cur_smp)->name, "fft-3"));
    shot("fft");
    for (i = k = 0; i < smp(cur_smp)->len; i++)
        k = (uint32_t)abs(smp(cur_smp)->d[i]) > k ? (uint32_t)abs(smp(cur_smp)->d[i]) : k;
    check("... at full level", k >= 124u && k <= 127u);
    quiet();
    host_midi(0x90, 60, 100);                           /* C4 plays it as it was heard */
    host_render(buf, 2048);
    host_render(buf, 22016);
    for (i = 0, b = 0; i < 4u; i++) {
        a = tone_at(buf, 22016, 130.81 * (i + 1)) / rms(buf, 22016);
        b = fabs(a - h0[i]) > b ? fabs(a - h0[i]) : b;
    }
    check("played at C4: the same pitch and partials", h0[0] > 0.5 && b < 0.05);
    resample_one(0);
    host_midi(0x80, 60, 0);
    check("a resampled sound resampled: fft-4", !strcmp(smp(cur_smp)->name, "fft-4"));
    quiet();

    fresh();                                            /* what the recording takes */
    snappy();
    cur.v[V_LEVEL] = 5;
    cur.v[V_LTARGET] = LT_LEVEL;
    cur.v[V_LDEPTH] = 100;
    cur.v[V_LRATE] = 56;                                /* 2.56 Hz: 2.5 periods in 1 s */
    host_adc[FM1_ADC_MASTER] = 0;
    for (i = 0; i < 100u; i++)
        host_frame();
    host_midi(0x90, 60, 100);
    resample_one(2);
    for (i = 0, a = 1e9, b = 0; i + 1000u < 22048u; i += 1000u) {
        double e = 0;
        for (k = 0; k < 1000u; k++)
            e += pow(smp(cur_smp)->d[i + k], 2);
        e = sqrt(e / 1000);
        a = e < a ? e : a;
        b = e > b ? e : b;
    }
    check("MASTER and LEVEL down: full level; the LFO's tremolo in it", b > 50 && a < b * 0.1);
    host_adc[FM1_ADC_MASTER] = 1023;
    for (i = 0; i < 100u; i++)
        host_frame();
    quiet();

    fresh();                                            /* more than there is room for */
    snappy();
    snd.hold = 1;
    host_midi(0x90, 48, 100);
    host_render(buf, 4096);
    resample_one(0);                                    /* fft-1, played on under all that follows */
    k = cur_smp;
    fm1_in.notes = 1u << 7;
    host_render(buf, 1024);
    fm1_in.notes = 0;
    host_render(buf, 1024);
    hold = snd.newest;
    for (i = 0; i < 13u; i++)
        resample_one(0);
    check("fourteen: the last one chosen", !strcmp(smp(cur_smp)->name, "fft-14"));
    check("... one that plays is never overwritten", ram[k - SMP_N].num == 1u && snd.v[hold].on && snd.v[hold].smp == k);
    for (i = 0, ok = 1; i < RAM_N - 1u; i++) {   /* round with SELECT: HUM ... MG10, fft-1, fft-6 .. fft-14 */
        uint32_t was = ram[cur_smp - SMP_N].num;
        turn(EN_SELECT, -1);
        ok &= cur_smp >= SMP_N && ram[cur_smp - SMP_N].num < was;
    }
    ok &= cur_smp == k;
    turn(EN_SELECT, -1);
    ok &= cur_smp == SMP_N - 1u;
    turn(EN_SELECT, 1);
    ok &= cur_smp == k;
    turn(EN_SELECT, (int32_t)RAM_N);
    ok &= cur_smp == 0u;
    turn(EN_SELECT, -1);
    check("SELECT: by number, after the built-in sounds, round and round", ok && ram[cur_smp - SMP_N].num == 14u);
    press(B_SAVE);
    shot("save_fft");
    for (i = 28u * 240u, k = 0; i < 40u * 240u; i++)
        k += host_fb[i] == T_REC;
    check("SAVE: says that the sound will be lost", k > 10u && host_clipped == 0u);
    press(B_SAVE);
    power_cycle();
    check("after power-off: NO SAMPLE, the first one plays", smp_missing && cur_smp == 0u && cur.smp_id == RAM_ID + 13u);
    host_render(buf, 1024);
    cur.smp_id = 0;                                     /* (what an empty place holds) */
    preset_save(4);
    preset_load(4);
    check("a damaged sound number: NO SAMPLE, not an empty one", smp_missing && cur_smp == 0u);

    fresh();
    cur.v[V_SUS] = 0;                                   /* a voice that makes no sound */
    cur.v[V_ATT] = 98;
    host_render(buf, 4096);
    host_midi(0x90, 60, 1);
    press(B_REC);
    press(B_REC);
    host_render(buf, 11264);
    host_frame();
    check("silence: not kept, said so", rs.silent && !rs.count && rs.state == RS_IDLE && ui.page == PG_RSMP);
    shot("rsmp_silent");
    press(B_REC);
    host_render(buf, 1024);
    app_audio_stop();
    host_render(buf, 1024);
    host_frame();
    check("app_audio_stop: the recording too", rs.state == RS_IDLE && !rs.count);
    for (i = 0; i < 4u; i++)                            /* the layout lint, every state */
        for (k = 0; k < 3u; k++) {
            rs.len = (int16_t)k;
            rs.state = i < 3u ? (uint8_t)i : RS_IDLE;
            rs.silent = i == 3u;
            app_redraw = 1;
            host_frame();
        }
    check("the page: nothing cut", host_clipped == 0u);
    rs.state = RS_IDLE;
    go(PG_SEQ);
    press(B_REC);
    check("REC on SEQ: still the steps", ui.page == PG_SEQ && rec.on);
}

static void sound(void)
{
    int32_t m1;
    uint32_t held;
    double f;
    uint32_t i, step;
    fresh();
    snappy();                                           /* HUM: C3 (note 48), a strong fundamental */
    host_render(buf, 1024);
    check("silence with nothing held", peak(buf, 1024) == 0);
    fm1_in.notes = 1u;                                  /* key 0: F3, 174.61 Hz */
    host_render(buf, FS / CTL * CTL);
    f = pitch(buf, FS / CTL * CTL);
    check("key F3: 174.6 Hz (+-0.5)", fabs(f - 174.61) < 0.5);
    check("key F3: a healthy level", peak(buf, FS / CTL * CTL) > 2000 && peak(buf, FS / CTL * CTL) < 12000);
    step = (uint32_t)max_step(buf + 2u * 8192u, 8192);
    check("the attack and the loop: no click", max_step(buf, 4096) <= (int32_t)step + 60 &&
              max_step(buf, FS / CTL * CTL) <= (int32_t)step + 60);
    fm1_in.notes = 0;
    host_render(buf, 1024);
    check("released: exact silence within 1024 frames, no click", peak(buf + 2u * 512u, 512) == 0 && max_step(buf, 1024) <= (int32_t)step + 60);
    {   /* notes that start and end anywhere in the wave */
        int ok = 1;
        for (i = 0; i < 16u; i++) {
            cur.v[V_START] = (int16_t)(i * 3u + 1u);
            fm1_in.notes = 1u;
            host_render(buf, 1024u + 32u * i);
            fm1_in.notes = 0;
            host_render(buf + 2u * (1024u + 32u * i), 1024);
            ok &= max_step(buf, 2048u + 32u * i) <= (int32_t)step + 60;
        }
        check("sixteen notes cut anywhere in the wave: no click", ok);
        cur.v[V_START] = 0;
    }
    cur.v[V_TUNE] = 12;
    fm1_in.notes = 1u;
    host_render(buf, FS / CTL * CTL);
    check("TUNE +12: an octave up", fabs(pitch(buf, FS / CTL * CTL) - 349.23) < 1.0);
    cur.v[V_TUNE] = 0;
    cur.v[V_FINE] = -50;
    host_render(buf, FS / CTL * CTL);
    check("FINE -50: a quarter tone down", fabs(pitch(buf, FS / CTL * CTL) - 169.64) < 0.5);
    cur.v[V_FINE] = 0;
    quiet();

    host_midi(0x90, 69, 100);                           /* A4 over MIDI */
    host_render(buf, FS / CTL * CTL);
    check("MIDI A4: 440 Hz (+-1)", fabs(pitch(buf, FS / CTL * CTL) - 440.0) < 1.0);
    host_midi(0x80, 60, 0);
    host_render(buf, 1024);
    check("another note's off: A4 goes on", gates() == 1u);
    host_midi(0x90, 69, 0);
    host_render(buf, 1024);
    check("note-on velocity 0: off", peak(buf + 2u * 512u, 512) == 0);
    set.g[G_CHANNEL] = 3;
    host_midi(0x91, 57, 100);
    host_render(buf, 1024);
    check("MIDI CH 3: channel 2 ignored", gates() == 0u);
    host_midi(0x92, 57, 100);
    host_render(buf, 1024);
    check("MIDI CH 3: channel 3 plays", gates() == 1u);
    set.g[G_CHANNEL] = 0;
    midi_in_overflow = 1;                               /* a broken stream: events lost */
    host_render(buf, 1024);
    check("MIDI ring overflow: every MIDI note released", gates() == 0u && !midi_in_overflow);

    fm1_in.notes = 1u;                                  /* the octave changes under a held key */
    host_render(buf, 1024);
    snd.oct = 1;
    fm1_in.notes = 0;
    host_render(buf, 1024);
    check("OCT+ while a key is held: its note still ends", gates() == 0u);
    snd.oct = 0;

    snd.hold = 1;                                       /* HOLD */
    fm1_in.notes = 1u | 1u << 7;
    host_render(buf, 1024);
    fm1_in.notes = 0;
    host_render(buf, 4096);
    host_frame();
    check("HOLD: released notes go on, their keys lit", gates() == 2u && peak(buf + 2u * 2048u, 2048) > 1000 && host_led[14] && host_led[21]);
    fm1_in.notes = 1u;
    host_render(buf, 1024);
    fm1_in.notes = 0;
    host_render(buf, 1024);
    check("HOLD: the key again ends its note only", gates() == 1u);
    fm1_in.notes = 1u << 3;
    host_render(buf, 1024);
    snd.hold = 0;
    host_render(buf, 1024);
    check("HOLD off: latched notes end, a held key's goes on", gates() == 1u);
    quiet();
    check("all released: exact silence", peak(buf + 2u * 1024u, 1024) == 0);

    fm1_in.notes = 0xFFu;                               /* eight voices, then a ninth */
    host_render(buf, 8192);
    check("eight keys: eight voices, never over full scale", gates() == 8u && peak(buf, 8192) <= 32767);
    fm1_in.notes = 0x1FFu;
    host_render(buf, 1024);
    {
        uint32_t oldest = 0, newest = 0;
        for (i = 0; i < NVOICE; i++) {
            oldest += snd.v[i].note == 53u;
            newest += snd.v[i].note == 61u;
        }
        check("a ninth key takes the oldest voice", gates() == 8u && !oldest && newest == 1u);
    }
    quiet();
    host_midi(0x90, 60, 100);
    host_render(buf, 1024);
    fm1_in.notes = 1u;
    host_render(buf, 1024);
    app_audio_stop();
    host_render(buf, 1024);
    check("app_audio_stop: silent at once, every note forgotten", peak(buf, 1024) == 0 && gates() == 0u);
    quiet();

    {   /* every sample, region and loop mode at both ends of the pitch range: inside the data (ASan watches), and
         * silent after the release */
        int ok = 1, end = 1;
        uint32_t m, r, k;
        static const uint8_t NOTE[3] = {0, 60, 127};
        for (i = 0; i < SMP_N; i++)
            for (m = 0; m < NMODE; m++)
                for (r = 0; r < 4u; r++)
                    for (k = 0; k < 3u; k++) {
                        uint32_t j;
                        cur_smp = (uint8_t)i;
                        cur.v[V_MODE] = (int16_t)m;
                        cur.v[V_START] = r & 1u ? 99 : 0;
                        cur.v[V_LOOP] = r & 2u ? 1 : 100;
                        host_midi(0x90, NOTE[k], 127);
                        host_render(buf, 3200);
                        for (j = 0; j < NVOICE; j++)
                            ok &= !snd.v[j].on || (snd.v[j].pos >= (int32_t)snd.v[j].start && snd.v[j].pos < (int32_t)snd.v[j].end &&
                                                   snd.v[j].end <= SMP[i].len);
                        cur.v[V_START] = 50;            /* the region moves under the voice */
                        host_render(buf, 64);
                        host_midi(0x80, NOTE[k], 0);
                        host_render(buf, 1024);
                        end &= peak(buf + 2u * 768u, 256) == 0;
                    }
        check("every sample, region and mode: the voice stays in its region", ok);
        check("... and ends in exact silence", end);
    }
    fresh();
    snappy();
    cur_smp = 13;                                       /* HD10, 0.59 s, once at its own pitch */
    cur.v[V_MODE] = MODE_ONESHOT;
    host_midi(0x90, 60, 100);
    host_render(buf, FS / 2u / CTL * CTL);
    check("ONE SHOT: sounding at 0.5 s", gates() == 1u);
    host_render(buf, FS / 4u / CTL * CTL);
    check("ONE SHOT: over by 0.75 s, the note still held", gates() == 0u && peak(buf + 2u * 8192u, 1024) == 0);
    host_midi(0x80, 60, 0);
    fresh();                                            /* HUM cut off in mid-wave */
    snappy();
    cur.v[V_MODE] = MODE_ONESHOT;
    for (i = 30, held = 0, m1 = 0; i < 50u; i++) {
        cur.v[V_LOOP] = (int16_t)i;
        host_midi(0x90, 48, 100);
        host_render(buf, 32768);
        m1 = max_step(buf, 32768) > m1 ? max_step(buf, 32768) : m1;
        held += gates();
        host_midi(0x80, 48, 0);
    }
    check("ONE SHOT cut off anywhere: no click at its end", held == 0u && m1 < 400);

    fresh();                                            /* the clock */
    cur.x[X_TON] = 0;
    cur.v[V_TEMPO] = 120;                               /* 8 sixteenths a second */
    cur.v[V_LENGTH] = 16;
    press(B_PLAY);
    host_render(buf, FS / CTL * CTL);
    check("PLAY at 120 BPM: step 8 after a second (a block short of 9)", seq.step == 7u || seq.step == 8u);
    go(PG_SEQ);
    shot("seq_play");
    cur.v[V_LENGTH] = 3;
    host_render(buf, FS / CTL * CTL);
    check("the pattern keeps its length", seq.step < 3u);
    host_adc[FM1_ADC_MASTER] = 0;
    for (i = 0; i < 100u; i++)
        host_frame();
    fm1_in.notes = 1u;
    host_render(buf, 1024);
    check("MASTER at zero: silent", peak(buf + 2u * 64u, 960) == 0);
    host_adc[FM1_ADC_MASTER] = 700;
    quiet();
}

/* ---------------------------------------------------------------- TURING, TIDE --- */
#define TN 400u
static struct { double t, off; uint32_t note; } tn[TN];
static uint32_t tns;
static void listen(double s)                            /* each note TURING begins, and when it lets go of it */
{
    uint32_t b, i, last = snd.age;
    tns = 0;
    for (b = 0; b < s * FS / CTL; b++) {
        host_render(buf, CTL);
        for (i = 0; i < NVOICE; i++)
            if (snd.v[i].on && snd.v[i].age == last + 1u + tns && snd.v[i].src == SRC_SEQ && tns < TN) {
                tn[tns].t = (double)b * CTL / FS;
                tn[tns].off = 0;
                tn[tns++].note = snd.v[i].note;
            }
        for (i = 0; i < tns; i++) {
            uint32_t k, held = 0;
            for (k = 0; k < NVOICE; k++)
                held |= snd.v[k].gate && snd.v[k].age == last + 1u + i;
            if (!held && !tn[i].off)
                tn[i].off = (double)b * CTL / FS;
        }
        if (tns && snd.age > last + tns)
            tns = TN;                                   /* (two in a block: never) */
    }
}
static int near_(double a, double b) { return fabs(a - b) < 0.0032; }

static void turing(void)
{
    uint32_t i, k, same, a[16];
    int ok;
    fresh();                                            /* straight from the box: PLAY, nothing else */
    press(B_PLAY);
    listen(6.0);
    check("PLAY without a pattern: TURING plays at once", tns > 1u && tn[0].t == 0);
    for (ok = tns < TN, i = 1; i < tns; i++)            /* attack 64 ms, release 640 ms */
        ok &= near_(tn[i].t - tn[i - 1u].t, 0.704);
    check("... a note as long as the envelope, one after the other", ok && tns == 9u && near_(tn[0].off, 0.064));
    for (ok = 1, i = 0; i < tns; i++)
        ok &= tn[i].note >= 48u && tn[i].note <= 72u && (0x295u >> tn[i].note % 12u & 1u);
    check("... pentatonic on C while no scale is chosen, two octaves", ok);
    go(PG_TURING);
    shot("turing_play");
    k = gates();
    press(B_PLAY);
    host_render(buf, FS / CTL * CTL);
    check("stop: the last note fades in its own time", k <= 1u && gates() == 0u && peak(buf + 2u * 40000u, 2048) == 0);

    fresh();
    cur.x[X_TCHANGE] = 0;
    cur.x[X_TLENGTH] = 5;
    press(B_PLAY);
    listen(12.0);
    for (ok = tns > 14u, same = 0, i = 5; i < tns; i++)
        ok &= tn[i].note == tn[i - 5u].note;
    for (i = 1; i < 5u; i++)
        same += tn[i].note == tn[0].note;
    check("CHANGE 0: the phrase of five goes round, always the same", ok && same < 4u);
    cur.x[X_TLENGTH] = 8;
    cur.x[X_TCHANGE] = 100;
    listen(20.0);
    for (same = 0, i = 8; i < tns; i++)
        same += tn[i].note == tn[i - 8u].note;
    check("CHANGE 100: another note nearly every time", tns > 20u && same < tns / 3u);
    cur.x[X_TCHANGE] = 25;
    for (i = 0; i < 16u; i++)
        a[i] = tur.cell[i];
    for (k = 0, i = 0; i < 40u; i++) {
        uint32_t j;
        listen(0.704 * 8);
        for (j = 0; j < 8u; j++) {
            k += a[j] != tur.cell[j];
            a[j] = tur.cell[j];
        }
    }
    check("CHANGE 25: about a quarter of them each time round, and they stay", k > 50u && k < 115u);

    for (ok = 1, i = 0; i < 3u; i++) {                  /* STEP: 25, 200, 400 % */
        static const int16_t X3[3] = {0, 24, 32};
        static const double T3[3] = {0.176, 1.408, 2.816};
        fresh();
        cur.x[X_TSTEP] = X3[i];
        press(B_PLAY);
        listen(T3[i] * 3.5);
        ok &= tns == 4u && near_(tn[3].t - tn[2].t, T3[i]) && near_(tn[1].off - tn[1].t, 0.064);
    }
    check("STEP 25, 200, 400 %: the steps' time, the notes' own unchanged", ok);
    fresh();
    cur.v[V_ATT] = 72;                                  /* 1.0 s, 1.4 s sustained below the top, 5.1 s */
    cur.v[V_DEC] = 76;
    cur.v[V_SUS] = 50;
    cur.v[V_REL] = 80;
    cur.x[X_TSTEP] = 0;
    press(B_PLAY);
    listen(8.0);
    for (i = 0, k = 0; i < NVOICE; i++)
        k += snd.v[i].on;
    check("a slow envelope with a decay: layers, each held for attack and decay", tns >= 4u && near_(tn[1].off - tn[1].t, 2.472) && near_(tn[2].t, 3.796) && k == 3u);
    fresh();
    cur_smp = 13;                                       /* 0.59 s */
    cur.v[V_MODE] = MODE_ONESHOT;
    cur.v[V_ATT] = cur.v[V_REL] = 0;
    press(B_PLAY);
    listen(2.0);
    check("ONE SHOT: at least as long as the recording", tns == 4u && fabs(tn[1].t - SMP[13].len / 22050.0) < 0.02);
    fresh();
    cur.v[V_ATT] = cur.v[V_REL] = 0;
    cur.x[X_TSTEP] = 0;
    press(B_PLAY);
    listen(1.0);
    check("no envelope: 60 ms a step at least", tns >= 16u && tns <= 18u);

    cur.x[X_TCHANGE] = 0;                               /* a thousand steps: not one chance in a hundred */
    for (i = 0; i < 16u; i++)
        a[i] = tur.cell[i];
    for (k = 0; k < 60u; k++)
        host_render(buf, 44032);
    for (ok = 1, i = 0; i < 16u; i++)
        ok &= a[i] == tur.cell[i];
    check("CHANGE 0: still the same after a thousand steps", ok);
    fresh();                                            /* its voice taken by the hands before its note ended */
    cur.v[V_ATT] = 72;
    cur.v[V_REL] = 80;
    cur.x[X_TSTEP] = 32;
    press(B_PLAY);
    host_render(buf, 4096);
    fm1_in.notes = 0xffu;
    host_render(buf, 44032);
    host_render(buf, 44032);
    for (i = 0, k = 0; i < NVOICE; i++)
        k += snd.v[i].gate && snd.v[i].src == SRC_KEY;
    check("a voice taken from TURING is the hands' as long as they hold it", k == 8u);
    quiet();
    for (ok = 1, k = 0; k < 5u * 12u * 4u * 7u; k++) {  /* every scale, root, span and octave, lowest to highest place */
        uint32_t lo, hi, j;
        cur.v[V_SCALE] = (int16_t)(k % 5u);
        cur.v[V_ROOT] = (int16_t)(k / 5u % 12u);
        cur.x[X_TSPAN] = (int16_t)(1u + k / 60u % 4u);
        snd.oct = (int8_t)((int32_t)(k / 240u) - 3);
        lo = tur_note(0);
        hi = tur_note(255);
        ok &= lo < 128u && hi < 128u && lo % 12u == (uint32_t)cur.v[V_ROOT] && hi % 12u == lo % 12u;
        if (!snd.oct)
            ok &= hi - lo == 12u * (uint32_t)cur.x[X_TSPAN] && lo <= 66u && hi >= 60u;
        for (j = 0; j < 256u; j++) {
            uint32_t n = tur_note(j);
            ok &= n < 128u && (SCALE[tur_scale()] >> (n + 12u - (uint32_t)cur.v[V_ROOT]) % 12u & 1u);
        }
    }
    check("every note in the scale, SPAN octaves from root to root", ok);

    fresh();                                            /* the panel */
    go(PG_TURING);
    host_render(buf, CTL);
    k = tur.cell[0] | (uint32_t)tur.cell[1] << 8 | (uint32_t)tur.cell[2] << 16;
    turn(EN_SELECT, 1);
    host_render(buf, CTL);
    ok = k != (tur.cell[0] | (uint32_t)tur.cell[1] << 8 | (uint32_t)tur.cell[2] << 16) && dirty && cur_smp == 0u;
    turn(EN_SELECT, -1);
    host_render(buf, CTL);
    check("SELECT: another phrase; back: the one before", ok && k == (tur.cell[0] | (uint32_t)tur.cell[1] << 8 | (uint32_t)tur.cell[2] << 16));
    turn(EN_ALGO, -1);
    k = cur.x[X_TON] == 0 && cur.v[V_MODE] == MODE_FORWARD;
    shot("turing_off");
    turn(EN_ALGO, 1);
    check("ALGORITHM: off, on; the loop mode stays", k && cur.x[X_TON] == 1);
    cur.x[X_TCHANGE] = 100;
    press(B_PLAY);
    listen(8.0);
    for (i = 0; i < 16u; i++)
        a[i] = tur.cell[i];
    press(B_SAVE);
    press(B_SAVE);
    seq.run = 0;
    power_cycle();
    host_render(buf, CTL);
    for (ok = cur.x[X_TCHANGE] == 100, i = 0; i < 16u; i++)
        ok &= tur.cell[i] == a[i];
    check("SAVE keeps the phrase as it has become", ok);
    cur.step[0].type = ST_NOTE;
    cur.step[0].n = 1;
    rec.cursor = 4;
    go(PG_SEQ);
    press(B_PLAY);
    host_render(buf, CTL);
    host_frame();
    ok = host_led[14] && host_fb[65u * 240u + 9u] != T_ACCENT;   /* (a filled step is lit; the playing one dark) */
    cur.step[0].type = ST_REST;
    host_frame();
    ok &= !host_led[14];
    cur.x[X_TON] = 0;
    host_render(buf, CTL);
    host_frame();
    check("SEQUENCE while TURING plays: no step is marked as playing", ok && host_led[14]);
    cur.x[X_TON] = 1;
    press(B_PLAY);
    press(B_REC);
    key(7);
    check("a step written: PLAY plays the pattern from now on", cur.x[X_TON] == 0);
    cur.x[X_TON] = 1;
    press(B_REC);
    turn(EN_ALGO, 1);
    check("... also one made with ALGORITHM", cur.x[X_TON] == 0);

    fresh();                                            /* presets from before TURING */
    for (i = 0; i < 2u; i++) {
        preset_t p;
        preset_default(&p, 0);
        p.version = 2;
        p.v[V_CUTOFF] = 31;
        if (i) {
            p.step[3].type = ST_NOTE;
            p.step[3].n = 1;
        }
        store_save(4u + i, APP_ID, &p, 4u + sizeof p.v + sizeof p.step);
        preset_load(4u + i);
        a[i] = (uint32_t)(cur.x[X_TON] == (i ? 0 : 1) && cur.v[V_CUTOFF] == 31 && cur.x[X_TSTEP] == 16 && cur.version == PRESET_VERSION);
    }
    check("an older preset: its values kept; its pattern plays, without one TURING", a[0] && a[1]);
    fresh();                                            /* HOLD, the hands */
    snd.hold = 1;
    fm1_in.notes = 1u << 3;
    host_render(buf, CTL);
    fm1_in.notes = 0;
    press(B_PLAY);
    listen(8.0);
    press(B_PLAY);
    host_render(buf, 44032);
    check("a drone held with HOLD stays under it, and after it", tns == 12u && gates() == 1u);
    quiet();
}

static uint32_t start_of(uint32_t cell)                 /* where that place begins in the current sound */
{
    int32_t at = cur.v[V_START] * 32768 / 100;
    return (uint32_t)((uint64_t)smp(cur_smp)->len * (uint32_t)(at + (32768 - at) * (int32_t)cell / 256 * cur.x[X_PRANGE] / 100) >> 15);
}
static int by(uint32_t a, uint32_t b, uint32_t d) { return (a > b ? a - b : b - a) <= d; }

static void places(void)
{
    uint32_t i, k, b, tol, steps = 0, moved = 0, cells[16];
    int ok, in = 1;
    double last = 0;
    fresh();
    press(B_PLAY);
    host_render(buf, 32768);
    for (i = 0, ok = 1; i < NVOICE; i++)
        ok &= !snd.v[i].on || snd.v[i].start == 0u;
    check("PLACES is off at first: START stays", ok && !cur.x[X_PON] && !pl.on);
    press(B_PLAY);

    fresh();                                            /* a held note, forward, no notes of its own */
    snappy();
    cur_smp = 9;                                        /* (a long one) */
    for (i = 0; i < SMP_N; i++)
        cur_smp = smp(i)->len > smp(cur_smp)->len ? (uint8_t)i : cur_smp;
    tol = smp(cur_smp)->len / 128u;
    cur.x[X_TON] = 0;
    cur.x[X_PON] = 1;
    cur.x[X_PCHANGE] = 0;
    cur.v[V_TEMPO] = 120;
    cur.v[V_START] = 20;
    cur.v[V_LOOP] = 30;
    fm1_in.notes = 1u << 7;
    host_render(buf, 1024);
    ok = by(snd.v[snd.newest].start, start_of(0), tol);
    for (i = 0; i < 16u; i++)
        cells[i] = pl.cell[i];
    press(B_PLAY);
    for (b = 0; b < 11u * FS / CTL / 2u; b++) {         /* 5.5 s: a place every half second */
        const voice_t *v = &snd.v[snd.newest];
        host_render(buf, CTL);
        in &= by(v->start, start_of(pl.cell[pl.pos]), tol) && v->on;
        if (pl.jump) {
            double t = (double)b * CTL / FS;
            in &= !steps || near_(t - last, 0.5);
            in &= by((uint32_t)v->pos, v->start, 200) && pl.pos == steps % 5u;
            last = t;
            steps++;
        }
    }
    check("PLACES under a held note: five places round and round, one a beat, read at once", ok && in && steps == 11u);
    for (i = 0, moved = 0; i < 5u; i++)
        moved += !by(start_of(pl.cell[i]), start_of(pl.cell[(i + 1u) % 5u]), tol);
    for (i = 0, k = 0; i < 16u; i++) {
        in &= cells[i] == pl.cell[i];
        k += pl.cell[i] == cur.phrase[i];
    }
    check("... CHANGE 0: the same ones all the time; not TURING's row", in && k < 4u);
    check("... different ones, none before START", moved >= 4u && start_of(0) == (uint32_t)((uint64_t)smp(cur_smp)->len * 6553u >> 15));
    go(PG_PLACES);
    shot("places_play");
    for (k = 0, i = 0; i < 125u; i++) {                 /* two seconds: four places */
        host_render(buf, 704);
        host_frame();
        k += host_blits != 0u;
    }
    check("the page follows, a redraw a place", k >= 3u && k <= 6u);
    k = snd.v[snd.newest].start;
    press(B_PLAY);
    host_render(buf, 32768);
    ok = snd.v[snd.newest].start == k && gates() == 1u;
    fm1_in.notes = 0;
    host_render(buf, 4096);
    fm1_in.notes = 1u << 9;
    host_render(buf, 1024);
    check("stop: the held note stays where it is; the next one begins at START", ok && !pl.on && snd.v[snd.newest].start == start_of(0));
    quiet();

    for (ok = 1, steps = 0, k = 0; k < 3u; k++) {       /* short loops, mostly crossfade: each step at its place at once */
        fresh();
        snappy();
        cur.v[V_MODE] = (int16_t)k;
        cur.v[V_LOOP] = 10;
        cur.x[X_TON] = 0;
        cur.x[X_PON] = 1;
        cur.x[X_PSTEP] = 0;
        cur.v[V_TEMPO] = 200;
        fm1_in.notes = 1u << 7;
        press(B_PLAY);
        for (b = 0; b < 4u * FS / CTL; b++) {
            const voice_t *v = &snd.v[snd.newest];
            host_render(buf, CTL);
            if (pl.jump && v->on) {
                steps++;
                ok &= by(v->start, start_of(pl.cell[pl.pos]), smp(cur_smp)->len / 100u);
            }
        }
    }
    check("in the middle of a crossfade too", ok && steps > 100u);
    quiet();
    {                                                   /* one low note, a long loop: a jump's edge is no click */
        int32_t m = 0, still = 0;
        for (k = 0; k < 2u; k++) {
            fresh();
            snappy();
            cur.v[V_MODE] = MODE_PINGPONG;
            cur.x[X_TON] = 0;
            cur.x[X_PON] = (int16_t)k;
            cur.x[X_PSTEP] = 0;
            cur.x[X_PCHANGE] = 100;
            cur.x[X_PRANGE] = 100;
            host_midi(0x90, 24, 127);
            press(B_PLAY);
            for (i = 0; i < 8u; i++) {
                host_render(buf, 32768);
                m = max_step(buf, 32768);
                still = !k && m > still ? m : still;
                if (k && m > 800)
                    printf("  a step of %d, %d without PLACES\n", m, still), ok = 0;
            }
        }
        check("a jump makes no click", ok);
    }
    for (ok = 1, k = 0; k < NMODE; k++) {               /* every mode, the shortest steps, CHANGE 100: inside, no clicks */
        int32_t m = 0;
        fresh();
        snappy();
        cur.v[V_MODE] = (int16_t)k;
        cur.x[X_TON] = 0;
        cur.x[X_PON] = 1;
        cur.x[X_PSTEP] = 0;
        cur.x[X_PCHANGE] = 100;
        cur.x[X_PRANGE] = 100;
        cur.v[V_TEMPO] = 240;
        cur.v[V_CUTOFF] = 60;
        press(B_PLAY);
        for (i = 0; i < 12u; i++) {
            uint32_t j;
            host_midi(0x90, 48 + (i & 3u) * 5u, 100);
            host_render(buf, 16384);
            for (j = 0; j < NVOICE; j++)
                ok &= !snd.v[j].on || (snd.v[j].end <= smp(cur_smp)->len && snd.v[j].pos >= 0 && snd.v[j].pos <= (int32_t)smp(cur_smp)->len);
            m = max_step(buf, 16384) > m ? max_step(buf, 16384) : m;            /* (limits only the gross) */
            host_midi(0x80, 48 + (i & 3u) * 5u, 0);
        }
        if (m > 2600)
            printf("  mode %u: a step of %d\n", k, m), ok = 0;
    }
    check("every mode, sixteenths at 240 BPM all over the recording: inside it, no clicks", ok);

    fresh();                                            /* with TURING, each in its own time; the panel; SAVE */
    go(PG_PLACES);
    turn(EN_ALGO, 1);
    ok = cur.x[X_PON] == 1 && cur.v[V_MODE] == MODE_FORWARD && cur.x[X_TON] == 1;
    host_render(buf, CTL);
    k = pl.cell[0] | (uint32_t)pl.cell[1] << 8 | (uint32_t)pl.cell[2] << 16;
    i = tur.cell[0];
    turn(EN_SELECT, 1);
    host_render(buf, CTL);
    ok &= k != (pl.cell[0] | (uint32_t)pl.cell[1] << 8 | (uint32_t)pl.cell[2] << 16) && tur.cell[0] == i && dirty;
    turn(EN_SELECT, -1);
    host_render(buf, CTL);
    check("the page: ALGORITHM on, SELECT other places and back, TURING's phrase untouched", ok &&
          k == (pl.cell[0] | (uint32_t)pl.cell[1] << 8 | (uint32_t)pl.cell[2] << 16));
    cur.x[X_PCHANGE] = 100;
    press(B_PLAY);
    listen(7.0);
    for (i = 1, ok = tns == 10u; i < tns; i++)
        ok &= near_(tn[i].t - tn[i - 1u].t, 0.704);
    for (i = 0; i < 16u; i++)
        cells[i] = pl.cell[i];
    press(B_SAVE);
    press(B_SAVE);
    seq.run = 0;
    power_cycle();
    host_render(buf, CTL);
    for (i = 0; i < 16u; i++)
        ok &= pl.cell[i] == cells[i];
    check("TURING keeps its own time beside it; SAVE keeps the places", ok && cur.x[X_PON] == 1);

    {                                                   /* a preset stored by 0.5: version 3, no places */
        preset_t p;
        fresh();
        preset_default(&p, 0);
        p.version = 3;
        p.x[X_TSTEP] = 9;
        p.x[X_DFILTER] = 40;
        p.phrase[0] = 77;
        for (i = X_PON; i < X_MAX; i++)
            p.x[i] = 0;
        store_save(6, APP_ID, &p, (uint32_t)((uint8_t *)p.place - (uint8_t *)&p));
        preset_load(6);
        check("a preset saved by 0.5: TURING and TIDE kept, PLACES at its defaults", cur.x[X_TSTEP] == 9 && cur.x[X_DFILTER] == 40 && cur.phrase[0] == 77 &&
              cur.x[X_PLENGTH] == 5 && cur.x[X_PRANGE] == 50 && !cur.x[X_PON] && (cur.place[0] | cur.place[1] | cur.place[2]) && cur.version == PRESET_VERSION);
    }
}

/* what TURING plays, step by step: a bit per note of the written melody's own, 0 a rest */
#define HN 1200u
static struct { uint8_t n, note[4]; double t; } heard[HN];
static uint32_t hears;
static void hear(uint32_t steps)
{
    uint32_t i, was = tur.pos, age = snd.age, first = 1, guard = 0;
    hears = 0;
    while (hears < steps && hears < HN && guard++ < 4000000u) {
        host_render(buf, CTL);
        if (tur.pos != was || first) {
            heard[hears].n = 0;
            heard[hears].t = (double)guard * CTL / FS;
            for (i = 0; i < NVOICE; i++)
                if (snd.v[i].on && snd.v[i].age > age && snd.v[i].src == SRC_SEQ && heard[hears].n < 4u)
                    heard[hears].note[heard[hears].n++] = snd.v[i].note;
            hears++;
        }
        first = 0;
        was = tur.pos;
        age = snd.age;
    }
}
static void melody(void)                                /* C3, E3+G3, -, A3, tie, D4, -, C3; 8 steps at 240 BPM */
{
    static const uint8_t N[8] = {48, 52, 0, 57, 255, 62, 0, 48};
    uint32_t i;
    fresh();
    snappy();
    cur.v[V_TEMPO] = 240;
    cur.v[V_LENGTH] = 8;
    for (i = 0; i < 8u; i++) {
        cur.step[i].type = N[i] == 255u ? ST_TIE : N[i] ? ST_NOTE : ST_REST;
        cur.step[i].n = N[i] && N[i] != 255u;
        cur.step[i].note[0] = N[i] & 127u;
    }
    cur.step[1].n = 2;
    cur.step[1].note[1] = 55;
}
static int as_written(uint32_t h, uint32_t i)
{
    const step_t *s = &cur.step[i];
    uint32_t k, ok = heard[h].n == (s->type == ST_NOTE ? s->n : 0u);
    for (k = 0; k < heard[h].n; k++)
        ok &= heard[h].note[k] == s->note[0] || (s->n > 1u && heard[h].note[k] == s->note[1]);
    return (int)ok;
}

static void source(void)
{
    uint32_t i, k, n[4], rhythm, own;
    int ok;
    melody();
    cur.x[X_TON] = 0;
    cur.x[X_TLENGTH] = 5;
    go(PG_SOURCE);
    turn(EN_K1, 1);
    check("SOURCE on: TURING on, the sequence's length and clock", cur.x[X_TSRC] && cur.x[X_TON] && cur.x[X_TLENGTH] == 8 && cur.x[X_TSTEP] == STEP_TEMPO);
    turn(EN_K1, -1);
    check("... off: as before", !cur.x[X_TSRC] && !cur.x[X_TON] && cur.x[X_TLENGTH] == 5 && cur.x[X_TSTEP] == 16);
    turn(EN_K1, 1);
    shot("source_written");
    cur.x[X_TCHANGE] = 0;
    press(B_PLAY);
    hear(40);
    for (ok = hears == 40u, i = 0; i < hears; i++)
        ok &= as_written(i, i % 8u) && (!i || near_(heard[i].t - heard[i - 1u].t, 0.0625));
    check("CHANGE 0: the melody as written, chord, rests, tie and time", ok);
    press(B_PLAY);

    melody();                                           /* the tie holds on both clocks */
    cur.v[V_GATE] = 50;
    cur.v[V_TEMPO] = 60;
    cur.x[X_TSRC] = cur.x[X_TON] = 1;
    cur.x[X_TCHANGE] = 0;
    cur.x[X_TSTEP] = STEP_TEMPO;
    press(B_PLAY);
    listen(1.9);
    ok = tns == 6u && tn[0].note == 48u && tn[1].note != 48u;    /* (the first one once) */
    for (i = 0, k = 0; i < tns; i++)
        if (tn[i].note == 57u)
            k = near_(tn[i].off - tn[i].t, 0.375);
    check("a tie holds its note, on the sequence's clock; each note begins once", ok && k);
    melody();
    cur.v[V_REL] = 56;
    cur.v[V_ATT] = 40;
    cur.x[X_TSRC] = cur.x[X_TON] = 1;
    cur.x[X_TCHANGE] = 0;
    press(B_PLAY);
    listen(5.6);
    for (i = 0, k = 0; i < tns; i++)
        if (tn[i].note == 57u)
            k = near_(tn[i].t, 3 * 0.704) && near_(tn[i].off - tn[i].t, 0.704 + 0.064);
    check("... and with steps of the envelope's length", k);

    for (k = 0; k < 3u; k++) {                          /* KEEP, always changing */
        melody();
        cur.x[X_TSRC] = cur.x[X_TON] = 1;
        cur.x[X_TSTEP] = STEP_TEMPO;
        cur.x[X_TCHANGE] = 100;
        cur.x[X_TKEEP] = (int16_t)k;
        cur.x[X_TSPAN] = 1;
        press(B_PLAY);
        hear(400);
        for (i = 0, own = 1, rhythm = 0, n[k] = 0; i < hears; i++) {
            uint32_t j, w = cur.step[i % 8u].type == ST_NOTE;
            rhythm += (heard[i].n != 0u) == w;
            n[k] += as_written(i, i % 8u) != 0;
            for (j = 0; j < heard[i].n; j++) {
                uint8_t x = heard[i].note[j];
                own &= x == 48u || x == 52u || x == 55u || x == 57u || x == 62u || i % 8u == 1u || k != 1u;
            }
        }
        if (k == KEEP_RHYTHM)
            check("KEEP RHYTHM: the written rhythm, the notes others of the written ones", rhythm == hears && own && n[k] > 150u && n[k] < 260u);
        else if (k == KEEP_PITCH) {
            uint32_t j, bad = 0;
            for (i = 0; i < hears; i++)
                for (j = 0; j < heard[i].n && cur.step[i % 8u].type == ST_NOTE; j++)
                    bad += !as_written(i, i % 8u);
            check("KEEP PITCH: the written notes, sounding or not", !bad && rhythm > 120u && rhythm < 280u);
        } else
            check("KEEP FREE: both change", rhythm > 120u && rhythm < 320u && n[k] < 160u);
    }
    ok = 1;
    for (k = 0; k < 2u; k++) {                          /* GRAVITY */
        melody();
        cur.x[X_TSRC] = cur.x[X_TON] = 1;
        cur.x[X_TSTEP] = STEP_TEMPO;
        cur.x[X_TCHANGE] = 100;
        cur.x[X_TGRAV] = k ? 50 : 100;
        press(B_PLAY);
        hear(400);
        for (i = 0, n[k] = 0; i < hears; i++)
            n[k] += as_written(i, i % 8u) != 0;
    }
    check("GRAVITY 100: always as written; 50: half the time and a little more", n[0] == 400u && n[1] > 200u && n[1] < 310u);
    go(PG_SOURCE);
    shot("source_changed");
    go(PG_TURING);
    shot("source_turing");
    press(B_PLAY);
    host_render(buf, 1024);
    cur.x[X_TCHANGE] = 0;
    cur.x[X_TGRAV] = 0;
    press(B_PLAY);
    hear(8);
    for (i = 0, ok = 1; i < 8u; i++)
        ok &= as_written(i, i);
    check("PLAY: from the melody as written again", ok);

    for (k = 0; k < 3u; k++) {                          /* CHANCE, also without SOURCE */
        static const int16_t C[3] = {0, 30, 100};
        fresh();
        snappy();
        cur.v[V_TEMPO] = 240;
        cur.x[X_TSTEP] = k == 1u ? 0 : STEP_TEMPO;
        cur.x[X_TCHANCE] = C[k];
        press(B_PLAY);
        hear(300);
        for (i = 0, n[k] = 0; i < hears; i++)
            n[k] += heard[i].n != 0u;
    }
    check("CHANCE 0, 30, 100 %: none, a third, every step", n[0] == 0u && n[1] > 60u && n[1] < 125u && n[2] == 300u);
    fresh();                                            /* nothing written */
    cur.x[X_TSRC] = 1;
    press(B_PLAY);
    listen(3.0);
    go(PG_SOURCE);
    shot("source_empty");
    check("SOURCE with no sequence: TURING's own phrase", tns == 5u);

    melody();                                           /* written into while it plays */
    cur.x[X_TON] = 0;
    go(PG_SOURCE);
    turn(EN_K1, 1);
    press(B_SEQ);
    go(PG_SEQ);
    press(B_REC);
    key(7);
    check("a step written with SOURCE on: TURING stays and takes it", cur.x[X_TON] == 1 && cur.step[0].note[0] == 60u);
    press(B_SAVE);
    press(B_SAVE);
    power_cycle();
    check("SAVE keeps SOURCE", cur.x[X_TSRC] && cur.x[X_TON] && cur.x[X_TSTEP] == STEP_TEMPO && cur.x[X_TCHANCE] == 100);
    ok = 1;
    for (k = 0; k < 20u; k++) {                         /* everything turned while it plays: no note off the keyboard, no hang */
        melody();
        for (i = 0; i < 8u; i++)
            cur.step[i].note[0] = (uint8_t)(i & 1u ? 127u : 0u);
        snd.oct = (int8_t)(k % 7u) - 3;
        cur.x[X_TSRC] = cur.x[X_TON] = 1;
        cur.x[X_TCHANGE] = 100;
        cur.x[X_TSPAN] = 4;
        press(B_PLAY);
        for (i = 0; i < 40u; i++) {
            uint32_t j;
            cur.x[X_TSTEP] = (int16_t)(i * 7u % 34u);
            cur.x[X_TLENGTH] = (int16_t)(1u + i * 5u % 16u);
            cur.x[X_TKEEP] = (int16_t)(i % 3u);
            if (i % 9u == 8u)
                memset(cur.step, 0, sizeof cur.step);
            host_render(buf, 2048);
            for (j = 0; j < NVOICE; j++)
                ok &= snd.v[j].note < 128u;
        }
    }
    check("any setting turned while it plays: notes stay on the keyboard", ok);
    {
        preset_t p;                                     /* a preset stored by 0.6 */
        fresh();
        preset_default(&p, 0);
        p.version = 4;
        p.x[X_PRANGE] = 81;
        for (i = X_TSRC; i < X_MAX; i++)
            p.x[i] = 0;
        store_save(6, APP_ID, &p, sizeof p);
        preset_load(6);
        check("a preset saved by 0.6: PLACES kept, every step sounds", cur.x[X_PRANGE] == 81 && cur.x[X_TCHANCE] == 100 && !cur.x[X_TSRC]);
    }
}

static void tide_test(void)
{
    uint32_t c, i, turns[3] = {0}, t, pairs = 0;
    int32_t lo[3] = {99999, 99999, 99999}, hi[3] = {-99999, -99999, -99999}, was[3] = {0}, jump = 0, side[3] = {0};
    int ok = 1;
    fresh();
    cur.x[X_DSPEED] = 0;                                /* the fastest: 15 s a turn for FILTER */
    for (i = 0; i < 1378u * 3600u; i++) {               /* an hour */
        tide_tick();
        for (c = 0; c < 3u; c++) {
            int32_t o = tide.out[c];
            lo[c] = o < lo[c] ? o : lo[c];
            hi[c] = o > hi[c] ? o : hi[c];
            if (i)
                jump = abs(o - was[c]) > jump ? abs(o - was[c]) : jump;
            was[c] = o;
            if (o > 6000 && side[c] <= 0) {             /* up through the middle */
                side[c] = 1;
                turns[c]++;
            } else if (o < -6000)
                side[c] = -1;
        }
    }
    for (c = 0; c < 3u; c++)
        ok &= lo[c] < -24000 && hi[c] > 24000;
    printf("  TIDE: %d..%d %d..%d %d..%d, turns %u %u %u an hour, steps of %d at most\n", lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], turns[0], turns[1], turns[2], jump);
    check("TIDE: an hour: each goes nearly all the way, both ways", ok);
    check("... each at its own pace, in no step above 1 %", turns[2] > turns[0] && turns[0] > turns[1] && turns[0] > 120u && turns[0] < 280u && jump < 330);
    cur.x[X_DSPEED] = 56;                               /* 32 min */
    t = (uint32_t)tide.x[0];
    for (i = 0; i < 1378u * 60u; i++)
        tide_tick();
    check("SPEED at its slowest: still moving", (uint32_t)tide.x[0] != t);
    for (i = 0; i < 2000000u; i++)                      /* 300 turns, a week at the slowest: it never leaves, never stops */
        for (c = 0; c < 3u; c++) {
            tide_step(c);
            pairs += abs(tide.x[c]) > 3 * TD_ONE;
        }
    for (c = 0, t = (uint32_t)tide.x[0], i = 0; i < 7000u; i++) {
        tide_step(0);
        c |= abs(tide.x[0] - (int32_t)t) > TD_ONE;
    }
    check("... for a week: never out of its range, never at rest", pairs == 0u && c);

    fresh();
    tide.out[0] = tide.out[1] = tide.out[2] = 32767;
    check("depth 0: nothing moves", tide_to(0) == 0 && tide_to(1) == 0 && tide_to(2) == 0);
    snappy();                                           /* each reaches what it says */
    cur.v[V_CUTOFF] = 50;
    cur.v[V_START] = 50;
    cur.v[V_LOOP] = 20;
    cur.x[X_DFILTER] = cur.x[X_DPLACE] = 50;
    snd.cut_set = 0;
    filter_set();
    c = (uint32_t)snd.cut;
    {
        voice_t v;
        uint32_t up;
        memset(&v, 0, sizeof v);
        voice_region(&v);
        up = v.start;
        tide.out[0] = tide.out[1] = -32767;
        snd.cut_set = 0;
        filter_set();
        voice_region(&v);
        check("FILTER and PLACE at 50 %: a quarter of the way each way", abs((int32_t)c - 75 * 256) < 30 && abs(snd.cut - 25 * 256) < 30 &&
              abs((int32_t)up - (int32_t)(smp(0)->len / 4u * 3u)) < 40 && abs((int32_t)v.start - (int32_t)(smp(0)->len / 4u)) < 40);
    }
    cur.v[V_MODE] = MODE_GRAIN;
    cur.v[V_GSIZE] = 26;
    cur.v[V_GDENS] = 16;
    cur.x[X_DGRAIN] = 100;
    tide.out[2] = 32767;
    c = (uint32_t)(grain_val(V_GSIZE, LT_SIZE) * 100 + grain_val(V_GDENS, LT_DENS));
    tide.out[2] = -32767;
    check("GRAINS: size and density together; spread and scan stay", c >= 5131u && grain_val(V_GSIZE, LT_SIZE) <= 1 && grain_val(V_GDENS, LT_DENS) <= 1 &&
          grain_val(V_GSPREAD, LT_SPREAD) == cur.v[V_GSPREAD] && grain_val(V_GSCAN, LT_SCAN) == cur.v[V_GSCAN]);
    cur.x[X_DSPEED] = 0;                                /* the screen follows, seldom */
    go(PG_TIDE);
    turn(EN_K2, 20);
    for (c = 0, i = 0; i < 125u; i++) {
        host_render(buf, 704);
        host_frame();
        c += host_blits != 0u;
    }
    check("the TIDE page moves, a few times a second", c >= 3u && c <= 20u);
    shot("tide");
    fresh();
    go(PG_TIDE);
    turn(EN_K4, 30);
    shot("tide_grains");
}

int main(void)
{
    if (system("mkdir -p build/shots"))
        return 1;
    screen();
    controls();
    persistence();
    sound();
    envelope();
    filter();
    loops();
    lfo();
    chorus_test();
    scales();
    sequencer();
    load();
    grains();
    lfo_curve();
    grain_lfo();
    stereo();
    resample();
    turing();
    places();
    source();
    tide_test();
    puts(failed ? "APP TEST FAILED" : "app test passed");
    return failed ? 1 : 0;
}
