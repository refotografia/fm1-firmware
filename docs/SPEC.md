# fm1-firmware-thing: specification

## What it is

fm1-firmware-thing (fft for short) is a texture and drone sampler for the M-VAVE FM-1. It plays short recordings
built into the firmware as pitched, looping sounds, up to 8 at once. Notes can be latched to build layers of drone, shaped with a filter, an
envelope, an LFO, a very slow TIDE and a stereo chorus. It plays by itself: TURING, a phrase that slowly changes, each note as long as
the preset's envelope, or a 16-step sequence; both are stored with each preset.
The recordings are the author's own WAV files. The FM-1 has no audio input: fft plays samples, it records only itself (resampling).

## Controls

| Control | What it does |
| --- | --- |
| 27 keys (F3..G5) | Play the current sample, pitched. With REC on: enter notes into the current step. On the SEQUENCE page with REC off: the 16 white keys select steps 1..16 |
| OCT- / OCT+ | Octave down / up, -3..+3. Lit while the octave is moved. Both held 5 s is the platform's recovery gesture and stays so |
| ARP | HOLD on / off (the FM-1 has no key printed HOLD). On: released notes go on sounding, pressing a latched key again releases it. Off: all latched notes release |
| HOME | Texture page; from any page. Pressed again in GRAIN mode: the GRAINS page, and back |
| FX | The CHORUS page; again: STEREO; again: back to HOME |
| ENV, EDIT, SCL, GLO | Their pages; pressed again: back to HOME |
| LFO | The LFO page; again: TIDE; again: back to HOME |
| SEQ | The TURING page; again: PLACES; again: SEQUENCE; again: SOURCE; again: back to HOME |
| PLAY | Start / stop, on any page: TURING when it is on, else the sequence; PLACES, when it is on, with either |
| REC | On the SEQUENCE page: step entry on / off. On any other: the RESAMPLE page; again there: records what plays |
| SAVE | Once: asks which slot (PRESETS chooses, the current one is offered); again: stores the preset and settings. Any page button cancels |
| SELECT | Choose the sound: the built-in ones, then the resampled ones by number; on the SEQUENCE page: move the step cursor; on TURING and PLACES: another phrase, other places (back: the ones before) |
| ALGORITHM | Loop mode: FORWARD, PING-PONG, ONE SHOT, GRAIN; on the SEQUENCE page: step type NOTE, TIE, REST; on TURING, PLACES and SOURCE: on / off (SOURCE: TURING) |
| PRESETS | Load preset 1..32 |
| KNOB 1..4 | The four values of the current page |
| MASTER | Output level |

| Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
| --- | --- | --- | --- | --- |
| HOME | Start | Loop length | Filter cutoff | Chorus amount |
| GRAINS | Size | Spread | Density | Scan |
| RESAMPLE | Length: 0.25, 0.5, 1 s | - | - | - |
| FX | Chorus rate | Chorus depth | Chorus amount | Stereo width |
| STEREO | Spread, 0..100 % | - | - | - |
| ENV | Attack | Decay | Sustain | Release |
| LFO | Rate | Depth | Shape: sine, triangle, random | Target: start, filter, pitch, level, pan; in GRAIN mode also size, density, spread, scan |
| TIDE | Speed, a turn: 15 s..32 min | Filter depth | Place depth | Grains depth |
| EDIT | Tune, semitones | Fine tune | Filter resonance | Preset level |
| SCL | Scale: chromatic, major, minor, pentatonic, whole tone | Root | - | - |
| GLO | MIDI channel: all, 1..16 | Palette | LEDs: off, on, dim, active | - |
| TURING | Step, 25..400 % of the envelope, or TEMPO | Change, 0..100 % | Length, 1..16 | Span, 1..4 octaves |
| PLACES | Step, 1/16..4 bars | Change, 0..100 % | Length, 1..16 | Range, 0..100 % |
| SEQUENCE | Tempo | Gate | Swing | Length, 1..16 steps |
| SOURCE | Source: off, steps | Keep: free, rhythm, pitch | Gravity, 0..100 % | Chance, 0..100 % |

## LEDs

Every button and key glows faintly from power-on; what is on is fully lit: the page's button, a pressed button, HOLD,
PLAY, REC, OCT- or OCT+ while the octave is moved, the keys that sound. On the SEQUENCE page the white keys are the steps:
filled ones lit, the cursor blinking, the rest of the pattern's length glowing, the other keys dark. LEDS on the GLO
page: ON (this), DIM (a darker glow), ACTIVE (no glow, only what is on), OFF.

