# Changelog

## 1.4.5 (in development)

- WAVE4ALL: the SYNTH page scrolls down to 12 more panels. D-pad focus follows the two-column grid; A cycles the four active stick axes through each six-knob panel. Edits are saved in the project.
- MIX: channel inserts with reorderable parametric EQ, Drive and COMP, band audition, automatic gain matching, parallel blending, chain presets and four automation lanes per channel.
- PERFORM and ARRANGE: record and replay live stick FX and send throws, punch in over part of a take, undo or clear. Full mix exports include the gestures.

- MIX: master momentary loudness (LUFS-M) measures the last 400 ms of stereo audio after the limiter, before the metronome. It updates every 100 ms. This is not a whole-song integrated reading and does not adjust the volume.

## 1.4.4

- Going through presets no longer plays them: in PRESETS, with left/right on the SYNTH page, and with SELECT + L2 / R2. Y plays the sound you are on (SELECT + Y outside the SYNTH page). While the song plays, its notes use the sound you are on, as before.

## 1.4.3

Changing the instrument of a channel:
- Notes of the old instrument went on ringing with the settings of the new one. They now fade out in 5 ms.
- A preview could start on the instrument before it.
- Settings of pads and slices, and the file of a SAMPLER channel, could end up on the next kit. A factory kit could keep the pads of a kit from MY KITS. A new instrument now starts as its preset is; going back with B or undo still brings back your own settings.
- PRESETS could show one plugin while the channel played another, when FAVORITES, RECENT or another category was empty. Empty categories are grey and the cursor goes over them.
- Taking the mark off a favorite in FAVORITES left the cursor on another sound than the one playing.
- B in PRESETS also ends the preview.

## 1.4.2

- SF2 (SoundFont 2) files in `data/sf2/`: every preset is a SAMPLER instrument in the category SF2. Key and velocity ranges, layers, tuning, volume, pan, loudness envelopes and loops per zone; cutoff and vibrato per preset. Not read: modulation envelopes, modulators, effects, choke groups, compressed SF3.
- New settings page SLICE. FIND SLICES by ATTACKS with a SENSITIVITY, or on a GRID, 8 to 64 of them; SPLIT, MERGE and MOVE single slices.
- SLICES on the SAMPLER page shows sixteen at a time, PERFORM eight pads in up to eight banks.
- TO PATTERN: a MIDI clip that plays the slices as recorded or on the grid. TAKE GROOVE and APPLY GROOVE: timing and loudness of a recording for other clips.
- RECORD TO PADS: audio input or the mix, with the song stopped or playing; each hit goes on a pad.
- GENERATE HIT and GENERATE KIT: computed drums in seven styles, a new variation each time.
- SAVE SOUND (MY SOUNDS, `data/instruments/`) and SAVE KIT (MY KITS, `data/kits/`), each with its audio.
- PRESETS: categories FAVORITES and RECENT. X marks a favorite there; it used to close the menu, as B does.
- A song holds up to 128 audio files, 48 before. Versions before 1.4.2 open songs made here without their own cuts; songs with more than 48 audio files they refuse.
- `tools/chip-sf2.py` writes GAME CHIPS.sf2, 22 computed instruments in the manner of old consoles (CC0).

## 1.4.1 (in development)

- New settings page RENDER: EXPORT AS WAV, TO SAMPLER, TO DRUM PAD, BOUNCE IN PLACE, FREEZE / UNFREEZE and REMOVE LAST OVERDUB. They work on the marked clips or the one under the cursor; the first three also on the loop range.
- FREEZE keeps the notes, the lanes, the link and the channel strip. The release of a sound rings on past the end of the clip, and a frozen kick still triggers DUCK. A tempo change or a missing file brings the notes back.
- RECORD SOURCE: ARMED CHANNELS records up to 16 channels at once, each into its own muted audio channel. The 3 minutes of recording time are shared between them.
- Audio takes over an audio clip become overdubs (up to 6 on a clip), in files of their own. Going round the loop, passes are added (OVERDUB) or replaced (REPLACE). Takes without room go to a new channel.
- Recordings are saved as 32-bit float WAV.
- Fixed: exporting with the loop on repeated the loop instead of writing the song.
- Fixed: REC could use the record source of the song that was open before.
- Fixed: a note on the edge of an audio block could play twice, 6 dB too loud. This happened in songs with swing (1.3.4 and 1.3.5 too) and in every song in 1.4.0. Older swung songs lose those accidental double hits; nothing else in them changes.

## 1.4.0 (in development)

- ROLL: per-note timing, chance, ratchets, conditions, accent and slide. MIDI export renders the first pass.
- MIX: trigger DUCK from a single pad such as the kick, or the entire source channel. Adjust attack, hold and release.
- GEN: set Euclidean hits and rotation for each STEP SEQUENCER lane using its existing independent length.

- Includes the 1.3.5 work below, including the sound library, compatibility settings and WAVE4ALL selection fix.
- ARRANGE: mute individual audio and MIDI clips without deleting notes or muting linked copies. Undo, redo, playback and MIDI export respect clip mute.

## 1.3.5

