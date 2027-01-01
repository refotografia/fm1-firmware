/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* The sound (audio ISR): keys, MIDI and the sequencer to eight sample voices, HOLD, the mix. A voice reads its sample with linear
 * interpolation through the preset's start / loop region, forward (the end crossfaded into the beginning), ping-pong
 * or once, or as a cloud of short grains (GRAIN), then its filter and its envelope. One LFO for all voices; the mix goes through a stereo chorus.
 * The mix has two parts, frame by frame: the middle, and what the right side has more of than it and the left less (pan.c).
 *
 * Main loop -> ISR: the volatile fields of snd, and the parameters in cur (single values, read once a block). */
#include "../hal/fm1_cc.h"
#define NVOICE 8u
#define KEY0 53                                  /* note key 0 is F3 */
#define ENV_MAX ((1u << 24) - 1u)
#define FADE_LOG2 10u                            /* the longest loop crossfade: 1024 samples, 46 ms at the root */
_Static_assert(CTL == 32, "voice_render's gain steps assume 32 frames");
#define LOOP_MIN 256u                            /* samples: longer than one step at INC_MAX */
#define INC_MAX (16u << 16)
#define CHO_N 2048u                              /* the chorus's delay line, frames (a power of two) */
#define CHO_MID (530 << 8)                       /* its middle delay, 12 ms, Q8 */
#define CHO_SWEEP (220 << 8)                     /* the widest sweep each way, 5 ms */

#define NGRAIN 5u                                /* a voice's: DENSITY's 4, and one ending as the next begins */
typedef struct {
    const int8_t *d;                             /* where it reads, the fraction in frac (Q16) */
    uint32_t frac, inc, ph, dph;                 /* ph: its way through its window, 2^32 the whole */
    int32_t left, wait, gain;                    /* frames to go (0: free) and before it begins; Q15 */
} grain_t;

typedef struct {
    uint8_t on, down, latched, gate;             /* sounding; its key is down; kept by HOLD; gate = down or latched */
    uint8_t note, src, vel, smp, back, mode;     /* back: the ping-pong's way back */
    uint32_t age, start, end;                    /* the region played, in samples */
    int32_t pos;                                 /* whole samples, the fraction in frac (Q16) */
    uint32_t frac, inc;                          /* inc: samples per output frame, Q16 */
    uint32_t fade, env;                          /* the crossfade's length (a power of two, 0: none); 0 .. ENV_MAX */
    int32_t gain, last, ic1, ic2;                /* env squared, Q15; the last output (for the declick); the filter */
    int32_t in, step;                            /* the filter's last input; a jump in it, fading (before the filter) */
    uint8_t over;                                /* the one shot reached its end */
    uint8_t fsh, peak, jump;                     /* 15 - log2(fade); the attack is over; the place jumped: declick */
    grain_t g[NGRAIN];
    int32_t next;                                /* frames until the next grain */
    uint8_t right;                               /* its side and distance (0 .. 256) from the middle; now, Q14 (pan.c) */
    uint16_t far;
    int32_t pan, last_s;                         /* last_s: last, of the side */
} voice_t;

static struct {
    voice_t v[NVOICE];
    uint32_t keys, age;
    uint8_t keynote[27];                         /* the note each held key plays (the octave may change under it) */
    uint8_t hold_was;
    uint32_t att, dec, rel, sus;                 /* the envelope, per block (env_set) */
    int32_t cut, a1, a2, a3, fin;                /* the filter (filter_set) */
    uint8_t cut_set, cho_set;
    uint8_t shed_in;                             /* blocks until the next voice may be shed */
    volatile uint16_t shed;                      /* ISR -> screen: voices shed since power-on */
    uint32_t grain_rnd, pan_rnd;
    uint8_t pan_side;                            /* the side of the newest note */
    uint32_t lfo_ph, lfo_rnd, cho_ph, cho_w;     /* phases, a period 2^32; the random generator; the line's write place */
    int32_t lfo_a, lfo_b;                        /* RANDOM: from one value to the next */
    int32_t lfo;                                 /* this block's LFO times DEPTH, Q15 */
    int32_t cho_amt, cho_wid, cho_swp, cho_dl, cho_dr;   /* the chorus, gliding: Q14, Q14, Q8 frames; the two delays */
    int32_t tail, tail_s;                        /* what joins declick after this block */
    int32_t level, declick, declick_s;           /* the smoothed output level (Q15); a stolen voice's step, fading; the side's */
    volatile uint8_t hold, stop_req, off_req;    /* HOLD on; silence now; release everything */
    volatile uint8_t keys_off;                   /* the keys select steps: new presses play nothing */
    volatile int8_t oct;
    volatile uint16_t master;                    /* 0 .. 1024 */
    volatile uint32_t lit;                       /* ISR -> LEDs: the keys whose notes sound */
    volatile uint8_t newest;                     /* ISR -> screen: the youngest voice */
} snd;

