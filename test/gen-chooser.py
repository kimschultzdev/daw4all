#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""GEN's visible engine chooser skips the legacy SONG mode and normalizes hidden focus when off."""
import os
import subprocess
import sys
from pathlib import Path

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
OUT = Path("build/test-gen-chooser")
OUT.mkdir(parents=True, exist_ok=True)

def run(script, filename):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="1",
               D4A_DATA=str(OUT / "data"), D4A_SCRIPT=script + ",0:save=" + str(OUT / filename))
    subprocess.run([BIN], env=env, capture_output=True, text=True, check=True)
    rows = [line.split() for line in (OUT / filename).read_text().splitlines() if line.startswith("gen ")]
    return int(next(row[2] for row in rows if row[1] == "0"))

# Seed a hidden row while OFF. The first right action must target ENGINE, then skip SONG.
assert run("0:new,0:tab=3,0:genrow=2.7," + ",".join(["0:act=RIGHT"] * 5), "forward.d4a") == 6
# Seven right steps cover six visible engines plus OFF; then left wraps OFF to DRUMMER.
assert run("0:new,0:tab=3,0:genrow=0.0," + ",".join(["0:act=RIGHT"] * 7 + ["0:act=LEFT"]), "wrap.d4a") == 7
print("GEN chooser: OK, hidden focus normalizes to ENGINE; SONG is skipped; off/wrap works")
