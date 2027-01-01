/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* fm1-firmware-thing: a texture and drone sampler (docs/SPEC.md). This file holds the app contract's main-loop side (app.h): boot,
 * the controls, the LEDs; the parts are data.c (presets), seq.c (the pattern), sound.c (the audio ISR), ui.c (the
 * screens), included below in dependency order. */
#ifndef APP_NAME
#define APP_NAME "fm1-firmware-thing"    /* (web/make_site.py and web/emu/build.sh read this line) */
#define APP_LINE1 "fm1-firmware-"                /* the start screen's two lines: in the large font it is too wide for one */
#define APP_LINE2 "thing"
#endif
#define APP_SHORT "fft"          /* where the whole name does not fit */
#ifndef APP_VERSION
#define APP_VERSION "v1.1"       /* build.py --release X.Y; the package identity follows it */
#endif
#define APP_ID 0x3876C6BFu       /* this app's records in the store (store.c): every app its own */

#include "samples.h"
#include "tables.h"
#include "data.c"
#include "seq.c"
#include "sound.c"
#include "ui.c"

static const uint8_t WHITE_KEY[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};   /* from F3 */

static void page_go(uint32_t page)
{
    if (page == PG_SAVE) {
        ui.back = ui.page;
        ui.slot = set.preset;
        ui.slot_used = (uint8_t)preset_used(ui.slot);
    }
    ui.result = 0;
    ui.page = (uint8_t)page;
    if (page != PG_RSMP && rs.state == RS_ARM)   /* armed, and nothing came */
        rs.state = RS_IDLE;
    if (page != PG_SEQ && rec.on) {              /* step entry lives on the SEQ page */
        rec.on = 0;
        rec_reset();
    }
}

/* SOURCE turned on: the sequence as written, at once: TURING on, its LENGTH and clock the sequence's; off: all as before */
static struct { uint8_t on; int16_t ton, step, length; } src_was;
static void source_set(void)
{
    if (cur.x[X_TSRC]) {
        src_was.on = 1;
        src_was.ton = cur.x[X_TON];
        src_was.step = cur.x[X_TSTEP];
        src_was.length = cur.x[X_TLENGTH];
        cur.x[X_TLENGTH] = cur.v[V_LENGTH];
        cur.x[X_TSTEP] = STEP_TEMPO;
        cur.x[X_TON] = 1;
    } else if (src_was.on) {
        src_was.on = 0;
        cur.x[X_TLENGTH] = src_was.length;
        cur.x[X_TSTEP] = src_was.step;
        cur.x[X_TON] = src_was.ton;
    }
}

static void preset_go(uint32_t i)                /* another preset: the notes of the one before fade */
{
    preset_load(i);
    src_was.on = 0;
    snd.off_req = 1;
    rec_reset();
    if (rec.cursor >= cur.v[V_LENGTH])
        rec.cursor = 0;
}

