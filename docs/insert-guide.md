# MIX: channel inserts

Select a channel in **MIX**, highlight **EQ LO**, **EQ MID** or **EQ HI**, then **tap A**. The insert editor opens on gain for band 1, 2 or 3 respectively. Double-click a channel EQ knob with a mouse to open the same editor. This is an overlay, not another page. **B** closes it and keeps edits. To undo, close it and use the usual undo shortcut.

The strip’s three original EQ knobs still work: hold A and use the D-pad to turn them. They are separate from the new parametric EQ. Old songs start with all three new bands flat, Drive off, Auto gain off and Wet at 100%. The compressor is the **same** COMP knob as the one on the strip, not a second compressor.

## Shape a channel

- **Up/down** selects a row. **Left/right** changes its value; hold to repeat. **A** resets that control, except on Load preset. On screen, select a row and use the buttons below the graphs.
- **Order** chooses one of all six orders of EQ, DRIVE and COMP. The three numbered boxes show the order from input to output. For example, try COMP before DRIVE to smooth peaks before saturation, then DRIVE before COMP to compress the saturated sound.
- **Wet** blends the whole chain with its input. At 0% you hear the signal after the original strip EQ but before the inserts. At 100% you hear only the chain. Fader, pan, ducking and sends follow. Try strong compression with 30% wet to keep the original transients.
- **Auto gain** compares stereo input and output energy and gradually adjusts the wet level by up to roughly 12 dB either way, before blending. Give it a moment to settle. This is a level comparison aid, not a limiter or a LUFS target. The master strip shows momentary **LUFS-M**; `--` means no reading yet or below the meter floor.
- **Drive** soft-clips the signal. Zero bypasses it. Start low, especially when Auto gain is off.
- Each of the three bell filters has **Frequency** (about 20 Hz–18 kHz), **Gain** (about ±12 dB) and **Q** (0.25–8). Higher Q narrows the band. The upper graph shows the combined EQ response on a logarithmic frequency axis, not a spectrum analyzer. Vertical markers follow the band centers.
- **Y** on a band control toggles **Listen**. During playback the channel plays just that band of the insert input, ignoring chain order, gain, Drive, COMP and Wet. Adjust frequency and Q to find a resonance, press Y again, then cut gain. Other channels continue normally. Switching bands follows the selection. Leaving the bands, closing the editor or loading a song ends Listen. It is not stored or applied to offline exports.

## Reuse a chain

At **Load preset**, left/right browses without changing the sound. Press **A** to apply Flat, Drum punch, Bass edge, Presence or Soft parallel. Flat resets the inserts, including COMP. The label names the candidate to load; tweaking a control does not overwrite a preset.

To save your own settings, select **User A** or **User B** and press **Y** (Store). This replaces that slot in this song, with undo. Open the editor on any other channel in the song and press A on the same slot to copy the chain. Save the project to retain the slots. Presets include the order, Wet, Auto gain, Drive, three parametric bands and COMP. They leave automation, strip EQ, fader and sends alone.

## Write a sweep

1. Stop playback and select a continuous control, for example band 2 Frequency. Set a starting value and press **X** to place a point at the playhead, rounded to the nearest sixteenth.
2. Press **R2** four times to move one beat forward. **L2** moves back. **L1/R1** close the editor and switch tabs. Set another value and press **X**. The lower graph shows one bar; the position reads **bar.sixteenth**.
3. Play across the points. Values interpolate in knob units, holding the first and last values outside the range. The controls show the base values; the EQ graph follows playback. While playing, X uses the moving playhead instead of a separate edit cursor.
4. **X on an existing point removes it**. To replace it, delete it, adjust the value, then press X again. Deleting the last point frees that lane. Green marks identify controls with points.

Each channel has four independent insert lanes with up to 128 points each, in song time. Targets are Wet, Drive, all nine EQ controls and COMP. Order and Auto gain are static. An insert COMP lane takes priority over the strip’s other COMP automation during playback. These lanes are separate from stick recording and do not require arming a track.

## Project records

Optional `fm insert` records contain the zero-based channel, order (0–5), Wet, Auto gain (0/1), Drive, then frequency/gain/Q for each band. Continuous settings use 0–127, with gain centered at 64. COMP stays in the original channel parameters. `fm ipreset` stores the zero-based user slot, COMP and the same chain fields. `fm iauto` stores channel, target, point count and `tick:value` pairs; targets use the chain field positions starting at 0, with COMP at 13. Readers that skip unknown `fm` records retain the original strip controls but cannot play or preserve the new fields on resave.
