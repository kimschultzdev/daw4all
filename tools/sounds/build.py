# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""build.py [NAME ...] : makes the instruments (all of them, or those named) and index.txt.
Use --revoice [NAME ...] on an existing public bank for an offline rebuild that leaves replays alone.
"""
import glob, json, sys, traceback
from concurrent.futures import ProcessPoolExecutor
from recorded import *
import fetch, made
from voicing import voice
CATS = ["PIANO", "ORGAN", "STRINGS", "BRASS", "WINDS", "GUITAR", "MALLETS", "BASS", "CHORDS", "VOICE", "LOOPS", "FX"]
def cat(n): return T[n][0] if n in T else SPLIT[n][0] if n in SPLIT else made.M[n][0]
def names():
    import breaks
    return sorted([*T, *SPLIT, *made.M], key=lambda n: (CATS.index(cat(n)), n not in breaks.FIRST))
def instrument(n):
    if n in made.M: I = made.M[n][1]()
    elif n in T: c, src, want, info, k = T[n]; I = recorded(n, c, info, {p: fetch.path(src, p) for p in fetch.wanted(src, want)}, voice=voice, **k)
    else:
        c, info, k, parts = SPLIT[n]; I = Inst(n, c, info, k.get("p"))
        for src, want, lo, hi in parts: J = recorded(n, c, info, {p: fetch.path(src, p) for p in fetch.wanted(src, want)}, lo=lo, hi=hi, voice=voice, **k); I.z += J.z; I.notes += J.notes; I.p = J.p
        I.spread()
    I.home = HOME.get(n, 0)
    return I

def build(n):
    I = instrument(n); os.makedirs(os.path.join(WORK, "index"), exist_ok=True); s = I.write(); open(os.path.join(WORK, "index", I.file() + ".txt"), "w").write(s); r = sorted({z["root"] for z in I.z}); return n, f"{len(I.z):3d} recordings, roots {r[0]}-{r[-1]}, {I.bytes / 1e6:5.1f} MB", I.notes
def safe(n):
    try: return build(n)
    except Exception: return n, "FAILED", [traceback.format_exc()[-700:]]
if __name__ == "__main__" and sys.argv[1:2] == ["--revoice"]:
    from revoice import update
    update(sys.argv[2:], instrument)
elif __name__ == "__main__":
    import breaks
    want = sys.argv[1:] or names(); bad = 0
    with ProcessPoolExecutor(4) as ex:
        for n, s, notes in ex.map(safe, want): print(f"{cat(n):8s} {n:18s} {s}"); bad += s == "FAILED"; [print("           ", q) for q in notes]
    trims = json.load(open(os.path.join(HERE, "trim.json"))) if os.path.exists(os.path.join(HERE, "trim.json")) else {}
    with open(os.path.join(OUT, "index.txt"), "w") as f:
        f.write("# written by tools/sounds/build.py; src/sounds.c says what the lines mean\n"); last = None; count = 0
        for n in names():
            p = os.path.join(WORK, "index", Inst(n, "", "").file() + ".txt")
            if not os.path.exists(p): print("not built yet:", n); continue
            if cat(n) != last: last = cat(n); f.write(f"cat {last}\n")
            s = open(p).read().split("\n", 1); a = s[0].split("|"); a[2] = str(trims.get(n, 0)); f.write("|".join(a) + "\n" + s[1]); count += 1
    keep = {Inst(n, "", "").file() + ".flac" for n in names()}; stray = [os.path.basename(g) for g in glob.glob(OUT + "/*.flac") if os.path.basename(g) not in keep]
    print(count, "instruments,", sum(os.path.getsize(g) for g in glob.glob(OUT + "/*.flac")) // 1000000, "MB of FLAC", ("| not in the list: " + ", ".join(stray)) if stray else ""); sys.exit(bad > 0)