/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* Resampling: what the firmware plays, recorded as a new sound (fft-1, fft-2, ...) in RAM, gone at power-off. REC on
 * any page but SEQ opens the page, REC again arms it: the recording begins with the first sound (at once when
 * something plays) and lasts LENGTH. The audio ISR takes the mix after the chorus, before LEVEL and MASTER, down to
 * 22 050 Hz in 16 bits (rs_take); the main loop then makes the sound of it (rs_finish). */
enum { RS_IDLE, RS_ARM, RS_ON, RS_DONE };
static const char *const L_RSLEN[] = {"0.25s", "0.5s", "1s"};
static const param_t RS_LEN = {"LENGTH", 0, 2, 0, F_LIST, L_RSLEN};
static struct {
    volatile uint8_t state;                      /* main: IDLE, ARM; ISR: ARM -> ON -> DONE */
    uint8_t silent;                              /* the last one was silence: not kept */
    int16_t len;                                 /* the page's knob: RS_LEN */
    uint32_t want, count;                        /* samples to take; sounds made since power-on */
    volatile uint32_t n;                         /* taken */
    int32_t trem;                                /* ISR: the LFO's LEVEL at the end of the last block */
    int32_t h[6 + CTL];                          /* ISR: the mix, six frames of the block before first */
    uint32_t rnd;
} rs;
static int16_t rs_raw[RAM_MAX] __attribute__((section(".pool")));

static void rs_button(void)                      /* REC on the page */
{
    if (rs.state == RS_ARM) {
        rs.state = RS_IDLE;
        return;
    }
    if (rs.state != RS_IDLE)
        return;
    rs.want = (RAM_MAX / 4u) << rs.len & ~1u;
    rs.n = 0;
    rs.silent = 0;
    rs.state = RS_ARM;
}

/* audio ISR, a block of the mix (stereo); trem: Q15; any: a voice sounds */
static __attribute__((noinline)) void rs_take(const int32_t *o, int32_t trem, int any)
{
    int32_t t = rs.trem, dt = (trem - t) / (int32_t)CTL, *h = rs.h, x;
    uint32_t i, n = rs.n;
    rs.trem = trem;
    if (rs.state == RS_ARM && any) {
        rs.state = RS_ON;
        for (i = 0; i < 6u; i++)
            h[i] = 0;
    }
    if (rs.state != RS_ON)
        return;
    for (i = 0; i < CTL; i++) {                  /* the two sides' middle, halved once more: 16 bits hold it */
        t += dt;
        h[6u + i] = (o[2u * i] / 4 + o[2u * i + 1u] / 4) * (t >> 1) / 16384;
    }
    for (i = 0; i < CTL && n < rs.want; i += 2u) {       /* a half-band low-pass, every second frame */
        x = (16 * h[i + 3u] + 9 * (h[i + 2u] + h[i + 4u]) - h[i] - h[i + 6u]) / 32;
        rs_raw[n++] = (int16_t)(x > 32767 ? 32767 : x < -32767 ? -32767 : x);
    }
    for (i = 0; i < 6u; i++)
        h[i] = h[CTL + i];
    rs.n = n;
    if (n >= rs.want)
        rs.state = RS_DONE;
}

static uint32_t rs_slot(void)                    /* an empty one, else the oldest that neither plays nor is chosen */
{
    uint32_t i, k, best = RAM_N;
    for (i = 0; i < RAM_N; i++) {
        int busy = cur_smp == SMP_N + i;
        for (k = 0; k < NVOICE; k++)
            busy |= snd.v[k].on && snd.v[k].smp == SMP_N + i;
        if (!busy && (best == RAM_N || ram[i].num < ram[best].num))
            best = i;
    }
    return best;                                 /* (eight voices and the chosen one: one of RAM_N is always left) */
}
_Static_assert(RAM_N > NVOICE + 1u, "a slot is free whatever plays");

/* main loop, once a frame: a recording that is complete becomes a sound, at full level, dithered to 8 bits, and is
 * chosen. 1: a new sound */
static int rs_finish(void)
{
    ram_t *r;
    uint32_t i, k, n = rs.want, step = n / SMP_OV_N;
    int32_t top = 0, gain;
    if (rs.state != RS_DONE)
        return 0;
    for (i = 0; i < n; i++) {
        int32_t a = rs_raw[i] < 0 ? -rs_raw[i] : rs_raw[i];
        top = a > top ? a : top;
    }
    if (top < 16) {                              /* (below -66 dB: nothing but noise to bring up) */
        rs.silent = 1;
        rs.state = RS_IDLE;
        return 0;
    }
    gain = (126 << 16) / top;                    /* Q16: the peak to 126, the dither stays inside */
    k = rs_slot();
    r = &ram[k];
    for (i = 0; i < n; i++) {
        int32_t d;
        rs.rnd = rs.rnd * 1664525u + 1013904223u;
        d = (int32_t)(rs.rnd >> 16 & 0xFFFFu) - 32768;
        rs.rnd = rs.rnd * 1664525u + 1013904223u;
        d += (int32_t)(rs.rnd >> 16 & 0xFFFFu);  /* triangular, -0.5 .. 1.5 steps: with the shift, rounded */
        ram_d[k][i] = (int8_t)((rs_raw[i] * gain + d) >> 16);
    }
    memset(r->ov, 0, sizeof r->ov);
    for (i = 0; i < step * SMP_OV_N; i++) {
        int32_t a = ram_d[k][i] < 0 ? -ram_d[k][i] : ram_d[k][i];
        if (a > r->ov[i / step])
            r->ov[i / step] = (uint8_t)a;
    }
    r->num = ++rs.count;
    str_cpy(r->name, "fft-", sizeof r->name);
    fmt_int(r->name + 4, (int32_t)r->num);
    r->s.id = (uint8_t)(RAM_ID + (r->num - 1u) % (256u - RAM_ID));
    r->s.root = 60;
    r->s.seamless = 0;
    r->s.name = r->name;
    r->s.len = n;
    r->s.d = ram_d[k];
    r->s.ov = r->ov;
    rs.state = RS_IDLE;
    smp_choose(SMP_N + k);
    return 1;
}
