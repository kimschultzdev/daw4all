# daw4all -- controls

Kim Schultz · @kimschultz.jpg · kimschultz.com.br -- bug reports on Instagram @kimschultz.jpg

## Gamepad defaults and tab-specific SELECT layer

This map is user-configurable in SETTINGS > PAD. ARRANGE and ROLL use the SELECT column below;
SYNTH, GEN, MATRIX, MIX and PERFORM use tab-specific SELECT controls described in those sections.
New context-specific controls do not change the plain, START or FN layers.

Tap **START** to play or stop. Hold a modifier first to see its shortcuts.
In editors, tap A to act or hold A and press a direction to adjust the value.
Live pads sound on press. Hold **SELECT + START** for one second to quit.

| Control | Plain | SELECT · edit | START · project | FN · channel |
|---|---|---|---|---|
| A | Confirm / place | Duplicate | Record enable | Arm channel |
| B | Back / erase / reset | Delete | Click | Mute |
| X | Extra action | Redo | Settings | Solo |
| Y | Listen / tab action | Undo | Save to current slot | Audition |
| L1 / R1 | Previous / next tab immediately | Split / crop on timeline; copy / paste elsewhere | Channel − / + | Channel − / + |
| L2 / R2 | Copy / paste on timeline; tab-specific elsewhere | Quantise / unassigned on timeline | Home / loop | Preset − / + |
| L3 / R3 | Channel − / + | Reset zoom / loop | Tap tempo / silence voices | SYNTH / live pads |
| Left / right | Navigate | Resize clip / move selected clip | Previous / next bar | System volume |
| Up / down | Navigate | Move selected clip / track | Tempo + / − | System brightness |

The FN directions stay unassigned in the DAW for ArkOS4Clone. Silence voices
leaves the transport running. Custom maps keep their bindings and gain the FN defaults.

**Nintendo Switch (homebrew, experimental):** A, B, X and Y are where the console prints them.
SELECT is **−**, START is **+**, L1 / R1 are **L / R**, L2 / R2 are **ZL / ZR**, L3 / R3 are the
stick clicks. There is no FN button: **hold the left stick's click for the FN layer**; a quick
click is still L3. Its shortcuts that need L3 together with FN are reached with the tabs instead.
Songs, samples and exports are in `switch/daw4all` on the SD card, music in `music`.
MIDI ports, Ableton Link and audio input are not available there.

**Android:** needs a gamepad. **Hold the left stick's click for the FN layer**, as on the Switch.
Touch reaches tabs, knobs and lists. The system's Back closes menus and never deletes anything;
Home saves the song. Songs, samples, exports and `log.txt` are in
`Android/data/br.com.kimschultz.daw4all/files`; removing the app removes them, so copy your songs first.
MIDI ports and Ableton Link are not available there.

**Windows, macOS, Linux:** samples, exports, MIDI files and `log.txt` are in `Music/daw4all`.

**Keyboard** uses arrows, Z/X/S/A for A/B/X/Y, Q/W for L1/R1, 1/2 for L2/R2,
3/4 for L3/R3, Shift for SELECT, Enter or Space for START and Tab for FN.
Escape quits on desktop. **Mouse** acts on the current selection. Left, right
and middle send A, B and Y. Scroll to move vertically, Alt + scroll or a
horizontal wheel to move sideways.

## ARRANGE
Timeline: A new clip / open; on an existing clip, A selects it (accent outline) or toggles it off · B delete · X import audio (browser) · Y duplicate · hold A size/move.
**Clipboard:** tap L2 to copy and release selection. Move the preview with the D-pad. R2 pastes in free space; B cancels the preview without deleting anything. L1/R1 switch tabs on press. Hold L2 for FX. Hold R2 for GRID LAYER; releasing either after 200 ms does not copy or paste.

**GRID LAYER:** hold R2 on the ARRANGE timeline. Release to close and keep the settings.

