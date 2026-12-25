/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* The sound (audio ISR): keys and MIDI to eight sample voices, HOLD, the mix. A voice reads its sample with linear
 * interpolation through the preset's start / loop region, forward (the end crossfaded into the beginning), ping-pong
 * or once, then its filter and its envelope. The LFO and the chorus come with their milestone (docs/SPEC.md).
 *
 * Main loop -> ISR: the volatile fields of snd, and the parameters in cur (single values, read once a block). */
#define NVOICE 8u
#define KEY0 53                                  /* note key 0 is F3 */
#define KEY_VEL 100u
#define ENV_MAX ((1u << 24) - 1u)
#define FADE_LOG2 10u                            /* the longest loop crossfade: 1024 samples, 46 ms at the root */
_Static_assert(CTL == 32, "voice_render's gain steps assume 32 frames");
#define LOOP_MIN 256u                            /* samples: longer than one step at INC_MAX */
#define INC_MAX (16u << 16)
enum { SRC_KEY, SRC_MIDI };

typedef struct {
    uint8_t on, down, latched, gate;             /* sounding; its key is down; kept by HOLD; gate = down or latched */
    uint8_t note, src, vel, smp, back, mode;     /* back: the ping-pong's way back */
    uint32_t age, start, end;                    /* the region played, in samples */
    int32_t pos;                                 /* whole samples, the fraction in frac (Q16) */
    uint32_t frac, inc;                          /* inc: samples per output frame, Q16 */
    uint32_t fade, env;                          /* the crossfade's length (a power of two, 0: none); 0 .. ENV_MAX */
    int32_t gain, last, ic1, ic2;                /* env squared, Q15; the last output (for the declick); the filter */
    int32_t in, step;                            /* the filter's last input; a jump in it, fading (before the filter) */
    uint8_t fsh, peak, jump;                     /* 15 - log2(fade); the attack is over; the place jumped: declick */
} voice_t;

static struct {
    voice_t v[NVOICE];
    uint32_t keys, age;
    uint8_t keynote[27];                         /* the note each held key plays (the octave may change under it) */
    uint8_t hold_was;
    uint32_t att, dec, rel, sus;                 /* the envelope, per block (env_set) */
    int32_t cut, a1, a2, a3, fin;                /* the filter (filter_set) */
    uint8_t cut_set;
    int32_t level, declick;                      /* the smoothed output level (Q15); a stolen voice's step, fading */
    volatile uint8_t hold, stop_req, off_req;    /* HOLD on; silence now; release everything */
    volatile uint8_t keys_off;                   /* the keys select steps: new presses play nothing */
    volatile int8_t oct;
    volatile uint16_t master;                    /* 0 .. 1024 */
    volatile uint32_t lit;                       /* ISR -> LEDs: the keys whose notes sound */
    volatile uint8_t newest;                     /* ISR -> screen: the youngest voice */
} snd;

static const uint32_t RATIO[13] = {65536, 69433, 73562, 77936, 82570, 87480, 92682, 98193, 104032, 110218, 116772,
                                   123715, 131072};              /* 2^(i/12), Q16 */

static uint32_t note_inc(uint32_t note, const smp_t *s)          /* with the preset's tuning */
{
    int32_t semi = (int32_t)note - s->root + cur.v[V_TUNE], cents = cur.v[V_FINE], oct;
    uint32_t r;
    if (cents < 0) {
        semi--;
        cents += 100;
    }
    semi += 120;                                 /* (note 0, root 127, tune -24: above -152 - 1) */
    if (semi < 0)
        semi = 0;
    oct = semi / 12 - 10;
    r = RATIO[semi % 12];
    r += (RATIO[semi % 12 + 1] - r) * (uint32_t)cents / 100u;
    r >>= 1;                                     /* the samples run at half the output's rate */
    if (oct > 6)
        return INC_MAX;
    r = oct >= 0 ? r << oct : r >> -oct;
    return r > INC_MAX ? INC_MAX : r;
}

