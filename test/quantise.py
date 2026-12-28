#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""SELECT + L2 cycles the saved preset from the played notes, even after reload.
Rapid taps share one undo step; OFF removes the transform without discarding edits."""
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
           + q(.4) + q(.45) + q(.5) + sv(.55, "hum") + q(.6) + sv(.65, "off") + ",0.7:down=SELECT,0.71:tap=Y,0.72:up=SELECT" + sv(.8, "undo"))
subprocess.run([BIN], env=env, capture_output=True, check=True)
assert [t for t, v in notes("q16")] == [0, 24, 72, 96, 192], notes("q16")
assert [t for t, v in notes("q50")] == [3, 27, 71, 99, 191], notes("q50")
assert [t for t, v in notes("q8")] == [0, 48, 48, 96, 192], notes("q8")
h = notes("hum")
assert all(abs(a - b) <= 6 for (a, _), (b, _) in zip(sorted(h), played)) and h != played and any(v != w for (_, v), (_, w) in zip(sorted(h), played)), h
assert notes("off") == played, notes("off")
assert notes("undo") == played, notes("undo")
def replay(source, script, target):
    env["D4A_SCRIPT"] = (f"0:load={A}/{source}.d4a,0:track=0,0:bar=0,0:clip=0"
                         + script + sv(1.8, target))
    subprocess.run([BIN], env=env, capture_output=True, check=True)

def full(name):
    with open(os.path.join(D, name + ".d4a")) as f:
        return [tuple(map(int, l.split()[1:5])) for l in f if l.startswith("n ")]

# Fresh processes: strength is relative to played time, not the last rounded time.
replay("q16", q(.1), "half")
assert full("half") == full("q50"), full("half")
replay("half", q(.1), "eighth")
assert full("eighth") == full("q8"), full("eighth")
replay("eighth", q(.1) + q(.2) + q(.3) + q(.4), "restored")
assert full("restored") == full("in"), full("restored")
replay("hum", q(.1), "natural")
assert full("natural") == full("in"), full("natural")
# A new song in the same slot, same note count, inside the undo group.
replay("in", q(.1) + f",0.2:load={A}/hum.d4a" + q(.3), "switched")
assert full("switched") == full("in"), full("switched")

# Edits after quantising survive both cycling and OFF, even after saving mid-edit.
roll = ",0.15:tab=1,0.2:down=SELECT,0.21:tap=UP,0.22:up=SELECT,0.3:down=A,0.31:tap=R2,0.32:up=A"
replay("in", q(.1) + roll + sv(.4, "edited") + q(.5), "next")
assert full("next") == [(t, 12, 61, v * 11 // 10) for t, v in notes("half")], full("next")
replay("edited", "".join(q(t / 10) for t in range(1, 7)), "edited-off")
assert full("edited-off") == [(t, 12, 61, v * 11 // 10) for t, v in played], full("edited-off")

replay("in", q(.1) + ",0.15:tab=1,0.2:down=SELECT,0.21:tap=RIGHT,0.22:up=SELECT"
       + "".join(q(t / 10) for t in range(3, 9)), "moved")
assert notes("moved") == [(t + 24, v) for t, v in notes("q16")], notes("moved")

# The scheduler must play the effective notes, never the hidden baseline.
def render(name):
    wav = f"{A}/{name}.wav"
    subprocess.run([BIN], env=dict(env, D4A_SCRIPT=f"0:load={A}/{name}.d4a,0.1:play",
                                   D4A_WAV=wav), capture_output=True, check=True)
    with open(wav, "rb") as f:
        return f.read()

with open(A + "/half.d4a") as src, open(A + "/baked.d4a", "w") as dst:
    dst.writelines(l for l in src if not l.startswith("nq "))
original = render("in")
assert render("half") == render("baked") != original
assert render("restored") == original
print("quantise: OK, strength, humanise, OFF after reload, edit/load isolation, playback and undo")