| Stick | Left / right | Down / up |
|---|---|---|
| Left | Wider / finer | Fixed / adaptive |
| Right | Straight / triplets | Snap off / on |

Fixed divisions run from one bar to 1/64. Adaptive follows horizontal zoom with five densities; switching back restores the last fixed division. The strip shows two bars. Snap off moves one tick per D-pad step. Changing the grid never quantises existing notes. The cursor lands on grid lines; selected clips and groups move by the step, preserving their relative timing.

**Snap:** hold A first, then SELECT. X cycles bar, beat, eighth and sixteenth. Y toggles playhead following without moving the edit cursor. Release both to navigate. A selects a clip for D-pad movement. SELECT + left/right still resizes.

**Multiple clips:** hold A and tap R1 on each clip to mark or unmark it. Tap A on a mark to move the set with the D-pad; A again releases it. Y duplicates, B deletes, SELECT + up/down transposes. A + L1 consolidates compatible MIDI clips.

**Trim:** A + L2/R2 chooses the left/right edge. For audio fades, hold A first, then SELECT and tap L2/R2 for fade in/out. Adjust with left/right; A or B finishes. Trim preserves hidden material, unlike crop.

**Linked clips:** hold A + Y makes a linked copy after the clip (edit one, all change); hold A + B unlinks it.
**AUTOMATION:** hold A + X opens the channel's lane over the whole song. Left/right move a beat,
A sets a point, hold A + up/down its value, hold A + left/right moves it a 1/16, B deletes it,
X picks the parameter, SELECT + B clears the lane, Y closes. Up from the first channel is MASTER
(volume, FX A return, FX B return). Stick moves recorded where an armed channel has no clip
are written into its lane.
Channel column: d-pad **left from bar 1** puts the selection square on the channel headers.
Then **A arm · B delete · X add · Y copy · hold SELECT + up/down move the channel up/down**.
Hold SELECT and use the left stick for channel height and bar zoom.
A new song starts with 4 channels; there can be up to 16. Mute/Solo, ARM and meters are on every header.

**Split at the playhead:** SELECT + L1 splits the selected clip at the nearest 1/16; hold A + L3 remains available for the existing split shortcut. MIDI notes across the cut are shortened; audio gets 3 ms fades; a linked clip is cut in every copy. One undo step.
**Crop to loop:** SELECT + R1 keeps only the selected clip's overlap with the current song loop range. Notes and automation outside the range are removed; the action is undoable.
**Song markers:** hold A + R3 puts a marker on the playhead's bar (INTRO, then the name
after the one before it: VERSE, PRE, CHORUS, BREAK, DROP, BRIDGE, OUTRO, END). On a marker,
hold A + R3 again gives it the next name; after END it is removed. With markers in the song,
**START + LEFT / RIGHT** jump to the previous / next marker instead of one bar.
**Quantise / humanise:** SELECT + L2 on a MIDI clip (ARRANGE or ROLL) quantises to 1/16.
Tap again to cycle through 1/16 at 50 %, 1/8, 1/32, 1/16 TRIPLET, HUMANISE (timing ±10 ms, velocity ±12), then OFF. The original timing survives saving and reopening. Consecutive taps within two seconds share one undo step.

**Projects:** SETTINGS → SONG → SAVE AS edits a name. OPEN PROJECT loads a named save, RECOVER opens a backup, and RELINK lets you choose a replacement for an offline sample.
**Undo history:** SELECT + Y undoes and SELECT + X redoes. The confirmation names the edit.

**Hold L2** in ARRANGE for live FX. The left stick adds delay and reverb sends. The right stick controls filter, roll and echo.

**SELECT layer** in ARRANGE: hold SELECT. Left stick X/Y zooms horizontally/vertically;
right stick X moves the loop start and Y changes its length. **L3** resets the zoom
(fit and default horizontal zoom). **R3** toggles the loop. The loop band, handles and bar range
are always visible. **SELECT + R2** is unassigned.