static const uint32_t RATIO[13] = {65536, 69433, 73562, 77936, 82570, 87480, 92682, 98193, 104032, 110218, 116772,
                                   123715, 131072};              /* 2^(i/12), Q16 */

static int32_t cho_line[CHO_N] __attribute__((section(".pool")));

static uint32_t rate_inc(int32_t x)              /* a RATE's phase step a block: 0.02 Hz * 2^(x / 8) */
{
    return (62330u * EXP8[x & 7] >> 10) << (x >> 3);
}

static int32_t sine(uint32_t ph)                 /* Q15 */
{
    int32_t a = SINE[ph >> 24], b = SINE[(ph >> 24) + 1u];
    return a + ((b - a) * (int32_t)((ph >> 16) & 255u) >> 8);
}

static __attribute__((noinline)) void lfo_tick(void)     /* once a block: it runs on, whatever is played */
{
    uint32_t ph = snd.lfo_ph + rate_inc(cur.v[V_LRATE]);
    int32_t p, x;
    if (ph < snd.lfo_ph) {                       /* RANDOM drifts to a new value every period */
        snd.lfo_rnd = snd.lfo_rnd * 1664525u + 1013904223u;
        snd.lfo_a = snd.lfo_b;
        snd.lfo_b = (int32_t)(snd.lfo_rnd >> 16) - 32768;
    }
    snd.lfo_ph = ph;
    p = (int32_t)(ph >> 16);
    if (cur.v[V_LSHAPE] == 0)
        x = sine(ph);
    else if (cur.v[V_LSHAPE] == 1)
        x = p < 16384 ? 2 * p : p < 49152 ? 65536 - 2 * p : 2 * p - 131072;
    else
        x = snd.lfo_a + ((snd.lfo_b - snd.lfo_a) / 2 * (p >> 2) >> 13);
    x = x > 32767 ? 32767 : x;
    snd.lfo = x * cur.v[V_LDEPTH] / 100;
}

#include "tide.c"
#include "places.c"

static int32_t glide(int32_t now, int32_t to)    /* an eighth of the way a block, there exactly in the end */
{
    int32_t d = to - now;
    return d > -8 && d < 8 ? to : now + d / 8;
}

static int32_t lfo_to(int32_t target) { return cur.v[V_LTARGET] == target ? snd.lfo : 0; }

#include "pan.c"

static uint32_t note_inc(uint32_t note, const smp_t *s)          /* with the preset's tuning and the LFO */
{
    int32_t cents = ((int32_t)note - s->root + cur.v[V_TUNE]) * 100 + cur.v[V_FINE], semi, oct;
    uint32_t r;
    /* PITCH: DEPTH squared, up to an octave each way (10 %: 12 cents, a slow detune) */
    cents += lfo_to(LT_PITCH) * cur.v[V_LDEPTH] / 100 * 1200 / 32768;
    cents += 16800;                              /* (note 0, root 127, tune -24, the LFO's octave: 450 left) */
    semi = cents / 100;
    cents -= semi * 100;
    oct = semi / 12 - 14;
    r = RATIO[semi % 12];
    r += (RATIO[semi % 12 + 1] - r) * (uint32_t)cents / 100u;
    r >>= 1;                                     /* the samples run at half the output's rate */
    if (oct > 6)
        return INC_MAX;
    r = oct >= 0 ? r << oct : r >> -oct;
    return r > INC_MAX ? INC_MAX : r;
}

static __attribute__((noinline)) void region_at(voice_t *v, int32_t at)  /* the preset's loop from at, Q15 of the sample */
{
    uint32_t len = smp(v->smp)->len, start, n, i;
    int fading = v->fade && v->pos >= (int32_t)(v->end - v->fade) && v->pos < (int32_t)v->end;
    if (fading && v->mode == (uint8_t)cur.v[V_MODE])
        return;                                  /* in the crossfade: finish it, move after */
    at = clampi(at, 0, 32440);                   /* (99 %) */
    start = (uint32_t)((uint64_t)len * (uint32_t)at >> 15);
    n = (len - start) / 100u * (uint32_t)cur.v[V_LOOP];
    if (cur.v[V_LOOP] == 100)
        n = len - start;                         /* (all of it: the made loops are seamless only whole) */
    if (n < LOOP_MIN)
        n = LOOP_MIN;
    if (start + n > len)
        start = len - n;
    if (v->start == start && v->end == start + n && v->mode == (uint8_t)cur.v[V_MODE])
        return;
    if (v->mode != (uint8_t)cur.v[V_MODE] && (v->mode == MODE_GRAIN || cur.v[V_MODE] == MODE_GRAIN)) {
        v->jump = 1;                             /* the other way of reading: the grains begin anew */
        v->next = 0;
        for (i = 0; i < NGRAIN; i++)
            v->g[i].left = 0;
    }
    if (cur.v[V_MODE] == MODE_GRAIN)
        v->pos += (int32_t)(start - v->start);   /* the place read goes with START (grain_fill keeps it inside) */
    v->start = start;
    v->end = start + n;
    v->mode = (uint8_t)cur.v[V_MODE];
    v->fade = 0;
    if (v->mode == MODE_FORWARD && !(smp(v->smp)->seamless && n == len)) {     /* a quarter of the loop at most */
        uint32_t l = FADE_LOG2;
        while ((4u << l) > n)
            l--;
        v->fade = 1u << l;
        v->fsh = (uint8_t)(15u - l);
    }
    if (v->mode != MODE_GRAIN && (fading || v->pos >= (int32_t)(v->end - v->fade)))
        v->jump = 1;                             /* out of a fade, into the middle of one, or past the end */
}

