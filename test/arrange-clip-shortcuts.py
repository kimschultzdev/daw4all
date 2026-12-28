#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later
"""ARRANGE plain copy/paste and SELECT split/crop shortcuts act on the selected clip."""
import os, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = os.path.abspath("build/test-arrange-clip-shortcuts")
os.makedirs(D, exist_ok=True)

def run(script):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="2", D4A_DATA=D, D4A_SCRIPT=script)
    subprocess.run([BIN], env=env, capture_output=True, text=True, check=True)

def lane(name):
    line = next(line for line in open(D + "/" + name + ".d4a") if line.startswith("lane 0 "))
    return bytes.fromhex(line.split()[2]).ljust(256, b"\xff")

def make_song():
    run("0:new,0.1:save=" + D + "/empty.d4a")
    out = []
    for line in open(D + "/empty.d4a"):
        if line.startswith("end"):
            out += ["clip 0 0 0 0 1536 -1", "lanes 0 0", "lane 0 " + "".join("%02x" % (i % 128) for i in range(256))]
            out += ["n %d 48 %d 90" % (t, p) for t, p in ((0, 60), (384, 62), (768, 64), (1152, 65))]
            out.append("end")
            break
        if line.startswith("loop "):
            line = "loop 384 768 1\n"
        out.append(line.rstrip("\n"))
    open(D + "/input.d4a", "w").write("\n".join(out) + "\n")

def state(name):
    clips, notes, current = [], [], None
    for line in open(D + "/" + name + ".d4a"):
        w = line.split()
        if not w: continue
        if w[0] == "clip":
            current = (int(w[2]), int(w[3]), int(w[4]), int(w[5]))
            clips.append(current)
        elif w[0] == "n" and current is not None:
            notes.append((current[0], int(w[1]), int(w[2]), int(w[3])))
    return clips, sorted(notes)

make_song()
run("0:load=" + D + "/input.d4a,0:track=0,0:bar=0,0.1:tap=L2,0.2:bar=4,0.3:tap=R2,0.4:save=" + D + "/copy-paste.d4a")
clips, _ = state("copy-paste")
assert len(clips) == 2 and clips[0][1:] == (0, 0, 1536) and clips[1][1:] == (0, 1536, 1536), clips

run("0:load=" + D + "/input.d4a,0:track=0,0:bar=0,0:tap=A,0:locate=2,0.1:down=SELECT,0.11:tap=L1,0.12:up=SELECT,0.2:save=" + D + "/split.d4a,0.3:down=SELECT,0.31:tap=Y,0.32:up=SELECT,0.4:save=" + D + "/split-undo.d4a")
clips, _ = state("split")
assert [(c[1], c[2], c[3]) for c in clips] == [(0, 0, 768), (0, 768, 768)], clips
assert state("split-undo") == state("input"), "split undo did not restore the selected clip"

run("0:load=" + D + "/input.d4a,0:track=0,0:bar=0,0:tap=A,0.1:down=SELECT,0.11:tap=R1,0.12:up=SELECT,0.2:save=" + D + "/crop.d4a,0.3:down=SELECT,0.31:tap=Y,0.32:up=SELECT,0.4:save=" + D + "/crop-undo.d4a")
clips, notes = state("crop")
assert [(c[1], c[2], c[3]) for c in clips] == [(0, 384, 768)], clips
assert [n[1] for n in notes] == [0, 384], notes
assert lane("crop") == bytes(list(range(16, 48)) + [255] * 224), lane("crop")
assert state("crop-undo") == state("input") and lane("crop-undo") == lane("input"), "crop undo did not restore the selected clip and automation"
print("ARRANGE: plain L2/R2 copy/paste; SELECT+L1 split; SELECT+R1 crop; both undo")
