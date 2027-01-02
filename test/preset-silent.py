#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""Going through presets makes no sound: in the menu, on the SYNTH page and with SELECT + L2 / R2. Y still plays."""
import os, re, subprocess, sys, tempfile, wave
from array import array
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = str(Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "build/daw4all.host").resolve()); R = 44100
def run(script, secs):
    with tempfile.TemporaryDirectory() as d:
        p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=d, D4A_WAV=d + "/o.wav", D4A_SOUNDS=str(ROOT / "port/daw4all/sounds"), D4A_SCRIPT=script.replace("@", d)))
        assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-800:]
        with wave.open(d + "/o.wav") as w: a = array("h"); a.frombytes(w.readframes(w.getnframes()))
        arm = lambda f: [l for l in (Path(d) / f).read_text().splitlines() if l.startswith(("track 1 ", "arm 1 "))]
        return a[::2], arm("a"), arm("b"), re.findall(r"pstate shown\[(.*?)\] has\[(.*?)\]", p.stderr)
peak = lambda x, a, b: max(map(abs, x[int(a * R):int(b * R)]))
taps = lambda t, keys: ",".join(f"{t + i * .12:.2f}:tap={k}" for i, k in enumerate(keys.split()))
OPEN = "UP UP DOWN A "          # the sound line of the SYNTH page, then A: the menu
START = "0:new,0:track=1,0:tab=2,0:plug=%d/%d,0.2:save=@/a,"
n = 0
for plug, name in enumerate(("WAVE4ALL", "LITE", "SAMPLE4ALL", "SAMPLER")):
    for what, keys, y in (("menu, presets", OPEN + "DOWN DOWN UP DOWN", "Y"), ("menu, categories", OPEN + "LEFT DOWN DOWN", "Y"), ("menu, plugins", OPEN + "LEFT LEFT DOWN", "Y"), ("SYNTH page", "UP UP DOWN RIGHT RIGHT LEFT RIGHT", "Y")):
        if what == "menu, plugins" and plug == 3: keys = OPEN + "LEFT LEFT UP"          # not to MIDI, which has no sound of its own
        x, a, b, log = run(START % (plug, 3) + taps(.3, keys) + f",1.8:save=@/b,1.8:pstate,2:tap={y}", 3); n += 1
        if what != "SYNTH page": assert log and log[0][0] == log[0][1], (name, what, "the menu is not open, or shows another sound", log)
        assert a != b, (name, what, "nothing was changed: the test proves nothing", a)
        assert peak(x, .25, 1.95) == 0, (name, what, "plays while choosing", peak(x, .25, 1.95)); assert peak(x, 2, 2.9) > 100, (name, what, "Y is silent", peak(x, 2, 2.9))
x, a, b, _ = run(START % (1, 3) + "0.3:tab=0,0.3:track=1,0.5:act=PRESET_NEXT,0.8:act=PRESET_NEXT,1.5:save=@/b", 2); assert a != b and peak(x, .25, 1.9) == 0, ("SELECT + R2 plays", a == b, peak(x, .25, 1.9)); n += 1
# a Y still sounding, or still waiting for its file, ends with the next step; the held note of a key does not play on either
x, a, b, _ = run(START % (3, 1) + "0.1:tap=UP,0.15:tap=UP,0.25:tap=DOWN,0.3:tap=A,0.6:tap=Y,1:tap=DOWN,1.5:save=@/b", 2); assert peak(x, .6, .95) > 100 and peak(x, 1.2, 1.9) < peak(x, .6, .95) * .1, ("the last sound goes on", peak(x, .6, .95), peak(x, 1.2, 1.9)); n += 1
print(f"SILENT CHOOSING OK: {n} ways through the presets make no sound, Y plays")
