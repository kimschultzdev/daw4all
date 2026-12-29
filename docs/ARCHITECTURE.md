# Architecture

daw4all is C11 + SDL2, with four C++ files: the LITE voice (`src/lite/lite.cpp`), WAVE4ALL (`src/wave.cpp`),
offline stretching (`src/dsp.cpp`) and Ableton Link (`src/link.cpp`). The 720x720 R36 Ultra is the reference
layout, but nothing is fixed in pixels.

## Threads

| Thread | Does |
|---|---|
| main | input, song edits, UI drawing, MIDI input, device rescans |
| SDL audio | transport, scheduler, sampler, mixer, return and live effects, master; its share of the synth voices |
| voice helpers | on four cores two of them, more on bigger machines: WAVE4ALL channels and groups of four LITE voices |
| MIDI out writer | drains the lock-free note ring to `/dev/snd/midi*` every ~1 ms |
| Ableton Link | its own network threads, only after Link is switched on |

The main thread and the audio thread share the song through a try-lock
(`song_lock` / `song_trylock`). The audio thread never waits: if the UI is
editing, it keeps the voices playing and catches up on the next block. Commands
from the UI (play, stop, notes, tempo) travel through a single-producer /
single-consumer ring. MIDI OUT notes travel through a second ring.

## Audio

- Device block: 512 frames (11 ms) or 1024 on AURKNIX PipeWire. The engine
  renders in 64-frame sub-blocks so note starts are sample-accurate.
- Notes are scheduled per sub-block from the clips. Swing warps each note's
  song tick inside its 1/8 at that point (`swing_warp()`), so the song data
  stays on the grid. A count-in holds the playhead and plays only clicks.
- `render_tracks()` cuts the segment into jobs: one per WAVE4ALL channel, one per four LITE voices of any channel.
  The audio thread and the helpers take them from a ticket counter; the result is the same on any number of cores
  (`test/cores.py`).
- Channel count is a song value (1..16). Audio, scheduling and UI iterate
  `track_count`; deleting a channel removes its clips and stops its voices,
  moving one swaps its clip ownership, both under song lock.
- The modulation matrix is evaluated once per sub-block: track LFO, sticks, mod
  wheel and held buttons add a bipolar amount to any parameter before the synth
  reads it. Stick matrix slots can also write destination automation lanes while
  recording.
- Per track: voices + audio clip, trim of the sound, 3-band EQ, one-knob compressor, level, pan, DUCK, mute/solo, send A and
  send B. Each stage runs over the whole segment, so its state stays in registers and the plain ones vectorise.
  Silent tracks skip the strip; their EQ/compressor state is reset so the next note is clean.
- Returns (`src/fx.c`): FX A and FX B each hold one of 12 effects with three settings. An effect sleeps when nothing is
  sent to it and its tail is below hearing. DELAY and REVERB compute exactly what they did before 1.3.4.
- Live effects (`src/live.c`): eight slots, one per stick direction, each with an effect and a setting; the stick's travel
  is the amount. They sit between the returns and the master.
- Master: glue compressor,
  soft limiter at -0.5 dBFS, output boost, metronome, recorder.
- Denormals are flushed on ARM (FPCR) and x86 (MXCSR). No malloc, file access
  or lock waits in the audio callback.

## Synth

### WAVE4ALL LITE (`src/lite/`)

`lite.cpp` includes `simd.h` (four lanes, NEON or SSE2), `tables.h`, `voice.h` and `render.h`. The numbers below are choices for
the Cortex-A35: it runs instructions in order, waits 4 to 8 cycles for each float result and has 32 vector registers.

- **Control rate 16 samples.** Envelopes, LFOs, pitch and filter coefficients move once per 16 samples and glide in between, so
  the inner loops only add and multiply. `exp`, `pow`, `tan` and `sin` are short polynomials.
- **Oscillators:** every unison copy and the sub is a lane. A table row stores two neighbouring frames as 16-bit pairs, so one
  64-bit load fetches both frames at both neighbours. 21 band-limited versions per table; `level_of()` picks one per block.
- **Filter:** four stereo voices at once in three passes over the 16 samples: up to 2x, ladder, down. Each pass fits in the
  registers. The four ladder stages are solved together, so only the feedback has to be waited for.
- **Groups:** `lite_begin()` lines up the voices of all channels, `lite_group()` renders four of them on any thread,
  `lite_end()` adds a channel up and runs its chorus. Results do not depend on the segment length, the group or the thread.
- **Sounds:** `presets.json` is the source; `tools/lite-presets.py` writes `presets.h`. Songs store the place in the bank, so new
  sounds go at the end of a bank. `tools/levels.py` measures every sound and writes its trim to `src/levels.h`.

`test/lite.py` checks note ends and extreme settings on both the NEON and the SSE2 code.

### WAVE4ALL (`src/wave.cpp`)

One engine per channel, up to WAVE4ALL CHANNELS. Eight values reach it, `P_M1` to `P_M8`: the controls named in the sound's
`play_knobs`. `param_reaches()` says which settings a channel has, for the page, the MATRIX and the sticks. A control whose
module the sound leaves off carries a switch (`Inst::wake`) that turns the module on away from the sound's own value.
`test/wave-page.py --all` renders every control of every sound at both ends.

### The voice of songs from before 1.3.4 (`src/synth.c`)