static void voice_region(voice_t *v)             /* the preset's start and loop, for a voice of the preset's sample */
{
    uint32_t len = SMP[v->smp].len, start = len / 100u * (uint32_t)cur.v[V_START], n;
    n = (len - start) / 100u * (uint32_t)cur.v[V_LOOP];
    if (cur.v[V_LOOP] == 100)
        n = len - start;                         /* (all of it: the made loops are seamless only whole) */
    if (n < LOOP_MIN)
        n = LOOP_MIN;
    if (start + n > len)
        start = len - n;
    if (v->start == start && v->end == start + n && v->mode == (uint8_t)cur.v[V_MODE])
        return;
    v->start = start;
    v->end = start + n;
    v->mode = (uint8_t)cur.v[V_MODE];
    v->fade = 0;
    if (v->mode == MODE_FORWARD && !(SMP[v->smp].seamless && n == len)) {     /* a quarter of the loop at most */
        uint32_t l = FADE_LOG2;
        while ((4u << l) > n)
            l--;
        v->fade = 1u << l;
        v->fsh = (uint8_t)(15u - l);
    }
    v->jump = 1;                                 /* the voice may land in the middle of a fade */
}

static void voice_gate(voice_t *v) { v->gate = v->down | v->latched; }

static __attribute__((noinline)) void note_on(uint32_t note, uint32_t vel, uint32_t src)
{
    voice_t *v = 0, *o;
    uint32_t i;
    for (i = 0; i < NVOICE; i++) {               /* the same note again */
        o = &snd.v[i];
        if (!o->on || !o->gate || o->note != note)
            continue;
        if (o->latched && !o->down) {            /* HOLD: a latched note played again ends */
            o->latched = 0;
            voice_gate(o);
            if (snd.hold)
                return;
        } else if (o->src == src) {
            o->down = o->latched = 0;
            voice_gate(o);
        }
    }
    for (i = 0; i < NVOICE; i++) {               /* a free voice, else the oldest released, else the oldest */
        o = &snd.v[i];
        if (!o->on) {
            v = o;
            break;
        }
        if (!v || o->gate < v->gate || (o->gate == v->gate && snd.age - o->age > snd.age - v->age))
            v = o;
    }
    if (v->on)
        snd.declick += v->last;
    memset(v, 0, sizeof *v);
    v->on = v->down = v->gate = 1;
    v->note = (uint8_t)note;
    v->vel = (uint8_t)vel;
    v->src = (uint8_t)src;
    v->smp = cur_smp;
    v->age = ++snd.age;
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
        int32_t note = KEY0 + (int32_t)k + 12 * snd.oct;
        if (!((ch >> k) & 1u))
            continue;
        if (!((keys >> k) & 1u)) {
            if (snd.keynote[k] < 128u)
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
        snd.declick = 0;
    }
}

/* The filter: a two-pole low-pass (a state-variable filter, trapezoidal: stable at every setting), one per voice, its
 * coefficients shared and made once a block. Signals carry 8 bits below Q15 in it; coefficients are Q31. */