## Screens

Dark ground, one accent colour, all from theme tokens. Common to every page: the preset number and the sample name on
top, HOLD / PLAY / REC marks beside them, the page's four knob names and values at the bottom.

### HOME
The waveform of the current sample across the middle, the loop region bright and the rest dim, start and end marked.
A thin line shows the play position of the newest voice (a few updates a second: a full redraw costs ~75 ms).

### GRAINS
The waveform again, with how far SPREAD reaches in a middle tone. Under it (as on HOME in GRAIN mode) the place being
read and a mark for each grain of the newest voice.

### FX, ENV, LFO, EDIT, SCL, GLO
A drawing of what the page shapes in place of the waveform: the envelope's curve, the LFO's curve (tighter as RATE rises: half
a wave to twelve across the screen, not to scale), the filter's curve,
the scale's notes. FX and GLO show larger values; GLO also the audio load, the short name (fft) and the version.

### STEREO
A line for each of the 8 voices, as wide as SPREAD lets them go, and a mark where each one that sounds is now, the newest in the
accent (at most eight times a second).

### TIDE
A line for each of the three, as wide as its depth, with a mark where it is now (four times a second).

### TURING
The phrase as bars, as high as their notes; the one that plays in the accent, those beyond LENGTH dim. Under it how long
a step is in seconds and the note that plays (stopped: the scale). On top ON or OFF.

### PLACES
The waveform, as far as RANGE reaches bright, a mark under it for each place and a line through the one being read. ON or OFF.

### SOURCE
The bars of TURING, the written steps in the theme's colour, the changed ones bright with a line where the written note was;
how many are changed, AS WRITTEN, or WRITE A SEQUENCE when there is none.

### SEQUENCE
TURING IS ON in the corner while PLAY plays that instead. Two rows of 8 step cells: empty, note, tie; the cursor framed, the playing step lit. Under them the notes of the
cursor's step by name.

### RESAMPLE
The length, large; REC: RECORD, PLAY A NOTE (armed, nothing sounds yet) or RECORDING. Then HOME with the new sound.

### SAVE
The target slot, whether it is used, and the result: SAVED or SAVE FAILED.

### Start
The name fm1-firmware-thing on two lines and the version, all in the large font, for about a second.

## Sound

- 8 voices, shared by keys, MIDI and the sequencer. When all are busy the oldest released voice is taken first, then the
  oldest one.
- Voice: a sample player with linear interpolation, start and loop points, a crossfade at the loop (up to a quarter of it,
  46 ms at most; none for a sample marked seamless and played whole), a 12 dB low-pass filter with resonance (60 Hz..19 kHz,
  up to a 16 dB peak), an ADSR envelope (squared; its times are for the way over the full range). One LFO per preset, shared by all voices.
