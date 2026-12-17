#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.26 GEN PRINT plays back what GEN played. With song swing on (66 %) and the loop on, STEPS
runs two passes, PRINT, GEN off: every note the printed clip plays matches a note of the pass
before in pitch and time (+-1 tick). Before 1.26 the song's swing moved the printed off-beats a
second time, and a note held over the loop end printed 1 tick long."""
import os, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = os.path.abspath("build/test-genprint")
os.makedirs(D, exist_ok=True)
env = dict(os.environ, D4A_TEST="1", D4A_NOTELOG="1", D4A_SECONDS="26", D4A_DATA=D,
           D4A_SCRIPT="0:new,0:swing=66,0:gen=0/1/0,0:act=LOOP,0:play,16.1:print=0,16.2:gen=0/0/0,25.9:save=" + D + "/p.d4a")
log = subprocess.run([BIN], env=env, capture_output=True, text=True).stderr.splitlines()
L = [l.split() for l in log if l.startswith("notelog")]
LOOP = 1536

def passes(kind):
    P = [[]]
    for x in L:
        if x[1] != kind: continue
        t, n = float(x[3]) % LOOP, int(x[4])
        if P[-1] and t < P[-1][-1][0] - 100: P.append([])
        P[-1].append((t, n))
    return P

g, c = passes("gen"), passes("clip")
assert len(g) >= 2 and c and c[0], (len(g), len(c))
ref = g[1]
got = [(t, n) for p in c for t, n in p]
offbeat = [t for t, n in ref if round(t) % 48 == 24]
assert offbeat, "STEPS plays 1/16 off-beats"
bad = [y for y in got if not any(abs(x[0] - y[0]) <= 1 and x[1] == y[1] for x in ref)]
assert not bad, ("printed notes GEN did not play", bad[:8])
heard = {(round(t), n) for t, n in got}
lost = [x for x in ref if not any(abs(x[0] - h[0]) <= 1 and x[1] == h[1] for h in heard)]
assert not lost, ("GEN notes the print lost", lost[:8])
# MOODS holds long chords: those played across the loop end must print long, not 1 tick
env.update(D4A_SECONDS="18", D4A_NOTELOG="", D4A_SCRIPT="0:new,0:gen=0/4/0,0:act=LOOP,0:play,17:print=0,17.5:save=" + D + "/m.d4a")
del env["D4A_NOTELOG"]
subprocess.run([BIN], env=env, capture_output=True, check=True)
mn = [tuple(map(int, l.split()[1:3])) for l in open(os.path.join(D, "m.d4a")) if l.startswith("n ")]
late = [(t, ln) for t, ln in mn if t >= LOOP - 384]
assert late and all(ln > 24 for t, ln in late), late
print("gen print: OK, %d notes match the pass GEN played (swing 66 %%), long chords keep their length over the loop end" % len(ref))
