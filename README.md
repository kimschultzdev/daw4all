# daw4all

A DAW for Linux handhelds, made first for the **R36 Ultra** (720x720 panel,
PortMaster / ArkOS4Clone, ROCKNIX and AURKNIX). It also runs on Windows, macOS,
Linux and Android, and on Nintendo Switch homebrew. Arrangement, piano roll / audio editor,
wavetable synthesizer, mixer with two effect sends, clip launcher and live
performance controls.

By **Kim Schultz** · [@kimschultz.jpg](https://instagram.com/kimschultz.jpg) ·
[kimschultz.com.br](https://kimschultz.com.br) · GPL-3.0-or-later.

The interface is a from-scratch 720x720 design: every position comes from the
layout grid, so the same screens work at 640x480, 960x544, 1280x720 and any
other size the handheld reports (landscape or portrait).

## 1.4.5 (in development) — Phase 4

- [WAVE4ALL editor](docs/wave-editor.md): move down the SYNTH page for oscillators, filters, envelopes, LFOs and effects. No extra tabs.
- [Channel inserts](docs/insert-guide.md): tap A on a MIX EQ knob to reorder EQ, Drive and COMP, audition a band, blend dry and wet, match gain, save chains and automate controls. The master shows momentary loudness.
- [Record live FX](docs/live-fx.md): SELECT + L3 in PERFORM arms gesture recording. Play back the moves in your song or export them in the mix.

## 1.4.4

Scrolling through presets is silent. **Y** plays the one you are on.

## 1.4.3

Changing instruments is clean: the old one stops at once, and nothing of it stays on the new one.

## 1.4.2

Your own sounds. **START + X, then R1 to SLICE** cuts sounds and fills pads; PRESETS keeps the results.
- **SF2 files** in `data/sf2/` appear in PRESETS > SAMPLER > **SF2**, one instrument per preset. Restart after copying.
- **Slices:** up to 64, found at the attacks (with a sensitivity) or on a grid. Split, merge and move them one by one.
- **TO PATTERN** writes a clip that plays the slices in place. **TAKE / APPLY GROOVE** moves the timing and loudness of
  a recording onto your own clips.
- **RECORD TO PADS** puts each hit that comes in on a pad of its own. **GENERATE HIT / KIT** makes new drums in seven styles.
- **SAVE SOUND** and **SAVE KIT** keep them in MY SOUNDS and MY KITS. X in PRESETS marks a favorite; RECENT fills itself.

## 1.4.1

Clips and ranges become audio. Everything is on one page: **START + X, then R1 to RENDER**.
- **FREEZE** plays a clip as audio and keeps its notes, which takes most of the load of a WAVE4ALL channel away. The
  channel's EQ, fader, sends and DUCK stay live. UNFREEZE brings the notes back.
- **BOUNCE IN PLACE**, **TO SAMPLER** and **TO DRUM PAD** turn clips into an audio clip, an instrument or a pad.
- **EXPORT AS WAV** writes the marked clips, or exactly the loop range.
- **Recording:** ARMED CHANNELS records each armed channel into an audio channel of its own. Recording the audio input over
  an audio clip makes an overdub, which can be taken off again.

## 1.4.0 (in development)

This version includes the 1.3.5 instruments, factory voicings, older song support and WAVE4ALL browser fix described below.
- **ROLL:** Hold A on a note and tap Y to choose timing, chance, ratchet, condition, accent or slide. Adjust with B/X while holding A.
- **GEN:** On the STEP SEQUENCER knobs, X switches to Euclidean hits and rotation for the selected lane.
- **MIX:** Hold A on DUCK to choose a trigger pad and shape attack, hold and release with the sticks.
- **ARRANGE:** Hold A first, then SELECT and tap L3 to mute or unmute just one clip. Linked copies keep playing.

## 1.3.5

- **SAMPLER is an instrument now.** 104 instruments in 12 categories: pianos, organs, strings, brass, winds, guitars, mallets, basses,
  chords, voices, 19 loops cut into slices, and effects. The classic breaks (AMEN, THINK, FUNKY DRUMMER, APACHE, IMPEACH) are replayed
  on our own drums: the patterns, not the records. Recorded at several pitches and strengths, or made for daw4all.
- **A new SAMPLER page:** the recording with its start, end and loop points, the keys with every recording on them, envelopes for
  loudness and filter, a filter and an LFO. KEYBOARD, ONE SHOT or SLICES; your own files work the same way.
- **66 new drum kits, 84 in all,** in ten categories from TECHNO and HARD to ACOUSTIC and WORLD.
- **Memory:** kits and instruments are read when you pick them and go again when nothing uses them.
- Songs you already have sound the same. The download is larger: about 250 MB of recordings.

Everything new in 1.3.4, which had no download of its own, comes with it:

- **New WAVE4ALL LITE sound engine.** 24 wavetables, a 24 dB ladder filter with 9 types, FM, two envelopes, two LFOs, chorus and
  glide, and 96 new or remade sounds. Songs you already have keep the old voice and sound the same.
- **Good levels from the start.** Every sound sets its own level, so channels no longer clip at the default fader.
- **MIX:** all channels have the same width and scroll. **FX A and FX B hold any of 12 effects**: delay, reverb, tape delay, chorus,
  flanger, phaser, drive, bit crush, gated reverb, resonator, auto pan and LFO filter.
- **PERFORM:** choose the live effect on each stick direction, hold a stick with L3 / R3, set when clips launch, loop and pads on screen.
- **MATRIX** starts with one row and takes as many routes as there are sources and settings.
- **Drums:** all 18 older SAMPLE4ALL kits are new, in stereo, with soft and hard hits and repeats that differ. On a kit, every GEN engine now plays drums with every note. Older songs keep their kits. To get the new one, open SYNTH, go down to the kit's name and step left, then right; choosing the same kit in the preset menu keeps the old one.
- **SYNTH:** new pages for LITE, SAMPLE4ALL and WAVE4ALL. On WAVE4ALL every control you see now changes the sound.
- **GEN:** GATE for MELODY, ALEATORIC, PARTICLES and HARMONY.
- **Faster:** on one core the demo song renders 28 % faster than in 1.3.0, and three WAVE4ALL channels 52 % faster (measured on an Apple M1).
- **Bigger songs:** up to 1024 clips of 512 notes each. A small song still costs as little as before.
- **Screens:** UI SIZE in percent, two pages at once on big screens, and 12 more themes (20).
- **Mouse and keyboard** work like in other DAWs. The gamepad stays the main way to play it.
- **Fixed:** WAVE4ALL could not be chosen with left/right on the instrument name. NEW kept the previous song's GEN patterns.
- From 1.3.1, which had no download of its own: 36 WAVE4ALL sounds and 8 drum kits (gabber, hard techno, baile funk, deep house and more),
  WAVE4ALL on several CPU cores, and a faster start.

## 1.3.0

- **ARRANGE:** L1/R1 switch tabs immediately. Tap L2 to copy and R2 to paste. Hold R2 for the editing grid: left stick sets division and fixed/adaptive mode, right stick sets triplets and snapping. SELECT + L1 splits at the playhead; SELECT + R1 crops to the loop. SELECT + R2 is free.
- Preview paste destinations, choose a snap grid, follow playback, mark several clips and consolidate MIDI. Trim either edge or adjust audio fades. See [controls](port/daw4all/CONTROLS.md).
- **SYNTH:** the preset menu is PLUGIN | CATEGORY | PRESET. Every channel chooses WAVE4ALL, WAVE4ALL LITE, SAMPLE4ALL, SAMPLER or MIDI (channels 1-16), and the song saves it.
- **Fixed:** adding a sound to the `wave` folder changed which sound existing songs played. Songs now find sounds by name.
- **Projects:** named projects, backup recovery and relinking of missing samples in SETTINGS > SONG.
- **New downloads:** Windows, macOS (Apple Silicon and Intel), Linux x86_64 and Android. See [Downloads](#downloads).

## Downloads

From the [releases page](https://github.com/kimschultzdev/daw4all/releases). Everything is the same program; it is
designed for a gamepad on every system.

| File | For | Notes |
|---|---|---|
| `-PortMaster.zip` | R36 Ultra and other aarch64 handhelds | The main target, tested by hand on the device |
| `-Windows-x64.zip` | Windows 10 (1903) or newer | Not signed: "More info", then "Run anyway" |
| `-macOS-AppleSilicon.zip`, `-macOS-Intel.zip` | macOS 11 or newer | Not notarized: open once, then System Settings > Privacy & Security > Open Anyway |
| `-Linux-x86_64.tar.gz` | Ubuntu 22.04, Debian 12, Fedora 36, SteamOS 3 or newer | Needs SDL2 2.0.18 from the system |
| `-Android.apk` | Android 8 or newer, arm64 or x86_64 | **Needs a gamepad**: touch reaches tabs, knobs and lists, not note editing |
| `-Switch.nro` | Nintendo Switch homebrew | Experimental: not run on a console yet |

MIDI ports work on Linux only (handhelds and desktop). Ableton Link is not available on Android and Switch.

## 1.2.1

- **HARMONY** shows each chord's function next to its name (IV7 D13), and the PROGRESSION knob
  shows the progression's everyday name under its technical one.
- **Nintendo Switch** homebrew build (`.nro`), experimental. See the controls guide for its buttons.

## 1.2.0

- **PLAY WINDOW:** a MIDI clip keeps all its notes and plays the part inside a window. ROLL shows
  the rest in gray, and the window's length is the clip's length in ARRANGE. CROP deletes what is outside.
- **GEN pictures:** each generator is drawn from its live state, and you can edit it there: the steps of
  the STEP SEQUENCER, and settings of PARTICLES, HARMONY, MELODY, ALEATORIC and BREAKBEAT
  that had no control before. The engines now have technical names.
- **Fixed:** PARTICLES stood still and silent on the R36 Ultra.

## 1.1.4

R36-first Wave4all synth surface and CHOPPAH removal:

- Reworked the Synth-tab WAVE interface for the 720×720 R36 Ultra: oscillator frame displays, a readable filter response, real ADSR values, filter-envelope state, and gridded LFOs.
- Kept the Synth page inside daw4all's DAW navigation and controller workflow; the interface is not a shrunken desktop plugin.
- Removed the CHOPPAH device, SDK adapter and associated build/test integration. The built-in WAVE engine remains.
- Preserved the existing unified mouse, touch, keyboard and gamepad routing and R36 aarch64 target.

## 1.0

The first numbered release. Highlights:

- **Arrange and edit:** clips, linked copies, split at the playhead, song
  markers, duplicate a bar range, quantise / humanise, piano roll with
  velocity and legato tools, audio editing with chop to pads, 64 undo steps
  with a history view.
- **Sound:** a light wavetable synth (LITE, 72 presets) and wave4all (WAVE),
  sample4all with 84 drum kits (stereo, velocity layers, alternating takes) and 4 pitched instruments (per-pad settings),
  a sampler with 104 instruments and MIDI OUT. seq4all's generators (GEN) play any channel and
  PRINT what they played into clips.
- **Mix:** compressor, ducking, 3-band EQ, two sends (delay, reverb), master
  compressor; automation lanes and a modulation matrix.
- **Live:** clip launcher, pads, two-stick control of four parameters at once,
  live FX, Ableton Link, MIDI clock in and out.
- **In and out:** WAV export, stems, MIDI file export and import, recording
  from the mix or the audio input.

**Engines inside:** seq4all 0.11 (GEN), wave4all 0.1 (WAVE) and sample4all 1.3
(drum kits and instruments). Each is its own project; daw4all builds in a copy of each one
(`third_party/`, versions in `third_party/ENGINES`, also in SETTINGS > SONG).

Use **SELECT** for editing, **START** for the project and **FN** for the
current channel. Hold any of them to see the bindings. Start with the
[controller reference](port/daw4all/CONTROLS.md) and [R36 notes](docs/R36.md).

## The synthesizer

WAVE4ALL LITE is the built-in synth, written for the small cores of the R36 (Cortex-A35):

- two wavetable oscillators, 24 tables with a position to move through, band-limited per octave, up to 8 unison copies, sub, noise and FM;
- a zero-delay ladder filter with saturation, run at twice the sample rate: LP, BP and HP with 12 or 24 dB, notch, phaser and LP + dry;
- an envelope for the level and one for the filter, which can also move pitch and wavetable position; two LFOs with six targets, in Hz or note lengths;
- chorus and glide;
- voices of all channels are rendered four at a time, on every core but one, and the oldest one makes room when the limit is reached
  (32 on the R36, 96 to 240 on computers);
- 96 sounds in six banks: SYNTH, BASS, KEYS, PAD, LEAD, PLUCK. They live in [`src/lite/presets.json`](src/lite/presets.json).

SAMPLER has 104 instruments and plays your own audio files over the keys, as a one shot or in slices. SAMPLE4ALL has 84 drum kits
and 4 sampled instruments. MIDI sends the notes out.

## GEN, WAVE and WARP

- **GEN tab**: the engines of **seq4all** (STEP SEQUENCER, PARTICLES, HARMONY, MELODY,
  ALEATORIC, BREAKBEAT) play any channel live, on the song's grid and in the song's key.
  Each has its own picture, drawn from the running engine. **A** enters it: steps are
  edited in the STEP SEQUENCER, and the other engines' extra settings are there too.
  **PRINT** turns what they played into a MIDI clip you can edit in ROLL.
- **WAVE4ALL**: the full **wave4all** sound engine with its 87 sounds, chosen per
  channel in the preset menu. WAVE4ALL LITE stays the default; WAVE4ALL is heavier
  and runs on at most WAVE4ALL CHANNELS channels (SETTINGS > SONG, default 3).
- **WARP**: a loop dropped in ARRANGE that reads as 1/2/4/8/16 bars near the song
  tempo is fitted to the song with key lock. Key lock and pitching now use
  Signalsmith Stretch and a sinc resampler (offline, never on the audio thread).

## Channels, arrangement and modulation

- A new song starts with **4 channels**; up to **16** can be created. The ARRANGE
  view has a selection square for the timeline and for the channel headers:
  d-pad left from bar 1 enters the channel column, then A arm · B delete ·
  X add · Y copy · hold SELECT + up/down moves the channel up/down.
- **L2 / R2** tap to copy / paste. Hold A + L2/R2 to trim the left / right edge.
- **SELECT layer**: hold SELECT and use the **left stick** to zoom horizontally (X)
  and vertically (Y), the **right stick** to set loop start (X) and loop length (Y).
  **SELECT + L3** resets zoom (fit and default horizontal zoom); **SELECT + R3** turns the
  loop on/off. The loop band and its handles are always visible.
- **SELECT + R2** stays unassigned.
- **Channel arm + automation**: every mixer strip has R (arm), M, S and A buttons. R arms the channel for recording; A adds a
  stick-to-setting route to the MATRIX and records its moves (X does the same). Arm a channel, press REC (START + A), play:
  the stick writes the lane.
- **MATRIX tab**: a list of routes per channel, as long as you need. Sources: the LFO, both sticks, mod wheel and the buttons
  while held. Destinations: every setting of the channel.
- **FX layer in ARRANGE**: hold L2. The left stick throws the mix into FX A and FX B, the right stick plays the
  effects chosen on PERFORM. Without L2 the sticks do not touch the master.
- With REC armed, stick movements from MATRIX stick slots are recorded into the
  clip's automation lanes, so they play back without the stick held.
- **Quick automation**: MIX > pick a channel > press **A** on the AUTO button
  (or X). It adds `STICK L X -> CUTOFF` to the MATRIX, arms the channel and turns
  REC on; play over a MIDI clip and move the stick. MATRIX/MIX show ARMED / AUTO.
- **MIX** shows every channel at the same width, with FX A, FX B and MASTER in place on the right. It scrolls with
  the selection; **L2 / R2** jump a screen. The **+** strip adds a channel.

FX A and FX B are the song's two return effects, 12 to choose from, each with its own strip and return level.
WAVE4ALL uses the **wave4all** integration of Matt Tytel's Vital engine (GPL-3.0-or-later).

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
make port      # dist/daw4all-1.4.5-PortMaster.zip
```

Other systems, built on an Apple Silicon Mac with zig, Xcode's tools and CMake:

```sh
make windows   # dist/daw4all-1.4.5-Windows-x64.zip
make macos     # dist/daw4all-1.4.5-macOS-AppleSilicon.zip and -Intel.zip
make linux     # dist/daw4all-1.4.5-Linux-x86_64.tar.gz
make android   # dist/daw4all-1.4.5-Android.apk (once before: make android-tools, 4.3 GB)
make switch    # dist/daw4all-1.4.5-Switch.nro (Docker)
```

## Controls

The bottom bar always shows what the buttons do now. Hold SELECT, START or FN to
see that layer. Full reference: [`port/daw4all/CONTROLS.md`](port/daw4all/CONTROLS.md).

- **L1 / R1**: previous / next tab (on press: ARRANGE, ROLL/CUT, SYNTH, GEN, MATRIX, MIX, PERFORM).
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
- **SETTINGS > THEME**: 20 themes, UI SIZE from 25 to 200 % (as far as the screen allows), split view, and the keyboard layout.
- **Computer:** mouse and keyboard work as in other DAWs. Press **H** for the list of shortcuts.
- **SELECT + START**: quit.

**SETTINGS** is tabbed (L1/R1): **SONG** (save/load/tempo/key), **RECORD**
(`RECORD SOURCE` = NOTES + STICKS / THE MIX / AUDIO INPUT), **THEME** (colours), **PADS** (gamepad
mapping layers) and **MIDI / LINK** (USB/WiFi MIDI, Ableton Link, port list,
MIDI learn). The AUTO button on a strip sets RECORD SOURCE to NOTES + STICKS and
turns REC on; SETTINGS > RECORD is where to check or change it. On the R36 these run the `r36midi` scripts from
`ports/r36midi`; the launcher exports `D4A_R36MIDI`.

## For developers

- [docs/DEVELOPING.md](docs/DEVELOPING.md): source map, threading rules, audio engine, themes, testing, benchmarking, packaging.
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): how the parts work together.
- [docs/daw4all.json](docs/daw4all.json): every sound, setting, effect, action, button, shortcut, theme and limit, for programs.
  The app writes it from its own tables.
- [docs/song-format.json](docs/song-format.json): every line of a `.d4a` song.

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
- Recordings: **Versilian Studios**, **Karoryfer Samples**, **FreePats** and **sfzinstruments**, all CC0-1.0. The full list is in
  [`RECORDINGS.txt`](port/daw4all/licenses/RECORDINGS.txt). Thank you for giving them away.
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
