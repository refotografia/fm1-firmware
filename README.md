# fm1-firmware-thing

An eight-voice texture and drone sampler for the **M-VAVE FM-1** pocket synthesizer: custom firmware, `fft` for short.

> **Version 1.0 runs on a real FM-1**, one unit so far, a newer one (UCUN flash).
> Saving, MIDI over USB and installing from the official V15 and from another firmware work, and so does leaving for
> another one; 8 voices at once load it 24 %. Still to be checked: MIDI over TRS, the older FM-1s (Puya flash).
> The FM-1 has no recovery button: read [Safety](#safety) before you install anything.

![The texture, grains, TIDE and TURING pages](docs/screens.png)

**Listen:** [three minutes of it on a real FM-1](https://youtu.be/kDeFTfWUv_0) (YouTube).

- Short recordings (hard disks, a coffee maker, a projector, a heater, church bells) as pitched, looping sounds; HOLD keeps notes for layers of drone
- GRAIN mode: each voice a cloud of short pieces, frozen or moving through the sound at its own speed
- Resampling: records what it plays as a new sound (in RAM, lost at power-off)
- Filter, envelope, an LFO that also reaches the grains, stereo chorus, scales
- Each note at its own place between left and right, still or swaying with the LFO (from 1.1)
- Plays by itself: TURING, a phrase that slowly becomes another, each note as long as the preset's envelope; PLACES, the same for where in the recording it reads; TIDE, three movements of minutes for the filter, the place in the recording and the grains
- SOURCE: your own 16 steps as TURING's seed, drifting away and pulled back by GRAVITY
- A 16-step sequencer with chords and ties, 32 presets (20 to start from), MIDI in over USB and TRS

How it plays, control by control: [docs/SPEC.md](docs/SPEC.md).

## Install

1. Download `fm1-firmware-thing-X.Y-instalador.zip` from the [releases](https://github.com/refotografia/fm1-firmware/releases)
   and unpack it. Charge the FM-1 and connect it by USB, directly to the computer.
2. In that folder: `python3 -m http.server 8000`, then open http://localhost:8000/ in Chrome or Edge and press Install.
   If the cable comes off, connect it again and press Install again.
3. Press PLAY: it plays by itself. PRESETS goes through the 20 it comes with.

To leave, install any other firmware the same way from its own page, or press "Return to official V15" on this one.

Built on the **FM-1 Firmware Kit**: the platform of [Felucca](https://github.com/hugelton/Felucca) (Leo Kuroshita,
Hügelton Instruments) as [M-Vave-OP1](https://github.com/janschulten/m-vave-op1) runs it.

```
firmware/
  hal/        header-only HAL: every register access lives here          (platform, from Felucca)
  loader/     the update loader that writes a new app                     (platform, from Felucca; do not touch)
  src/        boot, main loop, audio ISR, USB-MIDI, update entry, flash,  (platform)
              display and drawing, panel map, MIDI helpers, record store
  app/        app.h: the contract; app.c and its files: this firmware
docs/         SPEC.md (what the firmware does), PROJECT.json (how the repository was set up)
tests/        host tests: the platform's update path, input, USB, store; the app on a simulated FM-1
web/          the web installer (with "Return to official V15") and the browser emulator
tools/        build, package, install, font generators
.claude/      Claude Code skills: fm1-platform (rules, budgets, tests, safety), graphify (code graph)
```

## Build, test, try

```sh
sh .claude/skills/fm1-platform/scripts/setup_env.sh --emsdk   # once: toolchain, SDK files, Emscripten
./build.sh                                                     # build/firmware.fwsc
tests/run_tests.sh                                             # host tests, screenshots in build/shots/
sh web/emu/build.sh && python3 -m http.server -d build/emu 8000   # the emulator: http://localhost:8000/
```

Details: [BUILDING.md](BUILDING.md). With Claude Code, the `fm1-platform` skill holds the rules for every change.

## Safety

The FM-1 has **one firmware bank and no recovery button**. A firmware that does not start needs extra hardware to
recover. So the working order is always **host tests → browser emulator → careful install**, never the reverse.

- The platform keeps the ways back: the boot guard sends the unit to the chip's boot mode (`WL80UBOOT`) after two
  failed boots; OCT− and OCT+ held 5 s does the same on purpose; the update entry accepts a new package over USB
  while the firmware runs. Do not remove or bypass them, and do not change `firmware/loader/`, the boot guard, the
  package identity (`FM-1_43383` + version) or the update path.
- This firmware has run on one FM-1 only. Have the recovery hardware at hand for an install:
  [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter) (a Seeed XIAO RP2040 on the FM-1's USB lines,
  which reads and writes the flash from the boot mode). Back up the flash first.
- Newer FM-1s have another flash chip (UCUN, id `B36014`; older ones Puya, `856014`). Version 0.1
  neither saves nor updates on them: do not install it there. The transporter's web page (v0.1.0) refuses that chip.
- Presets saved on the unit may not survive another firmware: on one FM-1 they were gone after a trip to AMB-1 and back.
  Installing this firmware again keeps them. Write down the ones you care about before you change firmware.
- Way back while a firmware still starts: `python3 tools/fm1_install.py --stock`, the web installer's "Return to
  official V15", or M-VAVE's own updater.

## Licence

GPL-3.0-only, as Felucca. Copyright (C) 2026 Guilherme Maranhão; the platform: Leo Kuroshita (Hügelton Instruments) and
the M-Vave-OP1 contributors. Keep the licence headers, credit Felucca (and M-Vave-OP1) wherever you publish, and give
your users the source. The recordings in `assets/samples/`: Guilherme Maranhão, CC BY-SA 4.0. Details and third-party parts: [LICENSING.md](LICENSING.md).

M-VAVE and FM-1 are trademarks of their respective owners. This firmware is not affiliated with or endorsed by them,
nor by Hügelton Instruments.

*nani gigantum humeris insidentes*
