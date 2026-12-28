#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Guilherme Maranhão
"""The sampler's sounds (run by tools/build.py generate()).

  gen_samples.py OUT.h

Two kinds, in this order: test sounds made here (seamless loops: every partial has a whole number of periods in them, the
noise is filtered round the circle), only under TEST_BARE, for tests/app_test.c, and the author's recordings,
assets/samples/samples.json with the WAV files beside it: {"id", "file", "name" (up to 12), "root"}, and "seamless": true
for one that already loops without a seam (whole, it is then played without the crossfade). A recording that is
mono, 22 050 Hz and 8 bits already goes in untouched; any other PCM WAV (8, 16, 24 or 32 bits) is mixed to mono,
resampled, normalised and dithered.

An id is what a preset stores: never reuse or renumber one (1..10 made here, 11..127 recordings, 128.. resampled on the unit). The root is the MIDI
note at which the sound plays as recorded. The header also holds an overview of each sound (OV_N peaks) for the
waveform on the screen."""
import json
import math
import pathlib
import random
import sys
import wave

RATE = 22050
MAX_SAMPLES = 24
MAX_BYTES = 440 * 1024          # docs/SPEC.md: about 20 s in all
OV_N = 116                      # overview columns, 2 px each


def partials(n, parts):
    """sum of (periods in the loop, level, phase)"""
    out = [0.0] * n
    for k, a, ph in parts:
        w = 2 * math.pi * k / n
        for i in range(n):
            out[i] += a * math.sin(w * i + ph)
    return out


def circular_noise(rnd, n, lo, hi):
    """white noise through a one-pole low-pass (hi) minus a slower one (lo), run twice round for a seamless end"""
    x = [rnd.uniform(-1, 1) for _ in range(n)]
    a = b = 0.0
    out = [0.0] * n
    for _ in range(2):
        for i in range(n):
            a += hi * (x[i] - a)
            b += lo * (a - b)
            out[i] = a - b
    return out


def hum(rnd):                   # C3 (~130.8 Hz: 131 periods in ~1 s), a strong fundamental
    n = round(131 * RATE / 130.8128)
    return partials(n, [(131 * h, a, rnd.uniform(0, 6)) for h, a in ((1, 1), (2, .28), (3, .16), (4, .05), (5, .06))])


def noise(rnd):
    return circular_noise(rnd, RATE, 0.02, 0.6)


def wind(rnd):                  # dark noise that swells twice a loop
    n = RATE * 3 // 2
    x = circular_noise(rnd, n, 0.01, 0.06)
    return [v * (0.65 + 0.35 * math.sin(4 * math.pi * i / n)) for i, v in enumerate(x)]


def bells(rnd):                 # a cloud of inharmonic partials around C5, each beating with a neighbour
    n = RATE * 3 // 2
    parts = []
    for r, a in ((1, 1), (1.19, .5), (1.5, .6), (2.76, .35), (4.07, .2), (5.4, .12)):
        k = round(523.25 * r * n / RATE)
        parts += [(k, a, rnd.uniform(0, 6)), (k + rnd.randint(1, 3), a * .7, rnd.uniform(0, 6))]
    return partials(n, parts)


def resample(x, src):            # windowed sinc, low-passed below the lower of the two Nyquist frequencies
    ratio, half = src / RATE, 16
    cut = min(1.0, 1 / ratio) * 0.95
    span = half / cut
    out = []
    for i in range(int(len(x) / ratio)):
        c, acc, norm = i * ratio, 0.0, 0.0
        for j in range(max(0, math.ceil(c - span)), min(len(x), math.floor(c + span) + 1)):
            t = (j - c) * cut
            w = (math.sin(math.pi * t) / (math.pi * t) if t else 1.0) * (0.5 + 0.5 * math.cos(math.pi * (j - c) / span))
            acc += w * x[j]
            norm += w
        out.append(acc / norm if norm else 0.0)
    return out


