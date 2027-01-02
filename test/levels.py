#!/usr/bin/env python3
"""No sound clips its channel from the start: every one, picked in the menu and played at the default
fader, stays under -4 dB on the meter. The level is kept in the song, and songs from before 1.3.4 have none."""
import os, re, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
p = subprocess.run([sys.executable, str(ROOT / "tools/levels.py"), "--check"], capture_output=True, text=True)
assert p.returncode == 0, p.stdout[:800] + p.stderr[-800:]
expected = len(list((ROOT / 'port/daw4all/wave').glob('*.w4p'))) + 96 + 88 + sum(
    l.startswith('i ') for l in (ROOT / 'port/daw4all/sounds/index.txt').read_text().splitlines())
assert f'{expected} sounds, 0 above' in p.stdout, p.stdout.splitlines()[-1]
quiet = [l for l in p.stdout.splitlines() if " dB " in l and float(l.split()[0]) < -30]
assert not quiet, quiet
d = Path(tempfile.mkdtemp())
def run(script):
    q = subprocess.run([str(ROOT / "build/daw4all.host")], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="1", D4A_DATA=str(d), D4A_WAVE=str(ROOT / "port/daw4all/wave"), D4A_SCRIPT=script.replace("@", str(d))))
    assert q.returncode == 0 and "unknown" not in q.stderr, q.stderr[-500:]
trim = lambda f, t=1: int(re.search(rf"^arm {t} (.*)$", (d / f).read_text(), re.M)[1].split()[3])
run("0:new,0:track=1,0.1:sound=2/0/11,0.2:save=@/a,0.3:load=@/a,0.4:save=@/b,0.5:act=UNDO,0.6:sound=1/1/2,0.7:save=@/c")
assert trim("a") < 0 and trim("b") == trim("a") and trim("c") == 0, (trim("a"), trim("b"), trim("c"))
run(f"0:load={ROOT}/test/songs/demo-v1.19.d4a,0.2:save=@/old" if (ROOT / "test/songs/demo-v1.19.d4a").exists() else f"0:load={ROOT}/test/songs/swing-v1.19.d4a,0.2:save=@/old")
assert all(trim("old", t) == 0 for t in range(len(re.findall(r"^arm ", (d / "old").read_text(), re.M))))
print(p.stdout.splitlines()[-1]); print("LEVELS OK")