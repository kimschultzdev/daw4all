#!/usr/bin/env python3
"""Mouse and computer keyboard: the usual ways of a desktop DAW, checked in the saved song.
Every drag is one undo step, and nothing here is needed on a handheld."""
import os, re, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"; D = Path(tempfile.mkdtemp())
def run(script, secs=2, res="1280x800"):
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(D), D4A_RES=res, D4A_SCRIPT=script.replace("@", str(D))))
    assert p.returncode == 0 and "unknown command" not in p.stderr and "does nothing" not in p.stderr, p.stderr[-900:]; return p.stderr
def geo(log, what): return [int(x) for x in re.search(rf"test: {what} ([-\d ]+)", log)[1].split()]
def ctl(setup, *ids):
    log = run(setup + "".join(f",0.9:ctl={i}" for i in ids), 1)
    out = []
    for i in ids: x, y, w, h = geo(log, f"control {i} at"); out.append((x + w // 2, y + h // 2, w, h))
    return out
def clips(f): return sorted(tuple(int(l.split()[k]) for k in (2, 4, 5)) for l in (D / f).read_text().splitlines() if l.startswith("clip "))
def notes(f): return sorted(tuple(int(v) for v in l.split()[1:4]) for l in (D / f).read_text().splitlines() if re.match(r"n \d", l))
def tp(f, t): return [int(x) for x in re.search(rf"^tp {t} (.*)$", (D / f).read_text(), re.M)[1].split()]
seq = lambda at, *cmds: "".join(f",{at + i * .01:.3f}:{c}" for i, c in enumerate(cmds))

# ---- ARRANGE ----
base = "0:new,0:tab=0"
x0, y0, bw, rh, _, _ = geo(run(base + ",0.5:arrgeo", 1), "arrange")
at = lambda bar, tr: (x0 + int((bar + .5) * bw), y0 + int((tr + .5) * rh)); X = lambda p: f"{p[0]}.{p[1]}"
two = seq(.1, f"mdown={X(at(2, 1))}.0.1", "mup", f"mdown={X(at(2, 1))}.0.2", "mup", "tab=0")
run(base + two + ",0.3:save=@/a" + seq(.4, f"mdown={X(at(2, 1))}.0.1", f"mmove={X(at(3, 1))}", f"mmove={X(at(4, 2))}", "mup", "save=@/b", "act=UNDO", "save=@/c")
    + seq(.6, f"mdown={X(at(2, 1))}.0.1.2", f"mmove={X(at(5, 0))}.2", "mup", "save=@/d") + seq(.8, f"mdown={X(at(5, 0))}.1.1", "mup", "save=@/e", "key=ctrl+z", "save=@/f"))
a, b, c, d, e, f = (clips(k) for k in "abcdef"); (tr, st, ln), = a
assert (tr, st) == (1, 768), a
assert b == [(2, st + 768, ln)] and c == a, (a, b, c)
assert len(d) == 2 and a[0] in d and (0, st + 1152, ln) in d and e == a and f == d, (d, e, f)
edge = x0 + int((st + ln) / 384 * bw) - 2, at(2, 1)[1]
run(base + two + seq(.4, f"mdown={X(edge)}.0.1", f"mmove={edge[0] + 40}.{edge[1]}", f"mmove={edge[0] + bw}.{edge[1]}", "mup", "save=@/g", "act=UNDO", "save=@/h"))
assert clips("g") == [(tr, st, ln + 384)] and clips("h") == a, (clips("g"), clips("h"))
run(base + seq(.2, f"mdown={x0 + bw + 2}.{y0 - 6}.0.1", f"mmove={x0 + 2 * bw}.{y0 - 6}", f"mmove={x0 + 3 * bw + 2}.{y0 - 6}", "mup", "save=@/l"))
assert re.search(r"^loop .*\b384 768\b|loop[^\n]* 384 768", (D / "l").read_text(), re.M), "loop"
print("ARRANGE: double click makes a clip, drag moves it, Ctrl-drag copies it, an edge trims it, the ruler sets the loop; one undo each")

# ---- ROLL ----
roll = "0:new,0:tab=0" + two + ",0.3:track=1,0.31:tab=1"
gx, gy, cw, nh, step, top, ly, lh = geo(run(roll + ",0.6:rollgeo", 1), "roll")
cell = lambda s, r: f"{gx + int((s - step + .5) * cw)}.{gy + int((r + .5) * nh)}"
run(roll + seq(.4, f"mdown={cell(step + 4, 3)}.0.1", f"mmove={cell(step + 7, 3)}", "mup", "save=@/a") + seq(.5, f"mdown={cell(step + 5, 3)}.0.1", f"mmove={cell(step + 9, 5)}", "mup", "save=@/b", "act=UNDO", "save=@/c")
    + seq(.7, f"mdown={gx + int(4.5 * cw)}.{ly + lh // 4}.0.1", "mup", "save=@/v") + seq(.8, f"mdown={cell(step + 5, 3)}.1.1", "mup", "save=@/d", "key=ctrl+z", "save=@/e"))
a, b, c, d, e = (notes(k) for k in "abcde"); (t0, l0, p0), = a
assert (t0, l0, p0) == ((step + 4) * 24, 4 * 24, top - 3), a
assert b == [(t0 + 4 * 24, l0, p0 - 2)] and c == a and d == [] and e == a, (b, c, d, e)
vel = [int(l.split()[4]) for l in (D / "v").read_text().splitlines() if re.match(r"n \d", l)]; assert vel and 85 < vel[0] < 112, vel
print("ROLL: a click with a drag draws a note, a drag moves it, the strip below sets its velocity, right click deletes")

# ---- things that turn: drag, fine, wheel, double click ----
syn = "0:new,0:track=2,0:tab=2"
(kx, ky, _, _), = ctl(syn, 3004)
run(syn + ",0.1:save=@/a" + seq(.2, f"mdown={kx}.{ky}.0.1", f"mmove={kx}.{ky - 40}", f"mmove={kx}.{ky - 80}", "mup", "save=@/b", "act=UNDO", "save=@/c") + seq(.4, f"wheel={kx}.{ky}.0.-1", "save=@/d")
    + seq(.5, f"mdown={kx}.{ky}.0.1", f"mmove={kx}.{ky + 60}.1", "mup", "save=@/e", f"mdown={kx}.{ky}.0.2", "mup", "save=@/f"))
v = {k: tp(k, 2)[4] for k in "abcdef"}
assert v["b"] != v["a"] == v["c"] == v["f"] and v["d"] < v["a"] and 0 < v["d"] - v["e"] < 12, v
mix = "0:new,0:tab=5"
(fx, fy, _, _), (mx, my, _, _) = ctl(mix, 4000 + 5 * 16 + 6, 4000 + 5 * 16 + 8)
run(mix + ",0.1:save=@/a" + seq(.2, f"mdown={fx}.{fy}.0.1", f"mmove={fx}.{fy + 60}", "mup", "save=@/b", f"mdown={fx}.{fy}.0.2", "mup", "save=@/c", f"mdown={mx}.{my}.0.1", "mup", "save=@/d"))
same = lambda p, q: (D / p).read_text() == (D / q).read_text()
assert not same("a", "b") and same("a", "c") and not same("a", "d")
print("KNOBS AND FADERS: drag, Shift for fine, wheel, double click for the default")

# ---- keys ----
run(base + two + seq(.4, "key=ctrl+c", "track=2", "key=ctrl+v", "save=@/a", "key=ctrl+z", "save=@/b", "key=ctrl+shift+z", "save=@/c", "key=ctrl+a", "key=delete", "save=@/d", "key=ctrl+z", "save=@/e"))
a, b, c, d, e = (clips(k) for k in "abcde"); assert len(a) == 2 and len(b) == 1 and c == a and d == [] and e == a, (a, b, c, d, e)
(D / "x").write_text((D / "a").read_text())
log = run(base + seq(.1, "save=@/a", "track=1", "key=m", "save=@/m", "key=m", "key=s", "save=@/s", "key=s", "key=a", "save=@/r", "key=a", "key=l", "save=@/o", "key=l", "save=@/z"))
assert same("a", "z") and len({(D / k).read_text() for k in "amsro"}) == 5, "M S A L"
pages = run("0:new" + seq(.1, *[c for i in range(7) for c in (f"key=f{i + 1}", "page")], "key=tab", "page", "key=shift+tab", "page"))
assert [int(x) for x in re.findall(r"test: page (\d)", pages)] == [0, 1, 2, 3, 4, 5, 6, 0, 6], pages
# ALT + arrows change a value, SHIFT + arrows nudge, ESC never deletes
run(mix + seq(.2, "track=1", "tab=5", "key=up", "key=alt+up", "save=@/a", "key=ctrl+z", "save=@/b") + seq(.5, "tab=0") + ",0.6:save=@/c,0.62:key=escape,0.63:key=escape,0.65:save=@/d")
assert not same("a", "b") and same("c", "d")
# musical typing: letters are notes, Z X octaves; off again they are shortcuts
log = run("0:new,0:track=1" + seq(.1, "key=ctrl+k", "notes", "keydown=a", "keydown=d", "notes", "keyup=a", "keyup=d", "key=x", "keydown=a", "notes", "keyup=a", "notes", "save=@/t", "key=ctrl+k", "key=m", "save=@/u"))
held = re.findall(r"test: held([ \d]*)", log); held = [[int(x) for x in h.split()] for h in held]
assert held[0] == [] and held[1] == [48, 52] and held[2] == [60] and held[3] == [] and not same("t", "u"), held
# a name is typed, letter keys do nothing else meanwhile
run("0:new" + seq(.1, "key=ctrl+comma", "sel=18", "key=return", "key=backspace", "text=night drive 2", "key=m", "key=return")); assert any("NIGHT DRIVE 2" in str(p) for p in D.rglob("*")), list(D.rglob("*"))
print("KEYS: clipboard, undo, M S A L, pages, Alt and Shift arrows, musical typing, typed names; Esc lets go and never deletes")

# ---- split view: a click moves the focus to the page under it ----
big = "0:new,0:uisize=50,0:tab=0"
gx, gy, gw, gh = geo(run(big + ",0.1:tab=5,0.5:ctl=6001", 1, "1920x1080"), "control 6001 at"); cx, cy = gx + gw // 2, gy + gh // 2
log = run(big + seq(.1, "tab=5", "page", f"mdown={cx}.{cy}.0.1", "mup", "page"), res="1920x1080"); assert re.findall(r"test: page (\d)", log) == ["5", "0"], log
print("SPLIT VIEW: ARRANGE and MIX together, a click takes the focus there"); print("MOUSE AND KEYS OK")
