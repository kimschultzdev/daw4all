#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""SELECT + D-pad slides every MIDI note without changing the Arrangement clip bounds."""
import os
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(__file__))

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = os.path.abspath("build/test-roll-clip-slide")
os.makedirs(D, exist_ok=True)
A = D
base_env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="1", D4A_DATA=D)

subprocess.run([BIN], env=dict(base_env, D4A_SCRIPT="0:new,0.1:save=" + A + "/empty.d4a"), capture_output=True, check=True)
head = []
with open(A + "/empty.d4a") as f:
    for line in f:
        if line.startswith("end"):
            break
        head.append(line.rstrip("\n"))
original = [(0, 12, 60, 90), (48, 24, 64, 100), (96, 12, 67, 110), (420, 24, 62, 80)]
with open(A + "/in.d4a", "w") as f:
    f.write("\n".join(head + ["clip 0 0 0 0 384 -1", "lanes 0 0"] +
                     ["n %d %d %d %d" % n for n in original] + ["end"]) + "\n")

def run(script, **env):
    run_env = dict(base_env, D4A_RES="720x720", D4A_SECONDS="1", D4A_SCRIPT=script)
    run_env.update(env)
    return subprocess.run([BIN], env=run_env, capture_output=True, check=True)

def notes(name):
    with open(A + "/" + name + ".d4a") as f:
        return sorted(tuple(map(int, l.split()[1:5])) for l in f if l.startswith("n "))

def clip_len(name):
    with open(A + "/" + name + ".d4a") as f:
        return next(tuple(map(int, l.split()[1:6])) for l in f if l.startswith("clip "))[4]

held_tap = lambda t, button: ",%.2f:down=SELECT,%.2f:tap=%s,%.2f:up=SELECT" % (t, t + .01, button, t + .02)
sv = lambda t, name: ",%.2f:save=%s/%s.d4a" % (t, A, name)
script = ("0:load=" + A + "/in.d4a,0:track=0,0:bar=0,0:clip=0,0:cell=0.60,0.05:tab=1,0.08:shot=" + A + "/roll-default.png" +
          ",0.10:down=SELECT,0.11:stick=0.1000,0.55:shot=" + A + "/roll-zoomed.png,0.56:stick=0.0,0.57:up=SELECT" +
          held_tap(.60, "RIGHT") + sv(.65, "right") +
          held_tap(.70, "LEFT") + sv(.75, "left"))
run(script)
def check_shot(shot):
    with open(A + "/" + shot, "rb") as f:
        png = f.read()
    assert png[:8] == b"\x89PNG\r\n\x1a\n" and struct.unpack(">II", png[16:24]) == (720, 720), "native ROLL screenshot is missing or not 720x720"

check_shot("roll-default.png")
check_shot("roll-zoomed.png")
with open(A + "/roll-default.png", "rb") as f:
    before = f.read()
with open(A + "/roll-zoomed.png", "rb") as f:
    after = f.read()
assert before != after, "SELECT + left stick did not change the native ROLL view"
assert notes("right") == [(t + 24, length, pitch, velocity) for t, length, pitch, velocity in original], notes("right")
assert clip_len("right") == 384, clip_len("right")
assert notes("left") == original, notes("left")
assert clip_len("left") == 384, clip_len("left")
# Per-clip playback region is serialized separately from Arrangement bounds.
with open(A + "/in.d4a", "r") as f:
    source = f.read().replace("clip 0 0 0 0 384 -1", "clip 0 0 0 0 384 -1\nregion 0 96 192")
with open(A + "/region-in.d4a", "w") as f:
    f.write(source)
run("0:load=" + A + "/region-in.d4a,0.1:save=" + A + "/region-out.d4a")
with open(A + "/region-out.d4a") as f:
    saved = f.read()
assert "clip 0 0 0 0 192 -1" in saved, "Arrangement clip length did not follow the loaded PLAY WINDOW"
assert "region 0 96 192" in saved, "per-clip playback window did not survive save/load"
# A full-length window slides right across retained source notes without shrinking first.
run("0:load=" + A + "/in.d4a,0:clip=0,0:tab=1,0.05:down=SELECT,0.10:stick=2.1000,0.90:shot=" + A + "/roll-full-window-right.png,0.92:stick=2.0,0.94:up=SELECT,0.98:save=" + A + "/full-window-right.d4a")
with open(A + "/full-window-right.d4a") as f:
    full_right = f.read()
full_region = next((tuple(map(int, l.split()[1:4])) for l in full_right.splitlines() if l.startswith("region ")), (0, 0, 384))
assert full_region[1] > 0 and full_region[2] == 384, full_region
assert "clip 0 0 0 0 384 -1" in full_right, "sliding a full-size source window changed its timeline length"
# Right-stick X uses Arrangement-loop-sized bar steps so long saved tails are reachable.
long_source = A + "/long-source.d4a"
with open(long_source, "w") as f:
    f.write("\n".join(head + ["clip 0 0 0 0 384 -1", "lanes 0 0", "n 0 24 60 90", "n 1536 60 64 100", "end"]) + "\n")
run("0:load=" + long_source + ",0:clip=0,0:tab=1,0.05:down=SELECT,0.10:stick=2.1000,1.50:stick=2.0,1.52:up=SELECT,1.55:save=" + A + "/long-source-scrolled.d4a", D4A_SECONDS="2")
with open(A + "/long-source-scrolled.d4a") as f:
    long_saved = f.read()
long_region = next(tuple(map(int, l.split()[1:4])) for l in long_saved.splitlines() if l.startswith("region "))
assert long_region[1] >= 384, "right-stick X is too slow to reach retained notes across the source: %r" % (long_region,)
assert "n 1536 60 64 100" in long_saved, "scrolling discarded the retained tail note"
# SELECT + right-stick Y shortens the active window; X moves it without changing clip bounds.
run("0:load=" + A + "/in.d4a,0:clip=0,0:tab=1,0.05:down=SELECT,0.10:stick=3.1000,0.48:stick=3.0,0.50:stick=2.1000,0.90:shot=" + A + "/roll-region.png,0.92:stick=2.0,0.94:up=SELECT,0.98:save=" + A + "/stick-region.d4a")
check_shot("roll-region.png")
with open(A + "/stick-region.d4a") as f:
    stick_saved = f.read()
region = next(tuple(map(int, l.split()[1:4])) for l in stick_saved.splitlines() if l.startswith("region "))
assert f"clip 0 0 0 0 {region[2]} -1" in stick_saved, "Arrangement clip length did not follow the PLAY WINDOW length"
assert region[0] == 0 and region[1] > 0 and region[2] < 384, region
assert clip_len("stick-region") == region[2], "Arrangement clip length did not follow the PLAY WINDOW length"
assert "source 0 444" in stick_saved, "full retained MIDI source extent was not persisted"
assert sorted(tuple(map(int, l.split()[1:5])) for l in stick_saved.splitlines() if l.startswith("n ")) == original, "resizing the PLAY WINDOW changed source notes"
# Scheduler must honor the region while retaining the inaudible MIDI data in the saved clip.
playback = run("0:load=" + A + "/region-in.d4a,0:play", D4A_NOTELOG="1")
logged = [l for l in playback.stderr.decode(errors="replace").splitlines() if l.startswith("notelog clip")]
assert logged and all(0 <= float(l.split()[3]) < 192 for l in logged), logged
assert any(int(l.split()[4]) == 67 for l in logged), logged
print("ROLL SELECT slide/region: note slide, right-stick bounds, persistence, and playback gate verified")
