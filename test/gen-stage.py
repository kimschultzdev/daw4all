#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""GEN's engine pictures are editable. Every control is driven through the pad, and read back from
the engine (`genstate` logs its view, its knobs and its settings) or from the notes it plays."""
import os
import re
import subprocess
import sys
from pathlib import Path

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
OUT = Path("build/test-gen-stage").resolve()
OUT.mkdir(parents=True, exist_ok=True)
STEPS, PARTICLES, HARMONY, MELODY, ALEATORIC, BREAKBEAT = 1, 2, 3, 4, 6, 7
failed = []


def run(script, seconds=1, **extra):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(seconds), D4A_NOTELOG="1",
               D4A_DATA=str(OUT / "data"), D4A_SCRIPT=script)
    env.update(extra)
    r = subprocess.run([BIN], env=env, capture_output=True, text=True, errors="replace")
    assert r.returncode == 0, r.stderr[-800:]
    return r.stdout + r.stderr


def states(script, seconds=1):
    """each genstate line as a dict: mode, in, row, col, track, step, on, note, vel, mute, knobs, sets"""
    out = []
    for line in run(script, seconds).splitlines():
        if "genstate " not in line:
            continue
        d = {}
        for part in line.split("genstate ", 1)[1].split("|"):
            k, _, v = part.partition("=")
            d[k] = v
        for k in ("knobs", "sets"):
            d[k] = dict(x.split(":", 1) for x in d[k].split(";") if x)
        out.append(d)
    return out


def check(name, ok, detail=""):
    print(("ok      " if ok else "FAILED  ") + name + ("" if ok else "  " + str(detail)))
    if not ok:
        failed.append(name)


def seq(mode, *steps, head="0:genrow=3.0,0:tap=A,"):
    return f"0:new,0:tab=3,0:gen=0/{mode}/0," + head + ",".join("0:" + s for s in steps)


# ---- names ----------------------------------------------------------------------------------
NAMES = {STEPS: "STEP SEQUENCER", PARTICLES: "PARTICLES", HARMONY: "HARMONY", MELODY: "MELODY",
         ALEATORIC: "ALEATORIC", BREAKBEAT: "BREAKBEAT"}
for m, n in NAMES.items():
    s = states(seq(m, "genstate"))
    check(f"engine {m} is called {n}", s and s[0]["mode"] == n, s)

# ---- moving around: ENGINE on top, then KNOBS | PICTURE | TRICKS side by side -------------------
s = states(seq(STEPS, "tap=DOWN", "genstate", "tap=LEFT", "genstate", "tap=DOWN", "genstate", "tap=UP", "tap=UP",
               "genstate", head="0:genrow=0.0,"))
pos = [(x["row"], x["col"]) for x in s]
check("ENGINE > picture > KNOBS, up from the top knob is ENGINE", pos == [("3", "0"), ("1", "0"), ("1", "1"), ("0", "0")], pos)
s = states(seq(STEPS, "tap=RIGHT", "genstate", *["tap=DOWN"] * 9, "genstate", "tap=LEFT", "genstate", "tap=RIGHT",
               "tap=UP", "genstate", head="0:genrow=3.0,"))
pos = [(x["row"], x["col"]) for x in s]
check("picture > TRICKS (8 in a column) and back", pos == [("2", "0"), ("2", "7"), ("3", "0"), ("0", "0")], pos)

s = states(seq(STEPS, "genstate", "tap=B", "genstate", "tap=A", "tab=2", "act=NONE", head="0:genrow=3.0,0:tap=A,"))
check("A enters the picture, B leaves it", [x["in"] for x in s] == ["1", "0"], s)
s = states(seq(STEPS) + "0.1:tab=2,0.3:tab=3,0.4:genstate")
check("leaving the tab leaves the picture", s and s[0]["in"] == "0", s)
s = states("0:new,0:tab=3,0:gen=0/1/0,0:gen=1/3/0,0:genrow=3.0,0:tap=A,0.2:track=1,0.3:genstate")
check("another channel's engine is not entered", s and s[0]["in"] == "0" and s[0]["mode"] == "HARMONY", s)
s = states(seq(STEPS, "tap=B", "tap=B", "tap=X", "genstate", head="0:genrow=1.0,"))
check("B and X outside the picture change nothing", s and s[0]["mode"] == "STEP SEQUENCER" and s[0]["row"] == "1", s)

# ---- the SELECT pop-up lists the buttons that do something here, and only those ---------------------
PICTURE = "0:genrow=3.0,0:tap=A,"
LISTED = {
    "engine row": (STEPS, "0:genrow=0.0,", "A B Y LEFT RIGHT UP DOWN L2 R2"),
    "a knob": (STEPS, "0:genrow=1.1,", "Y RIGHT UP DOWN L2 R2"),
    "a trick": (STEPS, "0:genrow=2.1,", "A Y LEFT UP DOWN L2 R2"),
    "the picture": (PARTICLES, "0:genrow=3.0,", "A Y LEFT RIGHT UP DOWN L2 R2"),
    "inside STEP SEQUENCER": (STEPS, "0:genturn=0/24," + PICTURE + "0:tap=RIGHT,0:tap=R2,", "A B X Y LEFT RIGHT UP DOWN L2 R2"),
    "inside PARTICLES": (PARTICLES, PICTURE + "0:tap=RIGHT,", "B Y LEFT RIGHT UP DOWN"),
}
for where, (m, head, want) in LISTED.items():
    got = states(seq(m, "genstate", head=head))[0]["help"].split()
    check(f"SELECT pop-up, {where}: {want}", sorted(got) == sorted(want.split()), got)
    for b in "A B X L1 R1 L2 R2 L3 R3 LEFT RIGHT".split():
        # the mode is part of the state; GEN off logs nothing, which is a change too
        s = states(seq(m, "genstate", "down=SELECT", f"tap={b}", "up=SELECT", "genstate", head=head))
        changed = len(s) < 2 or {k: v for k, v in s[0].items()} != s[1]
        check(f"SELECT + {b}, {where}: {'works' if b in got else 'does nothing'}", changed == (b in got), s)
s = states("0:new,0:tab=3,0:genstate")
check("SELECT pop-up, GEN off: A Y LEFT RIGHT UP DOWN", s and sorted(s[0]["help"].split()) == sorted("A Y LEFT RIGHT UP DOWN".split()), s)

# ---- STEP SEQUENCER ---------------------------------------------------------------------------
s = states(seq(STEPS, "genstate", "tap=DOWN", "tap=DOWN", "tap=RIGHT", "genstate", "tap=UP", "tap=LEFT", "genstate"))
pos = [(x["track"], x["step"]) for x in s]
check("d-pad moves over tracks and steps", pos == [("0", "0"), ("2", "1"), ("1", "0")], pos)
s = states(seq(STEPS, "tap=LEFT", "tap=UP", "genstate", *["tap=RIGHT"] * 30, "genstate", *["tap=DOWN"] * 12, "genstate"))
pos = [(x["track"], x["step"]) for x in s]
check("the cursor stops at the edges", pos[:2] == [("0", "0"), ("0", "15")] and pos[2][0] == "7", pos)
s = states(seq(STEPS, *["tap=RIGHT"] * 30, *["tap=DOWN", "genstate", "tap=B", "genstate", "tap=A"] * 7))
inside = [(int(a["step"]), int(b["knobs"]["LENGTH"])) for a, b in zip(s[::2], s[1::2])]
check("the cursor stays inside each track's length", len(inside) == 7 and all(st < ln for st, ln in inside), inside)

s = states(seq(STEPS, "genstate", "tap=A", "genstate", "tap=A", "genstate"))
on = [x["on"] for x in s]
check("A switches the step on / off", len(on) == 3 and on[0] == on[2] != on[1], on)
s = states(seq(STEPS, "genstate", "tap=RIGHT", "tap=RIGHT", "tap=DOWN", "tap=B", "genstate", "tap=A", "genstate"))
check("moving and leaving edits nothing", s and s[0]["hash"] == s[1]["hash"] == s[2]["hash"], [x["hash"] for x in s])


def melodic(*steps):   # the first track that plays notes (not drums)
    base = states(seq(STEPS, *sum([["genstate", "tap=DOWN"] for _ in range(8)], [])))
    t = next(i for i, x in enumerate(base) if "NOTE" in x["knobs"])
    return states(seq(STEPS, *["tap=DOWN"] * t, *steps))


s = melodic("genstate", "down=A", "tap=UP", "up=A", "genstate", "down=A", "tap=DOWN", "tap=DOWN", "up=A", "genstate")
n = [int(x["note"]) for x in s]
check("hold A + up / down changes the note", n[1] == n[0] + 1 and n[2] == n[0] - 1, n)
check("a chord with A does not also toggle the step", s[1]["on"] == s[2]["on"] == "1", s)
s = melodic("genstate", "down=A", "tap=RIGHT", "up=A", "genstate", "down=A", "tap=LEFT", "tap=LEFT", "up=A", "genstate")
v = [int(x["vel"]) for x in s]
check("hold A + left / right changes the velocity", v[1] > v[0] > v[2], v)

s = states(seq(STEPS, "genstate", "tap=B", "genstate"))
check("the knobs follow: step inside, track outside", {"VELOCITY", "GATE", "PROB"} <= set(s[0]["knobs"]) and
      {"LENGTH", "RATE", "SWING"} <= set(s[1]["knobs"]), [list(x["knobs"]) for x in s])
for axis, knob in ((1, "VELOCITY"), (2, "GATE"), (3, "PROB")):
    st = states(seq(STEPS, "tap=RIGHT", "genstate") + f",0.1:stick={axis}.900,0.5:stick={axis}.0,0.6:genstate")
    a, b = st[0]["knobs"][knob], st[1]["knobs"][knob]
    check(f"stick {axis} edits the step's {knob}", a != b, (a, b))
st = states(seq(STEPS, "tap=RIGHT") + ",0.1:down=A,0.15:stick=2.900,0.4:stick=2.0,0.5:up=A,0.6:genstate")
check("a stick turned while A is down keeps the step", st and st[0]["on"] == "1", st)

s = states(seq(STEPS, "genstate", "tap=X", "genstate", "tap=X", "genstate"))
check("X mutes the track", [x["mute"] for x in s] == ["0", "1", "0"], s)
s = states(seq(STEPS, "tap=R2", "genstate"))
check("R2 stays inside a 16-step track", s and s[0]["step"] == "0", s)
# LENGTH is the track's knob 1: 16 -> 40 steps gives pages
s = states(seq(STEPS, *["genturn=0/24"], "genrow=3.0", "tap=A", "tap=RIGHT", "tap=R2", "genstate", "tap=R2", "genstate", "tap=R2",
               "genstate", "tap=L2", "genstate", *["tap=RIGHT"] * 30, "genstate", head=""))
check("L2 / R2 move 16 steps, within the length", [x["step"] for x in s] == ["17", "33", "33", "17", "39"], [x["step"] for x in s])

# what is drawn is what plays: silence track 1 step by step
def heard(edit):
    log = run(seq(STEPS, *edit) + ",0.1:play,2.3:stop", 3)
    played = sorted((round(float(l.split()[3])), int(l.split()[4])) for l in log.splitlines() if l.startswith("notelog gen"))
    return [x for x in played if x[1] == 36]        # the kick, track 1: other tracks play by chance


base, off = heard([]), heard(["tap=A"])
gone = [x for x in base if x not in off]
check("a step switched off is not played", gone and all(t % 384 == 0 for t, _ in gone) and not [x for x in off if x not in base],
      (gone, [x for x in off if x not in base]))
check("a muted track is not played", len(heard(["tap=X"])) < len(base))


def printed(name, during):
    run(seq(STEPS) + f",0:act=LOOP,0.1:play,{during}8.3:print=0,8.4:save={OUT}/{name}.d4a", 9)
    return sorted(tuple(map(int, l.split()[1:5])) for l in (OUT / f"{name}.d4a").read_text().splitlines() if l.startswith("n "))


# editing a pitch auditions nothing into the engine's output while it plays: up and down again = the same print
a = printed("quiet-a", "")
b = printed("quiet-b", "2.05:down=A,2.05:tap=UP,2.05:tap=UP,2.05:tap=DOWN,2.05:tap=DOWN,2.05:up=A,")
check("editing a note adds nothing to PRINT", a and a == b, (len(a), len(b), [x for x in b if x not in a][:5]))

# the R36 Ultra's SDL clock counts from 1970: in ms that does not fit 32 bits, and PARTICLES stood still
ULTRA = "1798054619.029"


def played(mode, steps, **extra):
    log = run(f"0:new,0:track=1,0:tab=3,0:gen=1/{mode}/0,0:genrow=3.0,0:tap=A,{steps}0.1:play", 8, **extra)
    return sum(l.startswith("notelog gen") for l in log.splitlines())


for m, n in NAMES.items():
    a, b = played(m, ""), played(m, "", D4A_CLOCK0=ULTRA)
    check(f"{n} plays on a clock that counts from 1970", a and b > a * 0.7, (a, b))
for i in range(1, 6):
    b = played(PARTICLES, "0:tap=UP," * i, D4A_CLOCK0=ULTRA)
    check(f"PARTICLES physics {i} plays on that clock", b > 10, b)

# ---- the settings of the other five ----------------------------------------------------------
BOXES = {PARTICLES: ["PHYSICS", "PARTICLE", "RANGE", "GATE"], HARMONY: ["VOICING", "CHORD LENGTH", "BASS PATTERN", "CHORD GATE", "BASS GATE"],
         MELODY: ["STYLE", "PHRASE LENGTH", "GATE"], ALEATORIC: ["ALGORITHM", "STEP RATE", "GATE"], BREAKBEAT: ["LOOP LENGTH"]}
for m, boxes in BOXES.items():
    s = states(seq(m, "genstate"))
    check(f"{NAMES[m]} shows {', '.join(boxes)}", s and list(s[0]["sets"]) == boxes, s)
    for i, box in enumerate(boxes):
        right = ["tap=RIGHT"] * i
        s = states(seq(m, *right, "genstate", "tap=DOWN", "genstate", "tap=UP", "genstate", "tap=UP", "genstate"))
        v = [x["sets"][box] for x in s]
        check(f"{NAMES[m]} {box}: up / down changes it", len(set(v)) > 1, v)
        others = [{k: w for k, w in x["sets"].items() if k != box} for x in s]
        check(f"{NAMES[m]} {box}: nothing else changes", all(o == others[0] for o in others), others)
        check(f"{NAMES[m]} {box}: the selected box is {i}", s[0]["box"] == str(i), s[0])
    last = len(boxes) - 1
    s = states(seq(m, "tap=LEFT", "genstate", *["tap=RIGHT"] * 5, "genstate"))
    check(f"{NAMES[m]}: the box cursor stops at the edges", [x["box"] for x in s] == ["0", str(last)], s)
    st = states(seq(m) + ",0:genstate,0.1:stick=1.-900,0.5:stick=1.0,0.6:genstate")
    k = [list(x["knobs"].values()) for x in st]
    check(f"{NAMES[m]}: the sticks still turn the knobs", k[0][1] != k[1][1], k)

# every value of every setting has a name, and all of them can be reached
WANT = {(PARTICLES, 0): 6, (PARTICLES, 1): 6, (PARTICLES, 2): 4, (HARMONY, 0): 7, (HARMONY, 1): 3, (HARMONY, 2): 7,
        (MELODY, 0): 9, (MELODY, 1): 3, (ALEATORIC, 0): 6, (ALEATORIC, 1): 6, (BREAKBEAT, 0): 3}
for (m, i), n in WANT.items():
    walk = sum([["tap=UP", "genstate"] for _ in range(10)], []) + sum([["tap=DOWN", "genstate"] for _ in range(20)], [])
    s = states(seq(m, *["tap=RIGHT"] * i, *walk))
    box = BOXES[m][i]
    got = {x["sets"][box] for x in s}
    check(f"{NAMES[m]} {box}: {n} values, each named", len(got) == n and all(re.fullmatch(r"[A-Z0-9 /.+-]{2,16}", g) for g in got), got)

# HARMONY's PROGRESSION is the one knob with two names: the degrees as its value, the nickname under it
walk = states(seq(HARMONY, *["genstate", "genturn=0/1"] * 37))
pairs = [(x["knobs"]["PROGRESSION"], x["nick"]) for x in walk]
check("every progression has its own nickname", len(set(n for _, n in pairs)) == 36 and pairs[0] == pairs[36] and all(n for _, n in pairs), pairs)
check("the technical name stays the value", ("I-V-vi-IV", "SING-ALONG") in pairs and ("vi-IV-I-V", "ANTHEM") in pairs
      and not {v for v, _ in pairs} & {n for _, n in pairs}, pairs)
# the chord functions under the circle: as plain triads and sevenths they spell the progression's own name
plain = {x["nick"]: x for x in states(seq(HARMONY, "genturn=1/-4", *["genstate", "genturn=0/1"] * 36))}
for nick, want in {"SING-ALONG": "I V vi IV", "ANTHEM": "vi IV I V", "JAZZ HOME": "ii7 V7 I7M", "EPIC": "i bVI bIII bVII",
                   "DARK DNB": "i bVI iv v", "LIQUID": "IV7M iii7 ii7 I7M", "VICTORY": "bVI bVII I", "BITTERSWEET": "I III IV iv"}.items():
    check(f"chord functions of {nick}: {want}", plain[nick]["degrees"] == want, plain[nick]["degrees"])
check("every chord of every progression has a function and a name", all(
    len(x["degrees"].split()) == len(x["chords"].split()) > 1 for x in plain.values()), [(n, x["degrees"], x["chords"]) for n, x in plain.items()])
# ... and the one that sounds reads the same there and in the circle, at every EXTENSIONS value
bad = []
for ext in range(5):
    for p in range(0, 36, 5):
        s = states(seq(HARMONY, "genturn=1/-4", f"genturn=1/{ext}", f"genturn=0/{p}") + ",0.1:play,0.9:genstate,2.9:genstate", 4)
        for x in s:
            i = int(x["now"])
            if (x["degrees"].split()[i], x["chords"].split()[i]) != (x["roman"], x["symbol"]):
                bad.append((ext, x["nick"], i, x["degrees"], x["chords"], x["roman"], x["symbol"]))
check("the sounding chord reads the same under the circle and inside it", not bad, bad[:4])
for m in NAMES:
    if m != HARMONY:
        s = states(seq(m, "genstate"))
        check(f"{NAMES[m]} shows technical names only", s and s[0]["nick"] == "", s)

# settings travel with the song
f = OUT / "settings.d4a"
s = states(seq(PARTICLES, "tap=UP", "genstate", f"save={f}", "tap=UP", "tap=UP", "genstate", f"load={f}", "genstate"))
check("a setting is saved with the song", s[0]["sets"] == s[2]["sets"] != s[1]["sets"], [x["sets"] for x in s])

# no screen shows seq4all's own symbol codes
for m in NAMES:
    s = states(seq(m, *["genturn=0/1", "genstate"] * (31 if m == HARMONY else 3), *["tap=RIGHT"] * 3))
    text = " ".join(" ".join(list(x["knobs"]) + list(x["knobs"].values()) + list(x["sets"].values())) for x in s)
    check(f"{NAMES[m]}: plain letters only", s and all(32 <= ord(c) < 127 for c in text), repr(text[:120]))

print(f"gen stage: {'%d FAILED' % len(failed) if failed else 'OK, six engine pictures edit what they show'}")
sys.exit(bool(failed))
