#!/usr/bin/env python3
"""Regression checks for durability and deterministic offline rendering.

These tests intentionally use the same scripted test mode as the product
smoke tests, not internal test-only hooks.
"""
from pathlib import Path
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import wave

BIN = Path(sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host").resolve()
root = Path(tempfile.mkdtemp(prefix="regressions-", dir="build"))

def run(data, script, seconds=2, wav=None):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_DATA=str(data),
               D4A_SECONDS=str(seconds), D4A_SCRIPT=script)
    if wav:
        env["D4A_WAV"] = str(wav)
    r = subprocess.run([BIN], env=env, capture_output=True, text=True)
    if r.returncode:
        raise AssertionError(r.stderr or r.stdout)
    if "unknown command" in r.stderr or "runtime error:" in r.stderr:
        raise AssertionError(r.stderr)
    return r.stdout + r.stderr

def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()

try:
    # 1. Autosave recovery after an edit has been quiet for the configured 6 s.
    data = root / "autosave-data"
    log = run(data, "0:new,0.1:tempo=137,0.2:play,8:stop", seconds=10)
    auto = data / "projects" / "autosave.d4a"
    assert auto.exists(), "autosave.d4a was not written"
    text = auto.read_text()
    assert "bpm 137.000" in text, "autosave lost the edited tempo"
    assert "autosave:" in log, "autosave was not reported"
    recovered = root / "recovered.d4a"
    run(data, f"0:load={auto},0.1:save={recovered}")
    assert "bpm 137.000" in recovered.read_text(), "autosave could not be recovered"
    print("autosave: edit, quiet-period write, restart-style load and recovery OK")

    # 2. Export determinism: two clean engine instances must produce the same WAV.
    d1, d2 = root / "export-a", root / "export-b"
    w1, w2 = root / "a.wav", root / "b.wav"
    script = "0:new,0:tempo=121,0:track=0,0:noteon=60/100,0.5:noteoff=60,0.6:export=" + str(root / "a-export.wav")
    run(d1, script, seconds=2)
    run(d2, script.replace("a-export", "b-export"), seconds=2)
    # The scripted export is the authoritative file; compare its complete bytes.
    assert sha(root / "a-export.wav") == sha(root / "b-export.wav"), "same song exported differently"
    with wave.open(str(root / "a-export.wav")) as f:
        assert f.getframerate() == 44100 and f.getnframes() > 0
    print("export: clean-instance WAV output is byte-identical")

    # 3. Undo-ring stress: 80 edits and 80 undo requests must not crash or corrupt
    # the save format. Existing feature tests assert semantic undo for editing
    # operations; this checks the ring's boundary behavior under sustained use.
    undo_data = root / "undo-data"
    edits = ",".join(f"{i / 100:.2f}:tempo={100 + i}" for i in range(80))
    undos = ",".join(f"{1 + i / 100:.2f}:down=SELECT,{1 + i / 100:.2f}:tap=Y,{1 + i / 100:.2f}:up=SELECT" for i in range(80))
    out = root / "undo.d4a"
    run(undo_data, "0:new," + edits + "," + undos + f",2:save={out}", seconds=3)
    saved = out.read_text()
    assert saved.startswith("daw4all ") and saved.endswith("\nend\n"), "undo stress damaged song format"
    print("undo: 80 edits + 80 undo requests stay stable at the ring boundary")

    print("settings: covered by existing automation.py UI persistence tests")
finally:
    shutil.rmtree(root, ignore_errors=True)
