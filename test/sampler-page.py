#!/usr/bin/env python3
"""SYNTH on a SAMPLER channel: d-pad, sticks, buttons, mouse and touch reach the settings they show, in all three ways to play."""
import os, re, struct, subprocess, sys, tempfile, wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"; D = Path(tempfile.mkdtemp()); S = str(ROOT / "port/daw4all/sounds")
def run(script, secs=2, res="720x720", **env):
    d = tempfile.mkdtemp(dir=D)
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=d, D4A_SOUNDS=S, D4A_RES=res, D4A_SCRIPT=script.replace("@", d), **env))
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-800:]
    return Path(d), p.stderr
text = lambda d, f: (d / f).read_text()
tp = lambda d, f: [int(x) for x in re.search(r"^tp 1 (.*)$", text(d, f), re.M)[1].split()]
pads = lambda d, f: {(int(l.split()[2]), int(l.split()[3])): int(l.split()[4]) for l in text(d, f).splitlines() if l.startswith("sapad 1 ")}
def state(d, f): return {**{("p", i): v for i, v in enumerate(tp(d, f))}, **{("slice",) + k: v for k, v in pads(d, f).items()}}
def diff(a, b): return {k for k in a.keys() | b.keys() if a.get(k) != b.get(k)}
def taps(t0, keys, dt=.05): return ",".join(f"{t0 + i * dt:.2f}:{'tap=' + k if k.isupper() or k[0] in 'LR' else k}" for i, k in enumerate(keys.split()))
def push(axis, t, v=-1000, d=.25): return f"{t:.2f}:stick={axis}.{v},{t + d:.2f}:stick={axis}.0"
START, END, LOOP, LOOPA, LOOPB, XFADE, TUNE, CUTOFF, RES, FENV, REVERSE, DRIVE, RATE, AMOUNT, DEST, MODE = range(16)
ATK, DEC, SUS, REL, PAN, FADE, VELF, VOICES, FINE, FATK, CUT, FTYPE, GLIDE = 16, 17, 18, 19, 21, 27, 29, 30, 31, 34, 46, 47, 49
_, log = run("0:new,0:sounds", 1); menu = {m[3]: m[1] for m in re.finditer(r"menu (3/(\d+)/\d+) \| \d+ \| \d+ \| (.+)", log) if m[2] != "0"}
assert len(menu) >= 88, len(menu)
base = lambda name: f"0:new,0:track=1,0:tab=2,0.02:sound={menu[name]},"
keys, slices, piano = base("VIOLIN SECTION"), base("ROOM BREAK"), base("GRAND PIANO")
p = lambda *k: tuple(("p", i) for i in k); sl = lambda *q: tuple(("slice", 0, i) for i in q)

# every stick axis on every panel: what it turns is what has the mark, and nothing else
views = [(piano, "DOWN DOWN", p(START, END, LOOP, LOOPA)), (piano, "DOWN DOWN A", p(END, LOOP, LOOPA, LOOPB)), (piano, "DOWN DOWN A A", p(LOOP, LOOPA, LOOPB, XFADE)),
         (keys, "DOWN DOWN DOWN", p(TUNE, FINE, REVERSE, PAN)), (keys, "DOWN DOWN DOWN DOWN", p(ATK, DEC, SUS, REL)), (keys, "DOWN DOWN DOWN DOWN A", p(FATK, FATK + 1, FATK + 2, FATK + 3)),
         (keys, "DOWN DOWN DOWN DOWN RIGHT", p(CUTOFF, RES, FENV, DRIVE)), (keys, "DOWN DOWN DOWN DOWN RIGHT A A", p(FENV, DRIVE, FTYPE, VELF)),
         (keys, "DOWN DOWN DOWN DOWN RIGHT RIGHT", p(RATE, AMOUNT, DEST, FADE)), (keys, "DOWN DOWN DOWN DOWN RIGHT RIGHT A", p(AMOUNT, DEST, FADE, GLIDE)), (keys, "DOWN DOWN DOWN DOWN DOWN", (None,) * 4),
         (slices, "DOWN DOWN", p(CUT, TUNE, FINE) + (None,)), (slices, "DOWN DOWN RIGHT", sl(1, 2, 0, 5)), (slices, "DOWN DOWN RIGHT A A", sl(0, 5, 12, 3)), (slices, "DOWN DOWN DOWN RIGHT", p(CUTOFF, RES, FENV, DRIVE)), (slices, "DOWN DOWN DOWN RIGHT RIGHT", p(RATE, AMOUNT, DEST, FADE))]