static void voice_region(voice_t *v)             /* for a voice of the preset's sample: START, and what moves it */
{
    /* the LFO, the TIDE: each up to half the sample each way */
    region_at(v, pl_at(cur.v[V_START] * 32768 / 100) + (lfo_to(LT_START) + tide_to(TD_PLACE)) / 2);
}

static void voice_gate(voice_t *v) { v->gate = v->down | v->latched; }

/* the voice to give up: a free one, else the oldest released, else the oldest */
static voice_t *voice_oldest(int free)
{
    voice_t *v = 0, *o;
    uint32_t i;
    for (i = 0; i < NVOICE; i++) {
        o = &snd.v[i];
        if (!o->on) {
            if (free)
                return o;
            continue;
        }
        if (!v || o->gate < v->gate || (o->gate == v->gate && snd.age - o->age > snd.age - v->age))
            v = o;
    }
    return v;
}

static void voice_cut(const voice_t *v)          /* it stops where it is: the step fades */
{
    snd.declick += v->last;
    snd.declick_s += v->last_s;
}

/* Too much work for the chip starves the main loop: the panel, and the way a new firmware gets in. So above LOAD_MAX
 * (of 256; audio.c averages the load over ~93 ms) a voice goes every ~46 ms until it fits. */
#define LOAD_MAX 218u                            /* 85 % */
static __attribute__((noinline)) void load_guard(void)   /* once a block */
{
    voice_t *v;
    if (snd.shed_in)
        snd.shed_in--;
    else if (audio_cpu_q8 > LOAD_MAX && (v = voice_oldest(0)) != 0) {
        voice_cut(v);
        v->on = v->gate = 0;
        snd.shed_in = 64;
        snd.shed++;
    }
}

static __attribute__((noinline)) void note_on(uint32_t note, uint32_t vel, uint32_t src)
{
    voice_t *v, *o;
    uint32_t i;
    for (i = 0; i < NVOICE; i++) {               /* the same note again */
        o = &snd.v[i];
        if (!o->on || !o->gate || o->note != note)
            continue;
        if (o->latched && !o->down) {
            if (src == SRC_SEQ)
                continue;
            /* HOLD: a latched note played again ends */
            o->latched = 0;
            voice_gate(o);
            if (snd.hold)
                return;
        } else if (o->src == src) {
            o->down = o->latched = 0;
            voice_gate(o);
        }
    }
    v = voice_oldest(1);
    if (v->on)
        voice_cut(v);
    memset(v, 0, sizeof *v);
    v->on = v->down = v->gate = 1;
    v->note = (uint8_t)note;
    v->vel = (uint8_t)vel;
    v->src = (uint8_t)src;
    v->smp = cur_smp;
    v->age = ++snd.age;
    pan_start(v);
    voice_region(v);
    v->jump = 0;
    v->pos = (int32_t)v->start;
    snd.newest = (uint8_t)(v - snd.v);
}

static __attribute__((noinline)) void note_off(uint32_t note, uint32_t src)
{
    uint32_t i;
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &snd.v[i];
        if (v->on && v->down && v->note == note && v->src == src) {
            v->down = 0;
            v->latched = snd.hold;
            voice_gate(v);
        }
    }
}

static __attribute__((noinline)) void release_all(uint32_t srcs)     /* bit per SRC_*: also the latched ones */
{
    uint32_t i;
    for (i = 0; i < NVOICE; i++)
        if ((srcs >> snd.v[i].src) & 1u)
            snd.v[i].down = snd.v[i].latched = snd.v[i].gate = 0;
}

