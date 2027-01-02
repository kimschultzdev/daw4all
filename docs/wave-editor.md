# Editing a WAVE4ALL channel

Open **SYNTH** and choose **WAVE4ALL** on the plugin line. The eight knobs at the top belong to the sound you chose. Keep pressing **Down** past OUTPUT, TONE and the shortcut buttons to reach the oscillators, filters, envelopes, LFOs and effects. It is one page. The orange bar at the right shows how far down you are.

**Left/Right** moves between neighbouring panels. **L1/R1** still switch DAW tabs immediately. Changing sounds is silent; press **Y** to hear the current sound. **X** opens the preset menu. Cancel a browse with **B** to recover your starting sound and edits.

## Turning a dial

The four axes, left horizontal, left vertical, right horizontal and right vertical, turn the four marked dials in order. Push right or up to increase a value. Push a little for a small change. In a six-dial panel, **A** moves the outline from 1–4 to 2–5, then 3–6 and back to 1–4. Changing panels starts at 1–4 again. **Hold A** and use Left/Right for the first marked dial or Up/Down for the second. **B** resets the marked four to the sound’s own settings.

With a mouse, scroll over a panel heading or graph to move through the page. Over a knob, use the wheel or drag vertically to edit it. Double-click a knob to reset just that value. The graphs are readouts, not drag handles.

## What changes the sound

* **SOUND 1–8** are the preset’s performance controls. If one also appears farther down, it is the same setting. Its automation and MATRIX routes still work. OUTPUT shows the live channel signal; TONE shows the mixer EQ. The three buttons open PRESETS, MATRIX and the WAVE channel limit.
* **OSCILLATOR 1 and 2:** power, level, semitones, frame, unison voice count and destination. A one-frame table has FINE tuning instead of frame selection. The graph shows the selected source frame at the base level, before unison, processing or modulation. TO chooses where the oscillator goes. For example, choose FLT 1 and turn FILTER 1 on to hear it.
* **FILTER 1 and 2:** power, cutoff, resonance, blend, drive and mix. The dot plots cutoff horizontally and resonance vertically. It is not a predicted frequency response. A filter needs input and a nonzero mix.
* **AMP ENV and ENV 2:** delay, attack, hold, decay, sustain and release. The display compresses long times to fit and shows a held segment before release. AMP ENV sets loudness. ENV 2 affects the preset’s modulation destinations.
* **LFO 1 and 2:** sync, division, free frequency, phase, fade and delay. The plot shows one cycle of the preset shape at the selected phase. FREE uses Hz; tempo, dotted and triplet modes use DIV. NOT ROUTED means the preset has no destination for that source. These panels do not create new internal routes. Try WARM PAD to hear LFO 1 on filter cutoff.
* **DISTORTION, CHORUS, DELAY and REVERB** belong to this synth, not the mixer inserts or sends. The bars show dry/wet settings. Turn POWER on to hear an effect. The distortion cutoff applies with the filter set to Pre or Post. Delay uses DIV or Hz according to SYNC.

Some performance controls automatically wake a sleeping module when moved. An explicit module switch or routing edit takes precedence. Reset it to return to the preset’s behaviour. Graphs show base values, not the modulation of individual playing voices.

## Saving

Save the project normally. Choosing a different preset starts with that preset’s settings; it never rewrites a `.w4p` file. A project stores the sound by name and writes only edited module settings as `fm wave TRACK SLOT VALUE` (zero-based track and slot, value 0–127). Slots are six per module, left to right and then down, starting at oscillator 1. Shared performance knobs remain in the existing `tp` record, not in a second copy. Without an override the engine keeps the preset’s original precision. Earlier readers that skip `fm` records can open the song but will not reproduce the extra module edits.
