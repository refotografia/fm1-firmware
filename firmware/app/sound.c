/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* The sound (audio ISR): keys and MIDI to eight sample voices, HOLD, the mix. A voice reads its sample with linear
 * interpolation through the preset's start / loop region, forward, ping-pong or once. This skeleton gives each note a
 * short ramp up and down; the envelope, the filter, the loop crossfade, the LFO and the chorus come with their
 * milestones (docs/SPEC.md).
 *
 * Main loop -> ISR: the volatile fields of snd, and the parameters in cur (single values, read once a block). */
#define NVOICE 8u
#define KEY0 53                                  /* note key 0 is F3 */
#define KEY_VEL 100u
#define GAIN 32767
#define RAMP 128                                 /* gain per sample: 256 samples, ~6 ms, from silence to full */
#define LOOP_MIN 256u                            /* samples: longer than one step at INC_MAX */
#define INC_MAX (16u << 16)
enum { SRC_KEY, SRC_MIDI };

typedef struct {
    uint8_t on, down, latched, gate;             /* sounding; its key is down; kept by HOLD; gate = down or latched */
    uint8_t note, src, vel, smp, back, mode;     /* back: the ping-pong's way back */
    uint32_t age, start, end;                    /* the region played, in samples */
    int32_t pos;                                 /* whole samples, the fraction in frac (Q16) */
    uint32_t frac, inc;                          /* inc: samples per output frame, Q16 */
    int32_t gain, last;                          /* 0 .. GAIN; the last output (for the declick) */
} voice_t;

static struct {
    voice_t v[NVOICE];
    uint32_t keys, age;
    uint8_t keynote[27];                         /* the note each held key plays (the octave may change under it) */
    uint8_t hold_was;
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
    v->start = start;
    v->end = start + n;
    v->mode = (uint8_t)cur.v[V_MODE];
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

/* (noinline: the hot loop, watched by name in tests/target_budget.txt) */
static __attribute__((noinline)) void voice_render(voice_t *v, int32_t *mix, uint32_t n)
{
    const int8_t *d = SMP[v->smp].d;
    int32_t pos = v->pos, start = (int32_t)v->start, end = (int32_t)v->end, gain = v->gain, out = 0;
    int32_t target = v->gate ? GAIN : 0, vel = v->vel * 86;      /* 127 -> a third of full scale */
    uint32_t frac = v->frac, inc = v->inc, i;
    if (pos >= end || pos < 0) {                 /* the region moved away from under it */
        pos = start;
        v->back = 0;
    }
    for (i = 0; i < n; i++) {
        int32_t nx = pos + 1 < end ? pos + 1 : v->mode == MODE_FORWARD ? start : pos, a = d[pos];
        if (gain < target)
            gain = gain + RAMP > target ? target : gain + RAMP;
        else if (gain > target)
            gain = gain - RAMP < target ? target : gain - RAMP;
        out = a * 256 + ((d[nx] - a) * (int32_t)(frac >> 1) >> 7);
        out = out * (gain * vel >> 15) / 32768;                  /* (rounds to zero: no DC left) */
        mix[i] += out;
        if (!v->back) {
            frac += inc;
            pos += (int32_t)(frac >> 16);
            frac &= 0xFFFFu;
            if (pos >= end) {
                if (v->mode == MODE_FORWARD)
                    pos -= end - start;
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
    v->gain = gain;
    v->last = out;
    if (!gain && !target)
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
        snd.declick -= snd.declick / 32 + (snd.declick > 0) - (snd.declick < 0);     /* reaches 0 exactly */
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
