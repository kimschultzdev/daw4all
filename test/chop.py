#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.25 CHOP TO PADS: X in CUT on the demo's drum loop makes a new sample4all channel whose pads
hold the loop's slices (saved as WAVs) and a MIDI clip that plays them where they were; the
song saves and loads with them; undo removes the channel."""
import os, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = os.path.abspath("build/test-chop")
os.makedirs(D, exist_ok=True)
for f in os.listdir(D):
    if f.endswith(".wav") or f.endswith(".d4a"): os.remove(os.path.join(D, f))

env = dict(os.environ, D4A_TEST="1", D4A_DEMO="1", D4A_SECONDS="3", D4A_DATA=D,
           D4A_SCRIPT="0:demo,0:track=7,0:bar=0,0:clip=0,0.1:tab=1,0.3:tap=X,0.6:save=" + D + "/a.d4a,0.62:down=SELECT,0.63:tap=Y,0.64:up=SELECT,0.66:save=" + D + "/c.d4a,0.7:load=" + D + "/a.d4a,0.9:save=" + D
           + "/b.d4a,1.0:down=SELECT,1.01:tap=Y,1.02:up=SELECT,1.2:save=" + D + "/isolated.d4a")
subprocess.run([BIN], env=env, capture_output=True, check=True)

def song(name):
    return open(os.path.join(D, name)).read().splitlines()
a = song("a.d4a")
tracks = int([l for l in a if l.startswith("tracks ")][0].split()[1])
assert tracks == 9, tracks
pads = [l.split() for l in a if l.startswith("sample4all 8 ")]
assert 4 <= len(pads) <= 16, pads
wavs = [l for l in a if l.startswith("sample ") and "chop" in l]
assert len(wavs) >= len(pads), wavs[:3]
clip = None; notes = []
for l in a:
    w = l.split()
    if w and w[0] == "clip": clip = w
    elif w and w[0] == "n" and clip and clip[2] == "8": notes.append(int(w[1]))
assert len(notes) == len(pads) and notes == sorted(notes) and notes[0] == 0, notes
b = song("b.d4a")
assert song('isolated.d4a') == b, 'undo crossed the sample bank boundary'
assert [l for l in b if l.startswith("sample4all 8 ")] == [l for l in a if l.startswith("sample4all 8 ")]
assert int([l for l in song("c.d4a") if l.startswith("tracks ")][0].split()[1]) == 8
print("chop: OK, %d slices on pads, a clip plays them in place, save / load / undo" % len(pads))