static __attribute__((noinline)) void snd_midi(uint32_t pkt)
{
    uint32_t st = (pkt >> 8) & 0xF0u, ch = (pkt >> 8) & 15u, d1 = (pkt >> 16) & 127u, d2 = (pkt >> 24) & 127u;
    if (pkt == MIDI_LOST) {
        release_all(1u << SRC_MIDI);
        return;
    }
    if (set.g[G_CHANNEL] && ch + 1u != (uint32_t)set.g[G_CHANNEL])
        return;
    if (st == 0x90u && d2)
        note_on(d1, d2, SRC_MIDI);
    else if (st == 0x80u || st == 0x90u)
        note_off(d1, SRC_MIDI);
}

static __attribute__((noinline)) void snd_keys(uint32_t keys)
{
    uint32_t ch = keys ^ snd.keys, k;
    snd.keys = keys;
    for (k = 0; k < 27u; k++) {
        int32_t note = scale_note(KEY0 + (int32_t)k + 12 * snd.oct);
        if (!((ch >> k) & 1u))
            continue;
        if (!((keys >> k) & 1u)) {
            uint32_t j = 0;                      /* (two keys on one note of the scale: the last one up ends it) */
            while (j < 27u && !(((keys >> j) & 1u) && snd.keynote[j] == snd.keynote[k]))
                j++;
            if (snd.keynote[k] < 128u && j == 27u)
                note_off(snd.keynote[k], SRC_KEY);
        } else if (snd.keys_off || note < 0 || note > 127)
            snd.keynote[k] = 255;
        else {
            snd.keynote[k] = (uint8_t)note;
            note_on((uint32_t)note, KEY_VEL, SRC_KEY);
        }
    }
}

static __attribute__((noinline)) void snd_requests(void)
{
    uint32_t i;
    if (snd.off_req) {
        snd.off_req = 0;
        release_all(~0u);
    }
    if (snd.hold_was && !snd.hold)
        for (i = 0; i < NVOICE; i++) {
            snd.v[i].latched = 0;
            voice_gate(&snd.v[i]);
        }
    snd.hold_was = snd.hold;
    if (snd.stop_req) {
        snd.stop_req = 0;
        for (i = 0; i < NVOICE; i++)
            snd.v[i].on = snd.v[i].gate = 0;
        snd.declick = snd.tail = snd.declick_s = snd.tail_s = 0;
        for (i = 0; i < CHO_N; i++)              /* (8 KB, once: an update or UBOOT follows) */
            cho_line[i] = 0;
    }
}

/* The filter: a two-pole low-pass (a state-variable filter, trapezoidal: stable at every setting), one per voice, its
 * coefficients shared and made once a block. Signals carry 8 bits below Q15 in it; coefficients are Q31. */
static __attribute__((noinline)) void filter_set(void)
{
    /* the LFO, the TIDE: each up to 50 % of the dial each way, ~4 octaves */
    uint32_t want = (uint32_t)clampi(cur.v[V_CUTOFF] * 256 + (lfo_to(LT_FILTER) + tide_to(TD_FILTER)) * 100 / 256, 0, 25600), res = (uint32_t)cur.v[V_RESO], i, g, k, d, a1, a2;
    snd.cut = snd.cut_set ? snd.cut + ((int32_t)want - snd.cut) / 8 : (int32_t)want;     /* glides: no steps */
    snd.cut_set = 1;
    i = (uint32_t)snd.cut >> 8;
    g = FILTER_G[i] + ((FILTER_G[i + 1u] - FILTER_G[i]) * ((uint32_t)snd.cut & 255u) >> 8);   /* Q16, to 5.3 */
    k = 92682u - res * 828u;                     /* damping, Q16: 1.41 (flat) .. 0.15 (a 16 dB peak) */
    d = 65536u + (uint32_t)((uint64_t)g * (g + k) >> 16);
    a1 = 0xFFFFFFFFu / d;                        /* 1 / (1 + g (g + k)), Q16 */
    a2 = (uint32_t)((uint64_t)g * a1 >> 1);      /* g a1, Q31 */
    snd.a1 = (int32_t)(a1 << 15);
    snd.a2 = (int32_t)a2;
    snd.a3 = (int32_t)((uint64_t)g * a2 >> 16);  /* g g a1, Q31 */
    snd.fin = 256 - (int32_t)(res * 3u / 2u);    /* the peak's level taken back at the input */
}

static uint32_t env_step(uint32_t ms) { return ENV_MAX / (ms * (FS / 100u) / (10u * CTL) + 1u); }   /* a block, full scale in ms */

static __attribute__((noinline)) void env_set(void)              /* the envelope's rates, once a block for all voices */
{
    snd.att = env_step(exp8(2, (uint32_t)cur.v[V_ATT]));
    snd.dec = env_step(exp8(2, (uint32_t)cur.v[V_DEC]));
    snd.rel = env_step(exp8(5, (uint32_t)cur.v[V_REL]));
    snd.sus = ENV_MAX / 100u * (uint32_t)cur.v[V_SUS];
}

