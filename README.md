# daw4all

A DAW for Linux handhelds, made first for the **R36 Ultra** (720x720 panel,
PortMaster / ArkOS4Clone, ROCKNIX and AURKNIX). Arrangement, piano roll / audio editor,
wavetable synthesizer, mixer with two effect sends, clip launcher and live
performance controls.

By **Kim Schultz** · [@kimschultz.jpg](https://instagram.com/kimschultz.jpg) ·
[kimschultz.com.br](https://kimschultz.com.br) · GPL-3.0-or-later.

The interface is a from-scratch 720x720 design: every position comes from the
layout grid, so the same screens work at 640x480, 960x544, 1280x720 and any
other size the handheld reports (landscape or portrait).

## 1.1.3

The first modernization release after 1.0:

- unified mouse, touch, keyboard and gamepad hit routing for desktop and handheld use;
- optional desktop layout and persisted UI scale modes while retaining the compact handheld layout;
- recursive sample indexing, keyboard search filtering and selected-file metadata in the browser;
- stable internal device identifiers for the built-in synth, sampler, samples4all, seq4all and MIDI devices;
- pointer and touch editing for synth macro knobs, including captured drag gestures;
- aarch64/R36 build remains supported alongside the native macOS ARM build.
- pinned the legal MPL-2.0 CHOPPAH SDK context engine and added a daw4all adapter self-test;
- added CHOPPAH as a selectable, playable Synth-tab instrument with a bundled generated demo break;
- note events, transport stop/panic and audio rendering route through the same internal device boundary.

External VST3/AU hosting remains intentionally deferred until the internal device contract is fully migrated.

## 1.0

The first numbered release. Highlights:

- **Arrange and edit:** clips, linked copies, split at the playhead, song
  markers, duplicate a bar range, quantise / humanise, piano roll with
  velocity and legato tools, audio editing with chop to pads, 64 undo steps
  with a history view.
- **Sound:** a light wavetable synth (LITE, 48 presets) and wave4all (WAVE),
  sample4all with 10 drum kits and 4 pitched instruments (per-pad settings),
  a sampler and MIDI OUT. seq4all's generators (GEN) play any channel and
  PRINT what they played into clips.
- **Mix:** compressor, ducking, 3-band EQ, two sends (delay, reverb), master
  compressor; automation lanes and a modulation matrix.
- **Live:** clip launcher, pads, two-stick control of four parameters at once,
  live FX, Ableton Link, MIDI clock in and out.
- **In and out:** WAV export, stems, MIDI file export and import, recording
  from the mix or the audio input.

**Engines inside:** seq4all 0.11 (GEN), wave4all 0.1 (WAVE) and sample4all 1.0
(drum kits and instruments). Each is its own project; daw4all builds in a copy of each one
(`third_party/`, versions in `third_party/ENGINES`, also in SETTINGS > SONG).

Use **SELECT** for editing, **START** for the project and **FN** for the
current channel. Hold any of them to see the bindings. Start with the
[controller reference](port/daw4all/CONTROLS.md) and [R36 notes](docs/R36.md).

## Synth device browser

The Synth surface has three views over the same state: **MACRO** for fast sound
shaping, **PERFORMANCE** for pad/slice/scene play, and **RACK** for device-chain
context. R2 / SELECT cycles these views. The handheld still defaults to the
compact macro view; larger windows get roomier performance and rack layouts.
This is an adaptive surface, not three separate implementations: a gamepad,
keyboard, mouse or touch action changes the same underlying parameter.

Choose a plugin first, then its preset bank, then its device category. The selected
plugin owns the rest of the Synth surface; the top plugin/preset faceplate stays
stable so the selection never disappears. The same semantic actions are used by
gamepad, keyboard, mouse and touch.

CHOPPAH is a built-in device adapter, not an embedded copy of the standalone
`choppah-boy` application. Its clean-room face uses the same performance ideas
(slice home, FX pads, arp/sequence, edit, mixer and global pages) in daw4all's
visual system. It includes 16 native programmable pattern slots and a generated
demo break. The upstream code/API is MPL-2.0, but the break recordings in the
public repositories may have separate copyright/redistribution rights. Those WAVs
are therefore not shipped until explicit redistribution permission is documented.
The official samples can be added later through the normal sample browser once
rights are clear.


The SYNTH tab is a compact wavetable engine written for the Cortex-A35:

- two wavetable oscillators with 12 shapes, four morph frames each and one
  band-limited version per octave (no aliasing, no FFT on the audio thread);
- one state-variable filter with resonance, envelope amount, key tracking and
  drive;
- one ADSR shared by the amplifier and the filter;
- one LFO (cutoff, pitch or wavetable position), unison up to four voices,
  noise, detune;
- 20 voices in one shared pool, stolen oldest-first, so the CPU has a ceiling;
- 48 presets in six banks: SYNTH, BASS, KEYS, PAD, LEAD, PLUCK. The preset menu
  keeps its category / preset layout and loads as you browse;
- 8 SAMPLER presets (ONE SHOT, LOOP, REVERSE, ...) play the loaded sample pool; a
  small PLUCK.wav ships in `samples/` so the bank works on a fresh install;
- both analog sticks turn the selected knob, and the SYNTH tab draws the
  wavetable (current frame + morph range) and the filter response. SAMPLER shows
  the sample waveform instead; MIDI OUT shows channel / transpose / ports;
- the envelope is a picture, not four knobs: pick ATTACK / DECAY / SUSTAIN /
  RELEASE and turn it with either stick;
- the launch demo includes a CC0 placeholder audio loop (DEMO_LOOP.wav) on the
  AUDIO channel.

## GEN, WAVE and WARP

- **GEN tab**: the engines of **seq4all** (STEPS, BUBBLES, MOODS, TUNES, SONG,
  DICE, DRUMMER) play any channel live, on the song's grid and in the song's key.
  **PRINT** turns what they played into a MIDI clip you can edit in ROLL.
- **WAVE engine** (SETTINGS > SONG > SYNTH ENGINE): the full **wave4all** sound
  engine with its 51 sounds, as a channel instrument. LITE stays the default; WAVE
  is for stronger devices and runs on at most WAVE CHANNELS channels (default 3).
- **WARP**: a loop dropped in ARRANGE that reads as 1/2/4/8/16 bars near the song
  tempo is fitted to the song with key lock. Key lock and pitching now use
  Signalsmith Stretch and a sinc resampler (offline, never on the audio thread).

## Channels, arrangement and modulation

- A new song starts with **4 channels**; up to **16** can be created. The ARRANGE
  view has a selection square for the timeline and for the channel headers:
  d-pad left from bar 1 enters the channel column, then A arm · B delete ·
  X add · Y copy · hold SELECT + up/down moves the channel up/down.
- **L2 / R2** change the channel height (fit, 2–5 units); hold A + L2/R2 changes
  the horizontal bar zoom. With more channels than fit, the view scrolls with
  the selection.
- **SELECT layer**: hold SELECT and use the **left stick** to zoom horizontally (X)
  and vertically (Y), the **right stick** to set loop start (X) and loop length (Y).
  **SELECT + L3** resets zoom (fit and default horizontal zoom); **SELECT + R3** turns the
  loop on/off. The loop band and its handles are always visible.
- **Loop edit** is also available on **SELECT + R2**: left/right move, up/down
  shorten/lengthen, A on/off, B finishes.
- **Channel arm + automation**: every mixer strip has R (arm), M, S and A
  buttons. R arms the channel for recording; A adds a stick-to-parameter
  automation slot to the MATRIX and enables auto-write (X does the same). Arm a
  channel, press REC (hold START + A), play: the stick writes the lane.
- **MATRIX tab**: a per-channel list of modulation slots. Sources: track LFO,
  both stick axes, mod wheel and the face/shoulder buttons while held.
  Destinations: every channel parameter. A adds/picks, B clears, d-pad selects;
  **X and Y open categorised SOURCE / DESTINATION pickers**, L2/R2 change AMOUNT.
- **FX layer in ARRANGE**: hold L2. The sticks become live FX: left X delay
  send, left Y reverb send, right stick filter / echo / beat roll. Without
  L2 the sticks do not touch the master FX.
- With REC armed, stick movements from MATRIX stick slots are recorded into the
  clip's automation lanes, so they play back without the stick held.
- **Quick automation**: MIX > pick a channel > press **A** on the AUTO button
  (or X). It adds `STICK L X -> CUTOFF` to the MATRIX, arms the channel and turns
  REC on; play over a MIDI clip and move the stick. MATRIX/MIX show ARMED / AUTO.
- The MIX view shows a bank of up to 8 channels plus FX A, FX B and MASTER;
  **L2 / R2** switch banks, **X** enables automation. Add a channel with X in the ARRANGE header column.

There are **no effects in the synth**. Delay and reverb are the mixer's FX A and
FX B sends, with their own return levels and strips. A track can also be a
SAMPLER (the loaded sample pool) or MIDI OUT (its notes go to the MIDI ports).

LITE is the compact built-in synth. WAVE uses the **wave4all** integration of
Matt Tytel's Vital engine (GPL-3.0-or-later).

## Build

Desktop build (needs SDL2 and a C++17 compiler for Ableton Link):

```sh
make host      # build/daw4all.host
make test      # offline smoke test: clicks, demo render, save/load
make verify    # full host/regression/perf/screenshot/aarch64 gate
make shots     # every tab as PNG at 720x720 and 640x480 -> shots/
```

Handheld / PortMaster (aarch64, zig, glibc 2.29, Cortex-A35):

```sh
make aarch64   # build/daw4all.aarch64
make port      # dist/daw4all-1.1.3-PortMaster.zip
```

Only the PortMaster target is maintained. Other platforms build from the same
sources but are not part of this release.

## Controls

The bottom bar always shows what the buttons do now. Hold SELECT, START or FN to
see that layer. Full reference: [`port/daw4all/CONTROLS.md`](port/daw4all/CONTROLS.md).

- **L1 / R1**: previous / next tab (ARRANGE, ROLL/CUT, SYNTH, GEN, MATRIX, MIX, PERFORM).
- **tap START**: play / stop.
- **A**: open / place / launch. **B**: back / erase / reset.
- **hold A + d-pad**: change the selected value.
- **left stick**: the current track's two assigned parameters, recorded as
  automation when armed. In **MIX** both sticks edit the selected mixer control
  (knob, pan or fader) directly.
- **ROLL/CUT sticks**: piano roll — left stick moves the cursor (X step / Y pitch),
  right stick changes the note under the cursor (X length / Y velocity); a new note
  repeats the last length. Audio CUT — left stick is the fast edit, right stick the
  precise edit. **MIX**: A on a strip arms/disarms the channel.
- **hold L2 in ARRANGE**: the sticks become the live FX layer (left = delay/reverb sends, right = filter / echo / beat roll).
- **SETTINGS > THEME**: DAW DARK, MIDNIGHT, FOREST, MONO, SUNSET. The theme changes
  every panel, text and track colour and is saved on the device.
- **SELECT + START**: quit.

**SETTINGS** is tabbed (L1/R1): **SONG** (save/load/tempo/key), **RECORD**
(`RECORD SOURCE` = NOTES + STICKS / THE MIX / AUDIO INPUT), **THEME** (colours), **PADS** (gamepad
mapping layers) and **MIDI / LINK** (USB/WiFi MIDI, Ableton Link, port list,
MIDI learn). The AUTO button on a strip sets RECORD SOURCE to NOTES + STICKS and
turns REC on; SETTINGS > RECORD is where to check or change it. On the R36 these run the `r36midi` scripts from
`ports/r36midi`; the launcher exports `D4A_R36MIDI`.

## For developers

See [docs/DEVELOPING.md](docs/DEVELOPING.md) for the source map, threading rules,
audio engine, theme system, save format, testing, benchmarking and packaging.
`make test`, `D4A_PLUGTEST=1` and `D4A_TEST=1 D4A_BENCH=5 D4A_DEMO=1` are the
quick health checks.

## Files on the device (ports/daw4all/)

- `data/projects/` songs (`SONG1..8.d4a`, and `autosave.d4a`, written shortly after edits pause and on exit).
- `data/recordings/` recorded audio, `renders/` exported WAVs.
- `data/settings.conf`, `mapping.conf`, `midi.conf`.
- `samples/` your one-shots and loops; the browser also shows `roms/music/`.
- `log.txt` next to the binary.

## Credits

- **Kim Schultz** · @kimschultz.jpg · kimschultz.com.br: concept, design, code.
- Wavetable engine direction: **wave4all**, whose engine is **Vital** by Matt
  Tytel (GPL-3.0-or-later).
- **seq4all** (Kim Schultz, GPL-3.0-or-later): the GEN engines, in
  `third_party/seq4all/`.
- **wave4all** (GPL-3.0-or-later): the WAVE engine and its sounds, in
  `third_party/wave4all/`. Its synthesis engine comes from Vital (GPL-3.0-or-later).
- **audio-resampler** by David Bryant (BSD-3-Clause) and **Signalsmith Stretch**
  / **signalsmith-linear** by Signalsmith Audio (MIT), in `third_party/`.
- **pffft** (BSD-style) for the WAVE engine's FFTs.
- **Ableton Link** (GPL-2.0-or-later) and **asio** (Boost licence) headers in
  `third_party/`.
- daw4all began as a fork of **Twill Studio 0.9.6** by liminalkid (GPL-3.0-or-later).
  Today's code is a rewrite; Twill's layout was the inspiration. Thank you.
- Fonts: Barlow Condensed (SIL Open Font License) — see
  `port/daw4all/LICENSE.font-barlow.txt`.
- Sample decoding: dr_wav / dr_mp3 / dr_flac (public domain / MIT).

Licence: **GPL-3.0-or-later**. Bug reports: Instagram @kimschultz.jpg.

## The 4all family

| Project | What it is |
|--|--|
| [decks4all](https://github.com/kimschultzdev/decks4all) | DJ app |
| [daw4all](https://github.com/kimschultzdev/daw4all) | DAW, with the three engines below built in |
| [seq4all](https://github.com/kimschultzdev/seq4all) | MIDI sequencer engine and app (GEN in daw4all) |
| [wave4all](https://github.com/kimschultzdev/wave4all) | wavetable synth engine and app (WAVE in daw4all) |
| [sample4all](https://github.com/kimschultzdev/sample4all) | sampler engine (drum kits and instruments in daw4all) |

Contributions: [CONTRIBUTING.md](CONTRIBUTING.md) · third-party code: [THIRD_PARTY.md](THIRD_PARTY.md)
