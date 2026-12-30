#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.25 sample4all pads with their own settings.
A CLUB KIT channel plays a kick, then a closed hat. In THIS PAD mode (SYNTH, A on the
KNOBS EDIT cell) the KICK pad's GAIN is turned to 0 with the stick:
1. the kick is silent, the hat is unchanged (the hat follows the channel);
2. the song file keeps it as a `sapad` line and it loads back;
3. RESET PAD brings the kick back."""
import os, struct, subprocess, sys, math

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = os.path.abspath("build/test-pads"); os.makedirs(D, exist_ok=True)

def run(script, wav):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="3", D4A_DATA=D, D4A_WAV=os.path.join(D, wav), D4A_SCRIPT=script)
    subprocess.run([BIN], env=env, capture_output=True, text=True)
    d = open(os.path.join(D, wav), "rb").read()
    i = d.index(b"data"); n = struct.unpack("<I", d[i + 4:i + 8])[0]
    pcm = struct.unpack("<%dh" % (n // 2), d[i + 8:i + 8 + n])
    return pcm[0::2]

def rms(x, a, b, rate=48000):
    s = x[int(a * rate):int(b * rate)]
    return math.sqrt(sum(v * v for v in s) / max(1, len(s)))

kit = "0:new,0:track=0,0:tab=2,0.05:plug=8/0"
play = ",1.0:noteon=36,2.0:noteon=42"
pick_kick = ",0.2:pad=5"                                                     # KICK
# SYNTH page: down to the panels, KNOBS EDIT cell = this pad only, then TONE / LEVEL: the left stick up / down is GAIN
only = ",0.3:tap=DOWN,0.32:tap=DOWN,0.34:tap=DOWN,0.36:tap=DOWN,0.4:tap=A"
gain_down = ",0.42:tap=UP,0.44:tap=RIGHT,0.46:stick=1.1000,0.9:stick=1.0"
base = run(kit + play, "base.wav")
mut = run(kit + pick_kick + only + gain_down + ",0.95:save=" + D + "/p.d4a" + play, "mut.wav")
rate = 48000 if len(base) > 135000 else 44100
k0, k1 = rms(base, 1.0, 1.3, rate), rms(mut, 1.0, 1.3, rate)
h0, h1 = rms(base, 2.0, 2.1, rate), rms(mut, 2.0, 2.1, rate)
assert k0 > 300, k0
assert k1 < k0 * 0.02, (k0, k1)
assert abs(h1 - h0) < h0 * 0.02 + 5, (h0, h1)
lines = [l for l in open(D + "/p.d4a") if l.startswith("sapad")]
assert "sapad 0 5 5 0\n" in lines, lines
back = run("0:load=" + D + "/p.d4a,0.05:track=0" + play, "load.wav")
assert rms(back, 1.0, 1.3, rate) < k0 * 0.02, "loaded pad setting"
reset = run("0:load=" + D + "/p.d4a,0.05:track=0,0.1:tab=2" + pick_kick + only + ",0.5:tap=RIGHT,0.55:tap=A" + play, "reset.wav")
assert rms(reset, 1.0, 1.3, rate) > k0 * 0.9, "RESET PAD"
print("pads: OK, KICK gain 0 on its own (kick %.0f -> %.0f, hat %.0f -> %.0f), saved, loaded, reset" % (k0, k1, h0, h1))
