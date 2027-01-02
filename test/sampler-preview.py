#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""Stepping through the SAMPLER's presets, with real button taps.
LENGTH: a preview lasts long enough to know the instrument (it was a third of a second), and it ends.
NAME:   from the moment the next name is shown the last sound is silent, also while the next one is still being read.
KEY:    the key of a preview lies inside what was recorded.
LATE:   read in the background as on a real device, the preset you stop at sounds, however fast you got there."""
import array, os, shutil, subprocess, sys, wave
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "build/daw4all.host"); LIB = ROOT / "port/daw4all/sounds"
D = ROOT / "build/test-sampler-preview"; shutil.rmtree(D, ignore_errors=True); D.mkdir(parents=True)
def run(tag, script, secs, lib=LIB, **env):
    d = D / tag; d.mkdir(); w = d / "a.wav"
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(d), D4A_WAV=str(w), D4A_SOUNDS=str(lib), D4A_SCRIPT=script, **env))
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-800:]
    with wave.open(str(w)) as f: return array.array("h", f.readframes(f.getnframes()))
def rms(x, a, b): s = x[int(a * 44100) * 2:int(b * 44100) * 2]; return (sum(v * v for v in s) / max(1, len(s))) ** .5
L, c, k = [], 0, 0
for l in (LIB / "index.txt").read_text().splitlines():
    if l.startswith("cat "): c += 1; k = 0; cat = l[4:]
    elif l.startswith("i "): f, n, *_ = l[2:].split("|"); L.append(dict(name=n, file=f, cat=cat, at=f"3/{c}/{k}", home=36 if cat == "BASS" else 60, roots=[])); k += 1
    elif l.startswith("k "): L[-1]["home"] = int(l[2:])
    elif l.startswith("z "): L[-1]["roots"].append(int(l.split()[3]))
OPEN = "0:tab=2,0.02:param=0/22/0,0.02:param=0/23/0,0.05:syn=1.0,"
first = lambda n: next(i for i, q in enumerate(L) if q["name"] == n)

# KEY
bad = [(q["name"], q["home"], min(q["roots"]), max(q["roots"])) for q in L if q["cat"] not in ("LOOPS", "FX", "VOICE") and not min(q["roots"]) - 2 <= q["home"] <= max(q["roots"]) + 2]
assert not bad, bad
# LENGTH: one tap to each of these
for n in ("CONCERT PIANO", "SOLO VIOLIN", "TROMBONE", "CLASSICAL GUITAR", "GLOCKENSPIEL", "SYNTH CHOIR"):
    i = first(n); x = run("len" + str(i), f"0:new,0:track=0,0:sound={L[i - 1]['at']},{OPEN}0.8:tap=RIGHT,1:tap=Y", 8); top = max(rms(x, 1 + t / 10, 1.1 + t / 10) for t in range(15))
    assert top > 60, (n, "no preview", top)
    assert rms(x, 2, 2.3) > top * .04, (n, "the preview is over after a second", rms(x, 2, 2.3), top)
    assert rms(x, 6.5, 7.5) < top * .02, (n, "the preview does not end", rms(x, 6.5, 7.5), top)
# NAME: the next one cannot be read (here: its file is gone), so whatever sounds after the tap is the last one
i = first("CLARINET"); lib = D / "lib"; lib.mkdir()
for f in LIB.iterdir(): (lib / f.name).symlink_to(f) if f.stem != L[i + 1]["file"] else None
x = run("name", f"0:new,0:track=0,0:sound={L[i - 1]['at']},{OPEN}0.8:tap=RIGHT,1:tap=Y,1.8:tap=RIGHT,1.9:tap=Y", 4, lib)
assert rms(x, 1.5, 1.75) > 60 and rms(x, 2.0, 2.2) < rms(x, 1.5, 1.75) * .03, ("the last sound rings under the next name", rms(x, 1.5, 1.75), rms(x, 2.0, 2.2))
# LATE
i = first("FRENCH HORN"); steps = ",".join(f"{1 + j * .1:.1f}:tap=RIGHT" for j in range(5)) + ",1.6:tap=Y"; x = run("late", f"0:new,0:track=0,0:sound={L[i]['at']},{OPEN}{steps}", 90, D4A_SOUNDLATE="1")
assert max(rms(x, t, t + 1) for t in range(1, 89)) > 60, "Y was not heard after fast steps"
print("SAMPLER PREVIEW OK: long enough, never under the wrong name, inside the recorded range")
