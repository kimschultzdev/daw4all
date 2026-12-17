#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.25 ROLL tools: hold A + R2 / L2 scales every velocity by 1.1 / 0.9 (kept in 1..127),
hold A + L3 makes the clip legato (a chord ends together, the last note runs to the end)."""
import os, subprocess, sys
sys.path.insert(0, os.path.dirname(__file__))

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = "build/test-rolltools"
A = os.path.abspath(D)
os.makedirs(D, exist_ok=True)

env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="1", D4A_DATA=D, D4A_SCRIPT="0:new,0.1:save=" + A + "/empty.d4a")
subprocess.run([BIN], env=env, capture_output=True, check=True)
head = []
for line in open(os.path.join(D, "empty.d4a")):
    if line.startswith("end"): break
    head.append(line.rstrip("\n"))
played = [(0, 12, 60, 100), (0, 12, 64, 120), (48, 24, 62, 60), (200, 12, 65, 2)]
open(os.path.join(D, "in.d4a"), "w").write("\n".join(head + ["clip 0 0 0 0 384 -1", "lanes 0 0"] + ["n %d %d %d %d" % n for n in played] + ["end"]) + "\n")

def notes(name):
    return sorted(tuple(map(int, l.split()[1:5])) for l in open(os.path.join(D, name + ".d4a")) if l.startswith("n "))

held = lambda t, b: ",%.2f:down=A,%.2f:tap=%s,%.2f:up=A" % (t, t + .01, b, t + .02)
sv = lambda t, n: ",%.2f:save=%s/%s.d4a" % (t, A, n)
env["D4A_SECONDS"] = "2"
env["D4A_SCRIPT"] = ("0:load=" + A + "/in.d4a,0:track=0,0:bar=0,0:clip=0,0.05:tab=1" + held(.1, "R2") + sv(.15, "up") + held(.2, "L2") + held(.25, "L2")
                     + sv(.3, "down") + held(.4, "L3") + sv(.45, "legato"))
subprocess.run([BIN], env=env, capture_output=True, check=True)
assert [n[3] for n in notes("up")] == [110, 127, 66, 3], notes("up")
assert [n[3] for n in notes("down")] == [89, 103, 53, 1], notes("down")
assert [(n[0], n[1]) for n in notes("legato")] == [(0, 48), (0, 48), (48, 152), (200, 184)], notes("legato")
print("roll tools: OK, velocity x1.1 / x0.9, legato")
