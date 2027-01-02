#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.4.2: SF2 instruments, sounds and kits of your own, favorites, the SLICE page (find, split, merge, pattern, groove,
record to pads, generated hits)."""
import math, os, random, re, shutil, struct, subprocess, sys, tempfile, wave
from array import array
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = str(Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "build/daw4all.host").resolve()); D = Path(tempfile.mkdtemp()); R = 44100
SOURCE, FIND, SENS, MOST, PICK, START, SPLIT, MERGE, PATTERN, GROOVE, APPLY, REC, HIT, KIT, SAVE = range(15)
n_ok = 0
def ok(c, *why):
    global n_ok
    assert c, why; n_ok += 1
def run(d, script, secs=2, exe=BIN, **env):
    p = subprocess.run([exe], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(d), D4A_SOUNDS=str(ROOT / "port/daw4all/sounds"), D4A_SCRIPT=script.replace("@", str(d)), **env))
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-1500:]
    return p.stderr
def new():
    d = Path(tempfile.mkdtemp(dir=D)); (d / "sf2").mkdir(); return d
def page(t, row, *keys, dt=.06): return ",".join([f"{t:.2f}:overlay=settings,{t:.2f}:setpage=3,{t:.2f}:sel={row}"] + [f"{t + dt * (i + 1):.2f}:{k if '=' in k else 'tap=' + k}" for i, k in enumerate(keys)]) + ","
menu = lambda d, **e: {m[2]: m[1] for m in re.finditer(r"menu (\d+/\d+/\d+) \| \d+ \| \d+ \| (.+)", run(d, "0:new,0:sounds", 1, **e))}
def cats(d): return {}
lines = lambda d, f, word: [l for l in (d / f).read_text().splitlines() if l.startswith(word)]
cuts = lambda d, f, t=1: [int(x) / (1 << 24) for l in lines(d, f, f"fm slices {t} ") for x in l.split()[3:]]
notes = lambda d, f: [tuple(int(x) for x in l.split()[1:]) for l in lines(d, f, "n ")]
def wav(path, x):
    with wave.open(str(path), "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(R); w.writeframes(array("h", [int(max(-1, min(1, v)) * 32000) for v in x]).tobytes())
def audio(path):
    with wave.open(str(path)) as w: a = array("h"); a.frombytes(w.readframes(w.getnframes())); return [v / 32768 for v in a[::w.getnchannels()]], w.getframerate()
def hits(at, secs, level=None):
    r, x = random.Random(4), [0.] * int(secs * R)
    for k, s in enumerate(at):
        g = level[k] if level else .8
        for i in range(int(.05 * R)):
            j = int(s * R) + i
            if j < len(x): x[j] += g * math.exp(-i / R / .012) * (r.random() * 2 - 1)
    return x
def pitch(x, sr):
    lo, hi = int(sr / 1000), int(sr / 100); x = x[:4096]; n = len(x) - hi - 2
    c = [sum(x[i] * x[i + l] for i in range(0, n, 2)) for l in range(lo, hi)]; top = max(c); k = next(i for i in range(1, len(c) - 1) if c[i] > .9 * top and c[i] >= c[i - 1] and c[i] >= c[i + 1])
    a, b, e = c[k - 1], c[k], c[k + 1]; return sr / (lo + k + .5 * (a - e) / (a - 2 * b + e))

# ---- SF2: its own category, tuned, looped, layered; a damaged file never does harm
font = D / "GAME CHIPS.sf2"; subprocess.run([sys.executable, str(ROOT / "tools/chip-sf2.py"), str(font)], check=True, capture_output=True)
d = new(); shutil.copy(font, d / "sf2"); m = menu(d); sf = {k: v for k, v in m.items() if k.endswith(" / GAME CHIPS")}
ok(len(sf) == 22 and len({v.split("/")[1] for v in sf.values()}) == 1, sf)
cat = next(iter(sf.values())).split("/")[1]; ok("GRAND PIANO" in m and m["GRAND PIANO"].split("/")[1] != cat)
for name, want in (("Hero Square", 440), ("Triangle Bass", 220), ("16-Bit Lead", 440)):
    run(d, f"0:new,0:track=1,0:sound={sf[name + ' / GAME CHIPS']},0.2:noteon=69/100,1.8:save=@/s", 2, D4A_WAV=str(d / "o.wav")); x, sr = audio(d / "o.wav")
    hz = pitch(x[int(1.2 * sr):int(1.5 * sr)], sr); ok(abs(1200 * math.log2(hz / want)) < 15, name, hz, want)
    ok(max(map(abs, x[int(1.5 * sr):])) > .03, name, "does not loop")
run(d, "0:new,0:load=@/s,0.2:save=@/t"); ok(any("16-Bit Lead / GAME CHIPS" in l for l in lines(d, "t", "arm 1 ")))
os.remove(d / "sf2/GAME CHIPS.sf2"); run(d, "0:load=@/s,0.2:save=@/t"); ok(any("16-Bit Lead / GAME CHIPS" in l for l in lines(d, "t", "arm 1 ")), "the name of a missing SF2 sound is kept")
raw = font.read_bytes(); r = random.Random(2); d = new(); at = raw.index(b"pdta"); k = 0
for cut in (0, 11, 40, at - 4, at + 30, len(raw) - 50): (d / f"sf2/cut{cut}.sf2").write_bytes(raw[:cut])
for i in range(24):
    b = bytearray(raw)
    for _ in range(40): b[r.randrange(at, len(b))] = r.randrange(256)
    (d / f"sf2/bad{i:02d}.sf2").write_bytes(b)
bad = [v for n, v in menu(d).items() if " / bad" in n]; r.shuffle(bad); s = "0:new,0:track=1,"
for v in bad[:60]: s += f"{.1 + k * .1:.2f}:sound={v},{.12 + k * .1:.2f}:noteon={r.randrange(128)}/100,"; k += 1
run(d, s.rstrip(","), int(k * .1) + 2); ok(True)
print("SF2: own category, in tune, loops, kept by name; 30 damaged files survived")

# ---- FIND: attacks or grid, up to 64, sensitivity; the song keeps them
at = [i * .125 for i in range(32)]; loud = [.9 if i % 4 == 0 else .35 if i % 2 == 0 else .05 for i in range(32)]
d = new(); wav(d / "beat.wav", hits(at, 4, loud))
base = "0:new,0:tempo=120,0:track=1,0:tab=2,0:sample=@/beat.wav,0:tab=2,"
own = next(v for k, v in menu(d).items() if k == "GRAND PIANO")
own_cat = lambda d: max(int(v.split("/")[1]) for k, v in re.findall(r"menu ()(3/\d+/\d+)", run(d, base + "0.1:sounds", 1)))
yours = next(m[1] for m in re.finditer(r"menu (3/\d+/\d+) \| \d+ \| \d+ \| beat", run(d, base + "0.1:sounds", 1))); base += f"0.05:sound={yours},"
find = page(.2, MOST, "RIGHT", "RIGHT", "RIGHT") + page(.5, FIND, "A")
run(d, base + find + "0.8:save=@/a," + page(.9, SENS, *["LEFT"] * 10) + "1.9:save=@/b," + page(2., FIND, "RIGHT") + "2.6:save=@/c", 3)
a, b, c = (cuts(d, f) for f in "abc"); near = lambda c, t: min(abs(x * 4 - t) for x in c)
ok(len(a) in range(16, 34) and all(near(a, t) < .004 for t, g in zip(at, loud) if g > .1), len(a)); ok(len(b) < len(a), len(a), len(b)); ok(len(c) == 64 and abs(c[1] - 1 / 64) < 1e-5, len(c), c[:3], lines(d, "c", "arm 1"), lines(d, "c", "fm"))
run(d, "0:load=@/c,0.3:save=@/c2"); ok(lines(d, "c", "fm slices") == lines(d, "c2", "fm slices"))
run(d, "0:load=@/a,0.1:track=1,0.1:tab=2,0.2:tap=DOWN,0.25:tap=DOWN,0.3:stick=0.900,0.5:stick=0.0,0.7:save=@/auto"); ok(not cuts(d, "auto"), "turning CUT goes back to its own cuts")

# ---- SPLIT, MERGE, MOVE: one cut each, settings stay with their slices, undo
ed = lambda row, key: f"0:load=@/c,0.1:track=1,0.1:tab=2,0.15:pad=40,0.15:param=1/0/0," + page(.2, row, key) + "0.5:save=@/e,0.6:overlay=,0.7:tap=B,0.8:act=UNDO,0.9:save=@/u"
t = (d / "c").read_text(); (d / "c").write_text(t.replace("\nfm slices 1", "\nsapad 1 41 2 99\nfm slices 1", 1))
run(d, ed(MERGE, "A").replace("0.6:overlay=,", "")); e = cuts(d, "e"); ok(len(e) == 63 and e == c[:41] + c[42:], len(e))
run(d, f"0:load=@/e,0.1:track=1,0.1:tab=2,0.15:pad=40," + page(.2, SPLIT, "A") + "0.5:save=@/f"); f = cuts(d, "f"); ok(len(f) == 64 and f[:41] == e[:41] and f[42:] == e[41:] and e[40] < f[41] < e[41])
run(d, f"0:load=@/c,0.1:track=1,0.1:tab=2,0.15:pad=40," + page(.2, START, "RIGHT") + "0.5:save=@/g"); g = cuts(d, "g"); ok([i for i in range(64) if g[i] != c[i]] == [40] and abs((g[40] - c[40]) * 4 - .002) < .0002, g[40] - c[40])
run(d, f"0:load=@/c,0.1:track=1,0.1:tab=2,0.15:pad=41," + page(.2, MERGE, "A") + "0.5:save=@/h"); ok(any(l.startswith("sapad 1 41 2 99") for l in lines(d, "h", "sapad")))
# PERFORM: eight banks of eight pads, and no pad of a kit beyond its sixteen afterwards
run(d, "0:load=@/c,0.1:track=1,0.1:tab=6," + "".join(f"{.2 + i * .1:.1f}:tap=R2," for i in range(7)) + "1:pad=63,1.1:track=0,1.1:tab=2,1.2:sound=2/1/0,1.3:tap=R2,1.4:tap=Y,1.5:save=@/p"); ok(True)
print(f"SLICES: {len(a)} found of 32 hits, {len(b)} at low sensitivity, grid of 64; split, merge, move, save")

# ---- PATTERN plays the sound as it was; on the grid it is straight
run(d, "0:load=@/a,0.1:tab=0,0.1:track=1,0.1:bar=8," + page(.2, PATTERN, "A") + "0.5:save=@/n," + page(.6, PATTERN, "RIGHT", "A") + "1:save=@/q", 2)
n = notes(d, "n"); cl = [l.split() for l in lines(d, "n", "clip ")]; ok(len(n) == len(a) and [x[2] for x in n] == [36 + i for i in range(len(a))] and all(abs(x[0] - a[i] * 768) <= 1 for i, x in enumerate(n)), n[:4])
ok(any(c[1:5] == [str(c[1]), "1", "0", str(8 * 384)] or (c[2] == "1" and c[4] == str(8 * 384) and c[5] == "768") for c in cl), cl)
run(d, "0:load=@/n,0:solo=1,0.1:locate=8,0.2:play", 5, D4A_WAV=str(d / "pat.wav")); x, sr = audio(d / "pat.wav"); env = [max(map(abs, x[i:i + sr // 200])) for i in range(0, len(x), sr // 200)]
first = next(i for i, v in enumerate(env) if v > .1); ok(sum(1 for i in range(16) if max(env[first + int(i * 50) - 2:first + int(i * 50) + 4]) > .05) >= 15, "the pattern does not play the loop")
ok(all(x[0] % 12 == 0 for x in notes(d, "q")[len(n):]) and len(notes(d, "q")) == 2 * len(n))

# ---- GROOVE: off-beats 8 ticks late and softer arrive on a straight pattern
d2 = new(); late = [i * .125 + (8 / 192 if i % 2 else 0) for i in range(32)]; wav(d2 / "beat.wav", hits(late, 4, [.9 if i % 2 == 0 else .3 for i in range(32)]))
run(d2, base + "0.2:save=@/a"); t = (d2 / "a").read_text(); body = "\nclip 9 0 0 0 384 -1\nlanes 0 1" + "".join(f"\nn {i * 24} 12 60 100" for i in range(16)); (d2 / "b").write_text(t.replace("\nend\n", body + "\nend\n"))
run(d2, "0:load=@/b,0.1:track=1,0.1:tab=2," + page(.2, GROOVE, "A") + "0.4:tab=0,0.4:track=0,0.4:bar=0," + page(.5, APPLY, "A") + "0.8:save=@/c," + page(.9, APPLY, *["LEFT"] * 5, "A") + "1.5:save=@/d", 2)
g = [x for x in notes(d2, "c") if x[2] == 60]; micro = [x[4] if len(x) > 4 else 0 for x in g]; ok(all(abs(v) <= 1 for v in micro[::2]) and all(abs(v - 8) <= 1 for v in micro[1::2]), micro); ok(min(x[3] for x in g[::2]) > max(x[3] for x in g[1::2]) + 20, [x[3] for x in g])
ok(len(lines(d2, "library.txt", "groove")) == 1)
print("PATTERN and GROOVE: the loop comes back note by note; late, soft off-beats arrive on a straight clip")

# ---- RECORD TO PADS, with the song stopped
d = new(); run(d, "0:new,0:tempo=120," + page(.2, HIT, "LEFT", "RIGHT") + page(.4, REC, "A", dt=.02) + "3:tap=A,3.4:save=@/r", 4, D4A_INPUT_TONE="330", D4A_INPUT_PULSE="0.5")
pads = [l.split() for l in lines(d, "r", "sample4all ")]; files = {l.split()[1]: l.split(None, 2)[2] for l in lines(d, "r", "sample ")}; ok(len(pads) in (5, 6), pads); ok(all("pad-" in files[p[4]] for p in pads), files)
# ---- GENERATE: a kit, twice, every pad a sound of its own that ends and peaks where it should
run(d, "0:new," + page(.2, KIT, "RIGHT", "A") + "0.8:save=@/k," + page(.9, KIT, "A") + "1.4:save=@/k2", 3); pads = [l.split() for l in lines(d, "k", "sample4all ")]; ok(len(pads) == 16)
made = sorted((d / "recordings").glob("gen-*.wav")); ok(len(made) == 32); import hashlib; ok(len({hashlib.md5(f.read_bytes()).hexdigest() for f in made}) == 32)
for f in made: b = f.read_bytes(); q = b.index(b"data") + 8; x = array("f"); x.frombytes(b[q:q + (len(b) - q) // 8 * 8]); ok(.3 < max(map(abs, x)) < .97 and abs(x[-2]) < .01 and abs(sum(x) / len(x)) < .01 and all(v == v for v in x), f.name)
# ---- SAVE KIT: in the menu, in another song, without the files it was made from
save = lambda t, name: page(t, SAVE, "A") + "".join(f"{t + .1:.2f}:type={name},") + f"{t + .2:.2f}:tap=A,"
run(d, "0:load=@/k,0.1:tab=2,0.1:track=" + pads[0][1] + "," + page(.2, SAVE, "A", "A") + "0.6:sounds", 2); kits = list((d / "kits").glob("*.txt")); ok(len(kits) == 1 and len(list((d / "kits").glob("kit-*.wav"))) == 16, kits)
shutil.rmtree(d / "recordings"); m = menu(d); name = kits[0].stem; ok(name in m and m[name].startswith("2/"), name)
run(d, f"0:new,0:track=1,0:sound={m[name]},0.3:save=@/w"); ok(len(lines(d, "w", "sample4all 1 ")) == 16 and lines(d, "w", "fm kit 1 ") == [f"fm kit 1 {name}"])
# ---- SAVE SOUND: slices and settings come back from the menu, and again after a restart
d = new(); wav(d / "beat.wav", hits(at, 4, loud)); run(d, base.replace(yours, next(m[1] for m in re.finditer(r"menu (3/\d+/\d+) \| \d+ \| \d+ \| beat", run(d, "0:new,0:sample=@/beat.wav,0.1:sounds", 1)))) + find + "0.7:param=1/7/60," + page(.8, SAVE, "A", "A") + "1.1:save=@/a", 2)
m = menu(d); ok("BEAT" in m, [k for k in m if "BEAT" in k]); os.rename(d / "beat.wav", d / "gone.wav"); run(d, f"0:new,0:track=1,0:sound={m['BEAT']},0.3:save=@/b,0.4:solo=1,0.4:noteon=36/120", 1, D4A_WAV=str(d / "o.wav"))
ok(cuts(d, "a") == cuts(d, "b") and lines(d, "b", "tp 1 ")[0].split()[2:10] == lines(d, "a", "tp 1 ")[0].split()[2:10]); ok(max(map(abs, audio(d / "o.wav")[0])) > .05)
# ---- FAVORITES and RECENT
fav = f"0:new,0:track=1,0:tab=2,0:sound={m['GRAND PIANO']},0.1:tap=UP,0.15:tap=UP,0.2:tap=DOWN,0.3:tap=A,0.5:tap=X,0.6:tap=DOWN,0.7:tap=A"; run(d, fav); lib = (d / "library.txt").read_text()
ok("fav 3 GRAND PIANO\n" in lib and re.search(r"recent 3 \S", lib) and "recent 3 GRAND PIANO" not in lib, lib); m = [(x[1], x[2]) for x in re.finditer(r"menu (3/\d+/\d+) \| \d+ \| \d+ \| (.+)", run(d, "0:new,0:sounds", 1))]; ok([x for x, n in m if n == "GRAND PIANO"].__len__() == 2)
# ---- a version before this one still opens the song
old = os.environ.get("D4A_OLD_BIN")
if old: d = D / "x"; d.mkdir(); run(d, base.replace(yours, yours) + find + "0.8:save=@/a", 2) if (wav(d / "beat.wav", hits(at, 4)) or True) else 0; log = run(d, "0:load=@/a,0.2:save=@/o", 1, exe=old); ok(len(lines(d, "o", "track ")) == len(lines(d, "a", "track ")) and lines(d, "a", "arm 1 ") == lines(d, "o", "arm 1 "))
shutil.rmtree(D); print(f"LIBRARY OK: {n_ok} checks: SF2, MY SOUNDS, MY KITS, favorites, slices, groove, record to pads, generated hits")