A channel with `voice` 0 uses the earlier engine: a pool of 20 voices, 12 shapes x 4 frames with seven octave versions, a
state-variable filter, ADSR and LFO. It is kept so that old songs render the same samples. The SAMPLER lives there too.

SYNTH/BASS/KEYS/PAD/LEAD/PLUCK are the same engine with different banks; SAMPLER plays the sample pool; MIDI OUT sends the track's
notes to the MIDI ring. The menu's PLUGIN | CATEGORY | PRESET lists come from
the `plg_*` functions in `synth.c`, used by both the drawing and the buttons.

A WAVE4ALL sound is identified by its file name. Its number (`Track.wsound`) is
only valid while the app runs; `song.c` writes the name at the end of the
channel's `gen` line, after the fields older versions read. Never store the
number: it moves when a file is added to the `wave` folder.

## Performance notes

- Hot synth maths uses prebuilt LUTs: cutoff/time (`knob_hz`, `knob_time`) and
  the SVF `tan` coefficient. The per-sample path avoids `powf`/`tanf`; LFO rate
  uses `exp2f`. Unison divides once per voice, not per sample.
- A bigger song costs only what it holds: clip walks stop at `clip_top`, routes at `nmod`, and undo copies `song_size()` bytes.
- The 64-frame engine means parameter, matrix, automation and FX updates are
  block-rate. Waveforms/caches come from `g_cache` and peak overviews, never
  from scanning samples per frame.
- Redraw only when dirty or while playing. Rectangles, shapes and text are collected and sent in a few draw calls.
- `D4A_BENCH=20 D4A_PARTS=1` prints the time by part; `D4A_SONG=file` and `D4A_LOOP=8` choose what is measured.

## Themes

`src/ui/themes.json` holds the palettes; `tools/themes.py` checks their contrast and writes `themes.h`. The `BG/PANEL/...` macros
and `TRACKC`/`CATC` read `g_theme`, so a theme changes the whole UI. The theme's number is saved in `data/settings.conf`.

## UI / layout

Channels carry an arm flag and an auto-write flag saved in the song; mixer strips expose R/M/S/A buttons. Automation
writing goes through the MATRIX: stick routes write destination values into the clip's two lanes, or the channel's lane,
while REC is on and the channel is armed.

ARRANGE uses a variable channel row height, a channel column with its own selection square, and a scroll that follows the
selection. MIX has strips of one width; `mix_fit()` says how many fit beside FX A, FX B and MASTER, and the rest scroll.

`layout_compute(w, h)` derives the unit size from the logical screen
(`min(w, 1.25h) / 36`, 20 px at 720x720), the top bar and hint bar. All views
place themselves in `g_lay.u` units. Short screens are drawn at 1.5x logical
size and scaled by SDL so text stays readable. A live window resize recomputes
the grid, sets the new logical size and re-bakes the font atlas. UI SIZE scales the unit; `ui_size_set()` keeps it where
every page still fits. In a split view `g_lay.pane[]` holds two bodies, and each page draws into `g_lay.body` as always. Drawing is
skipped entirely when nothing changed; playing redraws at 30 fps, idle waits on
events.

## Input

One set of actions (`ACTIONS` in `daw.h`) serves everything. `src/input.c` maps the pad's buttons and layers to them.
`src/edit/keys.c` is one table of computer shortcuts, which also draws the list on H. `src/edit/pointer.c` is the mouse and
touch: `ui_input_add()` calls in the drawing code say where a control is, and a drag changes the same values as the pad,
as one undo step.

## MIDI / Link

- Input: a reader thread polls all `/dev/snd/midiC*D*` devices (rescanned
  every 2 s) and timestamps each byte. Realtime bytes (clock, start, stop,
  continue) and song position go to `midiclock.c`, which fits tempo and phase
  over the last 48 pulses and publishes a seqlock snapshot; in FOLLOW the
  audio thread reads it each block and trims its tick rate (±3 %) to stay in
  phase. Channel messages go through a 512-entry ring to the main loop.
  Notes play the current track; CCs/notes can be learned to parameters or
  actions.
- Output: the audio thread pushes timestamped messages (due = when the
  segment's audio is heard) into a 1024-entry SPSC ring; the writer thread
  sleeps until each is due and sends it to every port. MIDI clock SEND adds
  F8 every 4 ticks at their sample offsets. Held MIDI OUT notes are tracked
  so they always get note-offs.
- USB/WiFi switches run the R36's `r36midi` scripts from a detached SDL thread.
- Ableton Link: `link_audio_beat()` is called once per audio callback; tempo
  follows the session and the playhead follows the beat when the loop is off.
  The Link object is created lazily, so an unused app pays nothing.

## Files

- `data/projects/` songs (`SONG1..8.d4a`, `autosave.d4a`), text format with a
  `daw4all 1.2` header: [song-format.json](song-format.json).
- `data/recordings/`, `renders/`, `samples/`.
- `data/settings.conf` (device settings), `mapping.conf` (gamepad), `midi.conf` (learn).

## Performance rules

1. Works live without bugs > sounds good > light on the R36 > looks good.
2. No allocation, locking or file access in the audio thread.
3. Coefficients per block or per 16 samples; no libm in per-sample loops
   (sine table, polynomial tanh, LCG noise).
4. One voice pool with a hard cap; silent tracks cost nothing.
5. Draw only when something changed; cache waveforms as peak overviews.
