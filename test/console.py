#!/usr/bin/env python3
"""The Nintendo Switch code paths, run on the desktop (make console-sim).

The simulated card refuses to rename a file over an existing one, as the Switch does. What this
cannot show: the console's own graphics, audio, memory and threads.
"""
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys
import tempfile

SOUNDS = len(list((Path(__file__).resolve().parent.parent / "port/daw4all/wave").glob("*.w4p")))

BIN = Path(sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.console").resolve()
root = Path(tempfile.mkdtemp(prefix="console-", dir="build"))
home = root / "daw4all"
failed = 0


def check(name, ok, got=""):
    global failed
    failed += not ok
    print(("ok      " if ok else "FAILED  ") + name + ("" if ok else f"  {got}"))


def run(script, seconds=1, **env):
    r = subprocess.run([BIN], capture_output=True, text=True, errors="replace", env=dict(
        os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(seconds), D4A_SIM_HOME=str(home), D4A_SCRIPT=script, **env))
    log = r.stdout + r.stderr
    check(f"runs clean: {script[:46]}", r.returncode == 0 and "unknown command" not in log and "runtime error" not in log, log[-400:])
    return log


def pads(log):
    return [dict(p.split("=") for p in line.split()[1:]) for line in log.splitlines() if line.startswith("padstate")]


try:
    # first launch on an empty card
    log = run("0:new")
    check("first launch makes the folders", all((home / d).is_dir() for d in ("data", "data/projects", "data/recordings", "samples", "midi")), list(home.rglob("*")))
    check("first launch copies the samples and the guide", all((home / f).stat().st_size > 1000 for f in ("samples/PLUCK.wav", "samples/DEMO_LOOP.wav", "CONTROLS.md")))
    check("the presets inside the app are found", f"wave: {SOUNDS} presets" in log, log[-300:])
    (home / "samples/PLUCK.wav").write_bytes(b"mine")
    run("0:new")
    check("a sample the user changed is left alone", (home / "samples/PLUCK.wav").read_bytes() == b"mine")
    (home / "samples/PLUCK.wav").unlink()

    # saving twice: the second save has to replace the first
    song = home / "data/projects/SONG1.d4a"
    run("0:new,0:tempo=101,0.5:act=SAVE")
    first = song.read_text()
    run("0:new,0:tempo=133,0.5:act=SAVE")
    second = song.read_text()
    check("a second save replaces the first", "133" in second and first != second, second[:200])
    left = [p.name for p in song.parent.iterdir() if p.suffix in (".old", ".tmp")]
    check("a save leaves no spare files", not left, left)
    auto = home / "data/projects/autosave.d4a"
    run("0:new,0.1:tempo=97,8:stop", 9)
    a = auto.read_text()
    run("0:new,0.1:tempo=143,8:stop", 9)
    check("autosave replaces the last autosave", a != auto.read_text() and "143" in auto.read_text())
    check("the button map is replaced too", "padstate" in run("0:mapsave=" + str(root) + ",0.1:mapsave=" + str(root) + ",0.2:padstate")
          and (root / "mapping.conf").exists() and not (root / "mapping.conf.tmp").exists() and not (root / "mapping.conf.old").exists())

    # power lost between the two renames: only the old file is left, and it loads
    os.rename(song, str(song) + ".old")
    out = root / "back.d4a"
    run(f"0:new,0.1:load={song},0.3:save={out}")
    check("a save cut off halfway comes back", song.exists() and "133" in out.read_text())

    # FN on the left stick's click
    s = pads(run("0:new,0:track=1,0:padstate,0.1:cdown=L3,0.2:padstate,0.3:cdown=A,0.35:cup=A,0.4:cup=L3,0.5:padstate"))
    check("L3 held is the FN layer", s[0]["layer"] == "0" and s[1]["layer"] != "0" and s[2]["layer"] == "0", s)
    check("L3 + A arms the channel, and stays on it", s[0]["armed"] != s[2]["armed"] and s[2]["track"] == "1", s)
    s = pads(run("0:new,0:track=1,0.1:cdown=L3,0.2:cup=L3,0.3:padstate"))
    check("L3 tapped is still the previous channel", s[0]["track"] == "0" and s[0]["layer"] == "0", s)
    s = pads(run("0:new,0:track=1,0.1:cdown=L3,0.9:cup=L3,1:padstate", 2))
    check("L3 held and let go does nothing", s[0]["track"] == "1", s)
    s = pads(run("0:new,0:track=1,0.1:cdown=L3,0.2:cdown=R3,0.3:cup=R3,0.4:cup=L3,0.5:padstate"))
    check("L3 + R3 opens the pads", s[0]["pads"] == "1" and s[0]["track"] == "1", s)
    s = pads(run("0:new,0:track=1,0.1:cdown=SELECT,0.2:cdown=L3,0.25:padstate,0.3:cup=L3,0.4:cup=SELECT,0.5:padstate"))
    check("SELECT + L3 keeps its own shortcut", s[0]["layer"] == "0" and s[1]["track"] == "1", s)

    # settings: no page for MIDI ports and Link, which a console does not have
    s = pads(run("0:new,0.1:down=R1,0.12:padstate,0.5:up=R1,0.52:padstate,0.55:tap=L1,0.6:down=L1,0.62:padstate,0.7:up=L1,0.8:padstate"))
    check("tabs switch once on press, before release", [p['tab'] for p in s] == ['1','1','6','6'], str(s))
    s = pads(run("0:new,0:overlay=settings," + ",".join(f"{0.1 + i / 10:.1f}:tap=R1,{0.15 + i / 10:.2f}:padstate" for i in range(5))))
    check("SETTINGS goes through six pages, without MIDI", [x["page"] for x in s] == ["1", "2", "3", "4", "5"], s)
    exe = BIN.read_bytes()
    check("no text sends the user to an FN button", not re.search(rb"[^\x00]*\bFN \+[^\x00]*|Hold FN[^\x00]*", exe), re.findall(rb"[^\x00]*\bFN \+[^\x00]*", exe)[:3])
    # touch only exists in the running app, on a real screen: guard the switch it depends on (1.3.4 nearly shipped without)
    main = (Path(__file__).resolve().parent.parent / "src/main.c").read_text()
    check("touch arrives as the mouse", 'SDL_HINT_TOUCH_MOUSE_EVENTS, "1"' in main and 'SDL_HINT_TOUCH_MOUSE_EVENTS, "0"' not in main)
finally:
    shutil.rmtree(root, ignore_errors=True)
print("console:", "OK" if not failed else f"{failed} FAILED")
sys.exit(1 if failed else 0)
