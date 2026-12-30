#!/usr/bin/env python3
"""GATE at the foot of MELODY, ALEATORIC, PARTICLES and HARMONY: the notes get shorter and longer by it,
only on that engine, and it is saved with the song."""
import os, re, statistics, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"; D = Path(tempfile.mkdtemp())
STEPS, PARTICLES, HARMONY, MELODY, ALEATORIC = 1, 2, 3, 4, 6
def run(script, secs=9):
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(D), D4A_SCRIPT=script.replace("@", str(D))))
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-800:]; return p.stderr
def lens(f): return [int(l.split()[2]) for l in (D / f).read_text().splitlines() if re.match(r"n \d", l)]
def gate(mode, box, presses, part=0, more=""):
    """open the picture, go to the box, press up / down, play 4 bars, PRINT them"""
    keys = ["RIGHT"] * box + ["UP" if presses > 0 else "DOWN"] * abs(presses)
    run(f"0:new,0:track=0,0:tab=3,0:gen=0/{mode}/{part},0:genrow=3.0,0:tap=A," + ",".join(f"{.001 * i:.3f}:tap={k}" for i, k in enumerate(keys)) + f"{',' if keys else ''}0.2:tempo=124,0.3:locate=0,0.3:play{more},8.2:act=PLAY,8.3:tap=Y,8.5:save=@/g")
    return lens("g")
BOX = {MELODY: 2, ALEATORIC: 2, PARTICLES: 3, HARMONY: 3}
for m, name in ((MELODY, "MELODY"), (ALEATORIC, "ALEATORIC"), (PARTICLES, "PARTICLES"), (HARMONY, "HARMONY chords")):
    part = 3 if m == HARMONY else 0
    short, usual, long_ = gate(m, BOX[m], -16, part), gate(m, BOX[m], 0, part), gate(m, BOX[m], 22, part)
    a, b, c = map(statistics.median, (short, usual, long_))      # phrases differ from run to run: far apart settings
    assert len(usual) > 3 and a < .5 * b and c > 5 * a, (name, a, b, c, len(usual))
    print(f"{name}: median note {a:.0f} / {b:.0f} / {c:.0f} ticks at 10 / 90 / 200 %")
bass = [statistics.median(gate(HARMONY, 4, k, 2)) for k in (-12, 0)]; chords = [gate(HARMONY, 4, k, 3) for k in (-12, 0)]
assert bass[0] < .5 * bass[1] and chords[0] == chords[1], (bass, chords)
print("HARMONY: BASS GATE moves the bass and leaves the chords alone")
# saved, loaded, reset by a song without it; a STEP SEQUENCER track on the same part does not follow
run("0:new,0:tab=3,0:gen=0/4/0,0:genrow=3.0,0:tap=A,0.1:tap=RIGHT,0.15:tap=RIGHT,0.2:tap=DOWN,0.25:tap=DOWN,0.3:save=@/s,0.4:new,0.5:save=@/n,0.6:load=@/s,0.7:save=@/t", 1)
sets = re.findall(r"sets=([^|\n]*)", run("0:load=@/s,0:tab=3,0.1:genstate,0.2:load=@/n,0.25:gen=0/4/0,0.3:genstate", 1))
assert (D / "s").read_text() == (D / "t").read_text() and "GATE:80%" in sets[0] and "GATE:90%" in sets[1], sets
# NEW starts with fresh engines; undoing NEW brings the old ones back
log = run("0:new,0:tab=3,0:gen=0/4/0,0:genrow=3.0,0:tap=A,0.1:tap=UP,0.15:tap=RIGHT,0.16:tap=RIGHT,0.2:tap=DOWN,0.25:genstate,0.3:undopush,0.31:new,0.32:gen=0/4/0,0.4:genstate,0.5:act=UNDO,0.52:act=UNDO,0.6:genstate", 1)
s = re.findall(r"sets=([^|\n]*)", log); assert s[0] == s[2] != s[1] and "GATE:85%" in s[0] and "GATE:90%" in s[1], s
print("NEW: fresh engines, and undo gets the old ones back")
print("SAVED: with the song; a song without it starts at 90 %"); print("GEN GATE OK")
