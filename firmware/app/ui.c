/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* The screens (main loop). Four strips, each drawn only when its signature changes: the header (preset, sample, HOLD
 * PLAY REC), the middle (what the page shapes), the play position under the waveform, the four knobs. */
enum { PG_HOME, PG_FX, PG_ENV, PG_LFO, PG_EDIT, PG_SCL, PG_GLO, PG_SEQ, PG_SAVE, PG_GRAIN, PG_RSMP, PG_TURING, PG_TIDE, PG_PLACES, PG_SOURCE, PG_STEREO, NPAGE };
#define NONE 255u
#define X 64u                                    /* in PAGE: X + X_* (data.c) */
#define SPLASH_MS 1000u
#define HEAD_H 26u
#define MID_Y 28u
#define MID_H 120u
#define POS_Y 148u
#define POS_H 8u
#define FOOT_Y 164u
#define FOOT_H 70u

static const struct { const char *name; uint8_t btn, v[4]; } PAGE[NPAGE] = {   /* v: V_* (GLO: G_*) of KNOB 1..4 */
    [PG_HOME] = {"TEXTURE", B_HOME, {V_START, V_LOOP, V_CUTOFF, V_CHORUS}},
    [PG_FX] = {"CHORUS", B_FX, {V_CRATE, V_CDEPTH, V_CHORUS, V_WIDTH}},
    [PG_ENV] = {"ENVELOPE", B_ENV, {V_ATT, V_DEC, V_SUS, V_REL}},
    [PG_LFO] = {"LFO", B_LFO, {V_LRATE, V_LDEPTH, V_LSHAPE, V_LTARGET}},
    [PG_EDIT] = {"SOUND", B_EDIT, {V_TUNE, V_FINE, V_RESO, V_LEVEL}},
    [PG_SCL] = {"SCALE", B_SCL, {V_SCALE, V_ROOT, NONE, NONE}},
    [PG_GLO] = {"GLOBAL", B_GLO, {G_CHANNEL, G_PALETTE, G_LEDS, NONE}},
    [PG_SEQ] = {"SEQUENCE", B_SEQ, {V_TEMPO, V_GATE, V_SWING, V_LENGTH}},
    [PG_GRAIN] = {"GRAINS", B_HOME, {V_GSIZE, V_GSPREAD, V_GDENS, V_GSCAN}},     /* HOME again, in GRAIN mode */
    [PG_RSMP] = {"RESAMPLE", B_REC, {0, NONE, NONE, NONE}},      /* KNOB 1: resample.c RS_LEN */
    [PG_TURING] = {"TURING", B_SEQ, {X + X_TSTEP, X + X_TCHANGE, X + X_TLENGTH, X + X_TSPAN}},   /* SEQ: first this, PLACES, SEQUENCE, SOURCE */
    [PG_SOURCE] = {"SOURCE", B_SEQ, {X + X_TSRC, X + X_TKEEP, X + X_TGRAV, X + X_TCHANCE}},
    [PG_PLACES] = {"PLACES", B_SEQ, {X + X_PSTEP, X + X_PCHANGE, X + X_PLENGTH, X + X_PRANGE}},
    [PG_TIDE] = {"TIDE", B_LFO, {X + X_DSPEED, X + X_DFILTER, X + X_DPLACE, X + X_DGRAIN}},      /* LFO again */
    [PG_STEREO] = {"STEREO", B_FX, {X + X_SSPREAD, NONE, NONE, NONE}},           /* FX again */
    [PG_SAVE] = {"SAVE", B_SAVE, {NONE, NONE, NONE, NONE}},
};

static struct {
    uint8_t page, back, slot, slot_used, splash;
    int8_t result;                               /* SAVE: 1 stored, -1 failed, 0 not pressed yet */
    uint32_t t0, sig[4];
    uint32_t row_ms, row;                        /* TURING, PLACES: when the one that plays was read; its number, 0: stopped */
    uint32_t tide_ms, tide;                      /* TIDE: when its marks were read; their places, 8 bits each */
    uint32_t pan_ms;                             /* STEREO: when the voices were read; each one's x, 0: silent */
    uint8_t pan[NVOICE];
    uint32_t load_ms, load;                      /* GLOBAL: the audio's load %, voices << 8, shed << 16 */
} ui;

