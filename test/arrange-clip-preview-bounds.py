#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""Notes retained beyond a shortened clip must not paint into Arrangement."""
import os
import subprocess
import sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = os.path.abspath("build/test-arrange-clip-preview-bounds")
os.makedirs(D, exist_ok=True)
env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="1",
           D4A_DATA=D, D4A_SCRIPT="0:new,0.1:save=" + D + "/empty.d4a")
subprocess.run([BIN], env=env, capture_output=True, check=True)
with open(D + "/empty.d4a") as f:
    header = []
    for line in f:
        if line.startswith("end"):
            break
        header.append(line.rstrip("\n"))

def shot(name, overflow, region=None):
    rows = header + ["clip 0 0 0 0 384 -1", "lanes 0 0"]
    if region is not None:
        rows.append("region 0 %d %d" % region)
    rows += ["n 0 24 60 100", "n 96 24 64 100", "n 336 24 67 100"]
    if overflow:
        rows.append("n 384 96 60 100")
    rows.append("end")
    path = D + "/" + name + ".d4a"
    image = D + "/" + name + ".png"
    with open(path, "w") as f:
        f.write("\n".join(rows) + "\n")
    script = "0:load=" + path + ",0.2:shot=" + image + ",0.3:quit"
    subprocess.run([BIN], env=dict(env, D4A_RES="720x720", D4A_SCRIPT=script), capture_output=True, check=True)
    with open(image, "rb") as f:
        return f.read()

baseline = shot("short", False)
with_extra_outside_clip = shot("overflow", True)
with_play_window = shot("play-window", False, (96, 192))
assert baseline == with_extra_outside_clip, "retained MIDI notes paint beyond their Arrangement clip boundary"
assert baseline != with_play_window, "Arrangement clip preview does not reflect the ROLL PLAY WINDOW"
print("ARRANGE MIDI preview stays inside its clip boundary and follows the ROLL PLAY WINDOW")
