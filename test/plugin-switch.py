#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""SYNTH, instrument name: LEFT / RIGHT go through all five plugins, WAVE4ALL included.
Real button taps, checked in the saved song.
CIRCLE: from every plugin, in both directions, on every channel.
BACK:   a plugin comes back with the sound and the edits this channel had there; the mixer strip never moves.
FULL:   all WAVE4ALL channels taken: it is skipped, nothing else changes.
SOUNDS: LEFT / RIGHT on the preset name reach every sound of the plugin."""
import os, subprocess, sys, tempfile
from pathlib import Path

BIN = Path(sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host").resolve()
WAVES = Path("port/daw4all/wave").resolve()
tmp = tempfile.TemporaryDirectory(prefix="d4a-plugin-")
ROOT = Path(tmp.name)
PLUGINS = ["WAVE4ALL", "LITE", "SAMPLE4ALL", "SAMPLER", "MIDI"]

def run(script, seconds, wavemax=8):
    (ROOT / "settings.conf").write_text(f"tour 1\nwavemax {wavemax}\n")
    e = dict(os.environ, D4A_TEST="1", D4A_DEMO="1", D4A_DATA=str(ROOT), D4A_WAVE=str(WAVES), D4A_SECONDS=str(int(seconds + 1)),
             D4A_SCRIPT=script.replace("@", str(ROOT)))
    p = subprocess.run([str(BIN)], env=e, capture_output=True, text=True, timeout=120)
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-1500:]
    return p.stderr

def channel(name, t):
    text = (ROOT / name).read_text().splitlines()
    tr = next(l for l in text if l.startswith(f"track {t} ")).split(None, 8)
    g = next(l for l in text if l.startswith(f"gen {t} ")).split(" ", 7)
    e, wave = int(tr[2]), len(g) > 6 and g[6] == "1"
    plug = "MIDI" if e == 7 else "SAMPLER" if e == 6 else "SAMPLE4ALL" if e == 8 else "WAVE4ALL" if wave else "LITE"
    p = [int(v) for v in next(l for l in text if l.startswith(f"tp {t} ")).split()[2:]]
    return plug, (e, int(tr[3]), g[7] if wave else ""), p

def walk(t, keys, row=0, wavemax=8, first=""):
    """the channel after every tap"""
    s, at = f"{first}0.05:track={t},0.1:tab=2,0.15:syn={row}.0,0.2:save=@/start.d4a", 0.4
    keys = keys.split()
    for i, k in enumerate(keys):
        s += f",{at:.2f}:tap={k},{at + .04:.2f}:save=@/s{i}.d4a"
        at += .06
    log = run(s, at, wavemax)
    return channel("start.d4a", t), [channel(f"s{i}.d4a", t) for i in range(len(keys))], log

for t in range(4):
    for key, d in (("RIGHT", 1), ("LEFT", -1)):
        start, got, _ = walk(t, f"{key} " * 6)
        at = PLUGINS.index(start[0])
        want = [PLUGINS[(at + d * (i + 1)) % 5] for i in range(6)]
        assert [g[0] for g in got] == want, (t, key, start[0], [g[0] for g in got])
print("CIRCLE: five plugins, both directions, 4 channels")

start, got, _ = walk(1, "RIGHT RIGHT RIGHT RIGHT RIGHT LEFT LEFT LEFT LEFT LEFT")
assert got[4][:2] == start[:2] and got[4][2] == start[2] and got[9] == start, (start, got[4], got[9])
print("BACK: the sound and its knobs return")

_, got, log = walk(3, "RIGHT " * 5, wavemax=1, first="0.02:engine=1,")
assert "WAVE4ALL" not in [g[0] for g in got] and len({g[0] for g in got}) == 4, [g[0] for g in got]
print("FULL: WAVE4ALL is skipped, the other four stay reachable")

n = len(list(WAVES.glob("*.w4p")))
s, at = "0.05:track=1,0.1:tab=2,0.15:syn=0.0", 0.4
for _ in range(5):                                   # to WAVE4ALL, wherever the channel starts
    s += f",{at:.2f}:save=@/w{_}.d4a,{at + .02:.2f}:tap=RIGHT"; at += .06
run(s, at)
to = [channel(f"w{i}.d4a", 1)[0] for i in range(5)].index("WAVE4ALL")
_, got, _ = walk(1, "RIGHT " * to + "DOWN " + "RIGHT " * n)
sounds = [g[1][2] for g in got[to + 1:]]
missing = {w.stem for w in WAVES.glob("*.w4p")} - set(sounds)
assert missing == {"INIT"}, missing                  # the blank patch has no category: menu, ALL
print(f"SOUNDS: {len(set(sounds))} WAVE4ALL sounds with RIGHT alone")
print("PLUGIN SWITCH OK")