- GRAIN, the fourth loop mode: a voice is a cloud of short pieces of the sample, each under a smooth window, at the
  note's pitch. They begin around a place that moves through the start / loop region at SCAN's speed (-100..+100 % of the
  recording's own; 0: frozen), whatever the pitch. SIZE 5..450 ms (half the sample at most), DENSITY 0.25..4 at a time,
  SPREAD how far from the place (up to half the sample each way) and how unevenly in time they begin. The LFO on START
  moves the place. With two at a time at SCAN 100 % and the root note the cloud gives back the recording itself.
- Resampling: the mix after the chorus (before LEVEL and MASTER, the LFO's tremolo in it) recorded from the first sound
  on, as a new sound for the keys: mono, 22 050 Hz, 8 bits, dithered, brought to full level, root C4, chosen at once.
  Names fft-1, fft-2, ... since power-on. In RAM: the last ten or so are kept (one that plays or is chosen is never
  overwritten), all are lost at power-off. A preset stores only which one it used and says NO SAMPLE when it is gone;
  SAVE warns of it. Silence is not kept.
- Samples: mono, 22 050 Hz, 8 bits, in flash. Planned limit 440 KB, about 20 s in all, shared by up to 24 samples (0.8 s each on average). 4-bit ADPCM would
  roughly double the time but makes free start points and ping-pong loops harder: only if the space is needed.
- `assets/samples/*.wav` are converted at build time (`tools/gen_samples.py`): mixed to mono, resampled, normalised,
  dithered; ids, names and root notes from `samples.json` beside them. A file already in that format goes in untouched. The
  build fails when the limit is exceeded.
- In so far: the author's 24 recordings, all the places taken: HD01..HD10 (short, percussive), MG01..MG10 (steady, bright),
  0.04..0.59 s each, and SINOS1..SINOS4 (church bells, 4.0 and 1.9 s; 3 and 4 are 1 and 2 backwards). Hard disks, a coffee
  maker, a projector, a heater and the bells: 18.0 s together, all at root C4, CC BY-SA 4.0.
- Ranges: attack and decay 2 ms..10 s, release 5 ms..20 s, LFO 0.02..10 Hz, tune +-24 semitones, fine +-50 cents.
- LFO: one per preset, always running. Sine, triangle or random (drifts to a new value every period). DEPTH 100 % is half
  the sample each way for the start, half the filter's dial (~4 octaves), an octave each way for the pitch (depth squared:
  10 % is 12 cents), down to silence for the level, half the dial for
  size, density, spread and scan (heard from the next grain on). A moved start is heard when the loop comes round.
- TIDE: three chaotic circuits (after SLOTH in Tessera Synth), always running, that never repeat and never line up. SPEED is
  about how long one turn of the filter's takes; the place's is slower (13/8), the grains' faster (5/8). Each has its depth,
  0 in every preset until turned up: FILTER up to half the dial each way, PLACE the start up to half the sample each way,
  GRAINS the size and the density together (crumbs to a stream), up to half their dials, only in GRAIN mode. They add to the LFO.
- Stereo: a note begins at its own place, one side and the other in turn, at a distance drawn between 35 and 100 % of what SPREAD
  allows, and stays there. SPREAD 30, 50, 100 %: up to 4, 6 and 15 dB between the sides, so nothing is ever on one side
  alone; below C3 (with TUNE) less and less, a quarter from C1 down. The LFO's PAN moves the voices around their places, those of one
  side against those of the other, as far as 15 dB at DEPTH 100 %. Both sides together are what they are at SPREAD 0, so nothing is lost
  in mono; a resampled sound is mono. The chorus takes the mix as it is in the middle, its dry part keeps the places.
- Effect: stereo chorus on the mix, two taps swept against each other around 12 ms; at most half wet; the sweep narrows
  at high rates so the detuning stays below 3 %. No other effects.
- Scale: the keys (and step entry) give the scale note at or just below the key; MIDI notes play as sent.
- Fixed point only; the load on the unit should stay well below 85 % with 8 voices. Above 85 % the oldest voice is cut,
  one every ~46 ms, so the panel and the USB update stay alive; GLO shows the load, the voices and how many were cut.

## Timing and sequencing

- TURING: a phrase of LENGTH notes goes round; at each one CHANGE is the chance that it becomes another note and stays it.
  0: always the same phrase, 100: never the same. A step is as long as the preset's envelope (attack, decay when SUSTAIN is
  below 100 %, release; a ONE SHOT at least the recording's length) times STEP; the note is held for attack and decay, so
  below 100 % the notes overlap, above there is silence between them. 60 ms a step at least. ENV changes it at once.
- Its notes: the preset's scale and root (pentatonic while the scale is CHROM), SPAN octaves around C4, moved by OCT.
- PLAY starts at the phrase's first note; SELECT on the page or another preset starts anew. SAVE keeps the phrase as it has become.
- STEP TEMPO, past 400 %: the steps are the sequence's sixteenths, with its TEMPO, GATE and SWING.
- CHANCE (SOURCE page): how likely a step sounds at all, 100 % in every preset.
- SOURCE STEPS: the phrase is the written sequence, chords, ties and rests too. Turning it on turns TURING on and takes the
  sequence's LENGTH and clock, so it begins exactly as written; turning it off puts those three back. CHANGE then makes a step
  something else, and KEEP says what: RHYTHM only its notes (a chord moves as a whole), PITCH only whether it sounds, FREE both.
  New notes are others of the written ones, over SPAN octaves, whatever the scale. GRAVITY is the chance, each time a step
  comes, that it goes back to what was written. The sequence itself never changes; PLAY begins with it again. OCT moves it all.
  With no note written within LENGTH TURING plays its own phrase.
- PLACES: TURING's twin for the recording, off until ALGORITHM turns it on. While PLAY runs a row of LENGTH places goes
  round, a step each STEP of the TEMPO (no swing), CHANGE as above. A place lies between START and the recording's end, RANGE
  how much of that they reach. It moves every sounding voice, whoever plays it: in GRAIN mode with the next grains, in the
  other modes at once (at RANGE 0 each step begins again at START). LFO and TIDE add to it. After stop the place stays while
  anything sounds. SELECT and SAVE as for TURING.
- TURING is on in every preset without a pattern, off in those with one. Writing a step turns it off, unless SOURCE is STEPS.
- One pattern per preset: 1..16 steps (sixteenths), each NOTE with up to 4 notes, TIE or REST. TIE keeps the step before
  sounding, for long drones.
- Tempo 30..240 BPM, gate 5..100 %, swing 50..75 %. The clock counts samples in the audio ISR.
- Step entry: with REC on, play a note or chord; letting go of all keys stores it and moves to the next step.
- Swing is counted in pairs from PLAY, so a pattern of odd length keeps the tempo. PLAY starts at step 1.
- Notes played live sound on top of the sequence; all share the 8 voices. The steps' notes never latch with HOLD.
- To replace a step: move the cursor there, REC, play. ALGORITHM turns a step into a REST and back, its notes kept.
- No external clock.

## What is stored

- 32 presets, one store record each (slots 0..31): sample, loop mode, every page value but GLO's, the pattern, the tempo,
  the phrase, the places. Presets saved before 0.5 are kept: those with a pattern play it, the others get TURING.
  Presets saved before 1.1 have SPREAD 0 and sound as they did.
- Settings (slot 32): GLO values, the last preset. Slots 33..35 stay free.
- Written only on SAVE, with the sound faded out for about 50 ms. Unsaved edits are lost at power-off and when another
  preset is loaded; a mark beside the preset number shows unsaved edits.
- Sample identities are stable ids, never reused. A preset whose sample is missing loads the first one and says so.
- Empty slots 1..20 load a factory preset (firmware/app/factory.c: page values, a pattern, TURING's STEP, CHANGE, LENGTH and
  SPAN, in P18 also PLACES, on; tuned by ear on the unit in 0.8 and 1.0; SPREAD 35 % in P01 and P18), the others the plain defaults. A stored preset takes
  its slot over for good: the factory one cannot be brought back on the unit.

## MIDI

- In: notes with velocity over USB and TRS; the channel from GLO. The FM-1's own keys have a fixed velocity.
- Out: none.

## Open questions

- The real audio load of 8 voices: P18 (GRAIN, DENSITY 4) showed 9 % with one voice (0.5) and 17 % with three (0.6, PLACES
  on); 8 notes over USB-MIDI showed 24 % (0.7, the preset not noted). Still to note: 8 voices in GRAIN at DENSITY 4.

## Out of scope for v1

Recording from outside (the FM-1 has no input), sample upload over USB, MIDI CCs, MIDI clock, MIDI out, arpeggiator, delay, reverb, distortion, songs, several
samples in one preset.

## Milestones

1. Done: the skeleton. All pages and controls, presets and settings stored, tests and emulator; ahead of plan, 8 voices
   with start, loop, three loop modes, tuning and HOLD, step entry, WAV conversion and the first ten recordings.
2. Done: envelope and filter; the crossfade at the loop.
3. Done: 24 recordings, the placeholders out (they live on in tests/app_test.c); factory presets.
4. Done: chorus and LFO; scales.
5. Done: the sequencer.
6. Done: the GRAIN mode; resampling.
7. Done: TURING and TIDE (0.5), PLACES (0.6), SOURCE (0.7), STEREO and the LFO's PAN (1.1, not yet on a unit). The factory presets tuned from use on the unit (0.8, 1.0).
   1.0 on the unit: installed over 0.8, to the official V15 and back, to another firmware and back.
8. First install done (0.2, 2026-12-31, a unit with UCUN flash, recovery hardware proven first): starts, sounds good,
   the screens work. Saving, MIDI over USB and resuming an install whose cable was pulled (0.7 over 0.7: nothing to erase) work, and so does
   leaving 0.7 for another firmware (AMB-1, 2027-01-01) and coming back from it, nothing else in between. The saved presets were
   gone after that, and a preset
   saved on 0.7 is still there after installing 0.7 again, so they were lost on the AMB-1 side of the trip; how is not known: its
   public source writes elsewhere (0xFC000, 0xDC000). To do: MIDI
   over TRS, a cut while a new version is written, polish.
