#!/usr/bin/env python3
"""A finished desktop download, run as a user would have it: from another folder, with an empty home.

usage: test/apps.py PROGRAM [reference program]     (the program inside the unpacked download)
With a reference (build/daw4all.host) the demo song also has to sound the same.
What this cannot show: a real window, sound card or gamepad.
"""
from pathlib import Path
import array
import math
import os
import re
import subprocess
import sys
import tempfile
import wave

SOUNDS = len(list((Path(__file__).resolve().parent.parent / "port/daw4all/wave").glob("*.w4p")))

BIN = Path(sys.argv[1]).resolve()
REF = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None
RUN = os.environ.get("RUNNER", "").split()          # for example: wine64
root = Path(tempfile.mkdtemp(prefix="daw4all-app-")).resolve()
user = Path(os.environ["USERDIR"]) if "USERDIR" in os.environ else root / "user"      # Wine has its own
(user / "elsewhere").mkdir(parents=True, exist_ok=True)
home = user / "Music" / "daw4all"
failed = 0


def check(name, ok, got=""):
    global failed
    failed += not ok
    print(("ok      " if ok else "FAILED  ") + name + ("" if ok else f"  {got}"), flush=True)


def run(script, seconds=1, program=BIN, test=True, **env):
    e = dict(os.environ, HOME=str(user), CFFIXED_USER_HOME=str(user), USERPROFILE=str(user), APPDATA=str(user / "AppData"),
             SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", D4A_SCRIPT=script, D4A_SECONDS=str(seconds), D4A_DEMO="0")
    e.pop("XDG_DATA_HOME", None)
    if test:
        e.update(D4A_TEST="1", D4A_DATA=str(root / "data"))
    e.update(env)
    if not test:
        for k in ("D4A_TEST", "D4A_DATA"):
            e.pop(k, None)
    p = subprocess.Popen([*RUN, program], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=e, cwd=user / "elsewhere")
    try:
        out = p.communicate(timeout=seconds if not test else 240)[0]
    except subprocess.TimeoutExpired:
        p.kill()
        return p.communicate()[0].decode(errors="replace"), None
    return out.decode(errors="replace"), p.returncode


log, rc = run("0:new")
check("starts", rc == 0, (rc, log[-600:]))
check(f"finds its {SOUNDS} WAVE4ALL sounds", f"wave: {SOUNDS} presets" in log, log[-600:])
log, rc = run("0:new,0:track=0,0:sound=2/0/8")
check("finds its drum kits", rc == 0 and "kits: 909 PUNCH, " in log, log[-600:])
log, rc = run("0:new,0:track=0,0:sound=3/1/0")
check("finds its instruments", rc == 0 and "sounds: 104 instruments in 12 categories" in log and "GRAND PIANO" in log, log[-600:])
check("puts the samples in Music/daw4all", all((home / "samples" / f).is_file() for f in ("PLUCK.wav", "DEMO_LOOP.wav")), list(user.rglob("*"))[:20])
check("puts the guide there too", (home / "CONTROLS.md").is_file())
check("leaves the current folder alone", not list((user / "elsewhere").iterdir()), list((user / "elsewhere").iterdir()))

song = root / "data/projects/SONG1.d4a"
run("0:new,0:tempo=101,0.5:act=SAVE")
first = song.read_text() if song.exists() else ""
run("0:new,0:tempo=133,0.5:act=SAVE")
second = song.read_text() if song.exists() else ""
check("saves a song", "101" in first, first[:200])
check("a second save replaces the first", first != second and "133" in second, second[:200])
check("and leaves no spare files", not [p for p in song.parent.iterdir() if p.suffix in (".old", ".tmp")], list(song.parent.iterdir()))
log, rc = run(f"0:load={song},0.5:save={root / 'again.d4a'}")
again = (root / "again.d4a").read_text() if (root / "again.d4a").exists() else ""
check("loads it back unchanged", again and again == second, (len(again), len(second), log[-300:]))


def pcm(path):
    with wave.open(str(path)) as f:
        a = array.array("h", f.readframes(f.getnframes()))
    return a


def compare(name, engine):
    out = {}
    for who, prog in (("app", BIN), ("ref", REF)):
        w = root / f"{who}-{engine}.wav"
        extra = {"D4A_WAVE": str(REF.parent.parent / "port/daw4all/wave")} if who == "ref" else {}
        run("0:play", 8, prog, D4A_DEMO="1", D4A_WAV=str(w), D4A_ENGINE=str(engine), D4A_DATA=str(root / f"{who}-{engine}"),
            D4A_SAMPLES=str(home / "samples"), **extra)
        out[who] = pcm(w)
    a, b = out["app"], out["ref"]
    n = min(len(a), len(b))
    rms = lambda s: math.sqrt(sum(x * x for x in s) / max(1, len(s)))
    diff = rms([x - y for x, y in zip(a, b)])
    level = rms(b)
    print(f"        {name}: level {level:.0f}, difference {diff:.1f} ({20 * math.log10(max(diff, 1e-3) / max(level, 1e-3)):.0f} dB)")
    check(f"{name} renders sound", len(a) > 44100 * 8 and rms(a) > 100, (len(a), rms(a)))
    return level, rms(a)


if REF:
    for name, engine in (("WAVE4ALL LITE", 0), ("WAVE4ALL", 1)):
        ref, app = compare(name, engine)
        check(f"{name} is as loud as the reference", abs(20 * math.log10(app / ref)) < 1, (app, ref))

# the real start, not the test mode: window, audio and settings in their real places
# SDL's dummy video hangs under Wine (1.3.0 too), so a runner needs a screen, for example Xvfb; its window takes 7 s there
log, rc = run("", 25 if RUN else 6, test=False, **({"SDL_VIDEODRIVER": "windows"} if RUN else {}))
text = (home / "log.txt").read_text(errors="replace") if (home / "log.txt").exists() else ""
check("a normal start keeps running", rc is None, (rc, log[-300:], text[-500:]))
check("it opens a window and audio", "video:" in text and "audio" in text, text[-600:])
data = re.search(r"data: (.*)", text)
check("its data folder is the user's own", data and "kimschultz" in data[1] and "\\" not in data[1], data and data[1])
print("        " + (data[0] if data else "no data line"))
print("APPS OK" if not failed else f"{failed} FAILED")
sys.exit(bool(failed))
