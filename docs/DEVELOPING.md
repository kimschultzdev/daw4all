# Developing daw4all

Version numbers in code comments and test names (1.15 ... 1.26) are development builds
from before the 1.0 restart.

## Engines (seq4all, wave4all, sample4all)

They live in their own repos next to daw4all (`../seq4all`, `../wave4all`, `../sample4all`).
Change an engine there, then:

```sh
make sync    # copies them into third_party/, writes third_party/ENGINES
make test
```

and commit. Never edit the copies in `third_party/` directly: the next sync overwrites them.

This is the short map for anyone taking over the code. The goal is a small,
predictable C11 engine + renderer for the R36 Ultra (RK3326, Cortex-A35,
720x720) that also builds and runs on the desktop.

## Build and run

```sh
make host        # build/daw4all.host, desktop build
make test        # click timing, demo render, audio checks, save
make shots       # layout screenshots at 720x720 / 640x480 -> shots/
make aarch64     # build/daw4all.aarch64 (zig or aarch64-linux-gnu-gcc)
make port        # dist/daw4all-<version>-PortMaster.zip
make switch      # dist/daw4all-<version>-Switch.nro (Docker + devkitPro's image)
make windows     # dist/daw4all-<version>-Windows-x64.zip (zig; downloads SDL2 for Windows once)
make linux       # dist/daw4all-<version>-Linux-x86_64.tar.gz (zig)
make macos       # dist/daw4all-<version>-macOS-AppleSilicon.zip and -Intel.zip (builds SDL2 once)
make android     # dist/daw4all-<version>-Android.apk (first: make android-tools)
make console-sim # build/daw4all.console: the Switch code paths on the desktop, for test/console.py
make docs-json   # docs/daw4all.json, written by the app from its own tables
make sd          # copy the handheld build to the SD card (SDCARD=...)
```

`make test` is the fast correctness loop (`test/timing.py` covers swing,
count-in, loop recording and record quantise; `test/oldsongs.py` loads
songs saved by old releases). It runs scripted input through the same
`main` loop, writes WAVs and screenshots, and checks them with `test/*.sh`.

### Desktop and Android downloads

`test/apps.py` runs the program from an unpacked download with an empty home, from another folder:

```sh
python3 test/apps.py /tmp/x/daw4all.app/Contents/MacOS/daw4all build/daw4all.host
RUNNER=wine64 USERDIR=$WINEPREFIX/drive_c/users/$USER python3 test/apps.py daw4all.exe
```

Keep these changes out of the handheld build: after touching shared files for another system,
`build/daw4all.aarch64` should be byte-identical to the one before.

Intel and ARM builds do not render identical WAVE4ALL samples: rounding shifts oscillator phases.
Compare loudness and spectrum, not samples.

Android only updates an installed app when the APK has the same signature. Releases use the
keystore in `$ANDROID_KEYSTORE` (default: `debug.jks` in the tools folder). Keep a copy of it.

### Health checks

```sh
D4A_PLUGTEST=1 ./build/daw4all.host        # every preset renders, non-silent
D4A_TEST=1 D4A_BENCH=5 D4A_DEMO=1 ./build/daw4all.host   # offline render benchmark
D4A_TEST=1 D4A_BENCH=60 D4A_LOOP=8 D4A_PARTS=1 D4A_CORES=1 D4A_SONG=x.d4a ./build/daw4all.host   # a song's last 8 bars, time by part
```

The benchmark is host-only; use `port/daw4all bench.sh` on the R36 for the real
realtime factor. UBSan is useful for hardening:

```sh
make clean && make host CFLAGS='-O1 -g -fsanitize=undefined -fno-omit-frame-pointer -std=gnu11' \
  CXXFLAGS='-O1 -g -fsanitize=undefined -fno-omit-frame-pointer -std=c++17'
```

ASan is not usable on this macOS/sandbox; UBSan is.

