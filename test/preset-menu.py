#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""The preset menu (PLUGIN | CATEGORY | PRESET) and what songs remember about WAVE4ALL.
Real button taps, checked in the saved song and in the MIDI OUT log.
FOLDER: a sound is its name: adding, removing or restoring .w4p files never changes a song.
MENU:   opens on the channel's sound, B restores it, A is one undo step, WAVE4ALL full = no change.
MIDI:   16 channels, and every preview note is released on the channel it was played on."""
import os, re, shutil, subprocess, sys, tempfile
from pathlib import Path

BIN = Path(sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host").resolve()
WAVES = Path("port/daw4all/wave").resolve()
tmp = tempfile.TemporaryDirectory(prefix="d4a-presets-")
ROOT = Path(tmp.name)

def run(script, seconds=2.5, demo=0, data="data", **env):
    env.setdefault("D4A_WAVE", str(WAVES))
    (ROOT / data).mkdir(exist_ok=True)
    e = dict(os.environ, D4A_TEST="1", D4A_DEMO=str(demo), D4A_DATA=str(ROOT / data), D4A_SECONDS=str(int(seconds + 1)),
             D4A_SCRIPT=script.replace("@", str(ROOT)), **env)
    p = subprocess.run([str(BIN)], env=e, capture_output=True, text=True, timeout=60)
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-1500:]
    return p.stderr

def taps(start, keys, gap=0.05):
    """a list of button taps as script events; returns the script and the time after it"""
    out = []
    for k in keys.split():
        out.append(f"{start:.2f}:tap={k}")
        start += gap
    return ",".join(out), start

class Ch:
    """one channel of a saved song"""
    def __init__(self, name, t):
        text = (ROOT / name).read_text().splitlines()
        tr = next(l for l in text if l.startswith(f"track {t} ")).split(None, 8)
        g = next(l for l in text if l.startswith(f"gen {t} ")).split(" ", 7)
        self.engine, self.preset = int(tr[2]), int(tr[3])
        self.p = [int(v) for v in next(l for l in text if l.startswith(f"tp {t} ")).split()[2:]]
        self.place, self.wave, self.sound = int(g[4]), int(g[6]) if len(g) > 6 else None, g[7] if len(g) > 7 else ""
    def key(self): return self.engine, self.preset, self.wave, self.sound if self.wave else "", self.p

def clips(name): return sum(l.startswith("clip ") for l in (ROOT / name).read_text().splitlines())
def plays(log): return {int(a): b for a, b in re.findall(r"test: ch (\d+) \|.*\| plays (.*)", log)}

# The checks below name places in the menu, so they run on the 51 sounds that songs saved before 1.3 can
# mean. ALL is the whole library, and only the last menu check uses it.
OLD = [
    "808 BOOM", "ACID LINE", "ACID PLUCK", "ARP SPARKLE", "BERLIN SEQ", "CHIP LEAD", "CHORUS PWM PAD",
    "DARK DRONE", "DEEP HOUSE PLUCK", "DONK", "DOWNLIFTER", "DUB SIREN", "FAT MONO LEAD", "FM GROWL",
    "FM KEYS", "FOLD BEAST", "FUNK CLAV", "FUTURE PLUCK", "GLASS BELL", "GLASS PAD", "GLIDE LEAD", "HOOVER",
    "HOUSE ORGAN", "HOUSE ORGAN BASS", "INIT", "KALIMBA", "LADDER BASS", "LASER ZAP", "MARIMBA", "METAL COMB",
    "NOISE HAT", "NOISE RISER", "NOISE SNARE", "NYLON PLUCK", "POLY BRASS", "RAVE STAB", "REESE BASS",
    "SCREAMER", "SINE KICK", "SPECTRAL DRIFT", "STRING MACHINE", "SUB BASS", "SUPERSAW", "SYNC LEAD",
    "TECHNO STAB", "TINE E-PIANO", "TRANCE PAD", "WARM PAD", "WHISTLE", "WOBBLE", "ZAP TOM"]
ALL, WAVES = WAVES, ROOT / "wave-51"
WAVES.mkdir()
for n in OLD: shutil.copy(ALL / f"{n}.w4p", WAVES)

CAT = {"Bass": 1, "Keys": 2, "Pad": 3, "Lead": 4, "Pluck": 5}
sounds = []
for f in sorted(WAVES.glob("*.w4p"), key=lambda f: f.stem.encode()):
    style = re.search(r'"preset_style"\s*:\s*"([^"]*)"', f.read_text(errors="replace")[:16384]).group(1)
    sounds.append((f.stem, CAT.get(style, 0), style))
of = lambda style: [n for n, c, s in sounds if s == style]

# ---- FOLDER ------------------------------------------------------------------------------------
more = ROOT / "wave-more"                       # the user's own sounds, sorting before and between ours
shutil.copytree(WAVES, more)
for n in ("AAA MINE", "KAZOO", "zz last"): shutil.copy(WAVES / "SUB BASS.w4p", more / f"{n}.w4p")
less = ROOT / "wave-less"
shutil.copytree(WAVES, less)
(less / "LADDER BASS.w4p").unlink()

# every number an old song could hold gives the sound it always meant, whatever is in the folder now
run("0:new,0.1:save=@/new", D4A_WAVE=str(WAVES))
base = (ROOT / "new").read_text()
old = re.sub(r"(?m)^(gen \d+ \d+ \d+ \d+ -?\d+).*$", r"\1", base)
wanted, jobs = [], []
for cat in range(6):
    names = [n for n, c, _ in sounds if not cat or c == cat]
    for k in range(0, len(names), 4):           # four channels at a time
        song = old
        for t in range(4):
            i = min(k + t, len(names) - 1)
            song = re.sub(rf"(?m)^track {t} \d+", f"track {t} {cat}", song)
            song = re.sub(rf"(?m)^gen {t} .*$", f"gen {t} 0 0 {i} 0", song)
            wanted.append((f"out{len(jobs)}", t, names[i], i))
        (ROOT / f"in{len(jobs)}").write_text(song)
        jobs.append(len(jobs))
for k in range(0, len(jobs), 8):
    run("0:new," + ",".join(f"{.1 + n * .1:.2f}:load=@/in{j},{.16 + n * .1:.2f}:save=@/out{j}" for n, j in enumerate(jobs[k:k + 8])),
        1.2, D4A_WAVE=str(more))
for out, t, name, place in wanted:
    c = Ch(out, t)
    assert (c.sound, c.place) == (name, place), (out, t, c.sound, c.place, name, place)
print(f"FOLDER: {len(wanted)} old song slots keep their sound with 3 files added")

# a new song: same sound with files added, kept by name while its file is gone, back when it returns
run("0:new,0:engine=1,0:track=0,0:wpre=5,0.1:save=@/ladder", D4A_WAVE=str(WAVES))
assert Ch("ladder", 0).sound == "LADDER BASS" and Ch("ladder", 0).wave == 1
assert plays(run("0:load=@/ladder,0.2:waves,0.3:save=@/l-more", D4A_WAVE=str(more)))[0] == "LADDER BASS"
assert Ch("l-more", 0).key() == Ch("ladder", 0).key()
log = run("0:load=@/ladder,0.2:waves,0.3:save=@/l-less", D4A_WAVE=str(less))
assert plays(log)[0] == "INIT" and "WAVE4ALL | LADDER BASS" in log, log
assert Ch("l-less", 0).sound == "LADDER BASS" and Ch("l-less", 0).place == 5
assert plays(run("0:load=@/l-less,0.2:waves", D4A_WAVE=str(WAVES)))[0] == "LADDER BASS"
run("0:load=@/ladder,0.3:save=@/l-none", D4A_WAVE=str(ROOT / "wave-less" / "INIT.w4p"))
print("FOLDER: missing sound plays INIT, keeps its name, returns with its file")

# an autosave from before 1.3 is loaded BEFORE the settings are read: WAVE must still be WAVE
(ROOT / "boot").mkdir()
(ROOT / "boot" / "settings.conf").write_text("link 0\nengine 1\nwavemax 2\ntour 0\n")
auto = re.sub(r"(?m)^gen 1 .*$", "gen 1 0 0 5 0", old)
(ROOT / "boot" / "projects").mkdir()
(ROOT / "boot" / "projects" / "autosave.d4a").write_text(auto)
log = run("0.3:waves,0.4:save=@/booted", 1, data="boot")
assert plays(log) == {0: "808 BOOM", 1: "LADDER BASS", 2: "-", 3: "-"}, log
assert [Ch("booted", t).wave for t in range(4)] == [1, 1, 0, 0]
print("FOLDER: an old autosave starts with the same WAVE4ALL channels")

# ---- MENU --------------------------------------------------------------------------------------
bass = of("Bass")
start = "0:new,0:tab=2,0:track=1"
s, end = taps(0.3, "X DOWN A")
run(f"{start},0:engine=1,0.1:wpre=3,{s},{end:.2f}:save=@/next")
assert Ch("next", 1).sound == bass[4], (Ch("next", 1).sound, bass)

# LITE and WAVE4ALL side by side, saved and loaded
s, end = taps(0.3, "X LEFT LEFT UP A")          # channel 2: LITE BASS -> WAVE4ALL, still BASS
run(f"{start},0:engine=0,{s},{end:.2f}:save=@/mix,{end + .1:.2f}:new,{end + .2:.2f}:load=@/mix,{end + .4:.2f}:save=@/mix2")
assert [Ch("mix", t).wave for t in range(4)] == [0, 1, 0, 0] and Ch("mix", 1).sound == bass[0]
assert [Ch("mix2", t).key() for t in range(4)] == [Ch("mix", t).key() for t in range(4)]

# B: the channel exactly as it was, edited knobs included; no undo step spent, redo still there
tour = "X LEFT LEFT DOWN DOWN DOWN UP UP RIGHT DOWN RIGHT DOWN R2 B"
for engine in (0, 1):
    s, end = taps(1.0, tour)
    run(f"{start},0:tab=0,0:engine={engine},0.1:tap=A,0.2:tab=2,0.3:param=1/5/77,0.5:save=@/b0,{s},{end:.2f}:save=@/b1,"
        f"{end + .1:.2f}:act=UNDO,{end + .2:.2f}:save=@/b2", end + 0.6)
    assert Ch("b0", 1).p[5] == 77 and Ch("b1", 1).key() == Ch("b0", 1).key(), engine
    assert clips("b1") == clips("b0"), engine
    assert (clips("b2"), Ch("b2", 1).p[5]) != (clips("b1"), Ch("b1", 1).p[5]), "cancel used up the undo"
s, end = taps(1.0, "X DOWN DOWN A")
run(f"{start},0.5:save=@/k0,{s},{end:.2f}:save=@/k1,{end + .1:.2f}:act=UNDO,{end + .2:.2f}:save=@/k2,"
    f"{end + .3:.2f}:act=REDO,{end + .4:.2f}:save=@/k3", end + 0.7)
assert Ch("k1", 1).key() != Ch("k0", 1).key() and Ch("k2", 1).key() == Ch("k0", 1).key() and Ch("k3", 1).key() == Ch("k1", 1).key()
print("MENU: opens on the sound, LITE beside WAVE4ALL, B restores, A = one undo step")

# L2 / R2: eight at a time, stops at the ends
ROWS = 16                                       # LITE sounds per category
s, end = taps(0.3, "X LEFT L2 RIGHT R2 A")      # BASS -> ALL keeps the sound (the 6th of BASS), then +8
run(f"{start},0:engine=0,{s},{end:.2f}:save=@/page")
assert (Ch("page", 1).engine, Ch("page", 1).preset) == divmod(ROWS + 5 + 8, ROWS), (Ch("page", 1).engine, Ch("page", 1).preset)
s, end = taps(0.3, "X R2 R2 A")
run(f"{start},0:engine=0,{s},{end:.2f}:save=@/last")
assert (Ch("last", 1).engine, Ch("last", 1).preset) == (1, ROWS - 1)

# all of WAVE4ALL's places taken: nothing changes, and A leaves no undo step
s, end = taps(0.4, "X LEFT LEFT UP RIGHT DOWN UP A")
log = run(f"0:new,0:tab=0,0:track=3,0:engine=1,0.1:tap=A,0.2:tab=2,0.3:save=@/f0,{s},{end:.2f}:save=@/f1,{end:.2f}:waves,"
          f"{end + .1:.2f}:act=UNDO,{end + .2:.2f}:save=@/f2", end + 0.6)
assert [v != "-" for v in plays(log).values()] == [True, True, True, False], log
assert Ch("f1", 3).key() == Ch("f0", 3).key() and Ch("f1", 3).wave == 0
assert clips("f0") == 1 and clips("f2") == 0, "the full menu left an undo step"

# a song with more WAVE4ALL channels than the limit: cancelling must not lose the place to a waiting one
over = re.sub(r"(?m)^gen (\d+) .*$", lambda m: f"gen {m[1]} 0 0 0 0 1 " + ["808 BOOM", "DONK", "HOOVER", "GLASS PAD"][int(m[1])], base)
(ROOT / "over").write_text(over)
s, end = taps(0.4, "X LEFT LEFT DOWN DOWN B")
log = run(f"0:load=@/over,0:track=0,0:tab=2,{s},{end + .1:.2f}:waves,{end + .1:.2f}:save=@/over1", end + 0.5)
assert plays(log) == {0: "808 BOOM", 1: "DONK", 2: "HOOVER", 3: "-"}, log
assert [Ch("over1", t).wave for t in range(4)] == [1] * 4 and Ch("over1", 3).sound == "GLASS PAD"
# channel 1 gives its place to channel 4, then wants it back (undo) and waits; channel 3 previews LITE and cancels
s, end = taps(0.4, "X LEFT LEFT DOWN A")
s2, end2 = taps(end + 0.4, "X LEFT LEFT DOWN DOWN B")
log = run(f"0:load=@/over,0:track=0,0:tab=2,{s},{end + .1:.2f}:act=UNDO,{end + .2:.2f}:track=2,{end + .3:.2f}:waves,{s2},{end2 + .2:.2f}:waves", end2 + 0.5)
one, two = log.split("ch 3 |", 1)[0], log.split("ch 0 |")[2]
assert plays(one) == {0: "-", 1: "DONK", 2: "HOOVER"}, one
assert plays("test: ch 0 |" + two) == {0: "-", 1: "DONK", 2: "HOOVER", 3: "GLASS PAD"}, two
print("MENU: L2/R2 jump 8, WAVE4ALL full changes nothing, places survive a cancel")

# every plugin's every sound can be reached and is what gets loaded
INST = len(re.findall(r"^i ", Path("port/daw4all/sounds/index.txt").read_text(), re.M))
want = {0: len(list(ALL.glob("*.w4p"))), 1: 6 * ROWS, 2: 88, 3: INST, 4: 16}
got = {}
go = {0: "UP", 1: "", 2: "DOWN", 3: "DOWN DOWN", 4: "DOWN DOWN DOWN"}
for plug, n in want.items():
    seen = []
    for first in range(0, n, 16):
        # to the plugin, its first category (L2 stops there), its first sound, then on from there
        s, end = taps(0.2, f"X LEFT LEFT {go[plug]} RIGHT L2 L2 RIGHT " + "L2 " * (n // 8 + 1) + "R2 " * (first // 8), 0.02)
        some = range(first, min(first + 16, n))
        for i in some: s += f",{end:.2f}:save=@/r{plug}-{i},{end + .02:.2f}:tap=DOWN"; end += 0.04
        run(f"{start},0:engine=0,{s}", end + 0.3, D4A_WAVE=str(ALL), D4A_SOUNDS=str(Path("port/daw4all/sounds").resolve()))
        for i in some:
            c = Ch(f"r{plug}-{i}", 1)
            seen.append(c.sound if c.wave else re.search(r"^arm 1 (.*)$", (ROOT / f"r{plug}-{i}").read_text(), re.M)[1] if plug == 3 else (c.engine, c.preset, c.p[0] if plug == 4 else 0))
    got[plug] = len(set(seen))
assert got == want, got
print("MENU: all", sum(want.values()), "sounds reachable:", got)

# a synth that takes a second to build: one press is still one step, and a held button goes on after it
def plug_after(first, script):
    run(f"{start},0:engine=0,0:track=1,0:sound={first},0:tab=2,0.1:syn=0.0,0.2:tap=A,0.3:tap=LEFT,0.4:tap=LEFT,{script},3:save=@/slow", 4); c = Ch("slow", 1); return 0 if c.wave else {8: 2, 6: 3, 7: 4}.get(c.engine, 1)
for first, key, plug in (("1/1/0", "UP", 0), ("1/1/0", "DOWN", 2), ("2/1/0", "DOWN", 3), ("4/0/0", "DOWN", 0)):
    for slow in (0, 1): assert plug_after(first, f"0.5:slow={slow},0.6:down={key},0.65:up={key},0.7:slow=0") == plug, (first, key, "slow" if slow else "quick", "not plugin", plug)
assert plug_after("1/1/0", "0.6:down=DOWN,0.99:up=DOWN") == 3                        # held: the second step after 0.35 s
# The direct SYNTH row is another entry point. A second-long build must not consume a short LEFT tap.
for env in ({}, {"D4A_WAVESPARE": "1"}):
    run("0:new,0:engine=0,0:track=0,0:sound=1/1/0,0:tab=2,0.1:syn=0.0,0.5:slow=1,"
        "0.6:down=LEFT,0.65:up=LEFT,0.7:slow=0,1.2:save=@/direct", 3,
        D4A_CLOCK0="1798672290", D4A_WAVE=str(ALL), **env)
    direct = Ch("direct", 0)
    assert direct.wave and direct.sound, "slow direct switch skipped WAVE4ALL"
    assert plays(run("0:load=@/direct,0.2:waves", D4A_WAVE=str(ALL)))[0] == direct.sound
print("SLOW: one press, one plugin; direct and menu selection")

# ---- MIDI --------------------------------------------------------------------------------------
LOG = ROOT / "midi.txt"
def hanging():
    """channels that got a note, and notes nobody released"""
    held, ons = set(), []
    for l in LOG.read_text().splitlines():
        m = [int(x, 16) for x in l.split()[1:]]
        if m[0] >> 4 == 9 and m[2]: held.add((m[0] & 15, m[1])); ons.append(m[0] & 15)
        elif m[0] >> 4 in (8, 9): held.discard((m[0] & 15, m[1]))
    return ons, held
s, end = taps(0.3, "X " + "DOWN Y " * 15 + "A", 0.04)     # Y plays each, faster than a note lasts
run(f"{start},0:plug=7/0,0.1:param=1/2/80,{s},{end:.2f}:save=@/chan", end + 1, D4A_MIDILOG=str(LOG))
c = Ch("chan", 1)
assert c.engine == 7 and c.p[0] * 15 // 127 == 15 and c.p[2] == 80, c.p[:4]
ons, held = hanging()
assert sorted(set(ons)) == list(range(1, 16)) and not held, (ons, held)
# a key held on a keyboard while the channel, the transpose or the whole plugin changes
for change in ("param=1/0/127", "param=1/2/20", "plug=1/0"):
    run(f"{start},0:plug=7/2,0.3:noteon=60/100,0.6:{change},0.9:noteoff=60", 1.5, D4A_MIDILOG=str(LOG))
    ons, held = hanging()
    assert ons == [2] and not held, (change, ons, held)
print("MIDI: channels 1-16, transpose kept, held notes released where they were played")
print("PRESET MENU OK")