/* one block of the envelope: linear in v->env, squared for the ear by the caller. A time is the way over the full
 * range: a decay to 50 % takes half of DECAY */
static void env_tick(voice_t *v)
{
    uint32_t e = v->env;
    if (!v->gate)
        e = e > snd.rel ? e - snd.rel : 0u;
    else if (!v->peak) {
        e += snd.att;
        if (e >= ENV_MAX) {
            e = ENV_MAX;
            v->peak = 1;
        }
    } else if (e > snd.sus)
        e = e - snd.sus > snd.dec ? e - snd.dec : snd.sus;
    else
        e = snd.sus - e > snd.dec ? e + snd.dec : snd.sus;       /* (SUSTAIN turned up under the note) */
    v->env = e;
}

#define MULQ31(a, b) ((int32_t)((int64_t)(a) * (b) >> 31))

/* GRAIN: short pieces of the sample, each at the note's pitch under a smooth window, begin around a place that moves
 * through the region at SCAN's speed, whatever the pitch (0: it stands, the sound is frozen). SIZE: a grain's length;
 * DENSITY: how many at a time; SPREAD: how far from the place, and how unevenly in time, they begin. A grain keeps
 * its pitch and length, and lies inside the sample as a whole: no checks in the loop. */
static int32_t grain_rnd(void)                   /* -32768 .. 32767 */
{
    snd.grain_rnd = snd.grain_rnd * 1664525u + 1013904223u;
    return (int32_t)(snd.grain_rnd >> 16) - 32768;
}

/* a GRAIN parameter with the LFO on it: half its dial each way; the TIDE: SIZE and DENSITY together, crumbs to a stream */
static int32_t grain_val(uint32_t v, int32_t target)
{
    int32_t lo = PARAM[v].lo, hi = PARAM[v].hi;
    int32_t m = lfo_to(target) + (target == LT_SIZE || target == LT_DENS ? tide_to(TD_GRAIN) : 0);
    return clampi(cur.v[v] + m * (hi - lo) / 65536, lo, hi);
}

static void grain_start(voice_t *v, int32_t wait, int32_t scan)
{
    static const uint16_t GAIN[9] = {32767, 31379, 30048, 28774, 27554, 26385, 25266, 24194, 23170};   /* 2^(-i/16) */
    const smp_t *s = smp(v->smp);
    uint32_t dens = (uint32_t)grain_val(V_GDENS, LT_DENS), spread = (uint32_t)grain_val(V_GSPREAD, LT_SPREAD), i, f, most, inc = v->inc, last;
    int32_t at, fr, gap;
    grain_t *g = 0;
    for (i = 0; i < NGRAIN; i++)
        if (!v->g[i].left)
            g = &v->g[i];
    if (!g)
        return;                                  /* (crowded: the next block tries again) */
    f = exp8(5, (uint32_t)grain_val(V_GSIZE, LT_SIZE)) * 441u / 10u;          /* frames */
    most = s->len / 2u * 256u / ((inc >> 8) + 1u);
    f = f > most ? most : f;                     /* half the sample at most: room to move */
    if (f < CTL) {
        f = CTL;
        most = (s->len - 6u) * (65536u / CTL);
        inc = inc > most ? most : inc;
    }
    last = s->len - 2u - ((f * (inc >> 4) >> 12) + 2u);          /* where the last possible one begins */
    fr = (int32_t)v->frac + wait * scan;
    at = v->pos + (fr >> 16);
    if (spread) {
        at += (int32_t)((int64_t)grain_rnd() * (int32_t)(s->len / 200u * spread) >> 15);
        at = at < 0 ? -at : at;                  /* over an edge: back in */
        at = at > (int32_t)last ? 2 * (int32_t)last - at : at;
    }
    at = clampi(at, 0, (int32_t)last);
    g->d = s->d + at;
    g->frac = (uint32_t)fr & 0xFFFFu;
    g->inc = inc;
    g->ph = 0;
    g->dph = 0xFFFFFFFFu / f;
    g->left = (int32_t)f;
    g->wait = wait;
    g->gain = GAIN[dens > 24u ? dens - 24u : 0u];                /* more than two at a time: each one softer */
    gap = (int32_t)(f * 100u / exp8(25, dens));
    gap += gap / 2 * (grain_rnd() * (int32_t)spread / 100) / 32768;
    v->next += gap < (int32_t)CTL ? (int32_t)CTL : gap;          /* (one a block at most) */
}