static void app_buttons(uint32_t pressed)
{
    uint32_t p;
    if (pressed & panel_mask(B_SAVE)) {
        if (ui.page != PG_SAVE)
            page_go(PG_SAVE);
        else if (!ui.result) {
            for (p = 0; p < PHRASE && !phrase_new; p++)          /* the phrase as it has become */
                cur.phrase[p] = tur.cell[p];
            for (p = 0; p < PHRASE && !place_new; p++)
                cur.place[p] = pl.cell[p];
            ui.result = preset_save(ui.slot) ? -1 : 1;
            ui.slot_used = (uint8_t)preset_used(ui.slot);
        }
    }
    for (p = 0; p < PG_SAVE; p++)                /* a page button: its page, again: its second one, HOME; from SAVE: the page it covered */
        if (pressed & panel_mask(PAGE[p].btn))
            page_go(ui.page == PG_SAVE && p == PG_HOME ? ui.back
                    : p == PG_HOME && ui.page == p && cur.v[V_MODE] == MODE_GRAIN ? PG_GRAIN     /* HOME again: the grains */
                    : p == PG_SEQ ? (ui.page == PG_TURING ? PG_PLACES : ui.page == PG_PLACES ? PG_SEQ : ui.page == PG_SEQ ? PG_SOURCE : ui.page == PG_SOURCE ? PG_HOME : PG_TURING)
                    : p == PG_LFO && ui.page == PG_LFO ? PG_TIDE
                    : p == PG_FX && ui.page == PG_FX ? PG_STEREO
                    : ui.page == p || (p == PG_LFO && ui.page == PG_TIDE) || (p == PG_FX && ui.page == PG_STEREO) ? PG_HOME : p);
    if (pressed & panel_mask(B_ARP))
        snd.hold ^= 1u;
    if (pressed & panel_mask(B_PLAY))
        seq.run ^= 1u;
    if (pressed & panel_mask(B_REC)) {
        if (ui.page == PG_SEQ) {                 /* REC: steps there, sound anywhere else */
            rec.on ^= 1u;
            rec_reset();
        } else if (ui.page != PG_RSMP) {
            page_go(PG_RSMP);
            rs.silent = 0;
        } else
            rs_button();
    }
    if (!panel_held(B_OCTDN) || !panel_held(B_OCTUP)) {   /* (both: the platform's recovery hold) */
        if (pressed & panel_mask(B_OCTDN))
            snd.oct = (int8_t)clampi(snd.oct - 1, -3, 3);
        if (pressed & panel_mask(B_OCTUP))
            snd.oct = (int8_t)clampi(snd.oct + 1, -3, 3);
    }
}

static int32_t wrap(int32_t v, int32_t n) { return ((v % n) + n) % n; }

static void app_knobs(void)
{
    int32_t s, k;
    if ((s = panel_enc(EN_PRESET)) != 0) {
        if (ui.page == PG_SAVE) {
            ui.slot = (uint8_t)wrap(ui.slot + s, PRESETS);
            ui.slot_used = (uint8_t)preset_used(ui.slot);
            ui.result = 0;
        } else
            preset_go((uint32_t)wrap(set.preset + s, PRESETS));
    }
    s = panel_enc(EN_SELECT);
    if (s && ui.page == PG_SEQ) {
        rec.cursor = (uint8_t)wrap(rec.cursor + s, cur.v[V_LENGTH]);
        rec_reset();
    } else if (s && ui.page == PG_TURING) {      /* another phrase; back: the one before */
        phrase_make(&cur, (uint32_t)wrap(cur.x[X_TSEED] + s, 10000));
        phrase_new = 1;
        dirty = 1;
    } else if (s && ui.page == PG_PLACES) {
        place_make(&cur, (uint32_t)wrap(cur.x[X_PSEED] + s, 10000));
        place_new = 1;
        dirty = 1;
    } else if (s && ui.page != PG_SAVE) {
        uint32_t to = cur_smp;
        for (k = s < 0 ? -s : s; k; k--)
            to = smp_next(to, s > 0);
        smp_choose(to);
    }
    s = panel_enc(EN_ALGO);
    if (s && ui.page == PG_SEQ)
        step_type(rec.cursor, (uint32_t)wrap(cur.step[rec.cursor].type + s, NSTEP));
    else if (s && (ui.page == PG_TURING || ui.page == PG_PLACES || ui.page == PG_SOURCE)) {
        cur.x[ui.page == PG_PLACES ? X_PON : X_TON] = s > 0;
        dirty = 1;
    } else if (s && ui.page != PG_SAVE) {
        cur.v[V_MODE] = (int16_t)wrap(cur.v[V_MODE] + s, NMODE);
        dirty = 1;
    }
    for (k = 0; k < 4; k++) {
        int16_t *v, was;
        const param_t *p = knob_param((uint32_t)k, &v);
        s = panel_enc((uint32_t)(EN_K1 + k));
        if (!s || !p)
            continue;
        was = *v;
        *v = (int16_t)clampi(was + s, p->lo, p->hi);
        if (*v == was)
            continue;
        if (ui.page != PG_GLO && ui.page != PG_RSMP)
            dirty = 1;
        else if (v == &set.g[G_PALETTE]) {
            palette_set((uint32_t)*v);
            app_redraw = 1;
        }
        if (v == &cur.x[X_TSRC])
            source_set();
        if (rec.cursor >= cur.v[V_LENGTH])
            rec.cursor = (uint8_t)(cur.v[V_LENGTH] - 1);
    }
    if (ui.page == PG_GRAIN && cur.v[V_MODE] != MODE_GRAIN)      /* another mode, another preset */
        page_go(PG_HOME);
}

