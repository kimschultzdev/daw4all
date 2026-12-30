#!/usr/bin/env python3
"""SYNTH on a SAMPLE4ALL channel: the panels, the pads and the sticks reach the settings they show."""
import os, re, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"; D = Path(tempfile.mkdtemp())
def run(script, secs=3):
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(D), D4A_SCRIPT=script.replace("@", str(D))))
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-800:]
tp = lambda f: [int(x) for x in re.search(r"^tp 1 (.*)$", (D / f).read_text(), re.M)[1].split()]
pads = lambda f: [tuple(map(int, l.split()[1:])) for l in (D / f).read_text().splitlines() if l.startswith("sapad 1 ")]
def taps(t0, keys, dt=.05): return ",".join(f"{t0 + i * dt:.2f}:{'tap=' + k if k.isupper() or k[0] in 'LR' else k}" for i, k in enumerate(keys.split()))
def push(axis, t, v=-1000, d=.25): return f"{t:.2f}:stick={axis}.{v},{t + d:.2f}:stick={axis}.0"
kit = "0:new,0:track=1,0:tab=2,0.05:plug=8/0,0.1:pad=0,"
TUNE, START, LENGTH, REVERSE, TONE, GAIN, VEL, MODE, ATK, PAN = 0, 1, 2, 3, 4, 5, 6, 7, 16, 21

# four stick axes on every panel: PADS, SAMPLE (two steps with A), ENVELOPE, TONE / LEVEL
where = {"DOWN DOWN": (TUNE, LENGTH, TONE, GAIN), "DOWN DOWN RIGHT": (TUNE, START, LENGTH, REVERSE), "DOWN DOWN RIGHT A": (START, LENGTH, REVERSE, MODE),
         "DOWN DOWN DOWN": (ATK, ATK + 1, ATK + 2, ATK + 3), "DOWN DOWN DOWN RIGHT": (TONE, GAIN, VEL, PAN)}
for keys, want in where.items():
    # up is negative on a stick; a setting already at its end moves the other way
    for ax, k in enumerate(want):
        run(kit + taps(.15, keys) + ",0.45:save=@/a," + push(ax, .5, 900) + ",0.8:save=@/b," + push(ax, .9, -900, .5) + ",1.5:save=@/c", 2)
        a, b, c = tp("a"), tp("b"), tp("c"); moved = {i for i in range(len(a)) if a[i] != b[i] or b[i] != c[i]}
        assert moved == {k}, (keys, ax, k, moved)
print("STICKS: 5 views, 20 axes, each turns the setting under its mark and nothing else")

# hold A + d-pad walks over the 4 x 4 pads; the knobs then edit that pad only once KNOBS EDIT says so
run(kit + taps(.15, "DOWN DOWN down=A RIGHT DOWN up=A DOWN DOWN A UP UP") + "," + push(0, .8) + ",1.1:save=@/p,1.2:act=UNDO,1.3:save=@/u")
assert [x[1] for x in pads("p")] == [5] and tp("p")[TUNE] == 64, (pads("p"), tp("p")[:8])      # pad 5 = row 1, column 1: KICK
assert pads("u") == []
# B: a pad follows the kit again; RESET PAD does it for everything at once
run(kit + "0.12:pad=5," + taps(.15, "DOWN DOWN DOWN DOWN A UP RIGHT") + "," + push(1, .6) + "," + push(3, .9) + ",1.2:save=@/x,1.25:tap=B,1.3:save=@/y,1.4:stick=3.-900,1.6:stick=3.0,1.65:save=@/z,1.7:tap=DOWN,1.75:tap=A,1.8:save=@/r")
assert {x[2] for x in pads("x")} == {GAIN, 12} and pads("y") == [] and pads("z") and pads("r") == [], [pads(k) for k in "xyzr"]
print("PADS: picked with hold A + d-pad, edited alone, B and RESET PAD bring them back")
print("SAMPLE PAGE OK")
