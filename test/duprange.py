#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.25 duplicate a bar range: the loop edit action copies every channel's bars inside the loop band
right after it; later clips move right; undo restores."""
import os, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = "build/test-duprange"
A = os.path.abspath(D)
os.makedirs(D, exist_ok=True)

def run(script):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="1", D4A_SECONDS="2", D4A_DATA=D, D4A_SCRIPT=script)
    subprocess.run([BIN], env=env, capture_output=True, text=True, check=True)

def notes(name):          # (channel, song tick, pitch) for every MIDI note
    out, clip = [], None
    for line in open(os.path.join(D, name)):
        w = line.split()
        if w and w[0] == "clip": clip = tuple(map(int, w[2:6]))
        elif w and w[0] == "n" and clip and clip[1] == 0 and int(w[1]) < clip[3]: out.append((clip[0], clip[2] + int(w[1]), int(w[3])))
    return sorted(out)

def loop(name):
    return [tuple(map(int, l.split()[1:3])) for l in open(os.path.join(D, name)) if l.startswith("loop ")][0]

# Remap SELECT+L1 to exercise the still-available loop-edit action; SELECT+R2 stays free.
with open(os.path.join(D, "mapping.conf"), "w") as f:
    f.write("select.L1 = SELECT_MODE\n")
run("0:demo,0:track=1,0:bar=0,0.1:save=" + A + "/a.d4a"
    + ",0.2:down=SELECT,0.21:tap=L1,0.22:up=SELECT,0.3:tap=RIGHT,0.31:tap=RIGHT,0.32:tap=RIGHT,0.33:tap=RIGHT,0.4:save=" + A + "/b.d4a"
    + ",0.5:tap=Y,0.6:save=" + A + "/c.d4a,0.7:tap=B,0.8:down=SELECT,0.81:tap=Y,0.82:up=SELECT,0.9:save=" + A + "/d.d4a")
a0, L = loop("b.d4a")
b0 = a0 + L
na, nc = notes("b.d4a"), notes("c.d4a")
want = sorted([n for n in na if n[1] < b0] + [(c, t + L, p) for c, t, p in na if a0 <= t < b0] + [(c, t + L, p) for c, t, p in na if t >= b0])
assert nc == want, (len(nc), len(want), [x for x in want if x not in nc][:5])
assert loop("c.d4a")[0] == b0, loop("c.d4a")
assert notes("d.d4a") == na
print("duplicate range: OK, bars %d-%d copied (%d notes in), later material moved, undo" % (a0 // 384 + 1, b0 // 384, len([n for n in na if a0 <= n[1] < b0])))