- New selections use individual factory settings for 87 WAVE4ALL sounds, 96 LITE sounds and the four pitched SAMPLE4ALL instruments. Tighter bass retriggers, shorter stabs and more velocity contrast. The original WAVE4ALL files, names and order are unchanged. An edited patch with the same name keeps its own settings.
- Songs from 1.3.4 and earlier keep the original WAVE4ALL voicing and the original 18 recorded kits. LITE and pitched SAMPLE4ALL store their settings directly. Step away and back on the preset name to use the new version. Old and new tracks can coexist.
- SAMPLE4ALL: 2,718 revised takes across all 84 kits. MINIMAL leaves space for a rolling bass; GABBER holds its distorted tail longer than HARD TECHNO. DEEP HOUSE keeps a softer high end. The crash and ride tails are preserved.
- SAMPLER: 98 instruments revoiced. Centered bass fundamentals, individual attacks and releases, shorter stabs and subtle balance changes in the 13 original loops. The six existing break presets are unchanged.

- SAMPLER: a new engine (`src/sampler.c`). Zones by key and velocity, alternating takes, loops with crossfade or ping-pong, up to 16 slices, two envelopes, four filter types with drive, an LFO with four targets, legato and glide.
- SAMPLER: 104 instruments in 12 categories (`port/daw4all/sounds/`, 891 zones, 115 MB as FLAC). 49 recorded instruments, 36 designed or layered sounds, 13 original drum loops and six existing breaks (`tools/sounds/`). `index.txt` lists keys, strengths and settings; every instrument has a measured level.
- SAMPLER: six classic breaks in LOOPS, two bars in sixteen slices each: AMEN BREAK 1-2 and 3-4, THINK, FUNKY DRUMMER, APACHE and IMPEACH. They are replayed with CC0 drum recordings at up to 36 strengths, on the patterns GEN BREAKBEAT has (`tools/sounds/breaks.py`). Nothing is taken from the records. A new slice stops the one before.
- The preset menu no longer jumps over a plugin. Building a WAVE4ALL engine takes about a second on the R36, and that second counted as holding the button. A held button now repeats from the end of its action, and one engine is built ahead in the background, so WAVE4ALL opens without the wait.
- SAMPLER: stepping through the presets plays each one long enough to know it (up to 2.5 seconds, effects up to 8, it was a third of a second) and at a key inside its real range. The last sound stops when the next name is shown, and the next presets are read ahead.
- SAMPLER: the recorded instruments start with the key; noise and silence before the note are gone.
- SAMPLER: a page of its own, with the recording, start, end and loop marks, the keys and their recordings, or sixteen slice pads. Gamepad, mouse and touch.
- SAMPLER: songs keep the instrument by name, so the library can grow. Older songs keep the old sampler, bit for bit.
- SAMPLE4ALL (sample4all 1.3): 66 new kits, 84 in all, 124 MB as FLAC plus 18 MB for the legacy bank, and categories in the menu: TECHNO, HARD, HOUSE, HIP HOP, TRAP, BREAKS, ACOUSTIC, MACHINES, EIGHTIES, WORLD, KEYS. Every kit keeps its number.
- SAMPLE4ALL: new crash and ride in every kit. They ring out for up to 4 seconds, get darker while they do, and no longer stop in the middle; the acoustic ones have two strengths.
- Memory: kits and instruments that no channel uses leave the memory when a limit is passed. On 1 GB of RAM the limits are 72 MB for kits and 160 MB for instruments.
- While the preset menu is open, only the kits next to the selected one are read ahead, not all of them.
- Fixed: a song opened after another one could inherit that song's own samples on SAMPLE4ALL and SAMPLER channels.
- Docs: `sampler_settings` in `docs/daw4all.json`; the SAMPLER fields in `docs/song-format.json`; every source of a recording in `port/daw4all/licenses/RECORDINGS.txt`.

## 1.3.4

Not published on its own: 1.3.5 is the first download with these changes.

