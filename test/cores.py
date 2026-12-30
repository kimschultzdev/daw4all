#!/usr/bin/env python3
"""WAVE4ALL channels are rendered on several cores. The number of cores must not change the sound, live
or in an export. Usage: python3 test/cores.py [build/daw4all.host]"""
import hashlib, os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
BIN, WAVES = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "build/daw4all.host"), REPO / "port/daw4all/wave"
ROOT = REPO / "build/test-cores"
shutil.rmtree(ROOT, ignore_errors=True); ROOT.mkdir(parents=True)
SOUNDS = ["SHEPARD RISER", "SHEPARD RISER", "GABBER STAB"]   # two spectral oscillators (an FFT in every block), chords and distortion


def run(script, seconds, cores, wav=None):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_WAVE=str(WAVES), D4A_SECONDS=str(seconds), D4A_DATA=str(ROOT / "data"), D4A_CORES=str(cores), D4A_SCRIPT=script, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    if wav: env["D4A_WAV"] = str(wav)
    p = subprocess.run([BIN], capture_output=True, text=True, errors="replace", check=True, env=env)
    return p.stdout + p.stderr


names = [f.stem for f in sorted(WAVES.glob("*.w4p"), key=lambda f: f.stem.encode())]
pick = ",".join(f"0.{t}:track={t},0.{t}1:plug=0/0,0.{t}2:wpre={names.index(n)}" for t, n in enumerate(SOUNDS))
run("0:new," + pick + f",0.5:save={ROOT / 'base'}", 1, 1)
text = (ROOT / "base").read_text()
for t, n in enumerate(SOUNDS): assert re.search(rf"^gen {t} .* 1 {n}$", text, re.M), (n, re.findall(r"^gen.*", text, re.M))
clips = "".join(f"clip {t} {t} 0 0 768 -1\ned 0.00000 1.00000 0.00 0.0000 0.0000 0 0 0 0 1.0000\nlanes 4 5\n" + "".join(f"n {b * 96} {80 if t else 380} {45 + 12 * t + k} 100\n" for b in range(0, 8, 1 if t else 4) for k in (0, 3, 7)) for t in range(3))
at = text.index("gen4all") if "gen4all" in text else text.index("end\n")
(ROOT / "song").write_text(text[:at] + clips + text[at:])

sums = {}
for cores in (1, 2, 4, 8, 4, 8):
    w = ROOT / f"{cores}.wav"
    run(f"0:load={ROOT / 'song'},0.2:play", 6, cores, w)
    data = w.read_bytes()
    assert max(abs(int.from_bytes(data[i:i + 2], "little", signed=True)) for i in range(44, len(data) - 2, 202)) > 1000, "silent"
    sums.setdefault(hashlib.sha256(data).hexdigest(), []).append(cores)
assert len(sums) == 1, sums
with ThreadPoolExecutor(8) as ex: list(ex.map(lambda k: run("0:new,0:plug=0/0,0.02:wpre=1,0.04:play", 1, 4), range(120)))   # check=True: every run must end cleanly
print("CORES OK: three WAVE4ALL channels sound the same on 1, 2, 4 and 8 cores, and 120 of 120 runs end cleanly")
