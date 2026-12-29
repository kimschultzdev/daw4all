"""Swing, count-in and loop recording (OVERDUB / REPLACE). Standard library only."""
from array import array
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import wave

binary = Path(sys.argv[1]).resolve()
temp = tempfile.TemporaryDirectory(dir='build', prefix='timing-')
root = Path(temp.name).resolve()

def run(script, seconds, wav=None):
    env = dict(os.environ, D4A_DATA=str(root / 'data'), D4A_TEST='1', D4A_DEMO='0',
               D4A_SECONDS=str(seconds), D4A_SCRIPT=script.replace('@', str(root)))
    if wav:
        env['D4A_WAV'] = str(root / wav)
    r = subprocess.run([binary], env=env, capture_output=True, text=True)
    if r.returncode or 'unknown command' in r.stderr or 'runtime error:' in r.stderr:
        raise RuntimeError(r.stderr)

# One channel, a 2-bar clip of 32 short 1/16 notes (pitch 84). A 2-bar loop.
run('0:new,0.1:save=@/empty.d4a', 1)   # D4A_SECONDS is whole seconds
head = []
F = 4 if (root / 'empty.d4a').read_text().startswith('daw4all 1.2') else 1   # ticks per beat / 24
for line in (root / 'empty.d4a').read_text().splitlines():
    if line.startswith(('gen4all', 'end')):
        continue
    if line.startswith('tp 0 '):                 # the pre-1.25 INIT envelope: short notes, clear onsets
        f = line.split(); f[2 + 16:2 + 20] = ['0', '64', '127', '20']; line = ' '.join(f)
    head.append('tracks 1' if line.startswith('tracks') else
                'loop 0 %d 1' % (192 * F) if line.startswith('loop') else line)
    if line.startswith('gen 0 '):
        break
clip = ['clip 0 0 0 0 %d -1' % (192 * F), 'lanes 0 0'] + ['n %d %d 84 110' % (k * 6 * F, 2 * F) for k in range(32)]
def song(name, swing=0):
    lines = head + (['swing %d' % swing] if swing else []) + clip + ['end']
    (root / name).write_text('\n'.join(lines).replace('track 0 1 ', 'track 0 4 ') + '\n')

def onsets(name):
    with wave.open(str(root / name)) as w:
        pcm = array('h', w.readframes(w.getnframes()))
        if sys.byteorder != 'little':
            pcm.byteswap()
        rate = w.getframerate()
    x, hop = pcm[::2], rate // 1000
    env = [max(map(abs, x[i:i + hop])) for i in range(0, len(x) - hop, hop)]
    k = 24000 / max(max(env), 1)                         # onsets, not levels
    env = [e * k for e in env]
    out, last = [], -100
    for i in range(1, len(env)):
        if env[i] > 800 and env[i] > 3 * env[i - 1] + 200 and i - last > 30:
            out.append(i)
            last = i
    return out          # milliseconds

# Swing: at 120 BPM a 1/8 is 250 ms; 66 % puts the off-beat 1/16 at 165 ms.
for pct, first in ((66, 165), (75, 188)):
    song('sw.d4a', pct)
    run('0:load=@/sw.d4a,0:tempo=120,0.2:locate=0,0.2:play', 3, 'sw.wav')
    o = onsets('sw.wav')
    gaps = [b - a for a, b in zip(o, o[1:])][:8]
    assert len(o) >= 20, o
    assert all(abs(g - (first if i % 2 == 0 else 250 - first)) <= 3 for i, g in enumerate(gaps)), (pct, gaps)
# A channel set to 50 % plays straight under a swung song.
run('0:load=@/sw.d4a,0:chswing=0/50,0:tempo=120,0.2:locate=0,0.2:play', 3, 'sw.wav')
gaps = [b - a for a, b in zip(*(lambda o: (o, o[1:]))(onsets('sw.wav')))]
assert sum(abs(g - 125) <= 3 for g in gaps) >= 0.8 * len(gaps), gaps