- LITE: new voice in `src/lite/`. 24 wavetables of 8 frames, band-limited per octave; up to 8 unison copies per oscillator; sub, noise, FM; a four-stage zero-delay ladder with saturation at twice the sample rate, 9 filter types; amp and filter envelopes; two LFOs with 6 targets, Hz or note lengths; pitch and position envelopes; chorus; glide. 96 sounds, 16 per bank, from `src/lite/presets.json`.
- LITE: songs from before 1.3.4 keep the old voice and the old sound settings (`voice` in the song's `arm` line). They render the same samples as 1.3.1.
- Levels: every sound has a measured trim (`tools/levels.py`), stored per channel. None peaks above -4 dB on its channel at the default fader.
- MIX: strips of one width that scroll, FX A / FX B / MASTER always visible, a + strip to add a channel.
- FX A and FX B: DELAY, REVERB, TAPE DELAY, CHORUS, FLANGER, PHASER, DRIVE, BIT CRUSH, GATED REVERB, RESONATOR, AUTO PAN, LFO FILTER, with three settings each. DELAY and REVERB are unchanged. An effect without input stops being calculated once its tail is gone.
- DUCK follows the source's rhythm instead of its level on channels made from now on.
- PERFORM: 12 live effects, one per stick direction, each with a setting; L3 / R3 hold a stick; LAUNCH from NOW to 4 BARS; LOOP, RECORD and PADS on the page; up to 64 clips per channel instead of 8.
- MATRIX: starts with one row; a route for every source on every setting. The lists now include filter type, FM, chorus, glide, LFO sync and the pitch and position envelopes.
- SYNTH: LITE and SAMPLE4ALL pages with panels, pictures drawn from the settings, and four knobs on the sticks. SAMPLE4ALL has a PAN and edits the whole kit or one pad.
- SAMPLE4ALL: all 18 drum kits are new. 607 hits at 44.1 kHz in stereo instead of one 24 kHz recipe with 18 settings: circuit models for the drum machine kits, CC0 recordings for the acoustic ones, up to three velocity layers and four takes of a hit. Measured against real machines and drums (tone balance, decay, attack, level). The files are in `kits/`, 18 MB.
- SAMPLE4ALL: a closed hat ends an open one in 6 ms, a kick ends its own tail, VELOCITY follows a curve (ghost notes were too loud), the user's own files play in stereo on a kit.
- SAMPLE4ALL: songs from before 1.3.4 keep their computed kits, bit for bit; stepping to another kit and back on the SYNTH page gives the new one (the preset menu keeps a channel's own sound as it was). Without the `kits` folder the computed kits play.
- SAMPLE4ALL on the R36: the handheld build compiled `sample4all.c` without optimisation, so a kit took up to 57 % of a core and crackled. Now 4.5 % for the dearest of all 18 kits with all 6 GEN engines, 11 % for its dearest audio block, both measured on the R36 Ultra.
- GEN on a drum kit: every note is a drum. PARTICLES lost 74 % of its notes, HARMONY 93 %, MELODY and ALEATORIC all of them, because a kit has no pad for most notes of a scale. Now each step of the key has a drum (root KICK, fifth SNARE, third C.HAT, seventh O.HAT). STEP SEQUENCER plays its drum lanes only (its bass used to play TOM L), unless PART asks for another. The GEN octave no longer moves drums off their pads.
- Start: SAMPLE4ALL computes nothing at the start any more; a kit is read when a channel needs it.
- Fixed: stepping back to a plugin on the SYNTH page brought back its sound but not its level.
- WAVE4ALL: a page of its own. Up to now it showed 33 settings of which only the sound's eight controls and the mixer strip did anything. The MATRIX and the sticks offer only those too.
- WAVE4ALL: 143 controls in 51 sounds did nothing, because their module was off in the sound or the table had one frame. Now turning them switches the module on; POSITION of a one-frame table is OSC SYNC. Channels saved before 1.3.4 keep their sound until you pick one again.
- GEN: GATE from 10 to 200 % for MELODY, ALEATORIC, PARTICLES and HARMONY (chords and bass apart).
- Songs: up to 1024 clips (was 160) with 512 notes each (was 192). Undo, autosave and playback cost what the song uses.
- SETTINGS > THEME: UI SIZE in percent instead of three steps, SPLIT VIEW, KEYBOARD, and 12 themes: NEON, LAVENDER, OCEAN, EMBER, NORDIC, VAPOR, TERMINAL, AMBER, BLACK, COLOUR SAFE, SAKURA, MATCHA. Themes come from `src/ui/themes.json` and must pass a contrast check.
- Computers: mouse editing in ARRANGE, ROLL, CUT, MIX, SYNTH, GEN, MATRIX and PERFORM; DAW shortcuts, H lists them; musical typing; names can be typed; the window opens as it was left. On Android a keyboard and touch do the same.
- Speed: LITE voices are rendered four at a time across channels and on several cores; channel strips and page drawing are batched. On one core of an Apple M1 the ARM Linux build renders the demo song at 61.8x real time (1.3.0: 48.3x), with three WAVE4ALL channels at 53.9x (35.5x). On the R36 Ultra the demo song runs at 5.5x real time.
- Fixed: LEFT / RIGHT on the instrument name skipped WAVE4ALL.
- Fixed: NEW kept the GEN patterns, knobs and switches of the song before it.
- Docs: `docs/daw4all.json` (sounds, settings, effects, actions, buttons, shortcuts, themes, limits) is written by the app; `docs/song-format.json` describes every line of a song. `test/docs.py` checks both and the control guide.

## 1.3.1 · 68 new sounds

Not published on its own: 1.3.4 is the first download with these changes. Its 24 LITE sounds were remade for the new voice.

- WAVE4ALL: 36 new sounds. 808 FOLD, 808 GLIDE, ALARM, ANTHEM LEAD, AUTOMOTIVO LEAD, BOLHA PLUCK, BOWED STRING, CHIP ARP, CHIP TRIANGLE BASS, CHORUS POLY KEYS, FELT KEYS, FM HOUSE BASS, FORMANT BASS, FUNK FLUTE, GABBER KICK, GABBER STAB, GATED SAWS, HARD ACID, HARD SEQUENCE, HARDCORE HOOVER, INDUSTRIAL HIT, LOW BRASS SWELL, MELODIC TECHNO PLUCK, MINOR CHORD STAB, NEON LEAD, NEURO BASS, OUTRUN BASS, OVERTONE DRONE, POWER CHORD STAB, PUMP PAD, REVERSE BASS, ROLLING BASS, RUMBLE BASS, SCREECH LEAD, SHEPARD RISER, SMEAR PAD.
- WAVE4ALL LITE: 24 new sounds, 4 at the end of each bank. SYNTH: PWM SYNTH, DETUNE STAB, GATED SYNTH, HOOVER SAW. BASS: 808 LONG, RUMBLE, FM BASS, HARD BASS. KEYS: DUB CHORD, CHIP KEYS, TREMOLO KEYS, HARD STAB. PAD: SLOW SWEEP PAD, TAPE PAD, FORMANT DRIFT, INDUSTRIAL PAD. LEAD: FUNK LEAD, PWM LEAD, WHISTLE LEAD, SCREECH. PLUCK: TECHNO PLUCK, CHIP PLUCK, WOOD PLUCK, METAL PLUCK. LITE presets can now set the filter envelope, LFO 2 and both LFO shapes.
- sample4all: 8 new kits. BAILE FUNK, DEEP HOUSE, TECHNO RUMBLE, SYNTHWAVE, CHIPTUNE, SOFT, GABBER, HARD TECHNO.
- WAVE4ALL channels are rendered on up to three CPU cores, in segments of 128 frames instead of 64. Demo song on the R36 Ultra: 1 channel 0.8x to 1.8x real time, 3 channels 0.6x to 1.8x. The number of cores does not change the sound (`test/cores.py`). Songs without a WAVE4ALL channel keep 64 frames and stay bit-identical. Consoles still use one core.
- Start: sample4all builds its bank on all cores. R36 Ultra: 2.3 s to 1.1 s, with 8 more kits. The samples are identical.
- Fixed: 18 LITE presets stored their LFO target on the wrong scale, so vibrato and wavetable movement went to the filter: DREAM BRASS, ORGAN, SWEEP, REESE, LOFI KEYS, ORGAN KEYS, STRINGS, GLASS PAD, SWEEP PAD, CHOIR, SHIMMER, SAW LEAD, SQUARE LEAD, SYNC LEAD, SUPERSAW LEAD, SINE LEAD, VIBRATO LEAD, OCTAVE LEAD.
- Songs save their own knob values, so older songs sound the same. Only sounds picked from now on have the corrected LFO.

## 1.3.0 · Arrangement editing and project safety

- L1/R1 switch tabs immediately. Hold L2 for FX; hold R2 for the two-stick editing grid: fixed or adaptive divisions, triplets and snap off/on. Copy releases the selection and previews valid or blocked destinations. B cancels the preview.
- Add bar, beat, eighth and sixteenth snap, optional playhead following, adaptive loop meter, contextual hints and named undo/redo confirmations.
- Mark and edit groups, consolidate MIDI, trim either edge and adjust audio fades. Warn when recording fills a clip.

- ARRANGE: tap L2/R2 to copy/paste instead of changing channel height. SELECT + L1 splits the selected clip at the playhead; SELECT + R1 crops it to the loop range. Both are undoable. Hold A + L3 remains available for splitting.
- ARRANGE: SELECT + R2 is unassigned; the redundant LOOP EDIT panel is removed. The normal SELECT LAYER remains. Quantise feedback now appears above the SELECT panel.
- SYNTH: the preset menu has three columns, PLUGIN | CATEGORY | PRESET. Plugins are WAVE4ALL, WAVE4ALL LITE, SAMPLE4ALL, SAMPLER and MIDI. WAVE4ALL's sequence, drum, FX and experimental sounds have their own categories. L2/R2 jump 8 rows.
- SYNTH: each channel chooses WAVE4ALL or WAVE4ALL LITE, and the song saves it. SYNTH ENGINE in Settings is now NEW SYNTH CHANNELS and no longer changes the open song. When every WAVE4ALL channel is in use, the menu shows who has them and changes nothing.
- SYNTH: the MIDI plugin lists channels 1-16.
- Fixed: adding a sound to the `wave` folder changed which sound existing songs played. Songs now store the sound's name; songs from older versions are matched to the 51 bundled sounds they were made with. A missing sound keeps its name in the song.
- Fixed: with WAVE on, the preset menu opened on the wrong sound, and L2/R2 and B on the SYNTH page used the LITE preset. Cancelling the menu no longer uses up an undo step.
- Fixed: a held MIDI OUT note stayed on when the channel, transpose or plugin changed before it was released.
- Quantise stores original note timing across saves. Cycle through 50% sixteenth strength or OFF without restoring another project's notes.
- Validate projects before replacing the active song. Keep offline sample references and offer relinking, named projects and backup recovery in Settings → Song.
- Audio crop accounts for reverse playback, CUT offsets, pitch and stretch.
- New downloads: Windows x64, macOS for Apple Silicon and Intel, Linux x86_64 and Android (arm64 and x86_64). The macOS apps bring their own SDL2 and replace the bare `daw4all.host` file. The Android app needs a gamepad.

## 1.2.1 · chord functions in HARMONY

- GEN HARMONY: every chord of the progression shows its function (roman numeral) next to its name, in two colours.
- GEN HARMONY: the PROGRESSION knob shows the technical name in white and the everyday name in gray under it. Every other control keeps technical names only.
- GEN HARMONY: the chord boxes follow EXTENSIONS, so a box and the sounding chord always read the same. Before, a box could say A while A13 played.
- Fixed: long progressions were cut short on the PROGRESSION knob.
- New: a Nintendo Switch homebrew build (`.nro`), experimental. Hold the left stick's click (L3) for the FN layer. MIDI ports, Ableton Link and audio input are not available there.

## 1.2.0 · PLAY WINDOW, editable GEN pictures

- GEN: every engine has its own picture, drawn from its live state: a step grid (STEP SEQUENCER), the physics box (PARTICLES), the chord on the circle of fifths (HARMONY), the phrase (MELODY), one die per step (ALEATORIC) and the break as a ring per drum (BREAKBEAT).
- GEN: knobs, picture and tricks stand side by side. Left/right moves between them, A enters the picture and B leaves it.
- GEN STEP SEQUENCER, inside the picture: d-pad moves over tracks and steps, A switches a step, hold A + d-pad changes its note and velocity, the sticks edit note, velocity, gate and probability, L2/R2 move 16 steps and X mutes the track.
- GEN: settings that had no control are in the picture: PARTICLES physics, particle and range; HARMONY voicing, chord length and bass pattern; MELODY style and phrase length; ALEATORIC algorithm and step rate; BREAKBEAT loop length.
- GEN: engines, knobs, tricks and settings use technical names (STEPS, BUBBLES, MOODS, TUNES, DICE and DRUMMER before). Saved songs are unaffected.
- GEN: X and B no longer change engine pages.
- Fixed: PARTICLES stood still on handhelds whose SDL clock counts from 1970 (R36 Ultra with ArkOS). The blink of a waiting clip in PERFORM had the same cause.
- GEN: the SELECT pop-up lists only the buttons that do something at the cursor's place.
- ROLL: a clip keeps its whole MIDI source and plays the part inside the PLAY WINDOW. Notes outside it stay visible and editable in gray, and never sound. ARRANGE shows exactly what the window plays; its clip length and the window length are the same thing.
- ROLL SELECT layer: D-pad left/right slides all notes, left stick zooms time and pitch, right stick moves (X) and resizes (Y) the PLAY WINDOW. A flick is one 1/16; holding speeds up to whole bars.
- ROLL: an overview strip under the header maps the whole source, with the PLAY WINDOW framed and retained notes in gray.
- ROLL: SELECT + R2 is CROP, which deletes the notes and automation outside the PLAY WINDOW (one undo step; a linked clip is unlinked first).
- Automation, recording, REPLACE, quantise, legato, split, duplicate range, clip doubling, paste and MIDI export all follow the PLAY WINDOW and leave retained notes alone.
- Fixed: editing an automation lane with the cursor past bar 16 of the source could write outside the lane.
- Songs from earlier versions load as before. An earlier version that opens a 1.2.0 song ignores the PLAY WINDOW and plays such a clip from the start of its source.

## 1.1.6

- ARRANGE: press A on a clip to select or deselect it; selected clips have an accent outline and move with the plain D-pad.
- ARRANGE: preserve SELECT + left/right clip resizing and show the SELECT-layer mappings in the bottom cheat sheet only; the SELECT LAYER panel is unchanged.
- Reset transient clip selection when starting or loading a song.

## 1.1.5

- GEN: holding SELECT + D-pad up/down transposes generated notes by octaves (±4 range); the current octave is shown in the GEN header and saved with the song.
- GEN: when the active channel has GEN off, focus returns to the visible ENGINE row; the engine chooser skips SONG (legacy SONG projects remain playable).
- ARRANGE: while SELECT is held, show only the SELECT LAYER stick panel; hide the redundant shortcut/history card and modifier footer.
- Removed the PART row and the three unpopulated middle-panel controls from GEN. KNOBS now shows only its four live parameters.

## 1.1.4 · R36-first Wave4all interface; CHOPPAH removed

- Holding SELECT uses tab-specific controls on SYNTH, GEN, MATRIX, MIX and PERFORM; ARRANGE and ROLL keep their clip-edit bindings. The hold-SELECT cheat sheet now labels each tab's actions and the GEN footer no longer shows clip-history status.
- SYNTH SELECT: A listen, B reset selected value, X browser, L1/R1 and L2/R2 preset step, D-pad navigate; L3 resets zoom and R3 opens pads.
- GEN SELECT: A toggle GEN/trick, B previous page or GEN off, X next page, Y PRINT, L2/R2 turn the selected knob, D-pad navigate.
- MATRIX SELECT: A add/choose, B clear/back, X source, Y destination, L2/R2 amount, D-pad slot/field navigation.
- MIX SELECT: A arm, B mute, X solo, Y listen, L1/R1 track, L2/R2 selected value, D-pad strip/knob navigation.
- PERFORM SELECT: A launch, B stop, X scene, Y follow arrangement, L1/R1 track, L2 toggles pads, R2 and D-pad up/down adjust octave or drum bank.

- Added independent LFO destinations and sine/triangle/square/saw waveforms for both LFOs, with four-axis panel editing and compact control readouts.
- Removed the PLAY bank from the instrument surface; the four main modules expose six labeled real-parameter knobs beneath their graphs. A cycles the stick mapping through 1–4, 2–5 and 3–6 on the focused panel.
- Restored shape-and-depth LFO previews and kept four editable controls (rate, amount, destination, shape) in each LFO panel.
- Refined the WAVE Synth-tab panels with oscillator frame-position displays, filter response scales and cutoff marker, filled ADSR stages with values beside their knobs, filter-envelope state, and gridded LFOs.
- Added a third four-axis bank to the four main LITE panels (1–4, 2–5, 3–6), with six real controls per panel and a shared accent frame around the mapped quartet.
- Kept each LFO at four controls, but replaced cramped per-knob focus boxes with one shared group selection and separated the preview graph from the knob row.
- Added backward-compatible LITE controls for filter key tracking, amp-envelope depth and filter-envelope curve shaping. New parameter values persist without changing existing saved parameter indices.
- Kept the interface within the daw4all Synth tab and the handheld control flow; only real engine parameters are presented.
- Applied the same R36-first graph-and-control layout to both WAVE and LITE synth channels, with engine-specific status instead of requiring a Wave channel to see the new design.
- Removed the CHOPPAH device, SDK adapter, SDK submodule and related build/test integration.
- Preserved the R36 aarch64 target and existing mouse/touch/keyboard/gamepad routes.

## 1.1.0 · desktop and touch modernization

- Added unified semantic hit routing for mouse, touch, keyboard and gamepad input.
- Added persisted desktop layout and UI scale choices without removing the handheld layout.
- Added recursive sample indexing, browser search filtering and selected-file metadata.
- Added stable internal device identifiers for built-in engines and future plugin adapters.
- Added pointer/touch macro-knob editing with captured drag gestures.
- Kept the R36 aarch64 target and native macOS ARM host build working.

External VST3/AU hosting remains deliberately deferred until the internal device contract is fully migrated.

## 1.0 · first numbered release

daw4all restarts its version numbers here. 1.0 is the code that was
developed as 1.1 to 1.26; the entries below are that development history,
kept for reference (their numbers are the old ones).

# Development history (before 1.0)

## 1.26 · GEN PRINT prints what you heard

- With song swing on, printed off-beat notes were swung a second time on
  playback. PRINT now stores them so the clip sounds where GEN played them.
- A note held over the loop end printed 1 tick long; lengths are now measured
  in elapsed time.
- Notes still sounding when you press PRINT (pads, long chords) are included.
- A note GEN had just started when you pressed PRINT was lost; PRINT now reads
  up to the latest note.
- New test: `test/genprint.py` compares the printed clip's playback with the
  pass GEN played, note by note.

## 1.25 · fixes, better sounds, editing tools

Fixes
- GEN: notes no longer hang. A note-off now goes to the engine and part that
  started the note, and held LITE notes are released when a channel changes
  engine, is deleted, or the transport stops (1.24 left 4 notes held after
  switching engines in the test).
- GEN PRINT keeps only the last pass of the loop (1.24 printed every pass on top
  of each other: 75 notes instead of 33 in the test).

Sound
- LITE: 48 new presets, original sounds built on common wavetable-synth
  techniques (supersaw, Reese, sine pluck, wobble, shimmer ...), level-matched
  within 1 dB. 5 new voice controls: OSC 2 PITCH, FILTER DECAY, VEL > FILTER,
  SUB, WIDTH (stereo unison). Songs keep their sound: the new controls load as 0.
- sample4all: 7 new kits (808 BOOM, 909 PUNCH, LO-FI TAPE, TECHNO STEEL,
  TRAP CRISP, ACOUSTIC ROOM, HAND PERC). Every pad of a kit can have its own
  knobs, envelope and pan (A on a knob row: ALL PADS / THIS PAD).
- New channels start at -4 dB.
- MIX: EQ MID (±12 dB at 1 kHz) and DUCK (sidechain from a source channel) on
  every channel strip.
- Metronome: 5 sounds and a volume (SETTINGS > RECORD).

Editing
- Split at the playhead: hold A + L3 in ARRANGE.
- Song markers: hold A + R3 in ARRANGE; START + LEFT / RIGHT jump between them.
- Duplicate a bar range: Y in LOOP EDIT (SELECT + R2).
- Quantise / humanise existing clips: SELECT + L2, tapped again for the next
  setting.
- ROLL: hold A + L2 / R2 scales velocities, hold A + L3 makes the clip legato.
- CUT: X chops an audio clip at its hits onto a new sample4all channel.
- Undo history in the hold-SELECT sheet.
- Both sticks edit four controls at once in SYNTH (a knob row or the ADSR),
  MIX and GEN, shown with L/R arrows.

Screen
- Holding SELECT or START shows the buttons only in the pop-up sheet; the
  bottom bar shows status instead (undo / redo, selected clip, clipboard,
  record quantise; tempo, swing, loop, click, record mode, MIDI clock, Link).
- Light themes: DAW LIGHT, PAPER, DAYLIGHT.

- The song file adds `mark`, `duck` and `sapad` lines and 7 values on `tp`;
  older versions ignore them.
- New tests: gen, split, pads, metronome, markers, duprange, quantise,
  rolltools, duck, chop.

## 1.24 · stems, MIDI files, MIDI clock out and in

- SETTINGS > SONG > EXPORT STEMS: one pass from bar 1 to the song end writes
  `renders/<song>-<time> STEMS/` with one 32-bit float WAV per channel (post
  fader and pan, before the master), `FX A DELAY.wav`, `FX B REVERB.wav` and
  a 16-bit `MIX.wav`. Silent stems are left out. The stems add up to the mix
  before the master bus (compressor, limiter, soft clip).
- EXPORT MIDI FILE: type 1, 96 PPQ, tempo, 4/4 and key; one track per
  channel with swing applied. Kits go on channel 10. GEN and WAVE-only
  channels need PRINT first (the toast says which).
- IMPORT MIDI FILE: a browser over `midi/`, `renders/` and `roms/music/`.
  Type 0 or 1, any PPQ. Each track + channel becomes a new channel (channel
  10 a sample4all kit), cut into clips at bar lines (up to 16 bars and 192
  notes each), placed at the ARRANGE cursor bar. An empty song takes the
  file's tempo. One undo step.
- SETTINGS > MIDI / LINK > MIDI CLOCK < OFF / SEND / FOLLOW >, saved in
  settings.conf. SEND: 24 pulses per beat with start, continue, stop and
  song position pointer (also after a locate and at the loop end),
  timed to the sample against the audio output. FOLLOW: tempo, start / stop /
  continue and song position come from a master; the playhead locks to the
  master's phase (measured within ±1 ms on a ±3 ms jittery clock in the tests).
- MIDI OUT is timestamped: messages leave when their audio is heard, not
  when a block is rendered. MIDI IN runs on its own thread and timestamps
  bytes as they arrive.
- Fix: clip notes on MIDI OUT channels now send note-offs, and keep their
  timing inside the audio block (before 1.24 they started up to a block
  early and some hung).
- New tests: `test/midiclock.c`, `test/stems.py`, `test/midifile.py`,
  `test/midiclock.py`.

## 1.23 · per-tab source files, AUDIO BUFFER setting

- edit.c and ui.c are split into src/edit/ (16 parts) and src/ui/ (11
  parts), one per tab or job. edit.c and ui.c include them in order, so they
  remain one translation unit each: the compiled edit.o and ui.o are
  byte-identical to 1.22's.
- SETTINGS > SONG > AUDIO BUFFER: AUTO (the launcher's 512, or 1024 on
  AURKNIX PipeWire), 256, 512 or 1024 frames, from the next start. The row
  shows the block in use, its length in ms, and "late": callbacks that used
  more than 90 % of their time (dropout risk). See docs/R36.md, check 5.
- settings.conf gains `audioblock`; it wins over D4A_BLOCK when set.
- Fix: autosave now notices edits made only on the GEN tab (its patterns
  live outside the song; their saved form is hashed too). GEN playing on
  its own does not trigger saves.

## 1.22 · walkthrough, recording strip, MIX arming, fixed button map

- First-run walkthrough: a card that moves on as you do each step (make or
  pick a clip, place four notes, play / stop, FN + A to arm, START + A for
  REC, record a take). It shows once on a new install (no settings.conf)
  and closes itself 10 s after the last step. SETTINGS > SONG >
  WALKTHROUGH starts or stops it.
- While REC is on, a strip above the button hints says what will be
  recorded: notes (+ sticks) into which channels, OVERDUB / REPLACE,
  quantise and count-in, or THE MIX / AUDIO INPUT into a new audio clip.
  Turning REC on shows the same line. (Not drawn in MIX, where the red R
  buttons show it.)
- MIX: plain A on a knob or fader no longer arms the channel; arm with the
  strip's R button or FN + A anywhere. The hints show what A does on each
  row.
- The default button map is fixed for 1.x. `make test` compares it with
  `test/mapping-1.x.conf`. CONTROLS.md now starts recording with the
  three-step flow.

## 1.21 · linked clips, channel and master automation lanes

- Linked clips. Hold A + Y on a MIDI clip in ARRANGE: a linked copy right
  after it (again on any copy: one more in the same group). Notes and clip
  automation are shared: change any copy in ROLL, by recording or with
  REPLACE, and every copy changes. Copies keep their own length and place.
  Linked clips show "L1", "L2"... and a solid foot. Hold A + B unlinks the
  clip under the cursor (it keeps its notes). Plain duplicate (Y) and paste
  make independent copies as before.
- Automation lanes on the channel. Hold A + X in ARRANGE opens AUTOMATION
  for the channel under the cursor: left / right moves a beat, A sets a
  point, hold A + up / down changes its value, hold A + left / right moves
  it by a 1/16, B deletes it, X picks the parameter (any channel setting,
  including volume, pan, sends and EQ), SELECT + B clears the lane, Y closes.
  Up from the first channel is the MASTER lane: volume, FX A return or FX B
  return. A lane draws a line from point to point over the whole song and
  plays while the transport runs; inside a clip, the clip's own lanes win
  for their parameter. Up to 128 points per lane.
- Stick automation recorded where the armed channel has no clip goes into
  its lane (each pass replaces what it passes over). Steady holds and
  straight moves are stored as a few points; jumps keep their exact tick.
- Saved as `env`, `menv` and `link` lines. Older versions ignore them: the
  lanes are skipped and linked copies load as ordinary copies.
- `make test` runs `test/automation.py`: linked copy / edit / unlink by
  button, a MASTER fade drawn by button and measured in the audio, and stick
  recording into a channel lane.

## 1.20 · 96 ticks per beat, unquantised recording, old-song tests

- Song time is 96 ticks per beat (was 24): about 5 ms per tick at 120 BPM.
  Swing, launch quantise, GEN channels and the grid work as before.
- RECORD QUANTISE in SETTINGS > RECORD: 1/16 (as before), 1/32 or OFF
  (as played). Shortest recorded note: a 1/32. Two notes of the same pitch
  inside one 1/16 are both kept when unquantised. QUANTIZE in the piano
  roll still moves notes onto the 1/16 grid afterwards, and cells select
  off-grid notes that start inside them.
- Recorded notes are timed from when the button, key or touch event
  arrived and from the beat you were hearing then (the audio block's start
  plus the clock time since, minus one device block of output latency),
  instead of the playhead as of the last audio block and screen frame.
- Song files are "daw4all 1.2". Files from 1.1 - 1.19 ("daw4all 1.1",
  24 ticks per beat) are scaled on load and render bit-identical to 1.19.
  Earlier versions refuse 1.2 files rather than playing them 4x slower.
- `make test` runs `test/oldsongs.py`: songs saved by 1.1, 1.9, 1.15, 1.18
  and 1.19 (test/songs/) must load, keep every record with its timing,
  play, and save the same twice.

## 1.19 · swing, count-in, overdub / replace loop recording

- SWING in SETTINGS > SONG, 50 % (straight) to 75 % in 1 % steps (66-67 %
  is a triplet feel). CHANNEL SWING on the same page sets the current
  channel to follow the song or to its own amount (A goes back to SONG).
  Notes stay on the grid in the song; playback warps time inside each 1/8,
  so the off-beat 1/16 is late and nothing crosses a 1/8 line. Swing is
  applied to MIDI clips and launched clips. GEN channels and audio clips
  are not swung.
- Recording un-swings what you play: a note played on a swung off-beat is
  saved on its straight 1/16.
- COUNT-IN in SETTINGS > RECORD: OFF, 1 BAR or 2 BARS. With REC armed, PLAY
  clicks the count-in on the beat (even with the metronome off) and a toast
  counts the beats down; then the song starts where the playhead was. Notes
  played during the count-in are not recorded; the MIX / INPUT recorder
  starts after it. Ableton Link starts at once, without a count-in.
- LOOP RECORDING in SETTINGS > RECORD: OVERDUB (as before: add notes) or
  REPLACE. In REPLACE, old notes on armed channels are erased just ahead of
  the playhead while REC runs, so each pass of the loop replaces the one
  before and stopping keeps what is past the playhead. Undo restores them.
- Swing is saved in the song (`swing`, `chswing` lines; old versions ignore
  them). Count-in and loop recording are device settings (settings.conf).
- `make test` runs `test/timing.py`: swing offsets, count-in timing and
  OVERDUB / REPLACE takes from rendered audio and saved songs. A song with
  swing off renders bit-identical to 1.18.

## 1.18 · wavetables per octave, new reverb, mono legato fix

- Every wavetable is built at seven harmonic limits, one per octave. Each
  voice plays the richest one that stays below Nyquist (detune and vibrato
  included). Notes around 350-700 Hz no longer alias (about 24 dB less
  alias energy on a bright saw at C5) and notes above 700 Hz keep their top
  end instead of stopping at 8 harmonics. Notes below about 345 Hz are
  bit-identical to 1.17.
- FX B is a new 8-line feedback delay network with input diffusion. SIZE and
  DAMP keep their decay times and level, so saved songs keep their balance,
  but the tail is denser from the first 30 ms and less metallic.
- Fix: BASS and LEAD (mono) ignored the pitch of a note that overlapped a
  held one: legato lines, held pads and overlapping GEN notes stayed on the
  first note. The voice now glides to the new note (15 ms).
- Cost: about 5% of the host demo benchmark. Check `bench.sh` on the R36.

## 1.17 · safer sessions, cleaner sound

- Autosave a few seconds after editing pauses, at least once a minute while
  you keep editing, and on exit. Never while a button is held or a take is
  recording. Saves are flushed to the card before they replace the old file.
- Undo and redo keep 64 steps each (was 12).
- Stolen voices fade out over about 10 ms instead of cutting off, so dense
  kits and long pads no longer click when all 20 voices are busy.
- Automation draws a line from each point to the next instead of jumping
  every 1/16. Continuous controls (cutoff, levels, pan, sends, EQ, drive,
  sample4all tone and gain) glide over 5 ms, so sticks, faders and the
  matrix no longer zipper. Selectors and envelopes still change at once.
  Songs with automation lanes will sound smoother than in 1.16.

## 1.16 · controller layout and sample4all

- Hold FN for channel shortcuts. SELECT edits and START controls the project.
  START + X opens Settings, START + R2 toggles loop and START + R3 silences voices.
  Preserve user maps and leave FN + directions free for ArkOS4Clone.
- Add sample4all to SYNTH with three 16-pad kits, four pitched sounds, file
  replacements, a folded drum roll, two live pad banks and DRUMMER support.
- Handle taps separately from value edits. Keep note releases on the original
  channel and make both returns and MASTER reachable from MIX.
- Fix LITE oscillator DC offset. Existing LITE songs may sound different.
  Correct legacy sampler reverse and sample selection. Refresh parameters
  before new notes and clear queued transport commands before offline export.
- Limit decoding to three minutes, reuse clip lookups and shorten the time
  spent holding the song lock. Add a handheld drum benchmark, standalone DSP
  checks and controller-driven recording, recall and export tests.

## 1.15 -- GEN channels, WAVE engine, loop warp (December 2026)

- **GEN tab**: seq4all's engines (STEPS, BUBBLES, MOODS, TUNES, SONG, DICE, DRUMMER) play
  daw4all channels live. They run on the audio thread, pulse by pulse (96 per beat), on the
  song's grid: sample-accurate, and loop / locate / Ableton Link apply to them. A channel can
  take every part of an engine or only one (LEAD, BASS, CHORDS ...). Knobs, pages and the eight
  tricks are on the tab; the song's key is the engines' key; their patterns save with the song.
- **PRINT** (Y on GEN): what a GEN channel played in the loop / the last 4 bars becomes a
  normal MIDI clip at the same place, ready for ROLL.
- **WAVE engine** (SETTINGS > SONG > SYNTH ENGINE): wave4all's sound engine (Vital's synthesis)
  as a channel instrument with wave4all's 51 sounds. **LITE stays the default**; WAVE is for
  stronger devices, limited to WAVE CHANNELS instances (default 3). Stereo channel path.
- **WARP**: an audio loop (up to 64 s) that reads as 1/2/4/8/16 bars near the song tempo is
  fitted to the song tempo with key lock when it lands in ARRANGE.
- Better audio editing: key lock / stretch now use **Signalsmith Stretch** (MIT) in one pass,
  and pitching / sample-rate conversion use **audio-resampler** (BSD-3, sinc) instead of
  linear steps. Both run once when a clip changes, never while playing. WSOLA stays as fallback.
- Bench (`daw4all bench.sh`) also measures WAVE on 1-3 channels and a GEN channel.
- Version 1.15. PortMaster: aarch64, glibc 2.29.

## 1.14 -- roll/cut sticks and mixer arm (December 2026)

- **ROLL (piano roll)**: left stick moves the cursor fast (X = step, Y = pitch);
  right stick changes the note under the cursor (X = length, Y = velocity). Creating a
  note now repeats the last note's length.
- **CUT (audio)**: left stick is the fast/coarse edit of the selected box, right stick is
  the precise edit. Field selection stays on the d-pad.
- **MIX**: A anywhere on a channel strip now arms/disarms that channel (not just the R
  row), so disarming is one press. Removed the `ARMED/AUTO` text that overlapped the top
  knob.
- Version 1.14. PortMaster: aarch64, glibc 2.29.

## 1.13 -- popup z-order + mixer sticks (December 2026)