static __attribute__((noinline)) void filter_set(void)
{
    uint32_t want = (uint32_t)cur.v[V_CUTOFF] * 256u, res = (uint32_t)cur.v[V_RESO], i, g, k, d, a1, a2;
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

/* (noinline: the hot loop, watched by name in tests/target_budget.txt) */
static __attribute__((noinline)) void voice_render(voice_t *v, int32_t *mix, uint32_t n)
{
    const int8_t *d = SMP[v->smp].d;
    int32_t pos = v->pos, start = (int32_t)v->start, end = (int32_t)v->end, out = 0, ic1 = v->ic1, ic2 = v->ic2;
    int32_t vel = v->vel * 86, g0 = v->gain, gain, dg, fade = end - (int32_t)v->fade, fsh = v->fsh;   /* vel 127: a third */
    int32_t a1 = snd.a1, a2 = snd.a2, a3 = snd.a3, fin = snd.fin, jump = v->jump, step = v->step, in = v->in, e;
    uint32_t frac = v->frac, inc = v->inc, i;
    v->jump = 0;
    if (pos >= end || pos < 0) {                 /* the region moved away from under it */
        pos = start;
        v->back = 0;
        jump = 1;
    }
    env_tick(v);
    e = (int32_t)(v->env >> 9);                  /* Q15 */
    v->gain = e * e >> 15;
    dg = v->gain - g0;                           /* a block's change, in 32 steps: gain carries 5 more bits */
    gain = g0 * (int32_t)CTL;
    for (i = 0; i < n; i++) {
        int32_t nx = pos + 1 < end ? pos + 1 : pos, a = d[pos], s, x, v1, v2;
        if (v->mode == MODE_FORWARD && nx == pos && !v->fade)
            nx = start;
        s = a * 256 + ((d[nx] - a) * (int32_t)(frac >> 1) >> 7);
        if (pos >= fade) {                       /* the loop's end over its beginning */
            int32_t h = pos - fade, w = h << fsh, b = d[start + h];
            b = b * 256 + ((d[start + h + 1] - b) * (int32_t)(frac >> 1) >> 7);
            s += (b - s) * w >> 15;
        }
        if (jump) {                              /* go on from the last input, over ~1.5 ms to the new place's */
            step = in - s;
            jump = 0;
        }
        in = s + step;
        step -= step >> 6;
        x = in * fin - ic2;
        v1 = MULQ31(a1, ic1) + MULQ31(a2, x);
        v2 = ic2 + MULQ31(a2, ic1) + MULQ31(a3, x);
        ic1 = 2 * v1 - ic1;
        ic2 = 2 * v2 - ic2;
        gain += dg;
        out = (v2 >> 8) * ((gain >> 5) * vel >> 15) / 32768;     /* (rounds to zero: no DC left) */
        mix[i] += out;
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
                    snd.declick += out;
                    v->on = v->gate = 0;
                    break;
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
    v->ic1 = ic1;
    v->ic2 = ic2;
    v->last = out;
    v->in = in;
    v->step = step;
    if (!v->env && !v->gate)
        v->on = 0;
}

static void app_audio(int32_t *out, uint32_t n)
{
    static int32_t mix[CTL];
    uint32_t pkt, i, k, keys = fm1_in.notes, lit = 0;
    int32_t want, step, level, low = KEY0 + 12 * snd.oct;
    while (midi_in_take(&pkt, 0))
        snd_midi(pkt);
    if (keys != snd.keys)
        snd_keys(keys);
    if (snd.off_req | snd.stop_req | (snd.hold ^ snd.hold_was))
        snd_requests();
    seq_tick(n);
    filter_set();
    env_set();
    for (i = 0; i < n; i++)
        mix[i] = 0;
    for (k = 0; k < NVOICE; k++) {
        voice_t *v = &snd.v[k];
        if (!v->on)
            continue;
        if (v->smp == cur_smp) {                 /* (a voice of the sample before keeps its region while it fades) */
            voice_region(v);
            v->inc = note_inc(v->note, &SMP[v->smp]);
        }
        voice_render(v, mix, n);
        if (v->gate && v->note >= low && v->note < low + 27)
            lit |= 1u << (v->note - low);
    }
    snd.lit = lit;
    want = cur.v[V_LEVEL] * 327 * snd.master >> 10;
    step = (want - snd.level) / (int32_t)CTL;
    level = snd.level;
    for (i = 0; i < n; i++) {
        int32_t s = mix[i] + snd.declick;
        snd.declick -= snd.declick / 64 + (snd.declick > 0) - (snd.declick < 0);     /* ~1.5 ms; reaches 0 */
        level += step;
        s = s > 65535 ? 65535 : s < -65535 ? -65535 : s;
        s = s * (level >> 1) / 16384;
        s = s > 32767 ? 32767 : s < -32767 ? -32767 : s;
        out[2u * i] = s;
        out[2u * i + 1u] = s;
    }
    snd.level = step ? level : want;
}

static void app_audio_stop(void) { snd.stop_req = 1; }