def recording(path, rnd):
    """a WAV file as signed 8-bit samples"""
    with wave.open(str(path)) as w:
        ch, width, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if (ch, width, rate) == (1, 1, RATE):
        return [max(-127, b - 128) for b in raw]
    if width == 1:
        v = [(b - 128) / 128 for b in raw]
    else:
        v = [int.from_bytes(raw[i:i + width], "little", signed=True) / (1 << 8 * width - 1)
             for i in range(0, len(raw), width)]
    x = [sum(v[i:i + ch]) / ch for i in range(0, len(v), ch)]
    if rate != RATE:
        x = resample(x, rate)
    g = 125 / max(max(map(abs, x)), 1e-9)
    return [max(-127, min(127, round(a * g + rnd.random() - rnd.random()))) for a in x]


#          id  name     root  make
SOUNDS = [(1, "HUM", 48, hum), (2, "NOISE", 60, noise), (3, "WIND", 60, wind), (4, "BELLS", 72, bells)]


def sounds():
    out = []
    for sid, name, root, make in SOUNDS:
        x = make(random.Random(sid))
        g = 120 / max(abs(v) for v in x)
        out.append((sid, name, root, True, [round(v * g) for v in x]))
    here = pathlib.Path(__file__).resolve().parent.parent / "assets" / "samples"
    for r in json.loads((here / "samples.json").read_text(encoding="utf-8")):
        out.append((r["id"], r["name"], r["root"], r.get("seamless", False), recording(here / r["file"], random.Random(r["id"]))))
    return out


def main(path):
    out = ["/* generated by tools/gen_samples.py: the sampler's sounds */", "#pragma once", "#include <stdint.h>",
           "typedef struct { uint8_t id, root, seamless; const char *name; uint32_t len; const int8_t *d; const uint8_t *ov; } smp_t;"]
    total, rows, ids, made = 0, [], set(), len(SOUNDS)
    for sid, name, root, seamless, d in sounds():
        n = len(d)
        if not (0 < sid < 128 and sid not in ids and 0 < len(name) <= 12 and name.isascii() and 0 <= root < 128 and n >= 256):
            raise SystemExit(f"gen_samples: {name!r}: a bad or repeated id, name or root, or shorter than 256 samples")
        ids.add(sid)
        ov = [max(map(abs, d[i * n // OV_N:max(i * n // OV_N + 1, (i + 1) * n // OV_N)])) for i in range(OV_N)]
        if sid <= 10:
            out.append("#ifdef TEST_BARE")
        out += [f"static const int8_t SMP_D{sid}[{n}] = {{"]
        out += [",".join(map(str, d[i:i + 32])) + "," for i in range(0, n, 32)]
        out += ["};", f"static const uint8_t SMP_O{sid}[{OV_N}] = {{{','.join(map(str, ov))}}};"]
        if sid <= 10:
            out.append("#endif")
        rows.append(f'    {{{sid}, {root}, {int(seamless)}, "{name}", {n}u, SMP_D{sid}, SMP_O{sid}}},')
        total += n if sid > 10 else 0
    if len(rows) - made > MAX_SAMPLES or total > MAX_BYTES:
        raise SystemExit(f"gen_samples: {len(rows) - made} sounds, {total} B; at most {MAX_SAMPLES} and {MAX_BYTES} B fit")
    out += ["#ifdef TEST_BARE", f"#define SMP_N {len(rows)}u", "#else", f"#define SMP_N {len(rows) - made}u", "#endif",
            f"#define SMP_OV_N {OV_N}u", "static const smp_t SMP[SMP_N] = {", "#ifdef TEST_BARE", *rows[:made], "#endif",
            *rows[made:], "};", ""]
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print(f"samples: {len(rows) - made} of {MAX_SAMPLES}, {total} B of {MAX_BYTES} ({total / RATE:.1f} s)")


if __name__ == "__main__":
    main(sys.argv[1])
