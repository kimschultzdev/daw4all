#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""Every edit on a clip whose PLAY WINDOW is not the whole source.
A windowed clip must sound and export exactly like the same clip already cropped, and no edit
except CROP may change or lose the retained (gray) notes outside the window.
All checks run; the failures are listed together."""
import os
import subprocess
import sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = os.path.abspath("build/test-clip-window")
os.makedirs(D, exist_ok=True)
BASE = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_DATA=D, D4A_RES="720x720")
STEP, BAR = 24, 384


def run(script, seconds=1, **env):
    r = subprocess.run([BIN], env=dict(BASE, D4A_SECONDS=str(seconds), D4A_SCRIPT=script, **env), capture_output=True)
    assert r.returncode == 0, "exit %d: %s" % (r.returncode, r.stderr[-300:])
    return r


run("0:new,0.1:save=" + D + "/empty.d4a")
HEAD = []
for line in open(D + "/empty.d4a"):
    if line.startswith("end"):
        break
    HEAD.append(line.rstrip("\n"))


def clip(idx, start, length, notes, window=0, source=0, lane=None, link=0):
    rows = ["clip %d 0 0 %d %d -1" % (idx, start, length)]
    if source:
        rows.append("source %d %d" % (idx, source))
    if window:
        rows.append("region %d %d %d" % (idx, window, length))
    if link:
        rows.append("link %d" % link)
    rows.append("lanes 0 1")
    if lane:
        rows.append("lane 0 " + "".join("%02x" % v for v in lane))
    return rows + ["n %d %d %d %d" % n for n in notes]


def write(name, *clips):
    with open("%s/%s.d4a" % (D, name), "w") as f:
        f.write("\n".join(HEAD + [r for c in clips for r in c] + ["end"]) + "\n")


def read(name):
    clips, c = [], None
    for line in open("%s/%s.d4a" % (D, name)):
        w = line.split()
        if not w:
            continue
        if w[0] == "clip":
            c = dict(start=int(w[4]), len=int(w[5]), window=0, notes=[], lane=[], link=0)
            clips.append(c)
        elif w[0] == "region":
            c["window"] = int(w[2])
        elif w[0] == "link":
            c["link"] = int(w[1])
        elif w[0] == "lane" and w[1] == "0":
            c["lane"] = [int(w[2][i:i + 2], 16) for i in range(0, len(w[2]), 2)]
        elif w[0] == "n" and c:
            c["notes"].append(tuple(map(int, w[1:5])))
    return clips


def heard(clips):
    out = []
    for c in clips:
        for t, l, p, v in c["notes"]:
            if c["window"] <= t < c["window"] + c["len"]:
                out.append((c["start"] + t - c["window"], min(l, c["window"] + c["len"] - t), p))
    return sorted(out)


def edit(src, script, seconds=1, tab=1):
    run("0:load=%s/%s.d4a,0:track=0,0:bar=0,0:clip=0,0.02:tab=%d%s,%.2f:save=%s/out.d4a" % (D, src, tab, script, seconds - .1, D), seconds)
    return read("out")


hold = lambda t, mod, b: ",%.2f:down=%s,%.2f:tap=%s,%.2f:up=%s" % (t, mod, t + .02, b, t + .04, mod)

PRE = [(5, 12, 60, 90), (101, 12, 60, 90)]
WIN = [(389, 12, 62, 100), (480, 24, 64, 100), (590, 24, 71, 100), (760, 48, 65, 100)]
POST = [(905, 24, 67, 90), (1100, 24, 69, 90)]
LANE = [20] * 16 + [127 - 7 * i for i in range(16)] + [64] * 8
write("win", clip(0, 0, BAR, PRE + WIN + POST, 384, 1152, LANE))
write("nolane", clip(0, 0, BAR, PRE + WIN + POST, 384, 1152))
CROPPED = [(t - 384, min(l, 768 - t), p, v) for t, l, p, v in WIN]
write("cropped", clip(0, 0, BAR, CROPPED, lane=LANE[16:32]))
outside = lambda c: [n for n in c["notes"] if n in PRE + POST]
failures = []


def check(fn):
    try:
        fn()
    except AssertionError as e:
        failures.append("%s: %s" % (fn.__doc__, str(e)[:260]))
    except Exception as e:
        failures.append("%s: %r" % (fn.__doc__, e))


@check
def playback():
    "playback and automation match the cropped clip"
    for n in ("win", "cropped", "nolane"):
        run("0:load=%s/%s.d4a,0.1:play" % (D, n), 3, D4A_WAV="%s/%s.wav" % (D, n))
    wav = {n: open("%s/%s.wav" % (D, n), "rb").read() for n in ("win", "cropped", "nolane")}
    assert wav["cropped"] != wav["nolane"], "fixture: the lane must be audible"
    assert wav["win"] == wav["cropped"], "rendered audio differs"


@check
def midi_export():
    "MIDI export matches the cropped clip"
    for n in ("win", "cropped"):
        run("0:load=%s/%s.d4a,0.1:midiexport=%s/%s.mid" % (D, n, D, n))
    assert open(D + "/win.mid", "rb").read() == open(D + "/cropped.mid", "rb").read(), "exported files differ"


@check
def quantise():
    "quantise touches only the window"
    c = edit("win", hold(.1, "SELECT", "L2"))[0]
    assert outside(c) == PRE + POST, c["notes"]
    assert sorted(n[0] for n in c["notes"] if n not in PRE + POST) == [384, 480, 600, 767], c["notes"]


@check
def split():
    "split cuts at the playhead and keeps every note"
    before = read("win")
    after = edit("win", ",0.05:locate=0.5" + hold(.2, "A", "L3"), tab=0)
    assert [(c["start"], c["len"]) for c in after] == [(0, 192), (192, 192)], [(c["start"], c["len"]) for c in after]
    assert heard(after) == [n if n[0] + n[1] <= 192 or n[0] >= 192 else (n[0], 192 - n[0], n[2]) for n in heard(before)], heard(after)
    assert sum(len(c["notes"]) for c in after) == len(PRE + WIN + POST), after
    assert after[1]["lane"][:8] == LANE[24:32], after[1]["lane"]
    os.replace(D + "/out.d4a", D + "/split.d4a")
    assert edit("split", "", tab=0) == after, "the halves changed on reload"


@check
def resize_after_split():
    "a clip resized to a shorter length stays short on reload"
    c = edit("win", ",0.05:locate=0.5" + hold(.2, "A", "L3"), tab=0)
    os.replace(D + "/out.d4a", D + "/again.d4a")
    r = edit("again", "", tab=0)
    assert r[0]["start"] + r[0]["len"] <= r[1]["start"], [(x["start"], x["len"]) for x in r]


@check
def linked_split():
    "splitting one linked copy leaves a copy with another window alone"
    notes = PRE + WIN + POST
    write("linked", clip(0, 0, BAR, notes, 384, 1152, link=1), clip(1, 768, BAR, notes, 0, 1152, link=1))
    before = heard(read("linked")[1:])
    r = edit("linked", ",0.05:locate=0.5" + hold(.2, "A", "L3"), tab=0)
    other = [c for c in r if c["start"] == 768]
    assert len(other) == 1 and other[0]["len"] == BAR and heard(other) == before, r


@check
def duplicate_range():
    "duplicate range cuts a windowed clip at the band edge and repeats what played"
    seed = clip(1, 0, BAR, [(0, 24, 40, 90)])
    seed[0] = "clip 1 1 0 0 %d -1" % BAR                  # channel 2: LOOP EDIT takes its band from this clip
    write("dup", clip(0, 192, BAR, PRE + WIN + POST, 384, 1152), seed)
    one = heard([c for c in read("dup") if c["start"] == 192])
    run("0:load=%s/dup.d4a,0:tab=0,0:track=1,0:bar=0,0.1:act=SELECT_MODE,0.3:tap=Y,0.6:save=%s/out.d4a" % (D, D))
    got = [n for n in heard(read("out")) if n[2] != 40]
    cut = [(t, min(l, BAR - t), p) if t < BAR else (t, l, p) for t, l, p in one]
    want = [n for n in cut if n[0] < BAR]
    want = sorted(want + [(t + BAR, l, p) for t, l, p in cut])
    assert got == want, (got, want)


@check
def legato():
    "legato stays inside the window"
    c = edit("win", hold(.1, "A", "L3"))[0]
    assert outside(c) == PRE + POST, c["notes"]
    assert [(t, l) for t, l, p, v in c["notes"] if 384 <= t < 768] == [(389, 91), (480, 110), (590, 170), (760, 8)], c["notes"]


@check
def note_length():
    "the right stick can lengthen a note inside a late window"
    c = edit("win", ",0.05:cell=20.64,0.1:stick=2.1000,0.5:stick=2.0")[0]
    assert [l for t, l, p, v in c["notes"] if t == 480][0] > 24, c["notes"]


@check
def cursor():
    "the left stick reaches notes outside the window"
    c = edit("win", ",0.05:cell=40.67,0.1:stick=0.300,0.13:stick=0.0,0.2:cell=45.69,0.25:tap=B")[0]
    assert all(t != 1100 for t, l, p, v in c["notes"]), c["notes"]
    c = edit("win", ",0.05:cell=30.72,0.1:stick=0.1000,0.9:stick=0.0,0.95:tap=A", 2)[0]
    placed = [t for t, l, p, v in c["notes"] if p == 72]
    assert placed and placed[0] >= 768, placed


@check
def paste():
    "copy and paste work inside a late window"
    c = edit("win", ",0.05:cell=16.80" + hold(.1, "SELECT", "L1") + ",0.2:cell=32.80" + hold(.3, "SELECT", "R1"))[0]
    assert (480 + BAR, 24, 64, 100) in c["notes"], c["notes"]


@check
def double():
    "doubling repeats the window and keeps the retained notes"
    r = edit("win", hold(.1, "SELECT", "A"))
    one = heard(read("win"))
    assert r[0]["len"] == 2 * BAR, r[0]["len"]
    assert heard(r) == sorted(one + [(t + BAR, l, p) for t, l, p in one]), heard(r)
    kept = sorted(p for t, l, p, v in r[0]["notes"] if not r[0]["window"] <= t < r[0]["window"] + r[0]["len"])
    assert kept == [60, 60, 67, 69], r[0]["notes"]
    assert r[0]["lane"][16:48] == LANE[16:32] * 2, r[0]["lane"]


@check
def record():
    "recording lands in the window"
    c = edit("win", ",0.05:countin=0,0.05:recmode=0,0.06:act=RECORD,0.1:play,1.1:noteon=50/100,1.3:noteoff=50,1.6:stop", 2, tab=0)[0]
    got = [t for t, l, p, v in c["notes"] if p == 50]
    assert len(got) == 1 and 384 + 144 <= got[0] <= 384 + 240, got
    assert outside(c) == PRE + POST, c["notes"]


@check
def replace():
    "REPLACE recording erases what plays and nothing else"
    c = edit("win", ",0.05:countin=0,0.05:recmode=1,0.06:act=RECORD,0.1:play,2.5:stop", 3, tab=0)[0]
    assert c["notes"] == PRE + POST, c["notes"]


@check
def lanes():
    "automation is edited where the cursor is, inside the lane"
    c = edit("win", ",0.05:lane=2,0.05:cell=20.60,0.1:tap=B")[0]
    assert c["lane"][20] == 255 and c["lane"][19] == LANE[19], c["lane"]
    far = [(0, 24, 60, 90), (12000, 24, 60, 90)]
    write("far", clip(0, 0, BAR, far, 0, 12024))
    c = edit("far", ",0.05:lane=2,0.05:cell=490.60,0.1:tap=UP,0.2:shot=%s/far.png" % D)[0]
    assert c["notes"] == far, c["notes"]
    assert not [l for l in open(D + "/out.d4a") if l.startswith("lane 1")], "an edit past step 256 wrote into the other lane"


def moved(script, seconds=1, src="long"):
    return edit(src, ",0.05:down=SELECT" + script + ",%.2f:up=SELECT" % (seconds - .15), seconds)[0]


write("long", clip(0, 0, BAR, [(0, 24, 60, 90), (6000, 24, 64, 90)], 0, 6144))


@check
def flick():
    "a flick moves the window one 1/16, a hold speeds up to bars"
    assert moved(",0.10:stick=2.1000,0.16:stick=2.0")["window"] == STEP
    assert moved(",0.10:stick=2.1000,0.16:stick=2.0,0.3:stick=2.-1000,0.36:stick=2.0")["window"] == 0
    c = moved(",0.10:stick=2.1000,3.0:stick=2.0", 4)
    assert c["window"] >= 6 * BAR and c["window"] % BAR == 0, c["window"]
    c = moved(",0.10:stick=2.1000,5.7:stick=2.0", 6)
    assert c["window"] == 6144 - BAR and c["len"] == BAR and len(c["notes"]) == 2, c


@check
def flick_length():
    "a flick resizes by one 1/16 and never moves the window start"
    c = moved(",0.10:stick=3.1000,0.16:stick=3.0", src="win")
    assert (c["window"], c["len"]) == (384, BAR - STEP), (c["window"], c["len"])
    c = moved(",0.10:stick=3.-1000,2.5:stick=3.0", 3, src="win")
    assert (c["window"], c["len"]) == (384, 768), (c["window"], c["len"])


@check
def crop():
    "CROP keeps what plays, drops the rest, and one undo restores it"
    c = edit("win", hold(.1, "SELECT", "R2"))[0]
    assert (c["window"], c["len"], c["notes"], c["lane"]) == (0, BAR, CROPPED, LANE[16:32]), c
    assert not [l for l in open(D + "/out.d4a") if l.startswith("source")], "source extent survived the crop"
    c = edit("win", hold(.1, "SELECT", "R2") + hold(.3, "SELECT", "Y"))[0]
    assert (c["window"], c["notes"], c["lane"]) == (384, PRE + WIN + POST, LANE), c


@check
def crop_linked():
    "CROP on a linked copy never cuts the other copy"
    notes = PRE + WIN + POST
    write("linked", clip(0, 0, BAR, notes, 384, 1152, link=1), clip(1, 768, BAR, notes, 0, 1152, link=1))
    r = edit("linked", hold(.1, "SELECT", "R2"))
    assert r[0]["notes"] == CROPPED and r[1]["notes"] == notes, r


@check
def overview():
    "the overview strip shows notes that are off screen, and the window"
    def shot(name, note, window=0):
        write(name, clip(0, 0, BAR, [(0, 24, 60, 90), note], window, 6144))
        run("0:load=%s/%s.d4a,0:track=0,0:bar=0,0:clip=0,0:tab=1,0:cell=0.60,0.2:shot=%s/%s.png" % (D, name, D, name))
        return open("%s/%s.png" % (D, name), "rb").read()
    base = shot("ov-base", (6000, 24, 64, 90))
    assert shot("ov-note", (3000, 24, 64, 90)) != base, "a hidden note moved and nothing on screen changed"
    assert shot("ov-window", (6000, 24, 64, 90), 4608) != base, "the window moved off screen and nothing changed"


if failures:
    print("clip window: %d FAILED" % len(failures))
    for f in failures:
        print("  - " + f)
    sys.exit(1)
print("clip window: OK, playback, automation, MIDI export, every edit, recording, flick / hold and CROP")