/* (noinline: a hot loop, watched by name in tests/target_budget.txt) */
static __attribute__((noinline)) void grain_fill(voice_t *v, int32_t *src, uint32_t n)
{
    int32_t scan = 32768 * grain_val(V_GSCAN, LT_SCAN) / 100, len = (int32_t)(v->end - v->start), at = v->pos - (int32_t)v->start, fr;
    uint32_t i, k;
    at %= len;                                   /* (the region may have moved) */
    v->pos = (int32_t)v->start + (at < 0 ? at + len : at);
    if (v->next < (int32_t)n)
        grain_start(v, v->next > 0 ? v->next : 0, scan);
    v->next = v->next < (int32_t)n ? 0 : v->next - (int32_t)n;
    for (i = 0; i < n; i++)
        src[i] = 0;
    for (k = 0; k < NGRAIN; k++) {
        grain_t *g = &v->g[k];
        const int8_t *d = g->d;
        uint32_t frac = g->frac, inc = g->inc, ph = g->ph, dph = g->dph, to;
        int32_t gain = g->gain;
        if (!g->left)
            continue;
        to = n - (uint32_t)g->wait < (uint32_t)g->left ? n : (uint32_t)(g->wait + g->left);
        g->left -= (int32_t)to - g->wait;
        for (i = (uint32_t)g->wait; i < to; i++) {
            uint32_t x = (ph ^ (uint32_t)((int32_t)ph >> 31)) >> 16, w;          /* up to the middle and down, Q15 */
            int32_t a = d[0];
            w = (x * x >> 15) * (98304u - 2u * x) >> 16;         /* x x (3 - 2x) / 2: two half overlapped add up to 1 */
            a = a * 256 + ((d[1] - a) * (int32_t)(frac >> 1) >> 7);
            src[i] += a * ((int32_t)w * gain >> 14) >> 15;
            ph += dph;
            frac += inc;
            d += frac >> 16;
            frac &= 0xFFFFu;
        }
        g->wait = 0;
        g->d = d;
        g->frac = frac;
        g->ph = ph;
    }
    fr = (int32_t)v->frac + scan * (int32_t)n;   /* the place moves on, round and round in the region */
    at = v->pos + (fr >> 16);
    v->frac = (uint32_t)fr & 0xFFFFu;
    v->pos = at >= (int32_t)v->end ? at - len : at < (int32_t)v->start ? at + len : at;
}

/* (noinline: a hot loop, watched by name in tests/target_budget.txt)
 * FORWARD, PING-PONG, ONE SHOT: the region, linearly interpolated. Returns the frames made: fewer than n when a one
 * shot ends */
static __attribute__((noinline)) uint32_t loop_fill(voice_t *v, int32_t *src, uint32_t n)
{
    const int8_t *d = smp(v->smp)->d;
    int32_t pos = v->pos, start = (int32_t)v->start, end = (int32_t)v->end, fade = end - (int32_t)v->fade, fsh = v->fsh;
    uint32_t frac = v->frac, inc = v->inc, i;
    if (pos >= end || pos < 0) {                 /* the region moved away from under it */
        pos = start;
        v->back = 0;
        v->jump = 1;
    }
    if (pos < start)                             /* START moved past it: a ping-pong on its way back turns here */
        v->back = 0;
    for (i = 0; i < n; i++) {
        int32_t nx = pos + 1 < end ? pos + 1 : pos, a = d[pos], s;
        if (v->mode == MODE_FORWARD && nx == pos && !v->fade)
            nx = start;
        s = a * 256 + ((d[nx] - a) * (int32_t)(frac >> 1) >> 7);
        if (pos >= fade) {                       /* the loop's end over its beginning */
            int32_t h = pos - fade, w = h << fsh, b = d[start + h];
            b = b * 256 + ((d[start + h + 1] - b) * (int32_t)(frac >> 1) >> 7);
            s += (b - s) * w >> 15;
        }
        src[i] = s;
        if (!v->back) {
            frac += inc;
            pos += (int32_t)(frac >> 16);
            frac &= 0xFFFFu;
            if (pos >= end) {
                if (v->mode == MODE_FORWARD)
                    pos -= fade - start;         /* (past what was faded in already) */
                else if (v->mode == MODE_PINGPONG) {
                    v->back = 1;
                    pos = 2 * end - 1 - pos;
                } else {                         /* once: over */
                    pos = end - 1;
                    v->over = 1;
                    n = i + 1u;
                }
            }
        } else {
            frac -= inc;                         /* (borrows: the high half goes negative) */
            pos += (int32_t)frac >> 16;
            frac &= 0xFFFFu;
            if (pos < start) {
                v->back = 0;
                pos = 2 * start - pos;
                if (pos >= end)
                    pos = start;
            }
        }
    }
    v->pos = pos;
    v->frac = frac;
    return n;
}

