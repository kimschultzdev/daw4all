#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.3.4: SAMPLE4ALL's recorded drum kits, and GEN playing them.
1. every GEN engine on a kit reaches a pad with every note: the melodic engines sent notes of the scale,
   and a kit dropped up to all of them; the step sequencer's bass played TOM L;
2. OCTAVE does not push drums off their pads; PART can still ask for the bass lane; PRINT writes pads;
3. all 84 files load; repeats of a hit differ; a soft hit is another sound, not only a quieter one;
4. a closed hat ends an open one, a kick ends the tail of the last one;
5. a missing or damaged file: the computed kit plays, nothing is silent and nothing stops;
6. a song from before 1.3.4 keeps its computed kit; a song exported right after loading has its drums."""
import os, re, shutil, subprocess, sys, wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import array

ROOT = Path(__file__).resolve().parent.parent
BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "build/daw4all.host")
D = ROOT / "build/test-kits"; shutil.rmtree(D, ignore_errors=True); D.mkdir(parents=True)
KITS = ROOT / "port/daw4all/kits"; NAMES = sorted(p.stem for p in KITS.glob("*.flac"))
PADS = {42, 46, 39, 37, 38, 36, 45, 49, 51, 70, 54, 56, 47, 50, 63, 75}
GEN = {"STEP SEQUENCER": 1, "PARTICLES": 2, "HARMONY": 3, "MELODY": 4, "ALEATORIC": 6, "BREAKBEAT": 7}

def run(tag, script, secs=3, **env):
    d = D / tag; d.mkdir(exist_ok=True); w = d / "a.wav"
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, **{"D4A_TEST": "1", "D4A_DEMO": "0", "D4A_SECONDS": str(secs), "D4A_DATA": str(d), "D4A_WAV": str(w), "D4A_KITS": str(KITS), "D4A_SCRIPT": script, **env}))
    assert p.returncode == 0, p.stderr[-800:]
    with wave.open(str(w)) as f: x = array.array("h", f.readframes(f.getnframes()))
    return p.stderr, x
def part(x, a, b): return x[int(a * 44100) * 2: int(b * 44100) * 2]
def rms(x): return (sum(v * v for v in x) / max(1, len(x))) ** .5
def notes(err): return [int(l.split()[-1]) for l in err.splitlines() if l.startswith("notelog gen")]

# 1
def engine(job):
    name, n = job; return name, notes(run("e%d" % n, f"0:new,0:track=0,0:sound=2/0/8,0.05:gen=0/{n}/0,0.2:play", 16, D4A_NOTELOG="1")[0])
heard = {}
with ThreadPoolExecutor(6) as ex:
    for name, ns in ex.map(engine, GEN.items()):
        heard[name] = ns; assert len(ns) > 20, (name, len(ns))
        assert set(ns) <= PADS, (name, "notes without a pad", sorted(set(ns) - PADS))
        assert 36 in ns and (38 in ns or 39 in ns) and {42, 46, 51} & set(ns), (name, "no beat", sorted(set(ns)))
assert set(heard["STEP SEQUENCER"]) == {36, 39, 42, 46}, ("only its four drum lanes", set(heard["STEP SEQUENCER"]))
# 2
run("mkoct", f"0:new,0:track=0,0:sound=2/0/8,0.05:gen=0/1/0,0.1:save={D}/oct.d4a", 1)
t = (D / "oct.d4a").read_text(); t2 = re.sub(r"^(gen 0 1 0 \d+) 0\b", r"\1 2", t, flags=re.M); assert t != t2; (D / "oct.d4a").write_text(t2)
up = notes(run("oct", f"0:load={D}/oct.d4a,0.2:play", 6, D4A_NOTELOG="1")[0])
assert up and set(up) <= PADS and 36 in up, ("OCTAVE moves the drums", sorted(set(up)))
bass = notes(run("bass", "0:new,0:track=0,0:sound=2/0/8,0.05:gen=0/1/2,0.2:play", 6, D4A_NOTELOG="1")[0])
assert bass and set(bass) <= PADS, ("PART = BASS", bass[:8])
run("print", f"0:new,0:track=0,0:sound=2/0/8,0:tab=3,0.05:gen=0/6/0,0.2:play,7.5:tap=Y,7.8:save={D}/print.d4a", 8)
printed = {int(l.split()[3]) for l in open(D / "print.d4a") if l.startswith("n ")}
assert len(printed) > 3 and printed <= PADS, ("PRINT", printed)
# 3
assert len(NAMES) == 84, len(NAMES)
legacy = {p.stem for p in (KITS / "1.3.4").glob("*.flac")}
assert len(legacy) == 18 and legacy <= set(NAMES), "legacy recordings are missing"
def kit(row):
    err, x = run(f"k{row}", f"0:new,0:track=0,0:sound=2/0/{row}," + ",".join(f"{.1 + i * .5:.2f}:noteon={n}/{v}" for i, (n, v) in enumerate([(38, 110), (38, 110), (38, 25), (36, 120)])), 3)
    name = re.search(r"test: sound SAMPLE4ALL \| (.*)", err)[1]; assert f"kits: {name}, " in err, (name, err[-300:])
    a, b, soft, kick = (part(x, .1 + i * .5, .3 + i * .5) for i in range(4)); assert min(map(rms, (a, b, kick))) > 60 and rms(soft) > 4, (name, "silent")
    assert max(abs(p - q) for p, q in zip(a, b)) > 200, (name, "the same snare twice")
    assert rms(a) > 4 * rms(soft), (name, "velocity"); g = rms(a) / rms(soft)
    assert rms([p - q * g for p, q in zip(a, soft)]) > .3 * rms(a), (name, "a soft hit is only a quieter one")
    return name
with ThreadPoolExecutor(6) as ex: assert sorted(ex.map(kit, [r for r in range(88) if not 3 <= r <= 6])) == NAMES
# memory: with little of it the kits no channel plays go again, oldest first; the ones in the song stay and sound the same
steps = ",".join(f"{.3 + i * .1:.2f}:tap=RIGHT" for i in range(24))
def walk(tag, mem): return run(tag, f"0:new,0:track=0,0:sound=2/0/0,0:track=1,0:sound=2/0/7,0:tab=2,0.05:syn=1.0,{steps},3:track=0,6.2:noteon=36/120,6.4:noteon=38/120,6.6:noteon=46/110,6.8:noteon=49/110", 9, D4A_KITMEM=str(mem))
(few, a), (lots, b) = walk("few", 16), walk("lots", 400); gone = re.findall(r"kits: (.*) leaves the memory", few)
assert len(gone) > 12 and "CLUB KIT" not in gone and "leaves the memory" not in lots, gone
# from 6 s on: before that a kit may leave while a hit played on the way through the menu still rings (1: rounding in the master compressor)
assert max(abs(p - q) for p, q in zip(part(a, 6, 8.9), part(b, 6, 8.9))) <= 1 and rms(part(a, 6.2, 6.4)) > 100, "a kit of the song changed"
# cymbals ring out: no crash or ride stops while it is still to be heard (the first ones of 1.3.5 were cut at 2 seconds)
def rings(row):
    x = run(f"cym{row}", f"0:new,0:track=0,0:sound=2/0/{row},0.02:param=0/22/0,0.02:param=0/23/0,0.1:noteon=49/112,6.1:noteon=51/112", 11)[1]; bad = []
    for name, at in (("crash", .1), ("ride", 6.1)):
        e = [rms(part(x, at + i * .05, at + i * .05 + .05)) for i in range(96)]; top = max(e); last = max(i for i, v in enumerate(e) if v > 1); k = e[last - max(1, round(last * .1))]          # just before the end
        if k > top * .035: bad.append((row, name, "stops %.0f dB under its peak" % (20 * __import__("math").log10(top / k))))
    return bad
rows = [r for r in range(88) if not 3 <= r <= 6]
with ThreadPoolExecutor(6) as ex: cut = [b for l in ex.map(rings, rows) for b in l]
assert not [c for c in cut if c[0] != 18], cut                   # 18, CHIPTUNE: sixteen volume steps, the last one is a step
# 4
DRY = ",0.02:param=0/22/0,0.02:param=0/23/0"                                # no sends: their echo is not the drum
alone = run("hat1", "0:new,0:track=0,0:sound=2/0/7" + DRY + ",0.1:noteon=46/110", 2)[1]; cut = run("hat2", "0:new,0:track=0,0:sound=2/0/7" + DRY + ",0.1:noteon=46/110,0.2:noteon=42/1", 2)[1]
assert rms(part(alone, .3, .4)) > 100 and rms(part(cut, .3, .4)) < .1 * rms(part(alone, .3, .4)), "the closed hat leaves the open one ringing"
one = run("kick1", "0:new,0:track=0,0:sound=2/0/7" + DRY + ",0.4:noteon=36/120", 2)[1]; two = run("kick2", "0:new,0:track=0,0:sound=2/0/7" + DRY + ",0.1:noteon=36/120,0.4:noteon=36/120", 2)[1]
assert max(abs(p - q) for p, q in zip(part(one, .45, 1), part(two, .45, 1))) < 40, "two kicks on top of each other"
# 5
bad = D / "bad"; bad.mkdir(); (bad / "909 PUNCH.flac").write_bytes((KITS / "909 PUNCH.flac").read_bytes()[:200000]); (bad / "808 BOOM.flac").write_bytes(b"not a sound"); (bad / "TECH HOUSE.flac").write_bytes(b"")
os.chdir(D)
for row in (8, 7, 40):                                                            # 40 never had a computed version: CLUB KIT helps out
    err, x = run(f"bad{row}", f"0:new,0:track=0,0:sound=2/0/{row},0.1:noteon=36/120,0.6:noteon=38/110", 1, D4A_KITS=str(bad)); assert "missing or damaged" in err and rms(part(x, .1, .4)) > 300 and rms(part(x, .6, .8)) > 100, (row, err[-300:])
os.chdir(ROOT)
# 6
run("save", f"0:new,0:track=0,0:sound=2/0/8,0.05:gen=0/1/0,0.1:save={D}/new.d4a", 1)
s = (D / "new.d4a").read_text(); assert re.search(r"^arm 0 \d \d 1 ", s, re.M)
(D / "old.d4a").write_text(re.sub(r"^(arm 0 \d \d) 1 -?\d+(?: 1)?$", r"\1", s, flags=re.M))
play = "0.2:track=0,0.3:noteon=36/120"
for f, loads in (("new", 1), ("old", 0)):
    err, x = run("load-" + f, f"0:load={D}/{f}.d4a,{play}", 1); assert ("kits: 909 PUNCH" in err) == bool(loads) and rms(part(x, .3, .5)) > 300, (f, err[-300:])
other = run("load-both", f"0:load={D}/old.d4a,0:track=1,0:sound=2/0/8,{play}", 1); assert "kits: 909 PUNCH" in other[0] and other[1] == x, "another channel's recorded kit changes an old one"
run("mk", f"0:new,0:track=0,0:sound=2/0/8,0:tab=3,0.05:gen=0/1/0,0.2:play,4.5:tap=Y,4.8:save={D}/clip.d4a", 5)
run("export", f"0:load={D}/clip.d4a,0:export={D}/bounce.wav", 1)
with wave.open(str(D / "bounce.wav")) as f: assert rms(array.array("h", f.readframes(44100 * 4))) > 200, "exported without its drums"
print("kits: OK, 84 kits, memory limit, 6 GEN engines without a lost note, takes, velocity, choke, broken files, old songs, export")