# Count-in: 4 clicks 500 ms apart, then the song at 2000 ms.
song('ci.d4a')
run('0:load=@/ci.d4a,0:tempo=120,0.1:countin=1,0.2:act=RECORD,0.3:act=PLAY_STOP', 4, 'ci.wav')
o = [t - o0 for o0 in [onsets('ci.wav')[0]] for t in onsets('ci.wav')]
assert [round(t / 100) for t in o[:6]] == [0, 5, 10, 15, 20, 21], o[:6]   # 21: next 1/16 (125 ms)

def take(mode, script, seconds, countin=0, swing=0):
    song('take.d4a', swing)
    (root / 'out.d4a').unlink(missing_ok=True)
    run('0:load=@/take.d4a,0:tempo=120,0.1:recmode=%d,0.1:countin=%d,0.2:act=RECORD,0.3:act=PLAY_STOP,%s'
        % (mode, countin, script), seconds)
    # notes as (t, len, pitch, vel) with t and len in 1/24 beat, as before 1.20
    return [(lambda v: (v[0] / F, v[1] / F, v[2], v[3]))(list(map(int, l.split()[1:])))
            for l in (root / 'out.d4a').read_text().splitlines() if l.startswith('n ')]

ONE = '1.3:noteon=60/100,1.5:noteoff=60,4.1:act=PLAY_STOP,4.5:save=@/out.d4a'
TWO = '1.3:noteon=60/100,1.5:noteoff=60,5.8:noteon=62/100,6.0:noteoff=62,8.1:act=PLAY_STOP,8.5:save=@/out.d4a'
assert take(1, ONE, 5) == [(48, 12, 60, 100)]
assert len(take(0, ONE, 5)) == 33
assert take(1, TWO, 9) == [(72, 12, 62, 100)]
assert [n for n in take(0, TWO, 9) if n[2] != 84] == [(48, 12, 60, 100), (72, 12, 62, 100)]
half = take(1, '1.3:noteon=60/100,1.5:noteoff=60,2.6:act=PLAY_STOP,3:save=@/out.d4a', 4)
assert len(half) == 13 and half[1][0] == 120, half      # erased up to just past where it stopped
# Notes played during the count-in are ignored; the take starts after it.
assert take(1, '1.0:noteon=64/100,1.2:noteoff=64,3.3:noteon=60/100,3.5:noteoff=60,6.1:act=PLAY_STOP,6.5:save=@/out.d4a', 7, countin=1) == [(48, 12, 60, 100)]
# Played late on a swung off-beat (tick 57 at 66 %), the note lands on the straight 1/16 (54), not 60.
assert [n for n in take(0, '1.4833:noteon=60/100,1.6:noteoff=60,3:act=PLAY_STOP,3.5:save=@/out.d4a', 4, swing=66) if n[2] == 60] == [(54, 6, 60, 100)]

# RECORD QUANTISE: the script runs at 60 frames/s, so a note at 1.3667 s fires on frame 83
# (1.3833 s), 1.0833 s = 52.0 (1/24 beat) after PLAY: 1/16 (6) -> 54, 1/32 (3) -> 51, OFF -> 52.
def at(q):
    return [n for n in take(0, '0.1:recq=%d,1.3667:noteon=60/100,1.6:noteoff=60,3:act=PLAY_STOP,3.5:save=@/out.d4a' % q, 4) if n[2] == 60]
q16, q32, qoff = at(0), at(1), at(2)
assert len(q16) == len(q32) == len(qoff) == 1, (q16, q32, qoff)
assert q16[0][0] == 54 and q32[0][0] == 51, (q16, q32)
if F > 1:
    assert qoff[0][0] * F % 6 != 0 and abs(qoff[0][0] - 52) < 0.6, qoff   # off the 1/16 and 1/32 grids, ~5 ms steps
# Two fast notes inside one 1/16 are both kept when unquantised.
if F > 1:
    two = [n for n in take(0, '0.1:recq=2,1.30:noteon=60/100,1.33:noteoff=60,1.37:noteon=60/100,1.40:noteoff=60,3:act=PLAY_STOP,3.5:save=@/out.d4a', 4) if n[2] == 60]
    assert len(two) == 2, two

print('timing OK: swing 66/75 %, channel swing, count-in, OVERDUB, REPLACE, swung recording, record quantise 1/16 1/32 OFF')
