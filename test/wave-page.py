#!/usr/bin/env python3
"""The SYNTH page of a WAVE4ALL channel shows only what reaches its sound: every knob on it changes what is
heard, no other setting is offered there, in the MATRIX or on the sticks, and the buttons below work."""
import os, re, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"; D = Path(tempfile.mkdtemp()); KNOB = 3000
def run(script, secs=1, wav=None):
    e = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(D), D4A_CORES="1", D4A_SCRIPT=script)
    if wav: e["D4A_WAV"] = str(wav)
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=e); assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-900:]; return p.stderr
song = (ROOT / "src/song.h").read_text(); body = song[song.index("enum { P_M1"):song.index("NPARAMS };")]; P = re.findall(r"\bP_\w+(?=,)", re.sub(r"/\*.*?\*/", "", body, flags=re.S))
base = "0:new,0:track=1,0:tab=2,0:sound=0/2/6"
log = run(base + "".join(f",0.5:ctl={KNOB + k}" for k in range(len(P))) + f",0.6:save={D}/a")
shown = [k for k in range(len(P)) if f"control {KNOB + k} at" in log]; names = [P[k] for k in shown]
assert len(shown) == 16 and names[:8] == [f"P_M{i}" for i in range(1, 9)], names
t = (D / "a").read_text(); line = next(l for l in t.splitlines() if l.startswith("tp 1 ")); v = line.split()[2:]
def heard(vals):
    (D / "x").write_text(t.replace(line, "tp 1 " + " ".join(vals))); run(f"0:load={D}/x,0.05:track=1,0.1:noteon=57,0.5:noteoff=57", 1, D / "x.wav"); return (D / "x.wav").read_bytes()
ref = heard(v); assert heard(v) == ref; still = []
for k in shown:                                       # one of two far away values has to be heard
    if all(heard([str(to) if i == k else x for i, x in enumerate(v)]) == ref for to in (0, 127) if str(to) != v[k]): still.append(P[k])
assert not still, f"on the page but not in the sound: {still}"
print("PAGE: 16 knobs, each one is heard:", " ".join(n[2:] for n in names))

# every control of every sound: its far ends differ from each other or from the sound as it is. Channels saved
# before 1.3.4 (no voice number) keep controls that did nothing doing nothing.
from concurrent.futures import ThreadPoolExecutor
def sweep(args):
    name, k, to, old = args; f = D / f"s{abs(hash(args))}"
    src = SONG[name]; ln = next(l for l in src.splitlines() if l.startswith("tp 1 ")); q = ln.split(); q[2 + k] = str(to) if to is not None else q[2 + k]
    out = src.replace(ln, " ".join(q)); out = re.sub(r"^(arm 1 \S+ \S+) .*$", r"\1", out, flags=re.M) if old else out
    f.write_text(out); run(f"0:load={f},0.05:track=1,0.1:noteon=45,0.15:noteon=57,0.6:noteoff=45,0.6:noteoff=57,0.8:noteon=48,0.83:noteoff=48", 1, str(f) + ".wav"); b = open(str(f) + ".wav", "rb").read(); os.remove(f); os.remove(str(f) + ".wav"); return b
import json
NAMES = [c["sounds"] for i in json.loads((ROOT / "docs/daw4all.json").read_text())["instruments"] if i["name"] == "WAVE4ALL" for c in i["categories"]]
FILES = {n: json.loads((ROOT / f"port/daw4all/wave/{n}.w4p").read_text()) for c in NAMES for n in c}; SONG = {}
for c, row in enumerate(NAMES):
    for r, n in enumerate(row): run(f"0:new,0:track=1,0:sound=0/{c + 1}/{r},0.2:save={D}/w"); SONG[n] = (D / "w").read_text(); assert f" {n}" in SONG[n], n
def off(d, k):                                          # its module is off in the file
    s, n = d["settings"], d["wave4all"]["play_knobs"][k]; pre = re.match(r"(filter_\d|osc_\d|distortion|reverb|delay|chorus|sample)_", n)
    if n == "osc_1_wave_frame" and d["wave4all"]["tables"][0] == 0: return True      # one frame: hard sync
    return bool(pre) and (not s.get(pre[1] + "_on", 0) or (n.endswith("unison_detune") and s.get(pre[1] + "_unison_voices", 1) <= 1))
ALL = [(n, k) for n in SONG for k in range(8)]; todo = [x for x in ALL if "--all" in sys.argv or off(FILES[x[0]], x[1])]
with ThreadPoolExecutor(os.cpu_count()) as ex:
    base_wav = dict(zip(SONG, ex.map(sweep, [(n, 0, None, False) for n in SONG])))
    hi = list(ex.map(sweep, [(n, k, 127, False) for n, k in todo])); lo = list(ex.map(sweep, [(n, k, 0, False) for n, k in todo]))
    dead = [f"{n}: {FILES[n]['wave4all']['play_knobs'][k]}" for (n, k), a, b in zip(todo, hi, lo) if a == b == base_wav[n]]
    sleeping = [x for x in todo if off(FILES[x[0]], x[1])][:12]
    old = [sweep((n, 0, None, True)) == sweep((n, k, 127, True)) for n, k in sleeping]
assert not dead, f"{len(dead)} controls do nothing: {dead}"
assert all(old), "an old song would sound different"
print(f"SOUNDS: {len(todo)} controls{'' if '--all' in sys.argv else ' of modules the sound leaves off'} are heard when turned; in songs from before 1.3.4 they stay as they were")

# the MATRIX destination list and hold A + d-pad stay inside them; B resets a panel
log = run(base + ",0.1:tab=4,0.15:tap=A" + "".join(f",{.2 + i * .02:.2f}:route=0.1.1,{.21 + i * .02:.2f}:dst" for i in range(20)))
seen = {int(x) for x in re.findall(r"test: dst (\d+)", log)}; assert seen and seen <= set(shown) | {P.index("P_DUCK")}, sorted(P[k] for k in seen)
run(base + f",0.2:tap=DOWN,0.25:tap=DOWN,0.3:tap=DOWN,0.35:param=1/20/10,0.4:save={D}/m,0.5:tap=B,0.6:save={D}/n")
val = lambda f: int(next(l for l in (D / f).read_text().splitlines() if l.startswith("tp 1 ")).split()[2 + 20]); assert (val("m"), val("n")) == (10, 80), (val("m"), val("n"))
log = run(base + ",0.2:tap=DOWN,0.25:tap=DOWN,0.3:tap=DOWN,0.35:tap=DOWN,0.4:tap=RIGHT,0.5:tap=A,0.6:page"); assert "test: page 4" in log
print("MATRIX: only what is heard; B resets, A on the buttons opens"); print("WAVE4ALL PAGE OK")