/* (noinline: the hot loop, watched by name in tests/target_budget.txt) */
static __attribute__((noinline)) void voice_render(voice_t *v, int32_t *mix, uint32_t n)
{
    static int32_t src[CTL];
    int32_t a1 = snd.a1, a2 = snd.a2, a3 = snd.a3, fin = snd.fin, ic1 = v->ic1, ic2 = v->ic2, step = v->step, in = v->in;
    int32_t vel = v->vel * 86, g0 = v->gain, gain, dg, out = 0, e;       /* vel 127: a third */
    int32_t pan, dp, side = 0;
    uint32_t i, made = n;
    if (v->mode == MODE_GRAIN)
        grain_fill(v, src, n);
    else
        made = loop_fill(v, src, n);
    if (v->jump) {                               /* go on from the last input, over ~1.5 ms to the new place's */
        v->jump = 0;
        step = in - src[0];
    }
    env_tick(v);
    e = (int32_t)(v->env >> 9);                  /* Q15 */
    v->gain = e * e >> 15;
    dg = v->gain - g0;                           /* a block's change, in 32 steps: gain carries 5 more bits */
    gain = g0 * (int32_t)CTL;
    pan = v->pan * (int32_t)CTL;                 /* (and so does pan) */
    dp = glide(v->pan, pan_to(v)) - v->pan;
    v->pan += dp;
    FM1_IN_REG(mix);                             /* (a sixth off the loop) */
    for (i = 0; i < made; i++) {
        int32_t x, w1, w2;
        in = src[i] + step;
        step -= step >> 6;
        x = in * fin - ic2;
        w1 = MULQ31(a1, ic1) + MULQ31(a2, x);
        w2 = ic2 + MULQ31(a2, ic1) + MULQ31(a3, x);
        ic1 = 2 * w1 - ic1;
        ic2 = 2 * w2 - ic2;
        gain += dg;
        out = (w2 >> 8) * ((gain >> 5) * vel >> 15) / 32768;     /* (rounds to zero: no DC left) */
        pan += dp;
        side = out * (pan >> 5) >> 14;           /* (0 stays 0) */
        mix[2u * i] += out;
        mix[2u * i + 1u] += side;
    }
    v->ic1 = ic1;
    v->ic2 = ic2;
    v->last = out;
    v->last_s = side;
    v->in = in;
    v->step = step;
    if (v->over) {                               /* a one shot, at its end */
        for (; i < n; i++) {                     /* its last value to the block's end, and away from there */
            mix[2u * i] += out;
            mix[2u * i + 1u] += side;
        }
        snd.tail += out;
        snd.tail_s += side;
        v->on = v->gate = 0;
    }
    if (!v->env && !v->gate)
        v->on = 0;
}

/* a delay of f frames (Q8) back from frame w */
static inline int32_t cho_tap(uint32_t w, int32_t f)
{
    int32_t a = cho_line[(w - (uint32_t)(f >> 8)) & (CHO_N - 1u)], b = cho_line[(w - (uint32_t)(f >> 8) - 1u) & (CHO_N - 1u)];
    return a + (b - a) * (f & 255) / 256;
}

/* The chorus: the mix into a delay line, two taps swept against each other, left and right. The sweep narrows as RATE
 * rises, so the detuning stays below 3 %. CHORUS fades the dry sound down to half and the taps up to half; WIDTH 0
 * gives both sides both taps. No feedback: silence in, silence out 17 ms later. s: n (CTL) frames, the
 * middle and the side: the middle alone goes into the line, the side fades with the dry sound. out: stereo */
static __attribute__((noinline)) void chorus(const int32_t *s, int32_t *out, uint32_t n)
{
    int32_t to_amt = cur.v[V_CHORUS] * 16384 / 100, to_wid = cur.v[V_WIDTH] * 16384 / 100;
    int32_t most = (int32_t)(21000u / exp8(2, (uint32_t)cur.v[V_CRATE])) << 8;           /* (exp8: 1/100 Hz) */
    int32_t swp = (most < CHO_SWEEP ? most : CHO_SWEEP) / 100 * cur.v[V_CDEPTH], amt, wid, dl, dr, sl, sr, da, m;
    uint32_t w = snd.cho_w, i;
    if (!snd.cho_set) {                          /* the first block after power-on starts where the preset says */
        snd.cho_set = 1;
        snd.cho_amt = to_amt;
        snd.cho_wid = to_wid;
        snd.cho_swp = swp;
        snd.cho_dl = snd.cho_dr = CHO_MID;
    }
    wid = snd.cho_wid = glide(snd.cho_wid, to_wid);
    snd.cho_swp = glide(snd.cho_swp, swp);
    snd.cho_ph += rate_inc(cur.v[V_CRATE]);
    m = (int32_t)((int64_t)snd.cho_swp * sine(snd.cho_ph) >> 15);
    amt = snd.cho_amt * (int32_t)CTL;            /* over the block, in 32 steps: 5 more bits */
    dl = snd.cho_dl * (int32_t)CTL;
    dr = snd.cho_dr * (int32_t)CTL;
    da = glide(snd.cho_amt, to_amt) - snd.cho_amt;
    sl = CHO_MID + m - snd.cho_dl;
    sr = CHO_MID - m - snd.cho_dr;
    for (i = 0; i < n; i++, w++) {
        int32_t l, r, dry, mid, side, q, c = s[2u * i], sd = s[2u * i + 1u];
        cho_line[w & (CHO_N - 1u)] = c;
        dl += sl;
        dr += sr;
        amt += da;
        q = amt >> 5;                            /* 0 .. 16384: half and half */
        l = cho_tap(w, dl >> 5);
        r = cho_tap(w, dr >> 5);
        mid = (l + r) / 2;
        side = (l - r) / 2 * wid / 16384;
        dry = c - c / 2 * q / 16384;
        sd -= (sd >> 1) * q >> 14;
        out[2u * i] = dry - sd + (mid + side) / 2 * q / 16384;
        out[2u * i + 1u] = dry + sd + (mid - side) / 2 * q / 16384;
    }
    snd.cho_w = w;
    snd.cho_amt += da;
    snd.cho_dl += sl;
    snd.cho_dr += sr;
}

