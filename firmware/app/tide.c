/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Theo Dainis (melodee-tess)
 * Copyright (C) 2026 Guilherme Maranhão */
/* TIDE (audio ISR): three very slow movements that never repeat and never line up, for the filter, the place read in
 * the recording and the grains. After SLOTH in Tessera Synth's organic.c (the idea of Nonlinear Circuits' Triple
 * Sloth), restated in integers: three chaotic circuits, each a jerk system x''' = -0.6 x'' - x' + |x| - 1 (J. C.
 * Sprott's piecewise linear one, 1997). x stays within -2.45 .. 1.25; a turn is about 6.45 units of its time.
 * They always run, as the LFO does. */
enum { TD_FILTER, TD_PLACE, TD_GRAIN, TD_N };
#define TD_ONE (1 << 24)                         /* 1.0 */
#define TD_DT 10                                 /* a step is 2^-10 units: 6605 a turn, less than one a block */
#define TD_RATE 80411000u                        /* 2^24 * 6605 steps / (FS / CTL) blocks: over a turn's seconds */
_Static_assert(FS == 44100 && CTL == 32, "TD_RATE");

static struct {
    int32_t x[TD_N], y[TD_N], z[TD_N];           /* Q24 */
    uint32_t due[TD_N];                          /* of the next step, Q24 */
    volatile int32_t out[TD_N];                  /* Q15; ISR -> screen */
    uint8_t set;
} tide;

static uint32_t tide_secs(uint32_t x) { return exp8(15, x); }    /* SPEED: a turn of the FILTER's, 15 s .. 32 min */

static void tide_start(uint32_t c)
{
    tide.x[c] = -TD_ONE / 2 + (int32_t)c * (TD_ONE / 9);
    tide.y[c] = (int32_t)c * (TD_ONE / 7) - TD_ONE / 8;
    tide.z[c] = 0;
}

static void tide_step(uint32_t c)
{
    int32_t x = tide.x[c], y = tide.y[c], z = tide.z[c];
    z += (-(z / 5) * 3 - y + (x < 0 ? -x : x) - TD_ONE) >> TD_DT;
    y += z >> TD_DT;
    x += y >> TD_DT;
    tide.x[c] = x;
    tide.y[c] = y;
    tide.z[c] = z;
    if (x > 4 * TD_ONE || x < -4 * TD_ONE)       /* (it cannot: but then it starts again) */
        tide_start(c);
}

static __attribute__((noinline)) void tide_tick(void)    /* once a block */
{
    static const uint8_t TURN[TD_N] = {8, 13, 5};        /* eighths of SPEED: none in step with another */
    uint32_t c, secs = tide_secs((uint32_t)cur.x[X_DSPEED]);
    for (c = 0; c < TD_N; c++) {
        int32_t o;
        if (!tide.set)
            tide_start(c);
        tide.due[c] += TD_RATE / (secs * TURN[c] / 8u);
        if (tide.due[c] >= (uint32_t)TD_ONE) {
            tide.due[c] -= TD_ONE;
            tide_step(c);
        }
        o = ((tide.x[c] + TD_ONE / 5 * 3) >> 9) * 17712 >> 15;   /* (x + 0.6) / 1.85 */
        tide.out[c] = o > 32767 ? 32767 : o < -32767 ? -32767 : o;
    }
    tide.set = 1;
}

static int32_t tide_to(uint32_t c) { return tide.out[c] * cur.x[X_DFILTER + c] / 100; }  /* times its depth, Q15 */
