#!/usr/bin/env python3
"""MATRIX: starts with one empty row, takes as many routes as wanted, removes them in place, saves them all."""
import os, re, subprocess, sys, tempfile, wave
from pathlib import Path
import numpy as np
ROOT = Path(__file__).resolve().parent.parent; BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"; D = Path(tempfile.mkdtemp())
def run(script, secs=1, wav=None):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(D), D4A_SCRIPT=script.replace("@", str(D)))
    if wav: env["D4A_WAV"] = str(D / wav)
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=env); assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-800:]
    if wav:
        with wave.open(str(D / wav)) as w: return np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(float)
def mods(f, t=1):
    v = [int(x) for x in re.search(rf"^mods {t}(.*)$", (D / f).read_text(), re.M)[1].split()]; return [tuple(v[i:i + 3]) for i in range(0, len(v), 3)]
new = "0:new,0:track=1,0:tab=4,"
run(new + "0.05:save=@/a,0.1:tap=A,0.15:save=@/b,0.2:tap=DOWN,0.25:tap=A,0.3:tap=DOWN,0.35:tap=A,0.4:save=@/c,0.45:tap=UP,0.5:tap=B,0.55:save=@/d,0.6:act=UNDO,0.65:save=@/e")
a, b, c, d, e = (mods(k) for k in "abcde")
assert a == [] and len(b) == 1 and len(c) == 3 and len(set(c)) == 3, (a, b, c)
assert d == [c[0], c[2]] and e == c, (c, d, e)
print("ROWS: none at first, A adds, B takes out the one in the middle, undo puts it back")

t = (D / "a").read_text(); many = [(s, k, ((s * 53 + k) % 255) - 127 or 1) for s in range(14) for k in range(53)]
(D / "m").write_text(re.sub(r"^mods 1.*$", "mods 1 " + " ".join(f"{s} {k} {v}" for s, k, v in many), t, flags=re.M))
run(f"0:load=@/m,0:track=1,0:tab=4,0.1:save=@/n,0.2:tap=UP,0.3:tap=A,0.4:save=@/o,0.5:shot=@/x.png")
assert mods("n") == many and mods("o") == many, "all 742 routes"
print("ALL: every one of the 14 sources on every one of the 53 settings, saved and loaded")

(D / "h").write_text(re.sub(r"^mods 1.*$", "mods 1 0 0 0 0 4 90 0 0 0 5 6 -20 0 0 0 0 0 0 0 0 0 0 0 0", t, flags=re.M))      # as 1.3 wrote it, with holes
run("0:load=@/h,0.1:save=@/i"); assert mods("i") == [(0, 4, 90), (5, 6, -20)], mods("i")
def sound(line):
    (D / "s").write_text(re.sub(r"^mods 1.*$", "mods 1" + line, t, flags=re.M)); return run("0:load=@/s,0:track=1,0:tab=0,0.1:noteon=45/110,0.9:noteoff=45", 1, "s.wav")
none, one, nine = sound(""), sound(" 0 4 90"), sound(" 0 0 0" * 8 + " 0 4 90")
assert np.array_equal(one, nine) and not np.array_equal(none, one)
print("SOUND: a ninth route is heard like the first; files from 1.3 keep theirs"); print("MATRIX OK")
