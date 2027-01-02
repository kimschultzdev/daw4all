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

A computer keyboard and a mouse work too: see [Mouse and keyboard](#mouse-and-keyboard).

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
A new song starts with 4 channels; there can be up to 16, with 1024 clips of up to 512 notes each. Mute/Solo, ARM and meters are on every header.

**ROLL / NOTES:** On a note, hold A and tap Y to cycle MICRO, CHANCE, RATCHET, WHEN, ACCENT and SLIDE. With A held, B decreases or disables; X increases or enables. Slide connects to the next pitch on a mono voice. Exported MIDI plays the first pass.

**GEN / STEP SEQUENCER:** Pick a lane in the grid, then B and Left to focus its knobs. Set LENGTH with L2/R2. Tap X on the knobs to switch banks, then Down to HITS or ROTATION. Turning either replaces the active on/off pattern in that lane. Shortening LENGTH hides later steps without deleting them. X in the grid still mutes.

**MIX / DUCK:** Tap A to pick the source. Hold A on DUCK and flick LX to select the whole channel, kick or another pad; recenter between steps. LY adjusts attack, RX hold and RY release. On a destination, A + D-pad sets depth. Muting the source stops pad triggers; a zero fader still triggers.

**Mute a clip:** Hold A first, then SELECT and tap L3. Repeat to unmute. This affects only the clip under the cursor, not its linked copies. Older versions ignore clip mute.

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
- Inside the other engines: left/right picks a setting under the picture, up/down changes it, the sticks still turn
  the knobs. PARTICLES: PHYSICS, PARTICLE, RANGE, GATE · HARMONY: VOICING, CHORD LENGTH, BASS PATTERN, CHORD GATE, BASS GATE ·
  MELODY: STYLE, PHRASE LENGTH, GATE · ALEATORIC: ALGORITHM, STEP RATE, GATE · BREAKBEAT: LOOP LENGTH.
  **GATE** is how long the notes are held: 10 % is staccato, 100 % the full length, 200 % overlaps the next one.
- **Y = PRINT** on the plain layer: what the channel played in the loop (loop on) or in the last 4 bars becomes a normal MIDI clip at the same place (after the channel's last clip if that place is taken).
- **Hold SELECT in GEN**: up/down transpose by an octave; the pop-up lists what the other buttons do at the cursor's place.
- **HARMONY** lists the progression's chords under the circle of fifths, each as its function in the key and its name (IV7 D13). The lit one is playing.
- The song's KEY (SETTINGS > SONG) is the engines' key. Their patterns save with the song.
- A SAMPLE4ALL kit works with every engine. STEP SEQUENCER plays its drum lanes, BREAKBEAT its break; the melodic engines
  play a drum for each step of the song's key: 1 KICK, 2 SHAKE, 3 C.HAT, 4 TOM M, 5 SNARE, 6 CONGA, 7 O.HAT.
- BREAKBEAT: pick a SAMPLE4ALL kit first, then open GEN, press left from OFF and tap START. Press Y after a few bars to print. Press B on ENGINE to stop generating and hear the clip alone.

## SYNTH · sample4all

1. On any channel open SYNTH, press **A** on the top row, pick **SAMPLE4ALL** in the PLUGIN column, then a kit
   (TECHNO to WORLD) or a playable sound (KEYS). FN + L2/R2 or left/right on the top row's second line also step through them.
2. Below the name the page has five panels. The d-pad moves between them and the lit one has the sticks:
   **PADS** (a kit's 16 pads, or a keyboard for pitched sounds) · **SAMPLE** (TUNE, START, LENGTH, REVERSE, MODE) ·
   **ENVELOPE** (ATTACK, DECAY, SUSTAIN, RELEASE) · **TONE / LEVEL** (TONE, GAIN, VELOCITY, PAN) · the row of buttons.
   The L and R arrows show which stick direction turns which knob.
3. **PADS:** hold A + d-pad or L2/R2 picks a pad and plays it. Y plays it again. While PADS is lit, the sticks turn
   TUNE, LENGTH, TONE and GAIN.
4. **WHOLE KIT / THIS PAD:** press A on the first button of the bottom row. In THIS PAD the knobs change only the picked pad.
   B gives a panel's settings back to the kit, and the second button (RESET PAD) all of the pad's own settings.
5. **LOAD FILE**, or X anywhere, opens the browser: a WAV, MP3 or FLAC replaces the picked pad, or the C4 source of a
   pitched sound. B on the preset row brings the factory sound back. SELECT + Y undoes.
6. MODE: ONE SHOT plays to the end, GATE follows the note's length, LOOP repeats the part between START and LENGTH while held.
7. Record: FN + R3 opens the pads, FN + A arms the channel, START + A turns REC on, START plays. The drum roll shows all
   16 pads, plus any other pitch the clip has.

Replacements are saved with the song by file path, so keep those files in place. Missing files fall back to the factory
sound and can be relinked in SETTINGS > SONG. Imports use the first three minutes and share the song's 48 audio files.

## SYNTH · SAMPLER

1. On any channel open SYNTH, press **A** on the top row, pick **SAMPLER** in the PLUGIN column, then a category: PIANO, ORGAN,
   STRINGS, BRASS, WINDS, GUITAR, MALLETS, BASS, CHORDS, VOICE, LOOPS, FX, SF2, MY SOUNDS, or YOUR FILES (the audio files of the song). SF2 and MY SOUNDS show when there is something in them.
   FAVORITES and RECENT come last: **X** on a preset marks it as a favorite, or takes the mark away. Empty categories are grey and skipped.
2. **SAMPLE FILE** (bottom row), or X anywhere, opens the browser: a WAV, MP3 or FLAC becomes the instrument.
3. The d-pad moves between the panels and the lit one has the sticks. A shows the next knobs, B gives the four knobs under
   the sticks back to the sound, hold A + d-pad turns two of them, Y plays a note.
4. **PLAY AS** (bottom row, A switches):
   - **KEYBOARD**: the recording over the keys, as long as a key is held. LOOP repeats the green part: OFF, FORWARD or PING-PONG.
   - **ONE SHOT**: every note plays to the end, however short it is.
   - **SLICES**: the recording in up to 16 parts, one per key from C2, on sixteen pads. Settings > SLICE cuts up to 64.
5. **SAMPLE**: START, END, LOOP, LOOP START, LOOP END and CROSSFADE, which blends the end of the loop into its start.
   The white line is the newest note. Gray is what does not play.
6. **KEYS**: every box is one recording, its keys across and how hard you play upwards. Hold A + d-pad picks a key and plays it
   (up and down an octave). The sticks turn TUNE, FINE, REVERSE and PAN.
7. **SLICES**: hold A + d-pad or L2 / R2 picks a slice and plays it. CUT sets where the parts begin: 16 ATTACKS, 16 EVEN,
   8 ATTACKS or 8 EVEN. The SAMPLE panel then belongs to that slice: START, LENGTH, TUNE, GAIN, PAN, REVERSE. A dot marks a
   slice with settings of its own.
8. **ENVELOPE**: A changes between loudness and filter. **FILTER**: CUTOFF, RESO, ENV, DRIVE, TYPE, VELO. **LFO**: RATE, AMOUNT,
   TO (PITCH, FILTER, LEVEL or PAN), FADE IN, and GLIDE.
9. **VOICES**: POLYPHONIC, ONE AT A TIME, or LEGATO (a new note slides over without starting again).

With the mouse or a finger: drag the marks in the recording, click the keys, the pads and the buttons.
Instruments are read when you pick them, and the name of the instrument is saved in the song. If its file is missing the channel
is silent, says which one it needs, and keeps the name. Songs from before 1.3.5 keep the old sampler until you pick a sound for it.

## SYNTH · wave4all, LITE and other instruments
Each channel has its own instrument, saved with the song:

- **WAVE4ALL LITE** — the built-in synth, light enough for every channel: 96 sounds.
- **WAVE4ALL** — the full wave4all engine, 87 sounds: richer and much heavier. SETTINGS > SONG > **WAVE4ALL CHANNELS**
  sets how many channels can use it at once (default 3, up to 8; on the R36 keep it at 3 or less).
- **SAMPLE4ALL** — drum kits and sampled instruments (above) · **SAMPLER** — 104 instruments, or a file of your own (below) · **MIDI** — channels 1-16.

**Left/right** on the first row changes the instrument, on the second row the sound. **A** on either opens the preset menu.
Changing sounds is silent, here and in the menu: **Y** plays the one you are on.

- **Preset menu: PLUGIN | CATEGORY | PRESET.** Left/right changes column, up/down moves, **L2/R2** jump 8. The sound loads
  and plays as you move. **A** keeps it (one undo step), **B** puts the channel back exactly as it was.
- Every sound sets its own level, so a new channel does not clip at the default fader.
- The number beside WAVE4ALL is how many of its channels are in use. When it is full the menu shows which channels have it,
  left/right skips it, and your channel keeps its sound.
- **Your own WAVE4ALL sounds** (handheld, Windows and Linux): copy `.w4p` files into the `wave` folder and restart. Songs
  find sounds by file name, so adding files is safe; renaming one is not. A missing sound plays INIT and says so.

**The WAVE4ALL page** shows what reaches the sound and nothing else:

- **SOUND 1-4, SOUND 5-8:** the eight controls the sound brings, with their own names. **OFF** means the sound leaves that part
  switched off; turning the control switches it on, and B off again.
- **OUTPUT:** what the channel plays now, with LEVEL, PAN and the two sends · **TONE:** the strip's EQ curve and COMP.
- Below: **PRESETS**, **MATRIX** and **ENGINE** (how many channels may use WAVE4ALL). A opens them.

- Keep pressing **Down** to scroll through two oscillators, two filters, AMP ENV, ENV 2, two LFOs, distortion, chorus, delay and reverb. **Left/Right** changes panel. The bar at the right shows your position.
- In each six-knob panel, **A** cycles the four stick axes through 1–4, 2–5 and 3–6. **B** resets those four. Hold A and use the D-pad for the first two marked knobs. The graphs show base settings. NOT ROUTED means the patch has no destination for that source. Edits belong to the song, not the original preset.

**The LITE page.** Panels: OSCILLATORS, FILTER, AMP ENVELOPE, FILTER ENVELOPE, LFO 1, LFO 2 and VOICE. The pictures are drawn
from the settings: what you see is what plays.

- **D-pad** moves between panels. The **two sticks turn four knobs at once**: L left/right, L up/down, R left/right,
  R up/down, in the order of the arrows. A small push is precise.
- **A** goes to the panel's next four knobs when it has more. **B** gives the four back the preset's values.
- **Hold A + d-pad** turns the first two of the four without the sticks. **Y** listens, **X** opens the preset menu.
- **OSCILLATORS:** two wavetables with a POSITION inside each, detune, levels, OSC 2 PITCH, UNISON, WIDTH, SUB, NOISE, DRIVE.
- **FILTER:** a 24 dB ladder with 9 types (LP 24, LP 12, BP 12, BP 24, HP 12, HP 24, NOTCH, PHASER, LP + DRY), KEY
  tracking and VELF (velocity opens it).
- **FILTER ENVELOPE** also raises the pitch (PITCH) and moves the wavetables (POS) as far as you set.
- **LFO 1, LFO 2:** RATE in Hz, or in note lengths with SYNC in the VOICE panel; go to filter, pitch, wavetable, level, pan or FM.
- **VOICE:** FM (oscillator 2 bends oscillator 1), CHORUS, GLIDE, SYNC.

A song from before 1.3.4 keeps the old LITE voice and sounds the same. Picking a sound in the preset menu moves that channel
to the new voice.

## MATRIX
A list of routes for the channel: SOURCE | DESTINATION | AMOUNT. It starts with one free row, and there is always one more:
every source can move every setting.

Sources: LFO, STICK L X/Y, STICK R X/Y, MOD WHEEL, and the buttons A, B, X, Y, L1, R1, L2, R2 while held (their normal
action still runs). Destinations: every setting of the channel, mixer strip included. Amounts go from -127 to 127, and the
bar beside them moves with the source.

- **A** on the last row adds a route. On SOURCE or DESTINATION it opens the list, on AMOUNT it plays the channel.
- **X** opens the SOURCE list, **Y** the DESTINATION list, **L2 / R2** change AMOUNT, **B** removes the route.
- **Hold A + d-pad** changes the cell without a list.
- In a list: left/right or L1/R1 change category, up/down moves, A chooses, B leaves.

## MIX

**Channel inserts:** tap A on EQ LO, MID or HI. Up/down selects a setting, left/right changes it, A resets it and B closes. Reorder the three processors, match gain automatically or blend the chain with Wet. On a parametric band, Y isolates it for listening. On Load preset, A applies the selection; Y stores a chain in User A or B. X adds/removes an automation point; while stopped, L2/R2 move by a sixteenth. L1/R1 leave for the next DAW tab. Master LUFS-M measures the last 400 ms.
All channels side by side, each as wide as the others, with **FX A**, **FX B** and **MASTER** always in place on the right.
When there are more channels than fit, the row scrolls: left/right walks through it, **L2 / R2** jump a screen.
The **+** strip after the last channel adds one (A).

A channel: COMP · DUCK · SEND A · SEND B · EQ LO · EQ MID · EQ HI · PAN · LEVEL · R M S A.

- **D-pad** picks a control, **hold A + d-pad** changes it, **B** resets it, **Y** plays the channel.
- The **sticks turn four controls at once**, marked with arrows: at PAN / LEVEL / SENDS L pan and level, R sends B and A; at
  COMP / DUCK / EQ L comp and EQ LO, R EQ MID and EQ HI. FX A, FX B and MASTER work the same way.
- **R** arms the channel for recording (red), **M** mutes, **S** solos, **A** adds a stick -> setting route to the MATRIX and
  records its moves. X does the same as A.
- **EQ MID** is a bell of ±12 dB at 1 kHz.
- **DUCK** turns the channel down while the DUCK source plays, up to -20 dB. A on a channel's DUCK knob makes that channel the
  source (marked SRC). It follows the source's rhythm, whatever its level.
- **Hold SELECT:** A arm, B mute, X solo, Y listen, L1/R1 previous / next channel, L2/R2 turn the control.

**Return effects.** FX A starts as DELAY and FX B as REVERB. On the effect's name press **A** or **X** for the next one,
**hold A + d-pad** to step through them, **B** for the default. SEND A and SEND B feed them, RETURN sets how loud they come back.

| Effect | Does | Settings |
|---|---|---|
| DELAY | Ping-pong echo in note lengths | TIME · FEEDBACK · TONE |
| REVERB | Diffuse room, 0.5 to 5.4 seconds | SIZE · DAMP · PRE |
| TAPE DELAY | Saturated echo with pitch drift | TIME · FEEDBACK · WOW |
| CHORUS | Two swept taps per side | RATE · DEPTH · WIDTH |
| FLANGER | Short swept comb with feedback | RATE · DEPTH · FEEDBACK |
| PHASER | Six swept allpass stages | RATE · DEPTH · FEEDBACK |
| DRIVE | Soft clipper without aliasing | DRIVE · TONE · LOW CUT |
| BIT CRUSH | Fewer bits, lower sample rate | BITS · RATE · TONE |
| GATED REVERB | Big reverb, cut off after each hit | LENGTH · DAMP · THRESH |
| RESONATOR | Four combs tuned to the song's key | NOTE · DECAY · TONE |
| AUTO PAN | Left / right in time with the song | RATE · DEPTH · SHAPE |
| LFO FILTER | Low-pass swept in time with the song | RATE · CUTOFF · RES |

An effect nobody sends to costs no time.

## PERFORM

**Live FX:** SELECT + L3 arms or disarms stick recording. Play and move the sticks here, or hold L2 in ARRANGE to record throws and effects. Centre the sticks, disarm and rewind to hear it. SELECT + R3 clears the recorded lane (undoable). Full mix renders include it.

Clips on top, the live effects below, and four boxes beside the clips. The d-pad moves between all of them: down past the last
channel reaches the effects, right past the last clip the boxes.

- **Clips:** A launches, B stops the channel, X launches the whole column (a scene), Y gives the channel back to the arrangement.
- **LOOP:** A on / off, hold A + left/right moves it, hold A + up/down doubles or halves it.
- **RECORD:** A turns REC on / off · **LAUNCH:** when a clip starts: NOW, NEXT BEAT, NEXT BAR, 2 BARS or 4 BARS (A, or hold A + d-pad).
- **PADS:** A or L2 turns them on. The d-pad and the face buttons then play eight notes of the song's scale, or the kit's pads.
  R2, or SELECT + up/down, changes octave or bank.

**Live effects.** Each stick direction holds one effect; how far you push is how much you hear.

- On a direction: **A** next effect, **hold A + left/right** picks one, **hold A + up/down** its setting, **B** the default,
  **X** switches it off.
- **L3 / R3** (or Y) while the stick is pushed **holds** it there after you let go. Press again to free it. Leaving the page frees both.

| Effect | Does | Setting |
|---|---|---|
| CHANNEL | Turns a setting of the selected channel | Which one |
| HIGH-PASS | Takes the bass away | Resonance |
| LOW-PASS | Takes the treble away | Resonance |
| BAND-PASS | Leaves the middle: a telephone | Resonance |
| TO FX A | Throws the mix into the effect on FX A | Level |
| TO FX B | Throws the mix into the effect on FX B | Level |
| BEAT REPEAT | Repeats what just played | Length |
| GATE | Chops the mix in time | Rate |
| BIT CRUSH | Fewer bits, lower sample rate | Depth |
| TAPE STOP | Slows the mix down to a halt | Time |
| NOISE SWEEP | Filtered noise that rises with the stick | Level |
| VOLUME CUT | Turns the mix down | Depth |

CHANNEL is for the left stick only: it turns the two settings the channel's stick has on the other pages too, and records them
when the channel is armed. The effects are saved with the song. **Hold L2 in ARRANGE** plays the right stick's effects there.

| Bank | Left | Down | Right | Up | Y | B | A | X |
|---|---|---|---|---|---|---|---|---|
| 1 | Closed hat | Open hat | Clap | Rim | Snare | Kick | Low tom | Crash |
| 2 | Ride | Shaker | Tambourine | Bell | Mid tom | High tom | Conga | Clave |

Open and closed hats cut each other off.

## Recording in three steps
1. **FN + A** arms the channel you are on (its R lights red).
2. **START + A** turns REC on. A strip above the button hints says what will be
   recorded: the source, into which channels, OVERDUB or REPLACE, the count-in.
3. Tap **START** and play the pads (FN + R3), the keyboard or MIDI. Tap START to stop.

**Stick automation:** hold A + X on the channel header in ARRANGE (or A on the A button of
its MIX strip) adds a stick -> parameter pair and arms it. While recording, stick moves are
written into the clip under the playhead, or into the channel's AUTOMATION lane where it
has no clip. MATRIX changes the source, destination and amount.

## SLICE: cut sounds, fill pads, keep them
**START + X**, then **R1** to SLICE. It works on the SAMPLER channel you are on. On an audio clip in ARRANGE, **A** on
SOUND slices it on a new channel. **Y** listens.

| Row | Does |
|---|---|
| FIND SLICES | Left/right: ATTACKS or GRID. A cuts |
| SENSITIVITY | Higher finds softer and closer hits. It cuts again as you change it |
| SLICES | Up to 8, 16, 32 or 64 |
| SLICE | Left/right picks one and plays it |
| MOVE ITS START | 2 ms a step, faster while held |
| SPLIT IT | At its next attack, else in the middle. Both keep its settings |
| MERGE WITH THE NEXT | Keeps the settings of the first |
| TO PATTERN | A clip that plays them: AS PLAYED or ON THE GRID. At the cursor's bar, or the next free place |
| TAKE GROOVE | Reads how late and how loud each 1/16 of the sound is |
| APPLY GROOVE | Onto the marked clips (A + R1 in ARRANGE) or the one under the cursor, by the percentage shown |
| RECORD TO PADS | AUDIO INPUT or THE MIX. A starts, play up to 16 hits, A ends. B throws it away. One minute at most |
| GENERATE HIT | Left/right picks the pad, also for RECORD TO PADS. Each A makes another one |
| GENERATE KIT | Left/right picks the style. All 16 pads |
| SAVE SOUND / SAVE KIT | Up/down letter, left/right moves, A saves. Into PRESETS > MY SOUNDS or MY KITS |

L2 / R2 go through all slices on the SAMPLER page, and through the banks in PERFORM. Turning CUT there goes back to the
automatic cuts. Changing the sound of a channel removes its cuts.

**SF2 files:** copy them to `ports/daw4all/data/sf2/` and start daw4all again. They are in PRESETS > SAMPLER > SF2, named
PRESET / FILE. A song needs the file to play them. Your own sounds are in `data/instruments/`, your kits in `data/kits/`:
to remove one, delete its files.

## RENDER: clips and ranges to audio
**START + X**, then **R1** to RENDER. Up/down picks a row, **A** does it. It works on the marked clips (hold A + R1 in
ARRANGE), else on the clip under the cursor. Playback stops while it renders; undo takes everything back.

| Row | Does |
|---|---|
| SOURCE | Left/right: CLIPS or LOOP RANGE (all channels). For the next three rows |
| EXPORT AS WAV | Into `renders/`. Clips get 2 s for their echoes; the loop range has exactly its length, so it loops |
| TO SAMPLER | The sound, with effects, on a new SAMPLER channel. C4 plays it at its own pitch |
| TO DRUM PAD | Left/right picks the pad. Uses this channel's kit, else the first kit, else a new one |
| BOUNCE IN PLACE | Each clip becomes an audio clip on its channel, without the notes |
| FREEZE / UNFREEZE | Each clip plays as audio and keeps its notes. Saves CPU; EQ, fader, sends and DUCK stay live |
| REMOVE LAST OVERDUB | Takes the newest overdub off the clip |

A frozen clip can be moved, copied and muted. To edit it, unfreeze it. Changing the tempo unfreezes it. CHANCE and WHEN
are fixed as they fall in the first pass. Renders are at most 3 minutes, except EXPORT. Freeze files are in
`data/recordings/`; if one is missing, the clip plays its notes.

## Recording settings
**SETTINGS > RECORD** is the one place for this. `RECORD SOURCE` can be:
NOTES + STICKS (pads / MIDI notes, quantised to 1/16, and stick moves),
THE MIX (resample the master into a new audio clip), AUDIO INPUT (microphone / line in) or ARMED CHANNELS.

**ARMED CHANNELS** records every armed channel by itself, after its fader and before the effect returns. Each becomes an audio
channel of its own, muted so nothing plays twice. The 3 minutes are shared: four channels get 45 seconds each.

**Overdubs:** AUDIO INPUT over an audio clip that covers the take adds a layer and never changes the clip's own audio. With the
loop on, every pass is added (LOOP RECORDING: OVERDUB) or replaces the one before (REPLACE). Take the last layer off with
undo or RENDER > REMOVE LAST OVERDUB. CHOP TO PADS and the CUT settings use the clip's own audio: BOUNCE IN PLACE first
to include the overdubs.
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
- **RECORD** — `RECORD SOURCE` (NOTES + STICKS / THE MIX / AUDIO INPUT / ARMED CHANNELS), count-in, loop
  recording (OVERDUB / REPLACE), record quantise and what each does.
  This is where to check or change the source that AUTO selects.
- **SLICE** — cut sounds, groove, pads, save your own: see above.
- **RENDER** — clips and ranges to audio, freeze, overdubs: see above.
- **THEME** — how it looks. **THEME**: DAW DARK, MIDNIGHT, FOREST, MONO, SUNSET, DAW LIGHT, PAPER, DAYLIGHT, NEON, LAVENDER, OCEAN, EMBER, NORDIC, VAPOR, TERMINAL, AMBER, BLACK, COLOUR SAFE, SAKURA, MATCHA.
  **UI SIZE**: from 25 to 200 %, as far as the screen allows. Small shows more channels, bars and notes at once, big reads from further away.
  **SPLIT VIEW**: on a big screen, or with a small UI SIZE, ARRANGE (or PERFORM) stays on top and the page you work on is below.
  **DESKTOP LAYOUT**: wider panels on wide screens. **KEYBOARD**: DAW SHORTCUTS or PAD BUTTONS.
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

## Mouse and keyboard
daw4all is made for a gamepad. On a computer the mouse and the keys work the way most DAWs do it; everything they do, the pad
does too. **H** shows this list in the app. `CTRL` is `CMD` on a Mac.

| | Keys |
|---|---|
| **Transport** | `SPACE` play / stop · `HOME` to the start · `,  .` a bar back / on · `R` record · `L` loop · `C` metronome · `T` tap the tempo |
| **Edit** | `CTRL Z` undo · `CTRL SHIFT Z` redo · `CTRL C  V  X` copy, paste, cut · `CTRL D` duplicate · `CTRL A` select every clip · `CTRL E` split at the playhead · `CTRL J` join the selected clips · `Q` quantise · `DELETE` delete |
| **Channel** | `M  S  A` mute, solo, arm · `PAGE UP  DOWN` previous / next · `1 .. 9` go to channel · `CTRL K` musical typing: letters play notes |
| **Pages** | `TAB` next page, SHIFT: previous · `F1 .. F7` ARRANGE .. PERFORM · `-  =` zoom, or a smaller / bigger value · `CTRL -  =  0` UI size · `F11` full screen |
| **Song** | `CTRL S` save · `CTRL O  N` open, new · `CTRL ,` settings · `CTRL Q` quit |
| **Move** | `ARROWS` move · `ALT ARROWS` change the value (pad: hold A) · `SHIFT ARROWS` nudge, resize (pad: SELECT) · `ENTER` pad A · `X  Y  [  ]` pad X, Y, L3, R3 · ``` hold: the SELECT layer · `ESC` close, let go of the selection · `H` this list |

**Musical typing** (`CTRL K`): A S D F G H J K L are the white keys, W E T Y U O P the black ones, Z X change octave, C V velocity.
Press `CTRL K` again to get the shortcuts back. SETTINGS > THEME > KEYBOARD > PAD BUTTONS brings back the layout of 1.3:
Z X S A are A B X Y, Q W are L1 R1, 1 2 are L2 R2, 3 4 are L3 R3, Shift is SELECT, Enter is START, Tab is FN.

| Mouse | |
|---|---|
| **Anything that turns** | Drag up / down, `SHIFT` for fine steps, wheel, double click = default |
| **ARRANGE clips** | Click selects, drag moves, `CTRL` + drag copies, drag an edge to trim, double click opens a clip or makes one, right click deletes |
| **ARRANGE ruler** | Click = playhead, drag = loop, right click = loop on / off |
| **ROLL** | Click adds a note and dragging sets its length, drag moves it, drag its end to resize, right click deletes. In the strip below, draw the values |
| **CUT** | Drag START and END on the waveform |
| **PERFORM** | Click a clip to launch it, hold the button on a stick to play its effects |
| **Wheel** | Scrolls, `SHIFT` + wheel sideways, `CTRL` + wheel zooms |

A drag is one undo step. Touch works like the left mouse button.
