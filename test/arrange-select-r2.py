#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later
"""ARRANGE leaves SELECT+R2 unassigned and keeps SELECT-layer toast feedback visible."""
import os, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = os.path.abspath("build/test-arrange-select-r2")
os.makedirs(D, exist_ok=True)

def run(script):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="1", D4A_DATA=D, D4A_SCRIPT=script)
    subprocess.run([BIN], env=env, capture_output=True, text=True, check=True)

run("0:new,0:down=SELECT,0.1:tap=R2,0.2:up=SELECT,0.3:save=" + D + "/unmapped.d4a")
loop = next(line for line in open(D + "/unmapped.d4a") if line.startswith("loop "))
assert loop.rstrip().endswith(" 0"), "default SELECT+R2 still entered loop edit: " + loop

run("0:new,0:down=SELECT,0.1:shot=" + D + "/without-toast.png,0.2:toast=quantised,0.3:shot=" + D + "/with-toast.png")
without = open(D + "/without-toast.png", "rb").read()
with_toast = open(D + "/with-toast.png", "rb").read()
assert without != with_toast, "toast feedback is not visible while SELECT LAYER is held"

run("0:new,0:tab=1,0:down=SELECT,0.1:shot=" + D + "/roll-without-toast.png,0.2:toast=quantised,0.3:shot=" + D + "/roll-with-toast.png")
without = open(D + "/roll-without-toast.png", "rb").read()
with_toast = open(D + "/roll-with-toast.png", "rb").read()
assert without != with_toast, "toast feedback is not visible while ROLL SELECT LAYER is held"
print("ARRANGE SELECT+R2 unassigned; toast feedback visible over held ARRANGE and ROLL SELECT LAYERS")