def axis(j):
    (song, keys_, want), ax = j
    d, _ = run(song + "0.05:pad=0," + taps(.1, keys_) + ",0.55:save=@/a," + push(ax, .6, 900) + ",0.9:save=@/b," + push(ax, 1., -900, .5) + ",1.6:save=@/c", 2)
    a, b, c = (state(d, f) for f in "abc"); moved = diff(a, b) | diff(b, c); assert moved == ({want[ax]} if want[ax] else set()), (keys_, ax, want[ax], moved)
with ThreadPoolExecutor(4) as ex: n = len(list(ex.map(axis, [(v, ax) for v in views for ax in range(4)])))
print(f"STICKS: {len(views)} views, {n} axes, each turns the setting under its mark and nothing else")

# the d-pad reaches every panel and comes back out at the top; hold A + d-pad goes from choice to choice
d, _ = run(keys + taps(.1, "DOWN DOWN down=A DOWN up=A save=@/a down=A RIGHT up=A save=@/b DOWN DOWN DOWN A save=@/c RIGHT A A save=@/d B save=@/e UP UP UP UP UP RIGHT save=@/f"), 3)
a, b, c, dd, e = (tp(d, f) for f in "abcde"); assert b[START] == a[START] + 1, (a[:3], b[:3])
name = lambda d, f: re.search(r"^arm 1 .*$", text(d, f), re.M)[0]
assert c[MODE] != b[MODE] and dd[VOICES] != c[VOICES] and e[VOICES] == c[VOICES], (b[MODE], c[MODE], dd[VOICES])
assert "VIOLIN SECTION" in name(d, "e") and "VIOLIN SECTION" not in name(d, "f"), (name(d, "e"), name(d, "f"))
d, _ = run(keys + taps(.1, "DOWN DOWN A A down=A LEFT up=A save=@/a down=A RIGHT up=A save=@/b down=A RIGHT up=A save=@/c B save=@/d act=UNDO save=@/e"), 3)
v = [tp(d, f)[LOOP] * 3 // 128 for f in "abcde"]; assert v == [0, 1, 2, 1, 2], v
print("BUTTONS: every panel reached, PLAY AS and VOICES switch, B and undo bring settings back")

# slices: picked with hold A + d-pad or L2 / R2, edited alone, kept in the song, B brings one back
d, _ = run(slices + "0.05:pad=0," + taps(.1, "DOWN DOWN down=A RIGHT DOWN up=A R2 RIGHT") + "," + push(3, .6) + ",0.9:save=@/a,1:load=@/a,1.1:save=@/b,1.2:tap=B,1.25:save=@/c", 2)
a, b, c = (pads(d, f) for f in "abc"); assert set(a) == {(6, 5)} and a == b and c == {}, (a, b, c)
print("SLICES: chosen on the pads, edited alone, saved with the song")

# mouse and touch: the marks, the keys, the pads, the three buttons, a double click on a knob
def ctl(setup, i): _, log = run(setup + f",0.9:ctl={i}", 1); return [int(x) for x in re.search(rf"control {i} at ([-\d ]+)", log)[1].split()]
seq = lambda at, *c: "".join(f",{at + i * .02:.3f}:{x}" for i, x in enumerate(c))
for res in ("720x720", "640x480", "1280x800"):
    def geo(song, i): _, log = run(song + "0.8:tap=Y", 1, res); _, log = run(song + f"0.9:ctl={i}", 1, res); return [int(x) for x in re.search(rf"control {i} at ([-\d ]+)", log)[1].split()]
    x, y, w, h = geo(keys, 3240); my = y + h // 2; kx, ky, kw, kh = geo(keys, 3241); bx, by, bw, bh = geo(keys, 3205)
    d, log = run(keys + "0.1:save=@/a" + seq(.2, f"mdown={x + 3}.{my}.0.1", f"mmove={x + w // 4}.{my}", "mup", "save=@/b", "act=UNDO", "save=@/c", f"mdown={x + w - 2}.{y + 4}.0.1", f"mmove={x + w // 2}.{y + 4}", "mup", "save=@/d", "act=UNDO", f"mdown={x + w - 2}.{y + h - 4}.0.1", f"mmove={x + w * 3 // 4}.{y + h - 4}", "mup", "save=@/g", "act=UNDO")
               + seq(.7, f"mdown={bx + bw // 2}.{by + bh // 2}.0.1", "mup", "save=@/e", f"mdown={bx + bw // 2}.{by + bh // 2}.1.1", "mup", "save=@/f")
               + seq(.9, f"mdown={kx + kw // 2}.{ky + kh - 3}.0.1", "notes", "mup") + seq(1.1, f"mdown={kx + kw - 3}.{ky + kh - 3}.0.1", "mup"), 2, res, D4A_NOTELOG="1")
    a, b, c, dd, e, f, g = (tp(d, q) for q in "abcdefg")
    assert a[LOOPA:LOOPB + 1] == [0, 127] and 20 < g[LOOPA] < 60 and abs(g[LOOPB] - 95) <= 3 and g[END] == 127, (res, "the recorded loop goes on from where it is drawn", g[:6])
    assert abs(b[START] - 32) <= 2 and c == a and abs(dd[END] - 64) <= 2 and dd[START] == a[START], (res, a[:3], b[:3], dd[:3])
    assert e[MODE] != a[MODE] and f[MODE] == a[MODE], (res, dd[MODE], e[MODE], f[MODE])
    px, py, pw, ph = geo(slices, 3220 + 9); wx, wy, ww, wh = geo(slices, 3240); my = wy + wh // 2
    d, _ = run(slices + "0.1:save=@/a" + seq(.2, f"mdown={px + pw // 2}.{py + ph // 2}.0.1", "mup", f"mdown={wx + ww - 2}.{my}.0.1", f"mmove={wx + ww // 2}.{my}", "mup", "save=@/b"), 1, res)
    b = pads(d, "b"); assert set(b) == {(9, 2)} and abs(b[9, 2] - 65) <= 2, (res, b)
    qx, qy, qw, qh = geo(slices, 3000 + len(a))                     # the slice's own TUNE comes after the shared settings
    d, _ = run(slices + "0.1:pad=0" + seq(.2, f"mdown={qx + qw // 2}.{qy + qh // 3}.0.1", f"mmove={qx + qw // 2}.{qy - 60}", "mup", "save=@/a", f"mdown={qx + qw // 2}.{qy + qh // 3}.0.2", "mup", "save=@/b"), 1, res)
    assert set(pads(d, "a")) == {(0, 0)} and pads(d, "b") == {}, (res, pads(d, "a"), pads(d, "b"))
print("MOUSE AND TOUCH: marks, keys, pads, knobs and buttons at 720x720, 640x480 and 1280x800")

# a file of the user's own: X opens the browser, the file lands on this channel, keeps its place in the song and can be cut
W = D / "files"; W.mkdir()
with wave.open(str(W / "beat.wav"), "wb") as f:
    f.setnchannels(1); f.setsampwidth(2); f.setframerate(44100)
    f.writeframes(b"".join(struct.pack("<h", int(20000 * (1 - (i % 11025) / 11025) ** 6 * (1 if i // 40 % 2 else -1))) for i in range(88200)))
d, log = run("0:new,0:track=1,0:tab=2,0.02:sound=" + menu["GRAND PIANO"] + ",0.1:sample=" + str(W / "beat.wav") + ",0.2:sounds,0.3:save=@/a", 1)
own = [m[1] for m in re.finditer(r"menu (3/\d+/\d+) \| \d+ \| \d+ \| (.+)", log) if "beat" in m[2].lower()]; assert own, "the file is not in the preset menu"
d, log = run("0:new,0:track=1,0:tab=2,0.05:sample=" + str(W / "beat.wav") + f",0.1:sound={own[-1]}," + taps(.2, "DOWN DOWN DOWN DOWN DOWN A A save=@/a") + ",0.7:pad=0,0.8:tap=Y,0.95:peaks,1:load=@/a,1.1:save=@/b,1.2:peaks,1.3:tap=Y,1.5:peaks", 2)
a, b = tp(d, "a"), tp(d, "b"); assert a == b and a[MODE] * 3 // 128 == 2, (a[MODE], b[MODE])
print("YOUR FILES: in the menu, cut into slices, back after a reload")
print("SAMPLER PAGE OK")
