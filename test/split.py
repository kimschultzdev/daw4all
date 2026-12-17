#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.25 split at the playhead (hold A + L3 in ARRANGE).
1. Every MIDI clip of the demo is cut where the playhead stands (bar 2.5, on a 1/16):
   the song holds one more clip per cut channel and every note keeps its song time and
   pitch; a note across the cut ends at the cut.
2. A cut with the playhead outside any clip changes nothing.
3. Undo brings back the uncut song."""
import os, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = "build/test-split"
A = os.path.abspath(D)
os.makedirs(D, exist_ok=True)

def run(script):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="1", D4A_SECONDS="2", D4A_DATA=D, D4A_SCRIPT=script)
    return subprocess.run([BIN], env=env, capture_output=True, text=True).stdout

def song(path):
    clips, notes, clip = [], [], None
    for line in open(os.path.join(D, path)):
        w = line.split()
        if not w: continue
        if w[0] == "clip":
            clip = (int(w[2]), int(w[3]), int(w[4]), int(w[5])); clips.append(clip)
        if w[0] == "n" and clip and clip[1] == 0:
            t, l, p = map(int, w[1:4])
            if t < clip[3]: notes.append((clip[0], clip[2] + t, min(l, clip[3] - t), p))
    return clips, sorted(notes)

cut_tick = 384 + 192    # bar 2, beat 3
split_all = "".join(",0.%d:track=%d,0.%d:down=A,0.%d:tap=L3,0.%d:up=A" % (30 + 4 * t, t, 31 + 4 * t, 32 + 4 * t, 33 + 4 * t) for t in range(8))
run("0:demo,0:locate=1.5,0.1:save=" + A + "/a.d4a" + split_all + ",0.9:save=" + A + "/b.d4a,1.0:tap=SELECT,1.0:down=SELECT,1.05:tap=Y,1.1:up=SELECT,1.2:save=" + A + "/c.d4a")
ca, na = song("a.d4a"); cb, nb = song("b.d4a")
crossing = [n for n in na if n[1] < cut_tick < n[1] + n[2] and any(c[0] == n[0] and c[1] == 0 and c[2] < cut_tick < c[2] + c[3] for c in ca)]
cut_ch = {c[0] for c in ca if c[2] < cut_tick < c[2] + c[3]}
assert cut_ch, "the demo has clips across bar 2.5"
assert len(cb) == len(ca) + len(cut_ch), (len(ca), len(cb), cut_ch)
exp = sorted((ch, t, (cut_tick - t) if (ch, t, l, p) in crossing else l, p) for ch, t, l, p in na)
assert nb == exp, [x for x in exp if x not in nb][:5]
assert any(c[2] == cut_tick for c in cb), "a clip starts at the cut"
# undo (one step per cut: undo all of them)
undo = "".join(",1.%d:down=SELECT,1.%d:tap=Y,1.%d:up=SELECT" % (10 + 3 * i, 11 + 3 * i, 12 + 3 * i) for i in range(8))
run("0:demo,0:locate=1.5" + split_all + undo + ",1.5:save=" + A + "/c.d4a")
assert song("c.d4a") == (ca, na), "undo"
# playhead outside any clip: nothing changes
run("0:demo,0:locate=200,0.1:save=" + A + "/d.d4a,0.3:track=0,0.31:down=A,0.32:tap=L3,0.33:up=A,0.5:save=" + A + "/e.d4a")
assert song("d.d4a") == song("e.d4a")
print("split: OK, %d channels cut at 2.3, %d notes kept (%d shortened), undo, no clip = no change" % (len(cut_ch), len(nb), len(crossing)))
