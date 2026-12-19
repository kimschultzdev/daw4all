"""Playable CHOPPAH device regression: Synth-tab note -> audio output."""
from pathlib import Path
from array import array
import os
import shutil
import subprocess
import sys
import tempfile
import wave

binary = Path(sys.argv[1]).resolve()
root = Path(tempfile.mkdtemp(prefix="choppah-play-", dir="build/test"))
try:
    wav = root / "choppah.wav"
    shot = root / "choppah.png"
    env = dict(os.environ,
               D4A_TEST="1", D4A_DEMO="0", D4A_RES="1280x720",
               D4A_SECONDS="2", D4A_DATA=str(root / "data"),
               D4A_WAV=str(wav),
               D4A_SCRIPT=("0:new,0:plug=9/0,0:tab=2,0:noteon=60/100,"
                           f"0.5:noteoff=60,0.6:shot={shot}"),
               SDL_VIDEODRIVER="dummy")
    result = subprocess.run([binary], env=env, capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(result.stderr)
    if not shot.exists() or shot.stat().st_size == 0:
        raise AssertionError("CHOPPAH Synth-tab screenshot was not written")
    with wave.open(str(wav)) as stream:
        pcm = array("h", stream.readframes(stream.getnframes()))
    peak = max(map(abs, pcm), default=0)
    if peak <= 400:
        raise AssertionError(f"CHOPPAH Synth-tab rendered silence (peak={peak})")
    print(f"choppah playable: Synth-tab note rendered audio (peak {peak})")
finally:
    shutil.rmtree(root, ignore_errors=True)
