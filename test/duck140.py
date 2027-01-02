#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Measure the gain on a constant test tone under separate kick and snare hits."""
from array import array
from pathlib import Path
import math, os, subprocess, sys, wave

binary = sys.argv[1] if len(sys.argv) > 1 else './build/daw4all.host'
root = Path('build/test-duck140').resolve()
root.mkdir(parents=True, exist_ok=True)
tone = root / 'tone.wav'
with wave.open(str(tone), 'wb') as w:
    w.setparams((1, 2, 44100, 0, 'NONE', 'not compressed'))
    w.writeframes(array('h', (int(4000 * math.sin(i * math.tau * 440 / 44100)) for i in range(88200))).tobytes())


def run(script):
    env = dict(os.environ, D4A_TEST='1', D4A_DATA=str(root), D4A_DEMO='0', D4A_SECONDS='2',
               D4A_SCRIPT=script.replace('@', str(root)), D4A_WAV=str(root / 'mix.wav'))
    p = subprocess.run([binary], env=env, capture_output=True, text=True)
    assert not p.returncode and 'unknown command' not in p.stderr, p.stderr


song = f"""daw4all 1.2
name PULSE
bpm 120
tracks 2
master 100 40 50 80 60 0
track 0 8 0 0 0 4 5 KIT
track 1 1 0 0 0 4 5 TONE
sample 0 {tone}
clip 0 0 0 0 384 -1
n 48 12 36 110
n 192 12 38 110
clip 1 1 1 0 384 0
end
"""


def render(settings, depth=127, volume=0, source=song):
    (root / 'in').write_text(source.replace('tracks 2', 'tracks 2\nduck ' + settings))
    run(f'0:load=@/in,0:track=0,0:plug=8/0,0:param=0/23/0,0:param=0/20/{volume},0:param=1/23/0,0:param=1/33/{depth},0.1:locate=0,0.1:play,1.8:save=@/out')
    with wave.open(str(root / 'mix.wav')) as w:
        rate = w.getframerate()
        pcm = array('h', w.readframes(w.getnframes()))[::w.getnchannels()]
    def rms(ms):
        buf = pcm[int(rate * (ms - 10) / 1000):int(rate * (ms + 10) / 1000)]
        return math.sqrt(sum(x*x for x in buf) / len(buf))
    return rms


ref = render('1', 0)
assert ref(410) > 100, ref(410)
kick = render('1 6 0 100 150')  # pad six, MIDI 36; fader down for a silent key
assert kick(410) < .2 * ref(410) and kick(1160) > .98 * ref(1160), (kick(410), kick(1160), ref(410))
assert 'duck 1 6 0 100 150' in (root / 'out').read_text().splitlines()
snare = render('1 5 0 100 150')
assert snare(410) > .98 * ref(410) and snare(1160) < .2 * ref(1160)
slow = render('1 6 120 100 150')
long = render('1 6 0 300 150')
tail = render('1 6 0 100 500')
assert .45 < slow(410) / ref(410) < .7 and slow(510) < .2 * ref(510)
assert long(560) < .2 * ref(560) and kick(560) > .6 * ref(560)
assert tail(720) < .7 * ref(720) and kick(720) > .98 * ref(720)
muted = render('1 6 0 100 150', source=song.replace('track 0 8 0 0', 'track 0 8 0 1'))
assert muted(410) > .98 * ref(410)
repeat = render('1 6 0 100 150', source=song.replace('n 192 12 38', 'n 84 12 36'))
assert repeat(580) < .2 * ref(580) and kick(580) > .8 * ref(580)
print('DUCK pad selection, mute, retrigger and attack/hold/release OK')
legacy = render('1', volume=100)
assert 'duck 1' in (root / 'out').read_text().splitlines()
held = render('1 0 0 400 150', volume=100)
assert held(700) < .85 * legacy(700), (held(700), legacy(700))

# Existing A tap sets the key, A + D-pad still edits depth on the destination.
# Edit the four key settings from that destination; releasing A must not reroute.
run('0:new,0:tab=5,0:tap=DOWN,0.05:tap=A,0.1:tap=RIGHT,0.15:down=A,0.16:tap=RIGHT,0.18:up=A,'
    '0.2:down=A,0.25:stick=0.1000,0.35:stick=0.0,0.4:stick=1.-950,0.55:stick=1.0,'
    '0.6:stick=2.950,0.75:stick=2.0,0.8:stick=3.-950,0.95:stick=3.0,1:up=A,'
    '1.1:save=@/ctrl,1.12:tab=0,1.15:down=SELECT,1.16:tap=Y,1.17:up=SELECT,1.18:save=@/undo,'
    '1.2:load=@/ctrl,1.25:down=SELECT,1.26:tap=Y,1.27:up=SELECT,1.3:save=@/again')
for name in ('ctrl', 'again'):
    rows = (root / name).read_text().splitlines()
    key = [int(x) for x in next(l for l in rows if l.startswith('duck ')).split()[1:]]
    assert key[:2] == [1, 6] and key[2] > 0 and key[3] > 0 and key[4] > 150, key
    assert next(l for l in rows if l.startswith('tp 1 ')).split()[35] == '1'
    if name == 'ctrl':
        saved = key
    else:
        assert key == saved
undo = next(l for l in (root / 'undo').read_text().splitlines() if l.startswith('duck '))
assert undo == 'duck ' + ' '.join(map(str, saved[:4] + [150])), undo
print('DUCK channel hold, controls, undo and round trip OK', key)