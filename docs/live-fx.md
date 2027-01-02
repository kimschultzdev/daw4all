# Recording live FX

1. In **PERFORM**, hold **SELECT** and press **L3**. Or tap **REC FX** in the left stick header. **FX ARMED** is independent of the channel arm buttons and the NOTES/AUDIO recorder.
2. Start playback and move either stick. **FX REC** means a gesture is being written. Plain L3/R3 still hold the respective stick; press again at centre to release. Directions assigned to CHANNEL or OFF are not live effects.
3. To record in **ARRANGE**, leave FX armed, switch tabs and hold **L2**. The left stick throws the mix to A (right) and B (up). The right stick uses the same four effects as PERFORM. Plain L1/R1 still switch tabs immediately.
4. Centre both sticks and disarm with **SELECT + L3** in PERFORM. Rewind and play from any tab. Live FX also run in a full mix render, not in a dry clip freeze. A manual FX gesture takes priority over the recorded gesture while you play it, even with recording off.

**SELECT + R3** in PERFORM or **CLEAR FX** in the right stick header clears the entire lane and disarms it. Use the usual **Undo** and **Redo** commands (SELECT + Y / X in ARRANGE). Undo/redo and opening or creating a project disarm FX recording. Stopping playback ends the gesture but leaves recording armed.

## What gets written

One song-wide lane follows transport ticks, not clip launches. Each gesture records all active effects together, including simultaneous directions, held sticks, effect settings, and send amounts. Changing a slot later does not remap earlier automation. The return processors themselves still use the mix settings. Re-recording replaces only the interval you touch, across **all** gesture axes. It does not erase the rest of the song. Each continuous pass is one undo step. A loop wrap starts a new pass.

Recording samples the controls each UI frame during playback, after count-in. Amounts use 7 bits and the normal live DSP smoothing. Constant holds use one span. A song can store 1,024 spans; if a punch would exceed that budget, recording disarms with a message and the last valid lane remains playable.

## Project format

Optional `fm livefx START END LX LY RX RY` lines are ordered and non-overlapping. Times are absolute ticks at 96 ticks per beat; START is inclusive, END exclusive. Each axis is three integers: `TYPE SETTING AMOUNT`. `0 0 0` is idle. Active types are the existing live effect IDs (2–12), with setting 0–127 and amount 1–127. Types 126 and 127 are reserved for ARRANGE throws on LX and LY respectively, with setting 0. No lines means no automation. Older readers that skip `fm` extensions play without it.

Run `python3 test/live-fx.py ./build/daw4all.host` for the controller, pointer, persistence and stereo playback checks.
