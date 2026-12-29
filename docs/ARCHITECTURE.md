# Architecture

daw4all is C11 + SDL2. The only C++ translation unit is `src/link.cpp`
(Ableton Link); the rest is plain C. The 720x720 R36 Ultra is the reference
layout, but nothing is fixed in pixels.

## Threads

| Thread | Does |
|---|---|
| main | input, song edits, UI drawing, MIDI input, device rescans |
| SDL audio | transport, scheduler, synth voices, sampler, mixer, sends, master |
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
- Channel count is a song value (1..16). Audio, scheduling and UI iterate
  `track_count`; deleting a channel removes its clips and stops its voices,
  moving one swaps its clip ownership, both under song lock.
- The modulation matrix is evaluated once per sub-block: track LFO, sticks, mod
  wheel and held buttons add a bipolar amount to any parameter before the synth
  reads it. Stick matrix slots can also write destination automation lanes while
  recording.
- Per track: synth voices (mono) + audio clip, then 2-band EQ, volume, pan,
  mute/solo, send A and send B, one-knob compressor. Silent tracks skip the
  whole strip; their EQ/compressor state is reset so the next note is clean.
- Sends: A = tempo-synced ping-pong delay, B = reverb (4 diffusion allpasses per side into an 8-line Hadamard FDN). Both
  are returned with their own level (FX A / FX B strips) and summed into the
  master.
- Master: right-stick DJ filter / beat roll / echo throw, glue compressor,
  soft limiter at -0.5 dBFS, output boost, metronome, recorder.
- Denormals are flushed on ARM (FPCR) and x86 (MXCSR). No malloc, file access
  or lock waits in the audio callback.

## Synth

`src/synth.c` is one shared pool of 20 voices, stolen oldest-first. The
wavetables are generated once at startup: 12 shapes x 4 morph frames, each with
seven versions limited to 64, 32 ... 1 harmonics (one per octave); each voice
reads the richest one whose top harmonic, with detune and vibrato, stays below
Nyquist. A voice has two oscillators (up to four
unison), one state-variable filter, one ADSR (amp and filter), one LFO, noise
and drive. Filter/LFO coefficients are updated every 16 samples; the envelopes
run per sample so releases do not click. Voices free themselves as soon as the
envelope is silent.

The preset menu is a table of `Preset` rows (name, eight macro values, eight
voicing values, ADSR, then the controls added in 1.25 and 1.3.1). Songs store the
position in the bank, so new rows go at the end. SYNTH/BASS/KEYS/PAD/LEAD/PLUCK are the same engine with
different banks; SAMPLER plays the sample pool; MIDI OUT sends the track's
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
- The 64-frame engine means parameter, matrix, automation and FX updates are
  block-rate. Waveforms/caches come from `g_cache` and peak overviews, never
  from scanning samples per frame.
- Redraw only when dirty or while playing; text/geometry is batched.

## Themes

`src/ui.c` has `ThemeDef`/`Theme` + `THEME_DEFS` (DAW DARK, MIDNIGHT, FOREST,
MONO, SUNSET). The `BG/PANEL/...` macros and `TRACKC`/`CATC` are resolved through
`g_theme`, so a theme changes the whole UI. The THEME settings tab persists the
id in `data/settings.conf`. See `docs/DEVELOPING.md` for adding one.

## UI / layout

ARRANGE has a LOOP EDIT mode (hold SELECT + R2) with a visible band, handles and
vertical guides; left/right nudge, up/down resize. Channels carry an arm flag
and an auto-write flag saved in the song; mixer strips expose R/M/S/A buttons.
Automation writing goes through the MATRIX: stick slots write destination values
into the clip's two lanes while REC is on and the channel is armed.

ARRANGE uses a variable channel row height (fit or 2-5 units), a channel column
with its own selection square, and a scroll that follows the selection. MIX
shows up to eight channels per bank plus FX A/B/MASTER; L2/R2 switch banks.
Hold SELECT in ARRANGE is the zoom/loop layer (left stick zoom, right stick loop);
hold L2 is the live FX layer.

`layout_compute(w, h)` derives the unit size from the logical screen
(`min(w, 1.25h) / 36`, 20 px at 720x720), the top bar and hint bar. All views
place themselves in `g_lay.u` units. Short screens are drawn at 1.5x logical
size and scaled by SDL so text stays readable. A live window resize recomputes
the grid, sets the new logical size and re-bakes the font atlas. Drawing is
skipped entirely when nothing changed; playing redraws at 30 fps, idle waits on
events.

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
  `daw4all 1.1` header.
- `data/recordings/`, `renders/`, `samples/`.
- `data/settings.conf` (Link), `mapping.conf` (gamepad), `midi.conf` (learn).

## Performance rules

1. Works live without bugs > sounds good > light on the R36 > looks good.
2. No allocation, locking or file access in the audio thread.
3. Coefficients per block or per 16 samples; no libm in per-sample loops
   (sine table, polynomial tanh, LCG noise).
4. One voice pool with a hard cap; silent tracks cost nothing.
5. Draw only when something changed; cache waveforms as peak overviews.
