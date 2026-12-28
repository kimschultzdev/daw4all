#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.25 song markers: hold A + R3 in ARRANGE adds one on the playhead's bar (named after the
one before it) or renames it; START + RIGHT jumps to the next marker; markers save, load
and undo."""
import os, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = "build/test-markers"
A = os.path.abspath(D)
os.makedirs(D, exist_ok=True)

def run(script):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="2", D4A_DATA=D, D4A_SCRIPT=script)
    subprocess.run([BIN], env=env, capture_output=True, text=True, check=True)

def marks(name):
    return [tuple(map(int, l.split()[1:3])) for l in open(os.path.join(D, name)) if l.startswith("mark ")]

mark = lambda t: ",%.2f:down=A,%.2f:tap=R3,%.2f:up=A" % (t, t + .01, t + .02)
run("0:new,0:locate=0" + mark(.1) + ",0.2:locate=4.2" + mark(.3) + mark(.4) + ",0.5:locate=8" + mark(.6)
    + ",0.7:locate=1,0.75:down=START,0.76:tap=RIGHT,0.77:up=START" + mark(.8)
    + ",1.0:save=" + A + "/a.d4a,1.04:down=SELECT,1.05:tap=Y,1.06:up=SELECT,1.08:save=" + A + "/c.d4a"
    + ",1.1:load=" + A + "/a.d4a,1.2:save=" + A + "/b.d4a"
    + ",1.3:down=SELECT,1.31:tap=Y,1.32:up=SELECT,1.4:save=" + A + "/isolated.d4a")
assert marks('isolated.d4a') == marks('a.d4a'), 'undo crossed project boundary'
want = [(0, 0), (1536, 3), (3072, 3)]       # INTRO, VERSE -> PRE -> CHORUS (after the jump), CHORUS
assert marks("a.d4a") == want, marks("a.d4a")
assert marks("b.d4a") == want, marks("b.d4a")
assert marks("c.d4a") == [(0, 0), (1536, 2), (3072, 3)], marks("c.d4a")
print("markers: OK, add / rename / jump / save / load / undo")
