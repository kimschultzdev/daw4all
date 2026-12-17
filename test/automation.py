"""Linked clips and channel / master automation lanes, driven through the buttons.
Standard library only."""
from array import array
from pathlib import Path
import math
import os
import subprocess
import sys
import tempfile
import wave

binary = Path(sys.argv[1]).resolve()
temp = tempfile.TemporaryDirectory(dir='build', prefix='automation-')
root = Path(temp.name).resolve()

def run(script, seconds, wav=None):
    env = dict(os.environ, D4A_DATA=str(root / 'data'), D4A_TEST='1', D4A_DEMO='0',
               D4A_SECONDS=str(seconds), D4A_SCRIPT=script.replace('@', str(root)))
    if wav:
        env['D4A_WAV'] = str(root / wav)
    r = subprocess.run([binary], env=env, capture_output=True, text=True)
    if r.returncode or 'unknown command' in r.stderr or 'runtime error:' in r.stderr:
        raise RuntimeError(r.stderr)

def clips(name):
    """{clip index: (start, link, [notes])} from a saved song"""
    out, cur = {}, None
    for line in (root / name).read_text().splitlines():
        f = line.split()
        if f and f[0] == 'clip':
            cur = int(f[1]); out[cur] = [int(f[4]), 0, []]
        elif f and f[0] == 'link' and cur is not None:
            out[cur][1] = int(f[1])
        elif f and f[0] == 'n' and cur is not None:
            out[cur][2].append(tuple(map(int, f[1:])))
    return out

def lines(name, tag):
    return [l for l in (root / name).read_text().splitlines() if l.startswith(tag + ' ')]

