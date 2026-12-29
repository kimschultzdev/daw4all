#!/usr/bin/env python3
"""MIX: strips keep their width, the channels scroll, "+" adds one, and FX A / FX B hold any effect."""
import os, re, subprocess, sys, tempfile, wave
from pathlib import Path
import numpy as np
ROOT = Path(__file__).resolve().parent.parent; BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = Path(tempfile.mkdtemp())
def run(script, secs=2, **env):
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(D), D4A_RES="720x720", D4A_WAVE=str(ROOT / "port/daw4all/wave"), D4A_SCRIPT=script.replace("@", str(D)), **env))
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-800:]
    return p.stderr
song = lambda f: (D / f).read_text()
master = lambda f: [int(x) for x in re.search(r"^master (.*)$", song(f), re.M)[1].split()]
strips = lambda s: [tuple(map(int, m)) for m in re.findall(r"strip ch=(-?\d+) x=(\d+) w=(\d+)", s)]

# the same width with 4 and with 16 channels; every channel can be reached, and is on screen when it is
few = strips(run("0:new,0:tab=5,0.1:shot=@/a.png,0.2:strips"))
s = "0:new," + "".join(f"0.0{i % 10}:addtrack," for i in range(12)) + "0.2:tab=5,0.2:tap=L1,0.22:tap=R1,0.25:mix=0.6,"
many = run(s + "".join(f"{.3 + i * .1:.2f}:tap=RIGHT,{.35 + i * .1:.2f}:shot=@/b.png,{.35 + i * .1:.2f}:strips," for i in range(16)) + "2:tracks", 3)
frames = [strips(f) for f in many.split("strips begin")[1:]]
assert {w for _, _, w in few} == {w for f in frames for _, _, w in f} and len({w for _, _, w in few}) == 1, few
assert [c for c, _, _ in few] == [0, 1, 2, 3, -4, -1, -2, -3], few
for i, f in enumerate(frames[:15]):
    ch = [c for c, _, _ in f]; assert i + 1 in ch and ch[-3:] == [-1, -2, -3] and len(ch) == len(set(ch)), (i, ch)
    assert ch[:-3] == list(range(ch[0], ch[0] + len(ch) - 3)), ch
assert [x for _, x, _ in few][-3:] == [x for _, x, _ in frames[9]][-3:], "FX A, FX B and MASTER moved"
print(f"WIDTH: {few[0][2]} px with 4 and 16 channels, all 16 reachable, returns stay in place")

# "+" adds a channel, one undo takes it away
log = run("0:new,0:tab=5,0.1:mix=3.6,0.2:tap=RIGHT,0.4:tap=A,0.6:tracks,0.7:act=UNDO,0.8:tracks")
assert re.findall(r"tracks: (\d+)", log) == ["5", "4"], log
print("ADD: + makes a channel, undo removes it")

# choosing an effect: A next, B back to the usual one, hold A + d-pad both ways; saved and loaded again
run("0:new,0:tab=5,0.1:mix=-1.4,0.2:tap=A,0.3:tap=A,0.4:save=@/f1,0.5:mix=-2.4,0.6:down=A,0.7:tap=LEFT,0.8:up=A,0.9:save=@/f2,1.0:tap=B,1.1:save=@/f3,1.2:load=@/f1,1.4:save=@/f4,1.5:act=UNDO,1.6:save=@/f5")
assert master("f1")[9:11] == [2, 1] and master("f2")[9:11] == [2, 0] and master("f3")[9:11] == [2, 1], (master("f1"), master("f2"), master("f3"))
assert master("f4") == master("f1") and master("f5") == master("f1")
# the sticks turn the strip: LX, LY, RX = the three settings, RY = RETURN
run("0:new,0:tab=5,0.1:mix=-1.0,0.2:stick=0.900,0.5:stick=0.0,0.6:stick=1.900,0.9:stick=1.0,1.0:stick=2.900,1.3:stick=2.0,1.4:stick=3.900,1.7:stick=3.0,1.8:save=@/s")
a, b = master("s"), master("f1"); assert a[1] > 40 and a[2] < 50 and a[11] > 64 and a[7] < 100, a
print("EFFECTS: chosen with A, B and hold A + d-pad, saved, undone; four stick axes")

# every effect is heard on the return and none is on the dry path
def level(ty):
    base = song("f1"); m = master("f1"); m[7] = 100; m[8] = 0; m[5] = 0; m[9] = ty
    from subprocess import run as r
    t = re.sub(r"^master .*$", "master " + " ".join(map(str, m)), base, flags=re.M)
    f = lambda q: re.sub(r"^tp 0 (.*)$", lambda k: "tp 0 " + " ".join("127" if i == 22 else "0" if i == 23 else v for i, v in enumerate(k[1].split())), q, flags=re.M)
    (D / "e").write_text(f(t)); (D / "stems").mkdir(exist_ok=True)
    run(f"0:load=@/e,0:track=0,0:tab=1,0.1:sound=1/6/2,0.3:noteon=57/110,0.9:noteoff=57,1:quit", 1, D4A_WAV=str(D / "e.wav"))
    with wave.open(str(D / "e.wav")) as w: return np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(float)
sounds = [level(t) for t in range(12)]; seen = set()
for t, x in enumerate(sounds):
    assert np.abs(x).max() > 300, t; k = hash(x.tobytes()); assert k not in seen, f"effect {t} sounds like another"; seen.add(k)
print("SOUND: 12 effects, 12 different results"); print("MIXER OK")