`D4A_PRESETSTAT=1 ./build/daw4all.host` renders every LITE preset (a chord, or one
note for BASS / LEAD, held 1 s then released) and prints its loudness, peak,
brightness and stereo width; `D4A_PRESETDUMP=<dir>` also writes each one as raw
stereo float. The LITE presets were level-matched with it (-14 dB short-term).

## Source map

`src/edit.c` and `src/ui.c` only include their parts from
`src/edit/` and `src/ui/` in a fixed order (one translation unit each; later
parts use earlier static helpers). Put new code in the part for its tab;
a helper two tabs share goes in `edit/common.c` or `ui/base.c`.


| File | Responsibility |
|---|---|
| `src/main.c` | SDL init, window/renderer, event loop, pad mapping, test/benchmark/offline drivers, WAV writers |
| `src/audio.c` | 64-frame engine, song try-lock, scheduler, automation/matrix application, voice jobs, channel strips, limiter, recorder, offline render |
| `src/fx.c`, `src/fx.h` | the 12 effects FX A and FX B can hold |
| `src/live.c`, `src/live.h` | the effects on the sticks (PERFORM) |
| `src/lite/` | the WAVE4ALL LITE voice and its sounds, see [ARCHITECTURE](ARCHITECTURE.md#synth) |
| `src/docs.c` | writes `docs/daw4all.json` |
| `src/synth.c` | note routing to the engines, the LITE voice of songs before 1.3.4, sampler voices, preset menu, names and units of settings, selftest |
| `src/song.c` | song/track/clip model, undo, save/load, samples, audio clip rendering, demo |
| `src/edit.c` + `src/edit/*.c` | every non-drawing action: `arrange`, `roll`, `cut`, `synth`, `mix`, `matrix`, `gen`, `perform`, `settings`, `browser`, `record`, `lanes` (automation + linked clips), `tour`, `pointer` (mouse and touch), `keys` (computer keyboard), `actions` (do_action), `frame` (per-frame work, autosave) |
| `src/ui.c` + `src/ui/*.c` | `base` (themes, primitives, fonts, layout), `bars` (top bar, hints, HUDs), one file per tab, `overlays`, `frame` (ui_draw) |
| `src/input.c` | physical buttons -> actions, four mapping layers, repeat |
| `src/console.c`, `src/console.h` | what apps without a launcher script do differently (Switch, Android, desktop downloads): folders and bundled files, replacing a file where `rename()` never overwrites (Switch, Windows), audio thread, FN on L3. `D4A_CONSOLE`, `D4A_APP` and `D4A_NO_OVERWRITE` are constant 0 in the handheld build |
| `platform/apps.mk`, `platform/package.sh`, `platform/android/` | the desktop and Android builds and their packages |
| `src/fn.c` | Linux FN discovery and key-state polling, with portable stubs |
| `third_party/sample4all/` | Independent C11 sample bank, pad mapping and voice playback. See its [host contract](../third_party/sample4all/README.daw4all.md). |
| `src/midi.c` | raw ALSA MIDI in/out (reader and writer threads, timestamped), USB/WiFi switches, MIDI learn/save |
| `src/midiclock.c` | MIDI clock in: tempo / phase fit over the pulses, start / stop / SPP, seqlock snapshot |
| `src/midifile.c` | standard MIDI file export (type 1) and import (type 0 / 1) |
| `src/wave.cpp`, `src/wave.h` | WAVE engine: wave4all `SoundEngine` per channel (cap = WAVE4ALL CHANNELS), `.w4p` presets, PLAY knobs; instances made on the UI thread under `audio_lock`, played on the audio thread |
| `src/gen.c` | GEN channels, daw4all side: routing snapshot, playhead -> seq4all pulses (1 tick = 4 pulses), notes -> `synth_note_on` with sample delay, capture ring, PRINT, save line `gen4all <hex>` |
| `src/gen_core.c`, `src/gen_core.h` | the seq4all shell: `pf_*` stubs, engine API (`gc_*`); includes only seq4all headers (gen.c only daw4all headers) |
| `src/gen_view.h` | `GenView`: the snapshot of one engine that the GEN tab draws (seq4all's `s4a_view.h` plus names and settings) |
| `src/dsp.cpp` | offline DSP: `dsp_resample` (audio-resampler sinc) and `dsp_stretch` (Signalsmith Stretch); WSOLA / linear are fallbacks in song.c |
| `third_party/` | wave4all (Vital engine src), seq4all core (clock.c patched, marked `daw4all:`), audio-resampler, signalsmith-stretch / -linear, Link, asio |
| `src/link.cpp` | Ableton Link (the only C++ TU), guarded/lazy |
| `src/song.h`, `src/daw.h` | data model and shared API; the authoritative constants |
| `src/fonts.c` | embedded Barlow Condensed atlas |
| `third_party/` | stb, Link/asio headers |

## Threading and locking rules

- **UI/main thread** owns `g_ui`, the song model writes, the undo stack and all
  allocation. It sends `Cmd` messages through the lock-free ring (`cmd_send`).
- **Audio thread** owns engine state (`E`), voices and FX state. Rules:
  - no `malloc`, file I/O, SDL calls that can block, or song lock waits;
  - read the song under `song_trylock()`; if the try-lock fails, keep the last
    block's parameters and continue;
  - use `g_play` atomics + `Cmd` for everything else.
- **Song lock** is a spin lock (`song_lock`/`song_unlock`). Keep the locked
  region tiny. UI code copies/edits a field then unlocks.
- **Undo** is a ring of 64 steps each way; a step holds `song_size()` bytes, what the song uses, not what it could hold. `undo_push(coalesce_key)` must be called
  before a user-visible edit; use a stable key while a value is being dragged.
- **Audio device** is locked by `audio_lock()` when the UI must change sample or
  cache data the callback can read. Prefer the command ring.

## Data model

Fixed arrays, no per-frame allocation:

- `Song`: tempo/key/loop, `Track tracks[MAX_TRACKS]`, `Clip clips[MAX_CLIPS]`.
  `track_count` is the active channel count (1..16). Hidden tracks keep their
  storage but are outside `track_count`.
- `Track`: engine, preset, 27 parameters (`P_*`), mute/solo/armed/auto_write,
  two left-stick parameter assignments, 8 matrix slots, name.
- `Clip`: track, start/len in ticks, MIDI notes or audio sample, two automation
  lanes (`lane_param` + `lane[NLANES][MAX_STEPS]`).
- `ModSlot`: block-rate source (`MOD_*`), any parameter destination (`P_*`),
  signed amount -127..127.
- `UI`: cursor/scroll/zoom state, settings page, picker state, themes; never
  saved with the song.
- `PlayState` (`g_play`): atomics between UI and audio (tick, playing, peaks,
  sticks, meter, mod wheel/buttons, layer flags).

Ticks: `TPB` ticks per beat, `BAR_TICKS` per bar, `STEP_TICKS` per 1/16. Audio
is always in frames; convert with `E.spt`.

## Audio engine

- Device block 512 frames; the engine renders 64-frame segments, or 128 (`BLK`) when a WAVE4ALL channel is on.
  WAVE4ALL channels are jobs for helper threads (`render_tracks` in `src/audio.c`); `D4A_CORES=1` turns that off. All
  timing/automation/FX is evaluated per sub-block, so note starts are accurate.
- `update_params()`: song value -> automation lane -> left-stick assignment ->
  matrix. Result is normalized `g_tp[track][param]` (0..1).
- `smooth_params()` glides continuous parameters over 5 ms (`sm_mask` per
  engine; at most 32 parameters). Selectors and ADSR are not smoothed; a
  preset or engine change snaps. Automation lanes interpolate between points.
- A stolen voice is copied to one of 4 ghost slots and released over ~10 ms.
- Wavetable voices: 20-slot fixed pool, 4 unison phases, `g_wtm` holds 7
  harmonic levels per table (`wt_level()` picks one per block; level 0 is the
  64-harmonic table the display uses), mono legato glides `freq` to `freq_to`, SVF filter, ADSR, LFO. `render_sampler()` uses the same voice pool.
- LUTs (`knob_hz`, `knob_time`, `tan`) are built once in `synth_init()`; the hot
  loops use table lookup + interpolation instead of `powf`/`tanf`.
- FX: all state is preallocated. FX A and FX B run in `fx_render()`, the stick effects in `live_render()`. Add an effect at
  the END of its enum: songs store the number. The reverb is an 8-line FDN (`fwht8`), line gains
  from the SIZE RT60 (same times as the earlier comb reverb), `FDN_OUT`
  level-matched to it. Limiter and meters run at the end of `audio_render()`.
- Count-in: `CMD_PLAY` with `i` = ticks. The engine holds the playhead,
  renders live voices and forced clicks on the song's beats before it, and
  publishes `g_play.countin_x1000`; `playing` reads 1 meanwhile.
- Recorded note times: `audio_render()` publishes the tick at the start of
  each block, the clock (`now_seconds()`) then and ticks per second;
  `audio_heard_tick(wall)` extrapolates and subtracts one device block.
  The UI sets `g_event_wall` from the SDL event timestamp while handling
  an event (0 = now, e.g. MIDI). Test mode renders synchronously, so there
  the result equals the playhead.
- REPLACE loop recording (`rec_replace_tick()`, edit.c) erases notes on
  armed channels from a front kept in unwrapped time just ahead of the
  playhead; a loop wrap adds the loop length, a locate restarts it.
- Audio clips are rendered into `g_cache` by the UI/main thread and read by the
  callback; refresh them under `audio_lock()` after edits.

## UI, layout and themes

- `layout_compute(w,h)` derives `g_lay.u` from the screen; all drawing uses that
  unit. Do not hard-code pixels.
- Primitives (`fill`, `rbox`, `frame`, `tri`, `arc`, text) batch into a few
  geometry calls. Draw functions must not allocate per frame.
- Only redraw when dirty (`main.c`), plus ~30 fps while playing and while a
  toast is visible. Expensive previews (waveforms) use cached peaks.
- **Themes** live in `src/ui/themes.json`. Add one at the END (songs do not care, `settings.conf` stores the number), run
  `python3 tools/themes.py`: it checks the contrast and writes `themes.h`. The order in SETTINGS is separate.
- Settings is tabbed: SONG / RECORD / THEME / PADS / MIDI-LINK. L1/R1 switches
  category, up/down selects, left/right changes, A acts, B closes. PAD and MIDI
  edits save on tab switch/close.
- MATRIX source/destination editing opens a categorised picker (`g_mod_pick` /
  `g_param_pick` in `song.c`); X/Y open it, A on a used cell opens it, L/R or
  L1/R1 switches category.

## Input and mapping

Mouse and touch: give a new control a hit area with `ui_input_add()` where it is drawn, and an ID in `daw.h`; `pointer.c` turns
IDs into edits. Keyboard: add a row to `SHORTCUT` in `keys.c`, and it is in the list on H and in `daw4all.json` too.
Tests drive both with the script commands `mdown`, `mmove`, `mup`, `wheel` and `key` (`test/mouse-keys.py`).

`input.c` maps plain, SELECT, START and FN. Modifier keys stay fixed.
Append actions to `ACTIONS` in `daw.h` to preserve MIDI action IDs.
The mapping file stores names. An older stock map upgrades on load, while
custom maps keep their assignments. Only the current editor receives a
plain A tap on release. Another press cancels that tap. Pad attacks bypass
the editor and remember both note and channel for release.

## Save formats

`autosave_tick()` (edit.c) hashes `g_song` every 2 s and writes
`autosave.d4a` 6 s after the last change, or after 60 s of continuous edits.
It skips while a pad button is held or a take is recording. `song_save()`
fsyncs the temp file before renaming it over the old one.

- Song: text `data/projects/*.d4a`. [song-format.json](song-format.json) describes every line; `test/docs.py` fails when a
  saved line is missing there. Add new values at the end of a line: older versions ignore them, but refuse unknown lines.
  Keep old files loading. Engine 8 is sample4all. Each optional
  `sample4all track preset pad sampleIndex` record uses zero-based indices.
  In memory, zero means factory and positive values are pool index + 1.
  Remap these indices after loading the files, just like audio clip sources.
- Header `daw4all 1.2`: ticks at `TPB` 96. `daw4all 1.1` (files from early development builds) is
  24 ticks per beat; `song_load()` multiplies `loop`, `clip` start/len and
  `n` t/len by `TPB / FILE1_TPB`. Lanes are per 1/16 in both. Add a song
  saved by each release that changes the format to `test/songs/`.
- Automation lanes: `env T param n t:v ...` (channel), `menv param n t:v
  ...` (master, `MENV_*`). `Envelope` holds up to `ENV_POINTS` sorted
  points; `env_value()` interpolates. `update_params()` applies a channel
  lane before clip lanes, and the master lane to `mix_state`.
- Button map: the defaults in `mapping_defaults()` are fixed for 1.x;
  `make test` diffs them with `test/mapping-1.x.conf`. Add features on free
  combinations instead of moving bindings.
- Walkthrough: `tour_tick()` (edit.c) advances on state (clip, notes,
  playing, armed, REC), `draw_tour()` draws the card. `rec_summary()` is the
  one place that describes what REC will record.
- Linked clips: `link g` after a `clip` line. Members share notes and lanes
  by copy: `links_sync()` (edit.c, every frame) hashes each member, takes
  the one that changed since last seen as the source and copies it to the
  rest. Anything may edit a member; nothing else needs to know.
- Swing: `swing pct` (song, 50..75) and `chswing track pct` (0 = follow
  the song). `swing_warp()` / `swing_unwarp()` in song.h are the only
  definition of the feel: `sched_clip()` warps at schedule time, recording
  unwarps before quantising.
- Device settings: `data/settings.conf` (`link`, `theme`, `engine`,
  `wavemax`, `ui_size` percent, `split`, `keys` 1 = pad buttons, `win_w`, `win_h`, `full`, `countin` bars, `recmode` 0 overdub / 1 replace, `recq`
  0 = 1/16, 1 = 1/32, 2 = off).
- Mapping: `data/mapping.conf`; MIDI: `data/midi.conf`. Keep action/button names
  stable.

## Performance checklist

1. No allocation/locks/file I/O in the audio callback.
2. Per-block, not per-sample, parameter/FX updates where possible. One stage at a time over the segment beats one sample
   through all stages: the A35 runs in order and has 32 vector registers.
3. Use the LUTs in `synth.c`; avoid `powf`/`tanf` in hot loops.
4. Cache waveforms/caches (`g_cache`, peak overviews); never scan samples per frame.
5. Batch UI drawing; only redraw when dirty.
6. Flush denormals on ARM (`ftz_on`) and keep the limiter last.
7. LITE's inner loops carry marks for llvm-mca (`LITE_MCA`), which counts their cycles on a Cortex-A35 without a device.
8. Benchmark with `D4A_TEST=1 D4A_BENCH=5 D4A_DEMO=1`; expect a high multiple
   on the host and use `bench.sh` for the R36.

## Packaging

`port/daw4all/` is copied into the zip with `daw4all.aarch64`, `daw4all.sh`,
`bench.sh`, samples, `port.json`, `CONTROLS.md` and `LICENSE`. The ARM build must
stay glibc 2.29 or older and depend only on SDL2/libc/libm/libpthread/libdl.
Do not add a new runtime dependency without checking PortMaster on the device.
