#!/usr/bin/env python3
"""GEN: edit two drum lanes through the default gamepad, then reopen the song."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def run(actions, data, play=False):
    script = ",".join("0:" + (a if a in ("new", "genstate") or "=" in a else "tap=" + a)
                      for a in actions.split())
    if play:
        script += ",0.1:play,3.7:stop"
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_DATA=str(data), D4A_SCRIPT=script,
               D4A_SECONDS="4" if play else "1", D4A_NOTELOG="1")
    result = subprocess.run([sys.argv[1]], env=env, capture_output=True, text=True, check=True)
    states, notes = [], []
    for line in (result.stdout + result.stderr).splitlines():
        if "genstate " in line:
            st = dict(field.split("=", 1) for field in line.split("genstate ", 1)[1].split("|"))
            st["knobs"] = dict(k.split(":", 1) for k in st["knobs"].split(";") if k)
            states.append(st)
        if line.startswith("notelog gen "):
            notes.append((round(float(line.split()[3])), int(line.split()[4])))
    return states, notes


with tempfile.TemporaryDirectory(dir="build") as tmp:
    song = Path(tmp) / "lanes.d4a"
    start = "new R1 R1 R1 RIGHT DOWN A "
    kick_length = start + "B LEFT " + "L2 " * 5 + "genstate RIGHT A DOWN "
    clap_length = "B LEFT " + "L2 " * 3 + "genstate "
    lengths = kick_length + clap_length
    st, notes = run(lengths, Path(tmp) / "lengths", True)
    assert [x["knobs"]["LENGTH"] for x in st] == ["11", "13"], st
    for pitch, length, hits in [(36, 11, [0, 4, 8]), (39, 13, [4, 12])]:
        ticks = [t for t, n in notes if n == pitch and t < 24 * 26]
        assert ticks == [24*i for i in range(26) if i % length in hits], (pitch, ticks)
    print("PASS independent kick/clap lengths and playback")

    # Place a custom hit past the future loop end, then shorten the clap lane.
    tail = "RIGHT " * 15 + "A " + "LEFT " * 15
    edit = kick_length + tail + clap_length + "X genstate DOWN R2 R2 R2 genstate "
    st, _ = run(edit, Path(tmp) / "edit")
    assert st[-1]["knobs"].get("HITS") == "3", st[-1]
    print("PASS Euclidean hits")
    assert st[1]["hash"] == st[2]["hash"], "opening Euclid changed the pattern"
    edit += "DOWN L2 genstate R2 R2 genstate X genstate X genstate RIGHT A genstate "
    scan = "RIGHT genstate " * 12
    st, notes = run(edit + scan + f"save={song}", Path(tmp) / "rotate", True)
    assert [x["knobs"]["ROTATION"] for x in st[4:6]] == ["12", "1"], st[4:6]
    assert st[6]["knobs"]["LENGTH"] == "13" and st[7]["knobs"] == st[5]["knobs"]
    assert "VELOCITY" in st[8]["knobs"], st[8]
    clap = st[8:]
    assert [i for i, x in enumerate(clap) if x["on"] == "1"] == [4, 8, 12], clap
    assert [x["vel"] for x in clap] == ["110" if i in (4, 12) else "100" for i in range(13)]
    assert [t for t, n in notes if n == 39 and t < 24*26] == [24*i for i in (4, 8, 12, 17, 21, 25)]
    kick = [t for t, n in notes if n == 36 and t < 24 * 26]
    assert kick == [24 * i for i in range(26) if i % 11 in (0, 4, 8)], kick
    assert song.is_file()
    print("PASS rotation, wrap, step controls, velocity and playback")

    reopen = f"new load={song} R1 R1 R1 DOWN A B LEFT genstate X genstate RIGHT A DOWN B LEFT genstate X genstate RIGHT A genstate "
    extend = "B LEFT R2 R2 R2 RIGHT A RIGHT RIGHT RIGHT genstate"
    loaded, _ = run(reopen + scan + extend, Path(tmp) / "reopen")
    assert loaded[0]["knobs"]["LENGTH"] == "11" and loaded[1]["knobs"]["HITS"] == "0", loaded[:2]
    assert loaded[2]["knobs"] == st[6]["knobs"] and loaded[3]["knobs"] == st[7]["knobs"], loaded[2:4]
    assert loaded[4:-1] == clap, loaded[4:-1]
    assert (loaded[-1]["step"], loaded[-1]["on"]) == ("15", "1"), loaded[-1]
    print("PASS fresh-process reload, both lengths, untouched kick, clap parameters and steps")
