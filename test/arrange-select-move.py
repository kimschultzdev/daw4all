#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""ARRANGE active clip selection, d-pad movement, toggle-off, and SELECT resize."""
import os, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = "build/test-arrange-select-move"
A = os.path.abspath(D)
os.makedirs(D, exist_ok=True)
env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="2", D4A_DATA=D)
script = (
    "0:new,0:tap=A,0.1:tap=A,0.2:tap=RIGHT,0.25:tap=DOWN,0.3:save=" + A + "/moved.d4a"
    + ",0.4:tap=A,0.5:tap=LEFT,0.6:save=" + A + "/unselected.d4a"
    + ",0.7:tap=RIGHT,0.75:tap=A,0.8:down=SELECT,0.81:tap=RIGHT,0.82:up=SELECT,0.9:save=" + A + "/resized.d4a"
)
subprocess.run([BIN], env=dict(env, D4A_SCRIPT=script), capture_output=True, text=True, check=True)

def clips(name):
    return [tuple(map(int, line.split()[1:6])) for line in open(os.path.join(D, name)) if line.startswith("clip ")]

moved, unselected, resized = clips("moved.d4a"), clips("unselected.d4a"), clips("resized.d4a")
assert len(moved) == 1 and moved[0][1] == 1 and moved[0][3] == 384, moved
assert unselected == moved, (moved, unselected)
assert len(resized) == 1 and resized[0][3] == 384 and resized[0][4] == 768, resized
print("ARRANGE clip selection: A toggle, d-pad move, SELECT+left/right resize OK")
