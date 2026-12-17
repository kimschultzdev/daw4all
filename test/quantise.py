#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.25 quantise / humanise on an existing clip: SELECT + L2 quantises to 1/16; tapped again within
2 s it starts from the original notes with the next setting (1/16 50 %, 1/8, 1/32, triplet,
HUMANISE). One undo step brings the played notes back."""
import os, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = "build/test-quantise"
A = os.path.abspath(D)
os.makedirs(D, exist_ok=True)

def song_with(notes):
    base = os.path.join(D, "empty.d4a")
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="1", D4A_DATA=D, D4A_SCRIPT="0:new,0.1:save=" + A + "/empty.d4a")
    subprocess.run([BIN], env=env, capture_output=True, check=True)
    out = []
    for line in open(base):
        if line.startswith("end"): break
        out.append(line.rstrip("\n"))
    out += ["clip 0 0 0 0 384 -1", "lanes 0 0"] + ["n %d 12 60 %d" % (t, v) for t, v in notes] + ["end"]
    open(os.path.join(D, "in.d4a"), "w").write("\n".join(out) + "\n")

def notes(name):          # (tick, velocity)
    return [(int(l.split()[1]), int(l.split()[4])) for l in open(os.path.join(D, name + ".d4a")) if l.startswith("n ")]

played = [(5, 100), (30, 90), (70, 110), (101, 80), (190, 100)]
song_with(played)
played = sorted(played)
q = lambda t: ",%.2f:down=SELECT,%.2f:tap=L2,%.2f:up=SELECT" % (t, t + .01, t + .02)
sv = lambda t, n: ",%.2f:save=%s/%s.d4a" % (t, A, n)
env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="2", D4A_DATA=D,
           D4A_SCRIPT="0:load=" + A + "/in.d4a,0:track=0,0:bar=0" + q(.1) + sv(.15, "q16") + q(.2) + sv(.25, "q50") + q(.3) + sv(.35, "q8")
           + q(.4) + q(.45) + q(.5) + sv(.55, "hum") + ",0.7:down=SELECT,0.71:tap=Y,0.72:up=SELECT" + sv(.8, "undo"))
subprocess.run([BIN], env=env, capture_output=True, check=True)
assert [t for t, v in notes("q16")] == [0, 24, 72, 96, 192], notes("q16")
assert [t for t, v in notes("q50")] == [3, 27, 71, 99, 191], notes("q50")
assert [t for t, v in notes("q8")] == [0, 48, 48, 96, 192], notes("q8")
h = notes("hum")
assert all(abs(a - b) <= 6 for (a, _), (b, _) in zip(sorted(h), played)) and h != played and any(v != w for (_, v), (_, w) in zip(sorted(h), played)), h
assert notes("undo") == played, notes("undo")
print("quantise: OK, 1/16, 50 %, 1/8, humanise, one undo")