/* what can be pressed glows, what is on is lit */
static void app_leds(void)
{
    uint32_t i, on = fm1_in.buttons, keys = 0, glow = (1u << 27) - 1u, blink = (fm1_ms >> 8) & 1u;
    uint32_t mode = (uint32_t)set.g[G_LEDS], dim = mode == LEDS_ON || mode == LEDS_DIM;
    on |= panel_mask(PAGE[ui.page].btn);
    if (snd.oct)                                 /* the octave is moved: seen without the finger on it */
        on |= panel_mask(snd.oct < 0 ? B_OCTDN : B_OCTUP);
    if (snd.hold)
        on |= panel_mask(B_ARP);
    if (seq.run)
        on |= panel_mask(B_PLAY);
    if (rec.on)
        on |= panel_mask(B_REC);
    if (snd.keys_off) {                          /* the steps on the white keys: filled ones lit, the cursor blinks; */
        glow = 0;                                /* the pattern's length glows */
        for (i = 0; i < STEPS; i++) {
            if (seq_on(i) ? cur.step[i].type == ST_REST
                                         : i == rec.cursor ? blink : cur.step[i].type != ST_REST)
                keys |= 1u << WHITE_KEY[i];
            if (i < (uint32_t)cur.v[V_LENGTH])
                glow |= 1u << WHITE_KEY[i];
        }
    } else
        keys = fm1_in.notes | snd.lit;
    if (mode == LEDS_OFF)
        on = keys = 0;
    fm1_led_dim_level(mode == LEDS_DIM);
    for (i = 0; i < 14u; i++) {
        fm1_led_key(i, (int)((on >> i) & 1u));
        fm1_led_dim_key(i, (int)dim);
    }
    for (i = 0; i < 27u; i++) {
        fm1_led_key(14u + i, (int)((keys >> i) & 1u));
        fm1_led_dim_key(14u + i, (int)(dim & (glow >> i)));
    }
}

static void app_master(void)                     /* the MASTER pot (10 bits), smoothed, squared for the ear */
{
    static int32_t f = -1;
    int32_t v = fm1_adc_read(FM1_ADC_MASTER);
    if (v < 0)
        return;                                  /* (no reading this time) */
    f = f < 0 ? v << 4 : f + ((v << 4) - f) / 8;
    v = f >> 4;
    v = v < 8 ? 0 : v > 1010 ? 1024 : v;
    snd.master = (uint16_t)(v * v >> 10);
}

static void app_init(void)
{
    data_init();
    palette_set((uint32_t)set.g[G_PALETTE]);
    app_master();
    fm1_input_note_edges();
    ui.splash = 1;
    ui.t0 = fm1_ms;
    app_redraw = 1;
    ui_draw();
}

static void app_frame(void)
{
    uint32_t i, pressed = fm1_input_edges(0), notes = fm1_input_note_edges();
    if (ui.splash && (pressed || notes || fm1_ms - ui.t0 >= SPLASH_MS)) {
        ui.splash = 0;
        app_redraw = 1;
    }
    app_buttons(pressed);
    app_knobs();
    if (rs_finish() && ui.page == PG_RSMP)       /* the new sound: there it is */
        page_go(PG_HOME);
    snd.keys_off = ui.page == PG_SEQ && !rec.on;
    if (snd.keys_off)
        for (i = 0; i < STEPS; i++)
            if (((notes >> WHITE_KEY[i]) & 1u) && i < (uint32_t)cur.v[V_LENGTH])
                rec.cursor = (uint8_t)i;
    if (rec.on)
        rec_keys(notes, fm1_in.notes, KEY0 + 12 * snd.oct);
    app_master();
    app_leds();
    ui_draw();
}

static const char *app_fault_name(void) { return APP_SHORT " CRASH"; }
