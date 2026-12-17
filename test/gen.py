#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.25 GEN fixes.
1. Hanging notes: four GEN channels on LITE switch engines while playing (in and out of
   a loop), then all stop following an engine. No LITE voice may still be held.
   (1.24 left 4 notes on: a note-off went to whichever engine fired last.)
2. PRINT takes only the most recent pass of the loop. A loop played with three engines
   in turn used to print all three on top of each other; now the clip holds no more notes
   than one pass of the last engine (printed twice in a row: same count)."""
import os, re, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"

def run(script, secs):
    env = dict(os.environ, D4A_TEST="1", D4A_SECONDS=str(secs), D4A_DATA="build/test-gen", D4A_SCRIPT=script)
    r = subprocess.run([BIN], env=env, capture_output=True, text=True)
    return r.stdout + r.stderr

out = run("0:new,0:engine=0,0:gen=0/1/0,0:gen=1/4/0,0:gen=2/7/0,0:gen=3/5/0,0:play,3:gen=1/2/0,4:gen=0/6/0,"
          "5:gen=2/4/0,6:act=LOOP,7:gen=3/1/0,8:gen=1/5/0,9:gen=0/4/0,10:gen=2/0/0,11:gen=1/0/0,11:gen=3/0/0,"
          "13:held,14:gen=0/0/0,16:held,17:stop,18:held", 19)
held = [int(x) for x in re.findall(r"test: held (\d+)", out)]
assert held == [0, 0, 0], held

out = run("0:new,0:gen=0/4/0,0:act=LOOP,0:play,6:gen=0/2/0,12:gen=0/6/0,20:print=0,24:print=0", 25)
n = [int(x) for x in re.findall(r"PRINT track 0 -> clip \d+, (\d+) notes", out)]
assert len(n) == 2 and 0 < n[0] < 60 and abs(n[0] - n[1]) <= n[0] // 4, n
print("gen: OK, no held notes after engine changes, PRINT keeps one pass (%d / %d notes)" % (n[0], n[1]))
