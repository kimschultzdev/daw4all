#!/usr/bin/env python3
"""PERFORM: every stick direction holds an effect that can be chosen, heard, held and saved; clips start when LAUNCH says."""
import os, re, subprocess, sys, tempfile, wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
ROOT = Path(__file__).resolve().parent.parent; BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"; D = Path(tempfile.mkdtemp())
def run(script, secs=2, wav=None):
    d = Path(tempfile.mkdtemp(dir=D)); env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(d), D4A_SCRIPT=script.replace("@", str(D)))
    if wav: env["D4A_WAV"] = str(d / "o.wav")
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=env)
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-800:]
    if not wav: return p.stderr
    with wave.open(str(d / "o.wav")) as w: return np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2).astype(float) / 32768
live = lambda f: [int(x) for x in re.search(r"^master (.*)$", (D / f).read_text(), re.M)[1].split()][13:]
slots = lambda f: live(f)[0:16:2]; sets = lambda f: live(f)[1:16:2]

# with the buttons: down past the last channel, A next, hold A + d-pad effect and setting, X off, B default, undo
run("0:demo,0:tab=6,0:track=7,0.05:save=@/a,0.1:tap=DOWN,0.2:tap=A,0.3:save=@/b,0.4:down=A,0.45:tap=RIGHT,0.5:tap=UP,0.55:up=A,0.6:save=@/c,0.7:tap=X,0.75:save=@/d,0.8:tap=B,0.85:save=@/e,0.9:act=UNDO,0.95:save=@/f,1.0:load=@/c,1.1:save=@/g")
assert slots("a") == [1, 1, 1, 1, 7, 5, 2, 3], slots("a")
assert slots("b")[2] == 2 and slots("c")[2] == 3 and sets("c")[2] == sets("a")[7] + 8, (live("b"), live("c"))
assert slots("d")[2] == 0 and slots("e")[2] == 1 and slots("f")[2] in (0, 3) and live("g") == live("c")
print("BUTTONS: effect and setting chosen with the d-pad, off, default, undone, saved and loaded")

# every effect on the right stick changes the sound, none runs away; OFF is silent about it
def song(ty):
    t = (D / "a").read_text(); m = re.search(r"^master (.*)$", t, re.M)[1].split(); m[13:29] = [str(x) for k in range(8) for x in ((ty, 100) if k == 6 else (0, 0))]
    (D / f"s{ty}").write_text(re.sub(r"^master .*$", "master " + " ".join(m), t, flags=re.M)); return f"0:load=@/s{ty},0:tab=6,0.1:play,"
PUSH = "0.5:stick=3.-900,1.5:stick=3.0"
with ThreadPoolExecutor(4) as ex:
    dry = ex.submit(run, song(0), 3, 1); wet = [ex.submit(run, song(t) + PUSH, 3, 1) for t in range(13)]
    dry, wet = dry.result(), [w.result() for w in wet]
assert np.array_equal(dry, wet[0]), "OFF changes the sound"
a, b = int(.7 * 44100), int(1.5 * 44100); seen = []
for t in range(2, 13):
    x = wet[t]; diff = np.abs(x[a:b] - dry[a:b]).max(); assert diff > .02, (t, diff)
    assert np.array_equal(x[:int(.49 * 44100)], dry[:int(.49 * 44100)]) and np.abs(x).max() <= .96, t
    if t == 11:                                            # noise jumps from sample to sample by nature: it has to fade out
        tail = np.abs((x - dry)[int(1.5 * 44100):int(1.9 * 44100)]).max(axis=1); assert tail[-2000:].max() < .02 < tail[:200].max(), t
    else: assert np.abs(np.diff(x[int(1.45 * 44100):int(1.7 * 44100)], axis=0)).max() < max(.35, 1.5 * np.abs(np.diff(dry, axis=0)).max()), f"effect {t} clicks when let go"
    for o in seen: assert not np.array_equal(o, x), t
    seen.append(x)
rms = lambda x: np.sqrt((x[a:b] ** 2).mean())
assert rms(wet[12]) < .4 * rms(dry), "VOLUME CUT"
print("SOUND: 11 effects heard, OFF exact, no click on letting go")

# R3 holds the stick: letting go changes nothing until R3 again
s = song(2); held = run(s + "0.5:stick=3.-900,1.0:tap=R3,1.2:stick=3.0", 3, 1); pushed = run(s + "0.5:stick=3.-900", 3, 1); freed = run(s + "0.5:stick=3.-900,1.0:tap=R3,1.2:stick=3.0,1.5:tap=R3", 3, 1)
assert np.array_equal(held, pushed) and not np.array_equal(held, freed)
print("HOLD: R3 keeps the effect on, R3 again lets go")

# LAUNCH: now, next beat, next bar (the cell is beside the clips: right past the last column)
for q, grid in ((0, 0), (1, 96), (2, 384)):
    t = (D / "a").read_text(); m = re.search(r"^master (.*)$", t, re.M)[1].split(); m[29] = str(q); (D / "q").write_text(re.sub(r"^master .*$", "master " + " ".join(m), t, flags=re.M))
    log = run("0:load=@/q,0:tab=6,0:track=0,0.1:play,0.72:tap=RIGHT,0.75:tap=A," + ",".join(f"{.8 + k * .05:.2f}:launched" for k in range(40)), 3)
    ev = [tuple(map(int, e)) for e in re.findall(r"launched (-?\d+) pending (-?\d+) at (\d+)", log)]; first = next(e for e in ev if e[0] >= 0)
    at = first[2]; press = .75 * 124 * 96 / 60 - .1 * 124 * 96 / 60
    want = press if not grid else -(-press // grid) * grid
    assert want - 2 <= at <= want + 24, (q, press, want, at)
run("0:demo,0:tab=6,0:track=0," + ",".join(f"0.{i:02d}:tap=RIGHT" for i in range(1, 9)) + ",0.3:tap=DOWN,0.35:tap=DOWN,0.4:tap=A,0.5:save=@/l,0.6:tap=UP,0.65:tap=UP,0.7:down=A,0.75:tap=UP,0.8:tap=RIGHT,0.85:up=A,0.9:save=@/m")
loop = lambda f: re.search(r"^loop .*$|loop[^\n]*", (D / f).read_text(), re.M)[0]
assert live("l")[16] == 3 and loop("l") != loop("m"), (live("l"), loop("l"), loop("m"))
print("LAUNCH: now, next beat and next bar start there; the cells beside the clips edit LAUNCH and LOOP"); print("PERFORM OK")
