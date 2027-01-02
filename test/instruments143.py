#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.4.3: changing the instrument of a channel. The last one ends, without a click, and leaves nothing behind; the preset
menu always shows what the channel plays; cancel, undo and redo are exact."""
import math, os, random, re, shutil, subprocess, sys, tempfile, wave
from array import array
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = str(Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "build/daw4all.host").resolve()); D = Path(tempfile.mkdtemp()); R = 44100
font = D / "GAME CHIPS.sf2"; subprocess.run([sys.executable, str(ROOT / "tools/chip-sf2.py"), str(font)], check=True, capture_output=True); n_ok = 0; bad = []
def ok(c, *why):
    global n_ok
    n_ok += 1
    if not c: bad.append(why); print("FAIL", *why)
def new():
    d = Path(tempfile.mkdtemp(dir=D)); (d / "sf2").mkdir(); shutil.copy(font, d / "sf2"); return d
def run(d, script, secs=2, wav=None):
    e = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(d), D4A_SOUNDS=str(ROOT / "port/daw4all/sounds"), D4A_SCRIPT=script.replace("@", str(d)))
    if wav: e["D4A_WAV"] = str(d / wav)
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=e); assert p.returncode == 0 and "unknown command" not in p.stderr, (p.returncode, p.stderr[-800:]); return p.stderr
def menu(d): return {m[2]: m[1] for m in reversed(list(re.finditer(r"menu (\d+/\d+/\d+) \| \d+ \| \d+ \| (.+)", run(d, "0:new,0:sounds", 1))))}
def chan(d, f): return [l for l in (d / f).read_text().splitlines() if re.match(r"(tp|arm|track|sapad|sample4all|gen|fm slices|fm kit) 1\b", l)]
def audio(p):
    with wave.open(str(p)) as w: a = array("h"); a.frombytes(w.readframes(w.getnframes())); return [v / 32768 for v in a[::2]]
def rms(x): return 20 * math.log10(math.sqrt(sum(v * v for v in x) / max(1, len(x))) + 1e-6)
def pmap(f, l):
    with ThreadPoolExecutor(6) as ex: return list(ex.map(f, l))

# ---- every kind to every other kind: the channel is the same as if it had never been anything else, and the old one is silent
base = new(); M = menu(base); S = ["ACID LINE", "TRANCE PAD", "DONK", "SYNTHWAVE BASS", "LIQUID", "TWELVE BIT", "FELT KEYS", "CHANNEL 3", "GRAND PIANO", "ROOM BREAK", "Hero Square / GAME CHIPS", "8-Bit Kit / GAME CHIPS"]
lite = [n for n, k in M.items() if k.startswith("1/")]; S += [lite[0], lite[len(lite) // 2], lite[-1]]; S = [s for s in S if s in M]; ok(len(S) >= 10, S); DRY = "0:param=1/22/0,0:param=1/23/0,"; EDIT = "0.3:param=1/3/99,0.3:param=1/11/88,0.3:pad=5,"
def change(ab):
    a, b = ab; d = new(); run(d, "0:new,0:track=1,0:tab=2," + DRY + (f"0:sound={M[a]},{EDIT}0.4:noteon=48/110," if a else "") + f"1:sound={M[b]},1.5:save=@/a", 2, "o.wav")
    r = chan(d, "a"), rms(audio(d / "o.wav")[int(1.05 * R):int(1.9 * R)]); shutil.rmtree(d); return r
clean = dict(zip(S, pmap(lambda b: change((None, b)), S)))
pairs = [(a, b) for a in S for b in S if a != b]
for (a, b), (st, level) in zip(pairs, pmap(change, pairs)):
    ok(level < -80, a, "rings on after the change to", b, round(level)); diff = set(st) ^ set(clean[b][0])
    ok(not diff, a, "leaves settings on", b, sorted(diff)[:2])
print(f"{len(pairs)} changes: the old instrument ends and leaves nothing behind")

# ---- no click: a held bass is taken away. The edge is no steeper than the wave itself was
for a in ("Triangle Bass / GAME CHIPS", "INIT"):
    d = new(); run(d, f"0:new,0:track=1,0:tab=2,{DRY}0:sound={M[a]},0.2:noteon=36/120,1:sound={M['CHANNEL 3']}", 2, "o.wav"); x = audio(d / "o.wav"); step = lambda a, b: max(abs(x[i + 1] - x[i]) for i in range(int(a * R), int(b * R)))
    loud = max(map(abs, x[int(.8 * R):int(.98 * R)])); ok(loud > .01 and step(.98, 1.1) < max(step(.8, .97) * 1.5, loud * .12), a, "clicks", step(.98, 1.1), step(.8, .97), loud)

# ---- the new note is heard at once, also while the song plays
for b in ("LIQUID", "DONK", "Hero Square / GAME CHIPS"):
    d = new(); run(d, f"0:new,0:track=1,0:tab=2,0:sound={M['TRANCE PAD']},0.1:play,0.3:noteon=48/100,0.8:sound={M['GRAND PIANO']},1:sound={M[b]},1.2:noteon=36/120", 2, "o.wav"); ok(rms(audio(d / "o.wav")[int(1.2 * R):int(1.5 * R)]) > -45, b, "is silent")

# ---- pads, slices, files and kits of your own stay with their instrument
d = new(); page = lambda t, row, *k: ",".join([f"{t:.2f}:overlay=settings,{t:.2f}:setpage=3,{t:.2f}:sel={row}"] + [f"{t + .06 * (i + 1):.2f}:tap={q}" for i, q in enumerate(k)]) + ","
run(d, "0:new," + page(.1, 13, "A") + "0.8:save=@/k,0.9:tab=2," + page(1., 14, "A", "A") + "1.5:overlay=", 2); kit = next(p.stem for p in (d / "kits").glob("*.txt")); m = menu(d)
run(d, f"0:new,0:track=1,0:sound={m[kit]},0.5:sound={m['LIQUID']},0.8:save=@/a,1:sound={m[kit]},1.3:save=@/b,1.5:sound={m['GRAND PIANO']},1.7:save=@/c"); ok(not any(l.startswith("sample4all") for l in chan(d, "a")), "LIQUID keeps the pads of", kit)
ok(sum(l.startswith("sample4all") for l in chan(d, "b")) == 16, "the kit comes back whole"); ok(not any(l.startswith(("sample4all", "fm kit")) for l in chan(d, "c")), "a piano with the pads of a kit")
loop = ROOT / "port/daw4all/samples/DEMO_LOOP.wav"; run(d, f"0:new,0:track=1,0:tab=2,0:sampler={loop},0.1:sound={m['ROOM BREAK']}," + page(.2, 1, "A") + f"0.5:save=@/a,0.5:overlay=,0.6:sound={m['LIQUID']},0.8:save=@/b")
ok(any(l.startswith("fm slices") for l in chan(d, "a")) and not any(l.startswith(("fm slices", "sample4all", "sapad")) for l in chan(d, "b")), "a kit with slices", chan(d, "b"))

# ---- the menu by buttons, and left / right on the SYNTH page: shown = played; cancel, undo and redo exact
def body(p): return [l for l in p.read_text().splitlines() if not l.startswith(("sample ", "gen4all"))]
def walk(seed):
    r, d, t, s, marks, out = random.Random(seed), new(), .1, "0:new,0:track=1,0:tab=2,", [], []
    def add(x, dt=.06):
        nonlocal s, t; s += f"{t:.2f}:{x},"; t += dt
    for k in range(5):
        add(f"save=@/b{k}", .03); [add("tap=" + x) for x in ("UP", "UP", "DOWN", "A")]; keys = [r.choice(["UP", "DOWN", "DOWN", "DOWN", "LEFT", "RIGHT", "R2", "L2", "Y", "X"]) for _ in range(r.randint(3, 14))]; [add("tap=" + x) for x in keys]
        end = r.choice("AAB"); add("pstate"); add("tap=" + end, .1); add(f"save=@/a{k}", .03); add("act=UNDO"); add(f"save=@/u{k}", .03); add("act=REDO"); add(f"save=@/r{k}", .03); marks.append((keys, end))
    log = re.findall(r"pstate shown\[(.*?)\] has\[(.*?)\]", run(d, s.rstrip(","), int(t) + 1)); out.append((len(log) == 5, seed, "states", len(log)))
    for k, ((keys, end), (shown, has)) in enumerate(zip(marks, log)):
        b, a, u, e = (body(d / f"{x}{k}") for x in "baur"); out.append((shown == has, seed, "menu shows", shown, "channel plays", has, keys))
        out.append((a == b if end == "B" else a == b or (u == b and e == a), seed, "cancel" if end == "B" else "undo / redo", keys))
    shutil.rmtree(d); return out
for o in (x for w in pmap(walk, range(30)) for x in w): ok(*o)
print("150 visits to the menu: it shows what plays; cancel, undo and redo are exact")
shutil.rmtree(D); assert not bad, f"{len(bad)} of {n_ok} failed"
print(f"INSTRUMENT CHANGE OK: {n_ok} checks")