static uint32_t sig_add(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static uint32_t sig_mem(uint32_t h, const void *p, uint32_t n)
{
    const uint8_t *b = p;
    while (n--)
        h = sig_add(h, *b++);
    return h;
}

/* the page's knob k: its parameter and where its value lives (0: nothing on this knob) */
static const param_t *knob_param(uint32_t k, int16_t **v)
{
    uint32_t i = PAGE[ui.page].v[k];
    if (i == NONE)
        return 0;
    if (ui.page == PG_RSMP) {
        *v = &rs.len;
        return &RS_LEN;
    }
    if (i >= X) {
        *v = &cur.x[i - X];
        return &XPARAM[i - X];
    }
    *v = ui.page == PG_GLO ? &set.g[i] : &cur.v[i];
    return ui.page == PG_GLO ? &GLOBAL[i] : &PARAM[i];
}

static void draw_head(void)
{
    char b[8] = "P";
    int32_t x;
    cv_begin(240, HEAD_H, T_BG);
    b[1] = (char)('0' + (set.preset + 1u) / 10u);
    b[2] = (char)('0' + (set.preset + 1u) % 10u);
    b[3] = dirty ? '*' : 0;
    b[4] = 0;
    cv_text(6, 4, &AF_M, b, T_ACCENT);
    cv_text_fit(46, 6, &AF_S, smp_missing ? "NO SAMPLE" : smp(cur_smp)->name, smp_missing ? T_REC : T_TEXT, T_BG, 88);
    x = cv_text_r(234, 6, &AF_S, "REC", rec.on || rs.state != RS_IDLE ? T_REC : T_DIM, T_BG);
    x = cv_text_r(x - 8, 6, &AF_S, "PLAY", seq.run ? T_ACCENT : T_DIM, T_BG);
    cv_text_r(x - 8, 6, &AF_S, "HOLD", snd.hold ? T_ACCENT : T_DIM, T_BG);
    cv_blit(0, 0);
}

static void draw_wave(void)      /* the sample, the region that plays bright; GRAINS: also as far as SPREAD reaches */
{
    const smp_t *s = smp(cur_smp);
    voice_t r;
    uint32_t i, far = ui.page == PG_GRAIN ? s->len / 200u * (uint32_t)cur.v[V_GSPREAD] : 0u;
    memset(&r, 0, sizeof r);
    r.smp = cur_smp;
    region_at(&r, cur.v[V_START] * 32768 / 100);
    for (i = 0; i < SMP_OV_N; i++) {
        uint32_t at = i * (s->len / SMP_OV_N);
        int32_t h = 1 + s->ov[i] * 44 / 127, in = at >= r.start && at < r.end;
        int near = at + far >= r.start && at < r.end + far;
        cv_rect(4 + 2 * (int32_t)i, 70 - h, 1, 2 * h, in ? T_THEME : near ? T_MID : T_DIM);
    }
    cv_rect(4 + (int32_t)(r.start / 64u * 232u / (s->len / 64u)), 22, 1, 96, T_ACCENT);
    cv_rect(3 + (int32_t)(r.end / 64u * 232u / (s->len / 64u)), 22, 1, 96, T_ACCENT);
}

static void draw_env(void)                       /* attack, decay, sustain, release: times on their own exponential scale */
{
    int32_t a = 4 + cur.v[V_ATT] * 60 / 98, d = a + 4 + cur.v[V_DEC] * 60 / 98, y = 110 - cur.v[V_SUS] * 80 / 100;
    int32_t r = 180 + cur.v[V_REL] * 52 / 96;
    cv_line_t(4, 110, a, 30, T_THEME, 2);
    cv_line_t(a, 30, d, y, T_THEME, 2);
    cv_line_t(d, y, 180, y, T_THEME, 2);
    cv_line_t(180, y, r, 110, T_THEME, 2);
}

static int32_t lfo_at(uint32_t ph, int32_t shape)        /* Q15; ph: periods, Q16 */
{
    static const int8_t RND[8] = {40, -96, 120, -24, 72, -120, 16, 104};
    int32_t p = (int32_t)(ph & 0xFFFFu), a, b;
    if (shape == 0)
        return sine(ph << 16);
    if (shape == 1)
        return p < 16384 ? 2 * p : p < 49152 ? 65536 - 2 * p : 2 * p - 131072;
    a = RND[ph >> 16 & 7u] * 256;                /* RANDOM: a new value every period */
    b = RND[((ph >> 16) + 1u) & 7u] * 256;
    return a + (b - a) / 256 * (p >> 8);
}

/* half a period across the screen at the slowest RATE, twelve at the fastest (the real range, 1:512, is not to be seen
 * at one scale); every step of the knob draws the curve tighter */
static void draw_lfo(void)
{
    uint32_t x, r = (uint32_t)cur.v[V_LRATE], step = 141u + 10u * r + r * r / 2u;
    int32_t y0 = 0;
    cv_rect(4, 70, 232, 1, T_LINE);
    for (x = 0; x < 232u; x += 2u) {
        int32_t y = 70 - lfo_at(x * step, cur.v[V_LSHAPE]) / 256 * (4 + cur.v[V_LDEPTH]) * 42 / (104 * 128);
        if (x)
            cv_line_t(2 + (int32_t)x, y0, 4 + (int32_t)x, y, T_THEME, 2);
        y0 = y;
    }
}

static void draw_filter(void)                    /* EDIT: the low-pass, its corner from HOME's FILTER */
{
    int32_t c = 40 + cur.v[V_CUTOFF] * 150 / 100, p = 60 - cur.v[V_RESO] * 32 / 100;
    cv_line_t(4, 60, c - 24, 60, T_THEME, 2);
    cv_line_t(c - 24, 60, c, p, T_THEME, 2);
    cv_line_t(c, p, c + 34, 112, T_THEME, 2);
}

static void draw_scale(void)                     /* an octave from C: the scale's notes filled, the root in the accent */
{
    static const uint8_t WHITE[7] = {0, 2, 4, 5, 7, 9, 11}, BLACK[5] = {1, 3, 6, 8, 10}, BX[5] = {0, 1, 3, 4, 5};
    uint32_t i, root = (uint32_t)cur.v[V_ROOT], m = SCALE[cur.v[V_SCALE]];
    for (i = 0; i < 12u; i++) {
        uint32_t n = i < 7u ? WHITE[i] : BLACK[i - 7u];
        int32_t x = i < 7u ? 11 + (int32_t)i * 32 : 30 + BX[i - 7u] * 32, y = i < 7u ? 70 : 28;
        int in = (int)((m >> ((n + 12u - root) % 12u)) & 1u);
        cv_rrect(x, y, 26, 36, 4, n == root ? T_ACCENT : in ? T_SEL : T_RAISE, T_BG);
        cv_text_in(x, y + CAP_IN(S, 36), 26, &AF_S, L_NOTE[n], in ? T_INK : T_MID, n == root ? T_ACCENT : in ? T_SEL : T_RAISE);
    }
}

static void draw_two(const char *l, const char *a, const char *r, const char *b)     /* two large values */
{
    cv_text_in(0, 40, 120, &AF_S, l, T_MID, T_BG);
    cv_text_in(0, 60, 120, &AF_L, a, T_THEME, T_BG);
    cv_text_in(120, 40, 120, &AF_S, r, T_MID, T_BG);
    cv_text_in(120, 60, 120, &AF_L, b, T_THEME, T_BG);
}

static void draw_steps(void)
{
    char b[40] = "", t[12];
    const step_t *c = &cur.step[rec.cursor];
    uint32_t i;
    for (i = 0; i < STEPS; i++) {
        const step_t *s = &cur.step[i];
        int32_t x = 5 + (int32_t)(i & 7u) * 29, y = 24 + (int32_t)(i >> 3) * 34;
        int play = seq_on(i), in = i < (uint32_t)cur.v[V_LENGTH];
        uint16_t f = play ? T_ACCENT : !in ? T_BG : s->type == ST_NOTE ? T_SEL : s->type == ST_TIE ? T_TINT : T_RAISE;
        if (i == rec.cursor)
            cv_rrect(x - 2, y - 2, 30, 32, 5, rec.on ? T_REC : T_TEXT, T_BG);
        cv_rrect(x, y, 26, 28, 4, f, i == rec.cursor ? (rec.on ? T_REC : T_TEXT) : T_BG);
        fmt_int(t, (int32_t)i + 1);
        cv_text_in(x, y + CAP_IN(S, 28), 26, &AF_S, t, play || (in && s->type == ST_NOTE) ? T_INK : in ? T_TEXT : T_DIM, f);
        if (in && s->type == ST_TIE)
            cv_rect(x + 3, y + 23, 20, 2, play ? T_INK : T_THEME);
    }
    fmt_int(b, rec.cursor + 1);
    add(b, "  ", sizeof b);
    if (c->type != ST_NOTE)
        add(b, L_STEP[c->type], sizeof b);
    else
        for (i = 0; i < c->n; i++) {
            note_text(t, c->note[i]);
            add(b, i ? " " : "", sizeof b);
            add(b, t, sizeof b);
        }
    cv_text(6, 97, &AF_M, b, T_TEXT);
}

/* the phrase: each place's height, those beyond LENGTH dim; with SOURCE a changed step brighter than the written ones, a
 * written one that it hides as a line. Returns how many are changed */
static uint32_t draw_row(void)
{
    uint8_t pool[STEPS * CHORD];
    uint32_t i, src = src_pool(pool), len = (uint32_t)cur.x[X_TLENGTH], changed = 0;
    int32_t lo = 127, hi = 0;
    for (i = 0; i < src; i++) {
        lo = pool[i] < lo ? pool[i] : lo;
        hi = pool[i] > hi ? pool[i] : hi;
    }
    hi += 12 * (cur.x[X_TSPAN] - 1);
    for (i = 0; i < PHRASE; i++) {
        int32_t x = 5 + (int32_t)i * 29 / 2, h = 6 + tur.cell[i] * 56 / 255, play = ui.row == i + 1u;
        uint32_t alt = src && i < len && (tur.changed >> i & 1u);
        step_t s;
        if (src && i < len) {
            tur_get(i, &s);
            h = s.type == ST_NOTE ? 6 + clampi((s.note[0] - 12 * snd.oct - lo) * 56 / (hi - lo + 1), 0, 56) : s.type == ST_TIE ? 3 : 1;
            changed += alt;
        }
        cv_rrect(x, 88 - h, 12, h, h > 5 ? 3 : 0, i >= len ? T_RAISE : play ? T_ACCENT : alt ? T_TEXT : T_SEL, T_BG);
        if (alt && cur.step[i].type == ST_NOTE)
            cv_rect(x, 82 - clampi((cur.step[i].note[0] - lo) * 56 / (hi - lo + 1), 0, 56), 12, 2, T_SEL);
    }
    return changed;
}

static void draw_turing(void)                    /* the step's real length, the note that plays, the scale */
{
    char b[24] = "", t[12];
    uint32_t gate;
    step_t s;
    (void)draw_row();
    fmt_time(t, tur_ms(&gate));
    add(b, "EVERY ", sizeof b);
    add(b, t, sizeof b);
    cv_text(6, 97, &AF_M, b, T_TEXT);
    b[0] = 0;
    if (ui.row) {
        tur_get((ui.row - 1u) & (PHRASE - 1u), &s);
        if (s.type == ST_NOTE)
            note_text(b, s.note[0]);
    } else {
        add(b, L_NOTE[cur.v[V_ROOT]], sizeof b);
        add(b, " ", sizeof b);
        add(b, L_SCALE[tur_scale()], sizeof b);
    }
    cv_text_r(234, 97, &AF_M, b, ui.row ? T_ACCENT : T_MID, T_BG);
}

static void draw_source(void)
{
    char b[24] = "", t[12];
    uint8_t pool[STEPS * CHORD];
    uint32_t n = draw_row();
    if (!cur.x[X_TSRC])
        add(b, "TURING'S OWN PHRASE", sizeof b);
    else if (!src_pool(pool))
        add(b, "WRITE A SEQUENCE", sizeof b);
    else if (!n)
        add(b, "AS WRITTEN", sizeof b);
    else {
        fmt_int(b, (int32_t)n);
        add(b, " OF ", sizeof b);
        fmt_int(t, cur.x[X_TLENGTH]);
        add(b, t, sizeof b);
        add(b, " CHANGED", sizeof b);
    }
    cv_text(6, 97, &AF_M, b, cur.x[X_TSRC] && !src_pool(pool) ? T_REC : T_TEXT);
}

static void row_read(uint32_t page)              /* eight times a second: a redraw takes longer than the shortest steps */
{
    if (ui.row && seq.run && fm1_ms - ui.row_ms < 125u)
        return;
    ui.row_ms = fm1_ms;
    ui.row = page != PG_PLACES ? (seq.run && cur.x[X_TON] ? tur.pos + 1u : 0u) : seq.run && cur.x[X_PON] ? pl.pos + 1u : 0u;
}

/* the recording, as far as RANGE reaches bright; a mark for each place, the one being read in the accent */
static void draw_places(void)
{
    const smp_t *s = smp(cur_smp);
    int32_t from = cur.v[V_START] * 232 / 100, wide = (232 - from) * cur.x[X_PRANGE] / 100;
    uint32_t i, n = (uint32_t)cur.x[X_PLENGTH];
    for (i = 0; i < SMP_OV_N; i++) {
        int32_t x = 2 * (int32_t)i, h = 1 + s->ov[i] * 34 / 127;
        cv_rect(4 + x, 62 - h, 1, 2 * h, x >= from && x <= from + wide ? T_THEME : T_DIM);
    }
    for (i = 0; i <= n; i++) {                   /* (the one being read last, over the others) */
        uint32_t k = i < n ? i : ui.row - 1u;
        if (k < n)
            cv_rect(3 + from + wide * pl.cell[k] / 256, i < n ? 102 : 24, i < n ? 2 : 3, i < n ? 12 : 90, i < n ? T_TEXT : T_ACCENT);
    }
}

static void tide_read(void)                      /* four times a second: where the three are on their lines */
{
    uint32_t c, r = 0;
    if (ui.tide && fm1_ms - ui.tide_ms < 250u)
        return;
    ui.tide_ms = fm1_ms;
    for (c = 0; c < TD_N; c++)
        r |= (uint32_t)(78 + tide_to(c) * 74 / 32768) << 8u * c;
    ui.tide = r;
}

static void draw_tide(void)                      /* three lines, as wide as their depth, and the water's mark on each */
{
    uint32_t c;
    for (c = 0; c < TD_N; c++) {
        int32_t y = 36 + (int32_t)c * 30, w = cur.x[X_DFILTER + c] * 74 / 100, x = 72 + (int32_t)(ui.tide >> 8u * c & 255u);
        cv_text(6, y - 6, &AF_S, XPARAM[X_DFILTER + c].name, w ? T_TEXT : T_DIM);
        cv_rect(76, y, 149, 1, T_LINE);
        cv_rect(150 - w, y - 1, 2 * w + 1, 3, T_THEME);
        cv_rrect(x - 4, y - 9, 9, 19, 4, w ? T_ACCENT : T_RAISE, T_BG);
    }
}

static void pan_read(void)                       /* eight times a second */
{
    uint32_t i;
    if (fm1_ms - ui.pan_ms < 125u)
        return;
    ui.pan_ms = fm1_ms;
    for (i = 0; i < NVOICE; i++)
        ui.pan[i] = snd.v[i].on ? (uint8_t)(120 + snd.v[i].pan * 96 / PAN_MOST) : 0u;
}

static void draw_pan(void)                       /* as far as SPREAD reaches, and a mark for each voice where it is */
{
    int32_t w = cur.x[X_SSPREAD] * 96 / 100;
    uint32_t i;
    cv_text(6, 97, &AF_M, "L", T_MID);
    cv_text_r(234, 97, &AF_M, "R", T_MID, T_BG);
    cv_rect(120, 20, 1, 72, T_LINE);
    for (i = 0; i < NVOICE; i++) {
        int32_t y = 22 + (int32_t)i * 9;
        cv_rect(120 - w, y + 2, 2 * w + 1, 1, T_TINT);
        if (ui.pan[i])
            cv_rrect(ui.pan[i] - 7, y - 1, 15, 7, 3, i == snd.newest ? T_ACCENT : T_THEME, T_BG);
    }
    cv_text_in(40, 97, 160, &AF_S, cur.v[V_LTARGET] == LT_PAN && cur.v[V_LDEPTH] ? "MOVED BY THE LFO" : w ? "EACH NOTE ITS PLACE" : "ALL IN THE MIDDLE", T_MID, T_BG);
}

static void draw_resample(void)
{
    static const char *const LEN[3] = {"0.25", "0.50", "1.00"};
    uint32_t st = rs.state;
    cv_text_in(0, 30, 240, &AF_L, LEN[rs.len], st == RS_IDLE ? T_THEME : T_REC, T_BG);
    cv_text_in(0, 60, 240, &AF_S, rs.len == 2 ? "SECOND" : "SECONDS", T_MID, T_BG);
    cv_text_in(0, 88, 240, &AF_M, st == RS_ARM ? "PLAY A NOTE" : st != RS_IDLE ? "RECORDING" : rs.silent ? "SILENCE: NOT KEPT" : "REC: RECORD",
               st != RS_IDLE || rs.silent ? T_REC : T_TEXT, T_BG);
}

static void draw_save(void)
{
    char b[4];
    b[0] = (char)('0' + (ui.slot + 1u) / 10u);
    b[1] = (char)('0' + (ui.slot + 1u) % 10u);
    b[2] = 0;
    if (cur_smp >= SMP_N)                        /* the preset is stored, the sound cannot be */
        cv_text_r(234, 0, &AF_S, "SOUND LOST AT POWER-OFF", T_REC, T_BG);
    cv_text_in(0, 30, 240, &AF_S, "STORE IN PRESET", T_MID, T_BG);
    cv_text_in(0, 50, 240, &AF_L, b, T_ACCENT, T_BG);
    cv_text_in(0, 94, 240, &AF_M, ui.result > 0 ? "SAVED" : ui.result < 0 ? "SAVE FAILED" : ui.slot_used ? "REPLACES A PRESET" : ui.slot < FACTORY_N ? "FACTORY PRESET" : "EMPTY",
               ui.result < 0 ? T_REC : T_TEXT, T_BG);
}

/* "LOAD 23%  VOICES 4", with "  CUT 2" once the load guard (sound.c) took voices away */
static void load_text(char *b)
{
    char t[12];
    b[0] = 0;
    add(b, "LOAD ", 40);
    fmt_int(t, (int32_t)(ui.load & 255u));
    add(b, t, 40);
    add(b, "%  VOICES ", 40);
    fmt_int(t, (int32_t)(ui.load >> 8 & 255u));
    add(b, t, 40);
    if (ui.load >> 16) {
        add(b, "  CUT ", 40);
        fmt_int(t, (int32_t)(ui.load >> 16));
        add(b, t, 40);
    }
}

static void load_read(void)                      /* twice a second */
{
    uint32_t i, n = 0, l = audio_cpu_q8 * 100u / 256u;
    if (ui.load && fm1_ms - ui.load_ms < 500u)
        return;
    ui.load_ms = fm1_ms;
    for (i = 0; i < NVOICE; i++)
        n += snd.v[i].on;
    ui.load = (l > 255u ? 255u : l) | n << 8 | (uint32_t)snd.shed << 16;
}

static void draw_mid(void)
{
    char a[12], b[12], c[40];
    cv_begin(240, MID_H, T_BG);
    cv_text(6, 0, &AF_S, PAGE[ui.page].name, T_MID);
    switch (ui.page) {
    case PG_HOME:
        cv_text_r(234, 0, &AF_S, L_MODE[cur.v[V_MODE]], T_MID, T_BG);
        draw_wave();
        break;
    case PG_GRAIN:
        cv_text_r(234, 0, &AF_S, "HOME: BACK", T_MID, T_BG);
        draw_wave();
        break;
    case PG_FX:
        param_text(a, &PARAM[V_CRATE], cur.v[V_CRATE]);
        fmt_int(b, cur.v[V_CHORUS]);
        draw_two("RATE, HZ", a, "AMOUNT, %", b);
        break;
    case PG_ENV: draw_env(); break;
    case PG_LFO:
        if (cur.v[V_LTARGET] >= LT_SIZE && cur.v[V_LTARGET] <= LT_SCAN && cur.v[V_MODE] != MODE_GRAIN)
            cv_text_r(234, 0, &AF_S, "ONLY IN GRAIN MODE", T_REC, T_BG);
        draw_lfo();
        break;
    case PG_RSMP: draw_resample(); break;
    case PG_EDIT: draw_filter(); break;
    case PG_SCL: draw_scale(); break;
    case PG_GLO:
        param_text(a, &GLOBAL[G_CHANNEL], set.g[G_CHANNEL]);
        cv_text_in(0, 36, 240, &AF_L, a, T_THEME, T_BG);
        cv_text_in(0, 76, 240, &AF_S, UI_PALETTES[set.g[G_PALETTE]].name, T_TEXT, T_BG);
        load_text(c);
        cv_text_in(0, 96, 240, &AF_S, c, ui.load >> 16 ? T_REC : T_MID, T_BG);
        cv_text_r(234, 0, &AF_S, APP_SHORT " " APP_VERSION, T_MID, T_BG);
        break;
    case PG_SEQ:
        if (cur.x[X_TON])
            cv_text_r(234, 0, &AF_S, "TURING IS ON", T_MID, T_BG);
        draw_steps();
        break;
    case PG_TURING:
        cv_text_r(234, 0, &AF_S, cur.x[X_TON] ? "ON" : "OFF", cur.x[X_TON] ? T_ACCENT : T_REC, T_BG);
        draw_turing();
        break;
    case PG_SOURCE:
        cv_text_r(234, 0, &AF_S, cur.x[X_TON] ? "TURING IS ON" : "TURING IS OFF", cur.x[X_TON] ? T_MID : T_REC, T_BG);
        draw_source();
        break;
    case PG_PLACES:
        cv_text_r(234, 0, &AF_S, cur.x[X_PON] ? "ON" : "OFF", cur.x[X_PON] ? T_ACCENT : T_REC, T_BG);
        draw_places();
        break;
    case PG_TIDE:
        if (cur.x[X_DGRAIN] && cur.v[V_MODE] != MODE_GRAIN)
            cv_text_r(234, 0, &AF_S, "GRAINS: IN GRAIN MODE", T_REC, T_BG);
        draw_tide();
        break;
    case PG_STEREO: draw_pan(); break;
    case PG_SAVE: draw_save(); break;
    }
    cv_blit(0, MID_Y);
}

static uint32_t strip_x(int32_t at)              /* a place in the sample: its x under the waveform */
{
    uint32_t p = (uint32_t)(at < 0 ? 0 : at) / 64u * 116u / (smp(cur_smp)->len / 64u);
    return 4u + 2u * (p > 115u ? 115u : p);
}

/* what the strip under the waveform shows of the newest voice: its place, and its grains (0: none) */
static uint32_t pos_read(uint8_t x[1u + NGRAIN])
{
    const voice_t *v = &snd.v[snd.newest & (NVOICE - 1u)];
    uint32_t i, h = 0;
    memset(x, 0, 1u + NGRAIN);
    if ((ui.page != PG_HOME && ui.page != PG_GRAIN) || !v->on || v->smp != cur_smp || v->pos < 0)
        return 0;
    x[0] = (uint8_t)strip_x(v->pos);
    if (v->mode == MODE_GRAIN)
        for (i = 0; i < NGRAIN; i++)
            if (v->g[i].left)
                x[1u + i] = (uint8_t)strip_x((int32_t)(v->g[i].d - smp(cur_smp)->d));
    for (i = 0; i <= NGRAIN; i++)
        h = h * 251u + x[i];
    return h | 1u;
}

static void draw_pos(const uint8_t x[1u + NGRAIN])
{
    uint32_t i;
    cv_begin(240, POS_H, T_BG);
    for (i = 1; i <= NGRAIN; i++)
        if (x[i])
            cv_rect(x[i], 0, 2, POS_H, T_THEME);
    if (x[0])
        cv_rect((int32_t)x[0] - 2, 1, 6, 5, T_ACCENT);
    cv_blit(0, POS_Y);
}

static void draw_foot(void)
{
    uint32_t k;
    char b[12];
    cv_begin(240, FOOT_H, T_BG);
    if (ui.page == PG_SAVE) {
        cv_text_in(0, 8, 240, &AF_S, ui.result ? "HOME: BACK" : "SAVE: STORE     PRESETS: SLOT", T_MID, T_BG);
        if (!ui.result)
            cv_text_in(0, 32, 240, &AF_S, "HOME: CANCEL", T_MID, T_BG);
    }
    for (k = 0; k < 4u; k++) {
        int32_t x = 2 + (int32_t)k * 60;
        int16_t *v;
        const param_t *p = knob_param(k, &v);
        if (!p)
            continue;
        param_text(b, p, *v);
        cv_rrect(x, 0, 56, 68, 5, T_SURF, T_BG);
        cv_text_in(x, 6, 56, &AF_S, p->name, T_MID, T_SURF);
        cv_text_in(x, 25, 56, text_w(&AF_M, b) <= 52 ? &AF_M : &AF_S, b, T_THEME, T_SURF);
        cv_rect(x + 6, 55, 44, 3, T_RAISE);
        cv_rect(x + 6, 55, 2 + 42 * (*v - p->lo) / (p->hi - p->lo), 3, T_ACCENT);
    }
    cv_blit(0, FOOT_Y);
}

static void ui_draw(void)
{
    static uint32_t pos_ms;
    uint32_t s[4], i, h = 2166136261u, x;
    uint8_t px[1u + NGRAIN];
    if (app_redraw) {
        app_redraw = 0;
        lcd_fill(0, 0, 240, 240, T_BG);
        for (i = 0; i < 4u; i++)
            ui.sig[i] = 0;
    }
    if (ui.splash) {
        if (!ui.sig[0]) {
            draw_text_line(0, 58, 240, &AF_L, APP_LINE1, T_TEXT, T_BG, 1);
            draw_text_line(0, 92, 240, &AF_L, APP_LINE2, T_TEXT, T_BG, 1);
            draw_text_line(0, 142, 240, &AF_L, APP_VERSION, T_ACCENT, T_BG, 1);
            ui.sig[0] = 1;
        }
        return;
    }
    s[0] = sig_add(sig_add(sig_add(sig_add(h, set.preset | (uint32_t)dirty << 8), cur_smp | (uint32_t)smp_missing << 8),
                           (uint32_t)rec.on | (uint32_t)(rs.state != RS_IDLE) << 1), (uint32_t)seq.run | (uint32_t)snd.hold << 1) | 1u;
    h = sig_add(h, ui.page);
    s[1] = sig_mem(sig_mem(sig_mem(h, cur.v, sizeof cur.v), cur.x, sizeof cur.x), set.g, sizeof set.g);
    s[3] = s[1] = sig_add(s[1], (uint32_t)(ui.result + 1)) | 1u;
    s[1] = sig_add(sig_add(s[1], cur_smp), ui.slot | (uint32_t)ui.slot_used << 8);
    if (ui.page == PG_GLO) {
        load_read();
        s[1] = sig_add(s[1], ui.load);
    }
    if (ui.page == PG_TIDE) {
        tide_read();
        s[1] = sig_add(s[1], ui.tide);
    }
    if (ui.page == PG_STEREO) {
        pan_read();
        s[1] = sig_add(sig_mem(s[1], ui.pan, sizeof ui.pan), snd.newest);
    }
    if (ui.page == PG_TURING || ui.page == PG_PLACES || ui.page == PG_SOURCE) {
        row_read(ui.page);
        for (i = 0; i < PHRASE; i++)
            s[1] = sig_add(s[1], ui.page == PG_PLACES ? pl.cell[i] : (uint32_t)tur.cell[i] | (uint32_t)tur.alt[i] << 8);
        s[1] = sig_add(s[1], tur.changed | (uint32_t)tur.hit << 16);
        s[1] = sig_add(s[1], ui.row | (uint32_t)(snd.oct + 3) << 8);
    }
    if (ui.page == PG_RSMP)
        s[3] = s[1] = sig_add(s[1], (uint32_t)rs.len | (uint32_t)rs.state << 4 | (uint32_t)rs.silent << 8);
    if (ui.page == PG_SEQ)
        s[1] = sig_add(sig_mem(s[1], cur.step, sizeof cur.step), rec.cursor | (uint32_t)rec.on << 8 | (seq.run ? seq.step + 1u : 0u) << 16);
    s[1] |= 1u;
    s[3] |= 1u;
    x = pos_read(px);
    s[2] = x ? x | 2u : 1u;
    if (s[0] != ui.sig[0])
        draw_head();
    if (s[1] != ui.sig[1])
        draw_mid();
    if (s[3] != ui.sig[3])
        draw_foot();
    if (s[2] != ui.sig[2] && (!ui.sig[2] || !x || fm1_ms - pos_ms >= 60u)) {
        pos_ms = fm1_ms;
        draw_pos(px);
        ui.sig[2] = s[2];
    }
    ui.sig[0] = s[0];
    ui.sig[1] = s[1];
    ui.sig[3] = s[3];
}
