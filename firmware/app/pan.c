/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Guilherme Maranhão */
/* Where the voices stand between left and right (audio ISR). A voice keeps the place it began in: one side and the
 * other in turn, at a distance drawn for each note, as far as SPREAD (the STEREO page) allows, the low ones nearer to
 * the middle. The LFO's PAN moves it from there, the voices of one side against those of the other. A place p takes
 * p of the sound from one side and gives it to the other, so both together stay what they are in the middle; PAN_MOST leaves
 * the far side 15 dB below the near one. */
#define PAN_MOST 11469                           /* 0.7, Q14 */

static int32_t pan_to(const voice_t *v)          /* where it belongs now, Q14; left is negative */
{
    int32_t low = clampi(v->note + cur.v[V_TUNE] - 16, 8, 32);   /* C3 and above: all of it; C1 and below: a quarter */
    int32_t p = PAN_MOST * cur.x[X_SSPREAD] / 100 * v->far / 256 * low / 32 + lfo_to(LT_PAN) * (PAN_MOST / 4) / 8192;
    p = p > PAN_MOST ? PAN_MOST : p < -PAN_MOST ? -PAN_MOST : p;
    return v->right ? p : -p;
}

static void pan_start(voice_t *v)                /* a new note: its side and its distance, 35 .. 100 % */
{
    snd.pan_rnd = snd.pan_rnd * 1664525u + 1013904223u;
    snd.pan_side ^= 1u;
    v->right = snd.pan_side;
    v->far = (uint16_t)(90u + (snd.pan_rnd >> 24) * 167u / 256u);
    v->pan = pan_to(v);
}