## ROLL/CUT
Opens the clip selected in ARRANGE.
- MIDI clip (piano roll): A note · B delete · X lane (velocity / automation A / B) · Y listen ·
  hold A length / pitch. **Left stick moves the cursor (X step / Y pitch); right stick changes
  the note under the cursor (X length / Y velocity).** A new note repeats the last note's length.
  **hold A + L2 / R2** scales every velocity in the clip by 0.9 / 1.1;
  **hold A + L3** makes the clip LEGATO (each note lasts until the next one starts).
  **PLAY WINDOW:** a MIDI clip keeps all its notes and plays the part inside the window. Notes
  outside it are gray: they can be edited but never sound. The window's length is the clip's
  length in ARRANGE. The strip under the header shows the whole clip with the window framed.
  **Hold SELECT:** right stick X moves the window and Y resizes it (a flick is 1/16, holding
  speeds up to bars) · left stick zooms time / pitch · d-pad slides or transposes all notes ·
  **R2 CROP** deletes everything outside the window (one undo step) · L2 quantises · X / Y redo / undo.
- Audio clip (CUT): pick a box with the d-pad, hold A + d-pad to change it.
  **Left stick makes fast/coarse changes, right stick makes small/precise changes** of the
  selected box. START / END trim, GAIN, FADE IN / OUT, PITCH (semitones, up/down = octave),
  FINE, MODE (repitch / KEY LOCK), STRETCH, REVERSE, NORMALISE, FIT TO CLIP.
  The clip is re-rendered a moment after you stop pressing; the original file is never changed.
  **X = CHOP TO PADS:** the audio between START and END is cut at its hits into up to 16
  slices (equal slices when it has no clear hits), saved as WAVs in `recordings/`, and put on
  the pads of a new sample4all channel (CHOP), with a MIDI clip that plays them where they
  were. Rearrange the notes to flip the loop. One undo step.

