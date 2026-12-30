#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.25 MIX: DUCK pulls a channel down while the source plays; EQ MID at 64 changes nothing,
turned up it adds level; songs from before 1.25 load with EQ MID flat (64)."""
from array import array
import math, os, subprocess, sys, wave

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = os.path.abspath("build/test-duck")
os.makedirs(D, exist_ok=True)

def render(extra, name):
    wav = os.path.join(D, name + ".wav")
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="1", D4A_SECONDS="4", D4A_DATA=D, D4A_WAV=wav,
               D4A_SCRIPT="0:demo,0:master=100/0" + extra + ",0.1:locate=0,0.1:play,3.9:save=" + D + "/" + name + ".d4a")
    subprocess.run([BIN], env=env, capture_output=True, check=True)
    with wave.open(wav) as w:
        pcm = array("h", w.readframes(w.getnframes()))
    if sys.byteorder != "little": pcm.byteswap()
    return math.sqrt(sum(x * x for x in pcm[::7]) / max(1, len(pcm[::7])))

solo = "".join(",0:param=%d/20/0" % t for t in range(7))   # only AUDIO (channel 8) sounds for the EQ checks
flat = render(solo, "flat")
mid = render(solo + ",0:param=7/%d/64" % 32, "mid64")          # EQ MID of BASS at 64 (flat)
boost = render(solo + ",0:param=7/%d/127" % 32, "mid127")
quiet = ",0:param=0/20/25"                                      # the source, SUB, almost silent: DUCK follows its rhythm, not its level
full = render(quiet, "full")
duck = render(quiet + "".join(",0:param=%d/33/127" % t for t in range(1, 8)), "duck")
assert abs(mid - flat) < flat * 0.002, (flat, mid)
assert boost > flat * 1.2, (flat, boost)
assert duck < full * 0.75, (full, duck)
tp = [l for l in open(os.path.join(D, "duck.d4a")) if l.startswith("tp 7 ")][0].split()
assert tp[2 + 32] == "64" and tp[2 + 33] == "127", tp[-4:]
print("duck / eq mid: OK, EQ MID +12 dB: %.0f -> %.0f, DUCK on 7 channels: %.0f -> %.0f" % (flat, boost, full, duck))