def rms_per_second(name):
    with wave.open(str(root / name)) as w:
        pcm = array('h', w.readframes(w.getnframes()))
        rate = w.getframerate()
    return [math.sqrt(sum(x * x for x in pcm[2 * s * rate:2 * (s + 1) * rate]) / (2 * rate)) for s in range(len(pcm) // (2 * rate))]

# Linked clips: a clip, two linked copies (hold A + Y), a note in the first; unlink the
# middle one (hold A + B); another note in the first only reaches the last copy.
run('0:new,0.1:track=1,0.1:bar=0,0.2:tap=A,0.3:down=A,0.35:tap=Y,0.4:up=A,0.5:down=A,0.55:tap=Y,0.6:up=A,'
    '0.7:bar=0,0.8:tab=1,0.9:tap=A,1.0:tap=RIGHT,1.05:tap=RIGHT,1.1:tap=A,1.3:save=@/l1.d4a,'
    '1.4:tab=0,1.5:bar=1,1.6:down=A,1.65:tap=B,1.7:up=A,1.8:bar=0,1.9:tab=1,2.0:tap=UP,2.05:tap=A,2.3:save=@/l2.d4a', 3)
c = clips('l1.d4a')
assert len(c) == 3 and len({v[1] for v in c.values()}) == 1 and list(c.values())[0][1] > 0, c
assert all(len(v[2]) == 2 and v[2] == list(c.values())[0][2] for v in c.values()), c
c = sorted(clips('l2.d4a').values())
assert [v[1] > 0 for v in c] == [True, False, True], c
assert len(c[0][2]) == 3 and c[2][2] == c[0][2] and len(c[1][2]) == 2, c

# Master lane drawn with the buttons: hold A + X opens AUTOMATION, up from the first
# channel is MASTER, A sets a point (volume 100), 16 beats right, hold A + down x25 -> 0.
right = ''.join(',1.%02d:tap=RIGHT' % (i + 10) for i in range(16))
down = ''.join(',2.%02d:tap=DOWN' % (i + 10) for i in range(25))
run('0:demo,0:track=0,0:bar=0,0.2:down=A,0.25:tap=X,0.3:up=A,0.5:tap=UP,0.6:tap=A%s,2.0:down=A%s,2.5:up=A,'
    '2.6:tap=Y,2.7:save=@/menv.d4a' % (right, down), 3)
assert lines('menv.d4a', 'menv') == ['menv 0 2 0:100 1536:0'], lines('menv.d4a', 'menv')
run('0:load=@/menv.d4a,0.1:locate=0,0.1:play', 11, 'menv.wav')
r = rms_per_second('menv.wav')
assert r[0] > 3200 and r[3] < r[1] * 0.75 and max(r[8:]) < 20, [round(x) for x in r]   # fader default -4 dB (1.25); 4 bars at 124 BPM = 7.7 s

# Stick moves recorded where the channel has no clip go into its lane: hold, jump, ramp.
run('0:new,0.1:track=0,0.1:bar=0,0.2:tap=LEFT,0.3:down=A,0.35:tap=X,0.4:up=A,0.5:tap=RIGHT,0.6:locate=0,0.6:play,'
    '1.0:stick=0.900,2.0:stick=0.-900,3.0:stick=0.0,3.5:stop,4:save=@/srec.d4a', 5)
env = lines('srec.d4a', 'env')
assert len(env) == 1, env
pts = [tuple(map(int, p.split(':'))) for p in env[0].split()[4:]]
assert 3 <= len(pts) <= 6 and pts[0][1] == pts[1][1] > 100 and pts[-1][1] < 30, pts   # flat high, jump, flat low (preset value - 57)
assert any(b[0] - a[0] < 24 and a[1] - b[1] > 100 for a, b in zip(pts, pts[1:])), pts  # the jump is sharp

# Lanes and links survive save / load / save.
run('0:load=@/menv.d4a,0.2:save=@/m2.d4a', 1)
run('0:load=@/l2.d4a,0.2:save=@/l3.d4a', 1)
assert lines('m2.d4a', 'menv') == lines('menv.d4a', 'menv')
assert lines('l3.d4a', 'link') == lines('l2.d4a', 'link') and clips('l3.d4a') == clips('l2.d4a')
# The walkthrough can be finished with exactly the buttons it names; then it stays off.
run('0:new,0.1:tour,0.3:tap=A,0.5:tap=R1,0.6:tap=A,0.7:tap=RIGHT,0.8:tap=A,0.9:tap=RIGHT,1.0:tap=A,1.1:tap=RIGHT,1.2:tap=A,'
    '1.5:tap=START,2.5:tap=START,2.7:down=FN,2.75:tap=A,2.8:up=FN,3.0:down=START,3.05:tap=A,3.1:up=START,3.3:tap=START,4.3:tap=START', 16)
assert 'tour 1' in (root / 'data' / 'settings.conf').read_text().split('\n'), (root / 'data' / 'settings.conf').read_text()

# MIX: plain A on a value row no longer arms; on the R row it does (9 rows down since 1.25: DUCK, EQ MID).
run('0:new,0:tab=5,0.1:track=1,0.2:tap=RIGHT,0.3:tap=A,0.5:save=@/mixa.d4a,0.6:tap=DOWN,0.6:tap=DOWN,0.7:tap=DOWN,0.7:tap=DOWN,'
    '0.8:tap=DOWN,0.8:tap=DOWN,0.9:tap=DOWN,0.9:tap=DOWN,0.95:tap=DOWN,1.0:tap=A,1.2:save=@/mixr.d4a', 2)
assert all(l.split()[2] == '0' for l in lines('mixa.d4a', 'arm')), lines('mixa.d4a', 'arm')
assert sum(l.split()[2] == '1' for l in lines('mixr.d4a', 'arm')) == 1, lines('mixr.d4a', 'arm')

# SETTINGS > SONG > AUDIO BUFFER (row 15 since 1.24): right once from AUTO -> 256, saved for the next start.
downs = ''.join(',0.%02d:tap=DOWN' % (20 + i) for i in range(14))
run('0:new,0.1:overlay=settings,0.15:setpage=0' + downs + ',0.5:tap=RIGHT', 1)
assert 'audioblock 256' in (root / 'data' / 'settings.conf').read_text(), (root / 'data' / 'settings.conf').read_text()

print('automation OK: linked clips (copy, edit, unlink), MASTER lane by buttons and in audio, stick recording into a channel lane, walkthrough, MIX arming, audio buffer setting')