#include "turing.c"
#include "resample.c"

static void app_audio(int32_t *out, uint32_t n)
{
    static int32_t mix[2u * CTL];                /* the middle and the side of each frame */
    uint32_t pkt, i, k, keys = fm1_in.notes, lit = 0;
    int any = 0;
    int32_t want, step, level, trem, low = KEY0 + 12 * snd.oct;
    while (midi_in_take(&pkt, 0))
        snd_midi(pkt);
    if (keys != snd.keys)
        snd_keys(keys);
    if (snd.off_req | snd.stop_req | (snd.hold ^ snd.hold_was))
        snd_requests();
    pl_tick(n);
    seq_tick(n);
    load_guard();
    lfo_tick();
    tide_tick();
    filter_set();
    env_set();
    for (i = 0; i < 2u * n; i++)
        mix[i] = 0;
    for (k = 0; k < NVOICE; k++) {
        voice_t *v = &snd.v[k];
        if (!v->on)
            continue;
        any = 1;
        if (v->smp == cur_smp) {                 /* (a voice of the sample before keeps its region while it fades) */
            if (pl.jump && v->mode != MODE_GRAIN)        /* PLACES: on from the new place (not in a crossfade) */
                v->pos = (int32_t)v->start;
            voice_region(v);
            if (pl.jump && v->mode != MODE_GRAIN) {
                v->pos = (int32_t)v->start;
                v->back = 0;
                v->jump = 1;
            }
            v->inc = note_inc(v->note, smp(v->smp));
        }
        voice_render(v, mix, n);
        if (v->gate && v->note >= low && v->note < low + 27)
            lit |= 1u << (v->note - low);
    }
    snd.lit = lit;
    trem = cur.v[V_LTARGET] == LT_LEVEL ? 32768 - (cur.v[V_LDEPTH] * 32768 / 100 + snd.lfo) / 2 : 32768;
    want = (cur.v[V_LEVEL] * 327 * snd.master >> 10) * trem >> 15;       /* LEVEL: down by DEPTH and back */
    step = (want - snd.level) / (int32_t)CTL;
    level = snd.level;
    for (i = 0; i < n; i++) {
        int32_t s = mix[2u * i] + snd.declick, d = mix[2u * i + 1u] + snd.declick_s;
        snd.declick -= snd.declick / 64 + (snd.declick > 0) - (snd.declick < 0);     /* ~1.5 ms; reaches 0 */
        snd.declick_s -= snd.declick_s / 64 + (snd.declick_s > 0) - (snd.declick_s < 0);
        mix[2u * i] = s > 65535 ? 65535 : s < -65535 ? -65535 : s;
        mix[2u * i + 1u] = d > 65535 ? 65535 : d < -65535 ? -65535 : d;
    }
    snd.declick += snd.tail;
    snd.declick_s += snd.tail_s;
    snd.tail = snd.tail_s = 0;
    chorus(mix, out, n);
    rs_take(out, trem, any);
    for (i = 0; i < n; i++) {
        int32_t l, r;
        level += step;
        l = out[2u * i] * (level >> 1) / 16384;
        r = out[2u * i + 1u] * (level >> 1) / 16384;
        out[2u * i] = l > 32767 ? 32767 : l < -32767 ? -32767 : l;
        out[2u * i + 1u] = r > 32767 ? 32767 : r < -32767 ? -32767 : r;
    }
    snd.level = step ? level : want;
}

static void app_audio_stop(void)
{
    rs.state = RS_IDLE;
    seq.run = 0;                                 /* (or the next step would sound again) */
    snd.stop_req = 1;
}
