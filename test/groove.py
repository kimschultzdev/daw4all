#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""ROLL note expression: real pad actions, stored data and rendered events."""
import os, re, subprocess, sys, tempfile
from pathlib import Path

work = tempfile.TemporaryDirectory(dir="build")
d = Path(work.name).resolve()
exe = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"


def run(script, seconds=1, **extra):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_DATA=str(d),
               D4A_SECONDS=str(seconds), D4A_SCRIPT=script, **extra)
    return subprocess.run([exe], env=env, check=True, capture_output=True, text=True).stderr


run(f"0:new,0.1:save={d}/blank.d4a")
head = (d / "blank.d4a").read_text().split("\nend")[0]
source = d / "in.d4a"
result = d / "out.d4a"


def song(notes):
    source.write_text(head + "\nclip 0 0 0 0 384 -1\nlanes 0 1\n" + notes + "\nend\n")


def notes(path):
    return [s for s in path.read_text().splitlines() if s.startswith("n ")]


song("n 0 24 48 85")
keys = "".join(f",{.18+i*.05:.2f}:tap={b}" for i, b in enumerate("YXYBYXYXYXYX"))
run(f"0:load={source},0:track=0,0:bar=0,0.05:tap=R1,0.1:cell=0.48,0.15:down=A" + keys +
    f",0.8:up=A,0.9:save={result},1:down=SELECT,1.05:tap=Y,1.1:up=SELECT,1.2:save={d}/undo.d4a", 2)
expected = ["n 0 24 48 85 1 95 2 1 1 1"]
assert notes(result) == expected, notes(result)
assert notes(d / "undo.d4a") == [expected[0][:-1] + "0"]
run(f"0:load={result},0.1:save={source}")
assert notes(source) == expected
print("groove: pad edit, undo and reload OK")

def playback(seconds=1):
    log = run(f"0:load={source},0.05:play,0.1:midiexport={d}/test.mid", seconds, D4A_NOTELOG="1")
    return [(float(t), int(n)) for t, n in re.findall(r"notelog clip 0 ([\d.]+) (\d+)", log)]


song("n 0 24 40 80 4 100 3 1 1 0\nn 48 24 41 80 -5 100 1 3 0 0\n"
     "n 72 24 42 80 0 0 1 0 0 0\nn 96 24 43 80 0 100 1 4 0 0")
played = playback()
assert played == [(4, 40), (12, 40), (20, 40), (43, 41)], played
mid = (d / "test.mid").read_bytes()
assert bytes([4, 144, 40, 104, 8, 128, 40, 64, 0, 144, 40, 104, 8, 128, 40, 64,
              0, 144, 40, 104, 8, 128, 40, 64, 15, 144, 41, 80, 24, 128, 41, 64, 0, 255, 47]) in mid, mid
song("n 0 12 40 80 0 100 1 1 0 0\nn 0 12 41 80 0 100 1 2 0 0\n"
     "n 0 12 42 80 0 100 1 3 0 0\nn 0 12 43 80 0 100 1 4 0 0\nn 0 12 44 80 0 100 1 5 0 0")
source.write_text(re.sub(r"(?m)^loop .*", "loop 0 384 1", source.read_text()))
played = [n for t, n in playback(7)]
assert played == [40, 42, 41, 43, 41, 42, 41, 43, 44], played
print("groove: scheduler, loops and MIDI OK")

# every note once, wherever the audio blocks fall: a boundary just past a note must not play it again
for bpm in (120, 124, 128, 140, 150, 174):
    for swing in (50, 58, 66):
        song("\n".join(f"n {i*24} 12 {36+i} 90" for i in range(16)))
        source.write_text(re.sub(r"(?m)^bpm .*", f"bpm {bpm}", source.read_text()).replace("\nclip 0", f"\nswing {swing}\nclip 0", 1))
        played = [n for t, n in playback(3)]
        assert played == list(range(36, 52)), (bpm, swing, played)
print("groove: every note exactly once OK")

def render(expr):
    song(f"n 0 24 36 127{expr}\nn 24 24 48 85")
    run(f"0:load={source},0.05:play,0.1:midiexport={d}/pair.mid", D4A_WAV=str(d / "pair.wav"))
    return (d / "pair.wav").read_bytes()[44:]


plain = render("")
assert any(plain) and render(" 0 100 1 0 0 0") == plain
accent = render(" 0 100 1 0 1 0")
slide = render(" 0 100 1 0 0 1")
assert accent != plain, "accent must reach the filter even at maximum velocity"
assert slide != plain, "mono glide did not change audio"
assert bytes([0, 144, 36, 127, 24, 144, 48, 85, 1, 128, 36, 64, 23, 128, 48, 64]) in (d / "pair.mid").read_bytes()
print("groove: audible accent, slide and MIDI overlap OK")

# No random state carries over across renders; rolls are all-or-nothing.
song("\n".join(f"n {i*8} 8 60 80 0 50 2 0 0 0" for i in range(16)))
hits = playback()
assert 0 < len(hits) < 32 and hits == playback()
assert all(b == a + 4 for (a, _), (b, _) in zip(hits[::2], hits[1::2]))

assert len(hits) % 2 == 0
# Clamp early/late notes to the playback window. Hidden tails must not leak in.
song("n 0 24 50 80 -12 100 1 0 0 0\nn 380 24 51 80 12 100 8 0 0 0\nn 384 24 52 80 -12 100 1 0 0 0")
assert playback(3) == [(0, 50), (383, 51)]
print("groove: deterministic probability and clip boundaries OK")