## GEN
The channel follows one of seq4all's engines; its own instrument (LITE, WAVE, SAMPLE4ALL, SAMPLER or
MIDI OUT) plays the notes, in time with the song, the loop and Ableton Link.
**ENGINE** is on top (left/right: OFF, STEP SEQUENCER, PARTICLES, HARMONY, MELODY, ALEATORIC,
BREAKBEAT; A on/off, B off). Under it, side by side: **KNOBS** (the engine's four live parameters),
the engine's **PICTURE** and **TRICKS** (eight switches, A toggles). Left/right moves between the
three, up from the top returns to ENGINE.
- Turn a knob: **hold A + d-pad** or **L2 / R2**. The **two sticks turn all four knobs at once**:
  L↔ knob 1, L↕ knob 2, R↔ knob 3, R↕ knob 4.
- **A** on the picture enters it, **B** leaves it.
- Inside **STEP SEQUENCER**: d-pad moves over tracks and steps · A step on / off · hold A + up/down
  note · hold A + left/right velocity · sticks: the step's note, velocity, gate and probability
  (on an empty step they create a note) · L2 / R2 16 steps back / on (tracks longer than 16) · X mutes the track.
  Outside the picture the knobs are the track's: LENGTH, RATE, SWING, TRANSPOSE.
- Inside the other engines: left/right picks a setting, up/down changes it, the sticks still turn
  the knobs. PARTICLES: PHYSICS, PARTICLE, RANGE · HARMONY: VOICING, CHORD LENGTH, BASS PATTERN ·
  MELODY: STYLE, PHRASE LENGTH · ALEATORIC: ALGORITHM, STEP RATE · BREAKBEAT: LOOP LENGTH.
- **Y = PRINT** on the plain layer: what the channel played in the loop (loop on) or in the last 4 bars becomes a normal MIDI clip at the same place (after the channel's last clip if that place is taken).
- **Hold SELECT in GEN**: up/down transpose by an octave; the pop-up lists what the other buttons do at the cursor's place.
- **HARMONY** lists the progression's chords under the circle of fifths, each as its function in the key and its name (IV7 D13). The lit one is playing.
- The song's KEY (SETTINGS > SONG) is the engines' key. Their patterns save with the song.
- BREAKBEAT plays GM drum notes. Pick a SAMPLE4ALL kit first, then open GEN, press left from OFF and tap START. Press Y after a few bars to print. Press B on ENGINE to stop generating and hear the clip alone.

## SYNTH · sample4all

1. On the first channel of a **new song**, hold FN and click L3, release FN,
   then tap left twice to reach SAMPLE4ALL. On any track, open SYNTH, press
   A on the top row, pick SAMPLE4ALL in the category column, move right to
   select a preset and press A. No change to the LITE / WAVE setting is needed.
2. Choose **CLUB KIT**, **DUST KIT**, **ELECTRO KIT** or one of the newer kits (**808 BOOM**,
   **909 PUNCH**, **LO-FI TAPE**, **TECHNO STEEL**, **TRAP CRISP**, **ACOUSTIC ROOM**,
   **HAND PERC**) for drums. Try
   **FELT KEYS**, **GLASS MALLET**, **ROUND BASS** or **TAPE STRINGS**
   for pitched playing. Change preset with FN + L2/R2 or the preset row.
3. In a kit use L2/R2 to select and hear one of 16 pads. Y previews it again.
   X opens the file browser. Choose WAV, MP3 or FLAC with A to replace just
   this pad or the pitched instrument's C4 source. Press B on the preset row
   to restore the selected factory sound. Undo works with SELECT + Y.
4. Edit TUNE (±24 semitones), START, LENGTH, REVERSE, TONE, GAIN, VELOCITY,
   MODE and the envelope. In a kit, **A on a knob row switches between ALL PADS and THIS PAD**:
   in THIS PAD the knobs, the envelope and a PAN (row 5) change only the selected pad
   (marked " *" and a dot on the pad); B on a knob gives it back to the channel, and
   A on RESET PAD clears all of the pad's own settings.
   One-shot plays through release, gate follows note length and loop repeats
   the trimmed range while held. Tone and gain respond during playback.
5. Press FN + R3 for pads. With NOTES + STICKS selected, arm the channel
   with FN + A, enable REC with START + A and tap START. Record into a free
   area or a MIDI clip. The drum roll shows all 16 pads plus any extra pitches
   used by the clip. Hold A + up/down to move a hit between rows.

Replacements are saved per channel and preset by file path. Keep those files
in place. Missing files fall back to the factory sound. Imports use the first
three minutes and share the 48-file project pool. Playback through sample4all
mixes stereo sources to mono before channel pan and FX.

## SYNTH · wave4all, LITE and other instruments
Each channel has its own plugin: **WAVE4ALL** (the full wave4all engine with its 51 sounds: richer,
much heavier), **WAVE4ALL LITE** (light, works on every channel), **SAMPLE4ALL**, **SAMPLER** or
**MIDI**. The song remembers it. On WAVE4ALL the 8 knobs are the preset's PLAY knobs.

**SETTINGS > SONG:** **WAVE4ALL CHANNELS** is how many channels can use WAVE4ALL at once (default 3,
up to 8; on the R36 keep it at 3 or less). **NEW SYNTH CHANNELS** is what new songs and channels start with.

Rows: instrument · preset · eight macro knobs · envelope · left-stick assignment.
**Hold SELECT:** A listens, B resets the selected value, X opens the preset browser, L1/R1 and L2/R2 step presets, the d-pad moves between panels/values, L3 resets zoom and R3 opens live pads.
- **A** on the instrument or preset row opens the preset menu: **PLUGIN | CATEGORY | PRESET**.
  Left/right changes column, up/down moves, **L2/R2** jump 8. The sound loads and plays as you
  move. **A** keeps it (one undo step), **B** puts the channel back exactly as it was.
  - The number beside WAVE4ALL is how many of its channels are in use. When it is full the menu
    shows which channels have it, and yours keeps its sound.
  - **MIDI** lists channels 1-16. Changing channel keeps transpose and velocity.
- **Your own WAVE4ALL sounds** (handheld, Windows and Linux): copy `.w4p` files into the `wave` folder and restart. Songs find sounds
  by file name, so adding files is safe; renaming one is not. If a song's sound is missing, the
  channel plays INIT, says so, and gets its sound back when the file returns.
- **left/right** on the instrument row changes the bank: SYNTH, BASS, KEYS, PAD, LEAD,
  PLUCK, SAMPLER, MIDI OUT, SAMPLE4ALL. **left/right** on the preset row changes the preset.
- **The two sticks turn a whole row at once**: on a row of four knobs, L↔ is the first
  knob, L↕ the second, R↔ the third and R↕ the fourth; on the ENVELOPE row they are ATTACK,
  DECAY, SUSTAIN and RELEASE. The L/R arrows on the knobs show which is which. A small push
  is precise; a full push covers the range in about half a second.
- **hold A + d-pad** also changes the selected knob (up/down = big steps). **B** returns it
  to the preset's value.
- The display at the top shows the wavetable and its morph range, and the filter response.
  SAMPLER shows the sample waveform; MIDI OUT shows channel / transpose / ports.
- The envelope is a **picture**: d-pad down to the ENVELOPE row, left/right picks
  ATTACK / DECAY / SUSTAIN / RELEASE, and either stick (or hold A + d-pad) turns it. The
  selected stage is highlighted.
- LITE has 48 level-matched presets. The parameter picker has 5 extra
  voice controls: OSC 2 PITCH (interval), FILTER DECAY, VEL > FILTER (FILTER), SUB, WIDTH (OSCILLATOR).
- Knobs: WAVE 1 · POSITION 1 · WAVE 2 · POSITION 2 · CUTOFF · RESONANCE · ENV AMOUNT ·
  UNISON, then ATTACK · DECAY · SUSTAIN · RELEASE. The stick strip sets which two
  parameters the left stick moves on the other tabs (while SYNTH is open the sticks turn
  the selected knob).
- SAMPLER bank: ONE SHOT · LOOP · REVERSE · PITCH UP · PITCH DOWN · DARK · BRIGHT ·
  START LATE. `samples/PLUCK.wav` is loaded automatically; X loads any other sample.

## MATRIX
A per-channel list of 8 modulation slots. SOURCE | DESTINATION | AMOUNT.
Sources: track LFO, STICK L X/Y, STICK R X/Y, MOD WHEEL, and BTN A/B/X/Y/L1/R1/L2/R2
while held. Destinations: every channel parameter. Amount is bipolar (-127..127).
d-pad moves over slots and columns; **A adds a free slot**; **B clears**.
Direct editing: **X** opens the SOURCE picker, **Y** opens the DESTINATION picker, **L2/R2**
change AMOUNT. **Hold SELECT:** A adds/chooses, B clears or backs out, X opens SOURCE, Y opens DESTINATION, L2/R2 change AMOUNT and the d-pad navigates slots/fields. On a used slot, put the cursor on SOURCE or DESTINATION and press **A** to
open the same picker. The picker is grouped in categories (LFO / STICKS / CONTROLLERS /
BUTTONS, or WAVETABLE / FILTER / ENVELOPE / OSCILLATOR / LFO / VOICE / MIXER):
**left/right or L1/R1** switch category, up/down selects, **A chooses**, **B backs out**.
Buttons assigned as sources act while held (their normal action still runs).
- **No effects here**: use the mixer's SEND A (delay) and SEND B (reverb).

## MIX
Eight channels per bank, then **FX A** (delay), **FX B** (reverb) and **MASTER**.
A channel: COMP · DUCK · SEND A · SEND B · EQ LO · EQ MID · EQ HI · PAN · LEVEL · MUTE · SOLO.
**EQ MID** is a ±12 dB bell at 1 kHz. **DUCK** turns the channel down while the
duck source plays (up to -20 dB, 150 ms release): A on a channel's DUCK knob makes that channel
the source (marked SRC; by default the first drum kit, else channel 1).
New channels start at -4 dB and B on the fader resets it there.
FX A: DLY TIME · DLY FB · RETURN. FX B: REV SIZE · REV DAMP · RETURN.
MASTER: COMP · LEVEL. Sends are post-fader and only the returned signal reaches the master.
A on R/M/S/A presses it · B reset · X automation · Y listen · hold A change.
**A on a knob or fader does nothing** (hold A + d-pad changes it). Arm with the
R button in the R/M/S/A row at the bottom, or with **FN + A** anywhere.
The **analog sticks edit a group of controls at once**, marked with L/R arrows on the strip:
on PAN / LEVEL / SEND rows, L↔ pan, L↕ level, R↔ send B, R↕ send A; on COMP / DUCK / EQ rows,
L↔ comp, L↕ EQ LO, R↔ EQ MID, R↕ EQ HI. FX A/B and MASTER work the same way.
Each strip has **R (arm) · M (mute) · S (solo) · A (add automation)**. R arms the channel
(red); A adds a stick -> parameter slot to the MATRIX and switches auto-write on; the first
press is STICK L X -> CUTOFF, later ones add more pairs. X does the same as A.
**L2 / R2** switch the channel bank (channels 1-8, 9-16, ...).
**Hold SELECT:** A arm, B mute, X solo, Y listen, L1/R1 select the previous/next track, L2/R2 turn the selected value, and the d-pad moves between strips and knobs.

## PERFORM
Clip launcher, launches on the next bar. A launch · B stop · X scene (whole column) · Y back to
the arrangement. L2 toggles pads. The left stick plays the assigned parameters
and the right stick controls filter, roll and echo. R2 switches kit bank or
raises the octave. SELECT + up/down picks bank 2/1 or steps the octave.

| Bank | Left | Down | Right | Up | Y | B | A | X |
|---|---|---|---|---|---|---|---|---|
| 1 | Closed hat | Open hat | Clap | Rim | Snare | Kick | Low tom | Crash |
| 2 | Ride | Shaker | Tambourine | Bell | Mid tom | High tom | Conga | Clave |

Open and closed hats cut each other off. Pitched instruments play eight
scale notes in the same button order, following the song key.

## Recording in three steps
1. **FN + A** arms the channel you are on (its R lights red).
2. **START + A** turns REC on. A strip above the button hints says what will be
   recorded: the source, into which channels, OVERDUB or REPLACE, the count-in.
3. Tap **START** and play the pads (FN + R3), the keyboard or MIDI. Tap START to stop.

**Stick automation:** hold A + X on the channel header in ARRANGE (or A on the A button of
its MIX strip) adds a stick -> parameter pair and arms it. While recording, stick moves are
written into the clip under the playhead, or into the channel's AUTOMATION lane where it
has no clip. MATRIX changes the source, destination and amount.

## Recording settings
**SETTINGS > RECORD** is the one place for this. `RECORD SOURCE` can be:
NOTES + STICKS (pads / MIDI notes, quantised to 1/16, and stick moves),
THE MIX (resample the master into a new audio clip) or AUDIO INPUT (microphone / line in).
A channel must be **armed** (R on its mixer strip) to record notes or stick automation.
Turning REC on arms the current channel if none is armed. Add an automation mapping with
A or X on the strip (or map it in MATRIX). With a MATRIX slot whose source is a stick,
moving that stick while recording writes the destination value into the clip's automation
lane; it plays back without the stick held. The two classic left-stick parameters still
record when no stick matrix slot is present.

`COUNT-IN` (OFF / 1 BAR / 2 BARS): with REC armed, PLAY clicks first, then
the song starts. `LOOP RECORDING`: OVERDUB adds to what is in the loop;
REPLACE erases the armed channel's old notes as the playhead passes, so each
pass replaces the last. Notes you play on a swung off-beat are saved on the
straight grid. `RECORD QUANTISE` puts recorded notes on 1/16, 1/32, or OFF
keeps them as played. `METRONOME SOUND`: BEEP, WOOD, STICK, COWBELL or HAT; changing it
plays one click. `METRONOME VOLUME` 0-10 (8 = the old level, 0 = silent). Both are saved in
settings.conf.

## SETTINGS (category tabs)
SETTINGS opens on **SONG**. **L1 / R1** switch categories:
- **SONG** — save/load slots, new, demo, export WAV, export stems, export / import MIDI file, tempo, key, swing (song and current
  channel), synth engine, AUDIO BUFFER (256 / 512 / 1024 frames from the next start, with a
  "late" counter), walkthrough, about.
- **RECORD** — `RECORD SOURCE` (NOTES + STICKS / THE MIX / AUDIO INPUT), count-in, loop
  recording (OVERDUB / REPLACE), record quantise and what each does.
  This is where to check or change the source that AUTO selects.
- **THEME** — choose a colour scheme (dark and light: DAW LIGHT, PAPER and DAYLIGHT are the light ones).
- **PADS** — choose plain, SELECT, START or FN with left/right on the top row.
  Move down to a button, change its action with left/right, reset it with A,
  or save and exit with B. Navigation inside Settings stays fixed.
- **MIDI / LINK** — USB/WiFi MIDI, Ableton Link, MIDI learn and mappings.
Up/down selects, left/right changes, A acts, B closes. PAD and MIDI edits save when you
switch tabs or close.

## Settings > MIDI / ABLETON LINK
- **USB MIDI**: the R36's USB MIDI gadget (card R36MIDI). A toggles it; a computer sees
  "R36 MIDI". A USB keyboard/controller plugged into the handheld is found automatically.
- **WiFi MIDI**: the rtpmidid port (VirMIDI) for wireless MIDI. A toggles it.
- **ABLETON LINK**: tempo and beat follow a Link session on the same network. The top bar
  shows LINK and the peer count while it is on.
- **MIDI IN**: the ports found right now (USB, WiFi, a controller).
- **MIDI CLOCK**: OFF, SEND (clock, start / stop and song position to every port, for
  drum machines and synths that follow) or FOLLOW (tempo, start / stop and position
  come from the gear that sends clock). Saved for the next start.
- **LEARN SETTING / LEARN BUTTON**: A, then move a CC or press a note/pad to map it.
- MIDI OUT: a track whose engine is MIDI OUT sends its notes to every port above.

## R36 bench / self-test
`daw4all bench.sh` in Ports renders the demo through the engine without a window
or audio device, including WAVE, GEN and sample4all with BREAKBEAT. It also checks the built-in presets. It writes `ports/daw4all-bench/bench.txt`
(realtime factor, voices, CPU governor) and `presets.txt` (peak of every preset).
Send both files when reporting performance.

## Files (on the SD card, in ports/daw4all/)
- `data/projects/` songs (SONG1..8.d4a; autosave.d4a is written a few seconds after edits pause, at least once a minute while editing, and on exit)
- `data/recordings/` recorded audio · `renders/` WAV, stem and MIDI file exports
- `midi/` put .mid files here for SETTINGS > SONG > IMPORT MIDI FILE (new channels
  at the ARRANGE cursor bar; the browser also shows `renders/` and `roms/music/`)
- `samples/` put your own WAV / MP3 / FLAC here; the browser also shows `roms/music/`.
  `DEMO_LOOP.wav` is the launch demo's CC0 placeholder audio example (2 bars at 124 BPM);
  `PLUCK.wav` is the sampler test sound. Both are public domain, replace them freely.
