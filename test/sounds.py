#!/usr/bin/env python3
"""The shipped WAVE4ALL sounds are complete. The engine skips a modulation whose source or target it
does not know, and shows a default knob for a PLAY knob it does not know, both without a message:
a typo gives a sound that plays, but without its movement. Usage: python3 test/sounds.py"""
import json, re
from pathlib import Path

WAVES = Path(__file__).resolve().parent.parent / "port/daw4all/wave"
SOURCE = re.compile(r"(macro_control_[1-4]|env_[1-6]|lfo_[1-8]|random_[1-4]|velocity|note|note_in_octave|aftertouch|slide|lift|mod_wheel|pitch_wheel|random|stereo)$")
init = json.loads((WAVES / "INIT.w4p").read_text())["settings"]
routes = 0
files = sorted(WAVES.glob("*.w4p"))
for f in files:
    d = json.loads(f.read_text())
    s, w, n = d["settings"], d["wave4all"], f.stem
    assert len(n.encode()) < 32 and d["preset_style"], n
    assert set(init) <= set(s) and not set(s) - set(init), (n, "settings the engine does not have", set(s) ^ set(init))
    k = w["play_knobs"]
    assert len(k) == len(set(k)) == 8 and all(x in s for x in k), (n, k)
    assert all(0 <= t < 7 for t in w["tables"]), n
    for i, m in enumerate(s["modulations"], 1):
        if not m["source"]: continue
        assert SOURCE.match(m["source"]) and m["destination"] in s, (n, m)
        assert s[f"modulation_{i}_amount"] != 0 or i <= 4, (n, m, "has no amount")
        routes += 1
print(f"SOUNDS: {len(files)} WAVE4ALL sounds, {routes} modulation routes, all known to the engine")
