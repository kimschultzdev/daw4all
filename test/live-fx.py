#!/usr/bin/env python3
"""Gamepad live FX recording, history, persistence and actual stereo output."""
from array import array
from pathlib import Path
import os, subprocess, sys, tempfile, wave

binary = Path(sys.argv[1]).resolve()
tmp = tempfile.TemporaryDirectory(dir='build', prefix='live-fx-')
root = Path(tmp.name).resolve()

def run(script):
    data = tempfile.mkdtemp(dir=root)
    env = dict(os.environ, D4A_TEST='1', D4A_DEMO='0', D4A_DATA=data, D4A_SECONDS='3', D4A_RES='720x720',
               D4A_WAV=str(root/'audio.wav'), D4A_SCRIPT=script.replace('@', str(root)))
    p = subprocess.run([binary], env=env, capture_output=True, text=True)
    assert not p.returncode and 'unknown command' not in p.stderr, p.stderr[-800:]
    with wave.open(str(root/'audio.wav')) as w:
        assert w.getnchannels() == w.getsampwidth() == 2
        return w.readframes(w.getnframes())

def points(name):
    return [list(map(int, line.split()[2:])) for line in (root/name).read_text().splitlines()
            if line.startswith('fm livefx ')]

arm = '0.02:down=SELECT,0.04:tap=L3,0.06:up=SELECT,'
start = '0:load=@/dry,0:tab=6,'
move = '0.1:play,0.5:stick=3.-900,0.9:stick=3.-550,1.3:stick=3.0,'
run('0:demo,0.05:save=@/dry')
wet = run(start + arm + move + '1.5:save=@/take,1.6:act=UNDO,1.7:save=@/undo,1.8:act=REDO,1.9:save=@/redo')
take = points('take')
assert len(take) == 2, take
assert not points('undo') and points('redo') == take
assert take[0][1] == take[1][0] and take[0][-3] == 2 and take[0][-1] > take[1][-1] > 0
manual = run(start + move + '1.5:save=@/manual')
assert not points('manual') and manual == wet, 'recording changed monitoring'
dry = run('0:load=@/dry,0.1:play')
play = run('0:load=@/take,0.1:play,0.2:act=UNDO,1.7:save=@/reload')
assert points('reload') == take
assert dry != play and any(dry), 'saved live FX not heard'
assert play == run('0:load=@/reload,0.1:play')
# Dry lead-in and audible change in the same time window as the monitor.
def error(a, b, lo, hi):
    start, end = int(lo*44100)*4, int(hi*44100)*4
    return sum(abs(x-y) for x,y in zip(array('h', a[start:end]), array('h', b[start:end])))
assert not error(dry, play, 0, .4)
assert error(manual, play, .6, .85) < error(dry, play, .6, .85) / 10

# Re-enter a short interval. The two old edges and next change must survive.
run('0:load=@/take,0:tab=6,' + arm + '0.1:play,0.6:stick=3.800,0.8:stick=3.0,1:save=@/punch,'
    '1.2:act=UNDO,1.3:save=@/back,1.4:down=SELECT,1.45:tap=R3,1.5:up=SELECT,'
    '1.6:save=@/clear,1.7:act=UNDO,1.8:save=@/back2')
a, b, c, d = points('punch')
assert a[0] == take[0][0] and a[1] == b[0] and b[1] == c[0] and c[1] == d[0]
assert a[2:] == c[2:] == take[0][2:] and b[-3] == 3 and d == take[1]
assert not points('clear') and points('back') == points('back2') == take

# Immediate R1 wraps PERFORM to ARRANGE. L2 combines both sends and a filter.
run(start + arm + '0.1:play,0.15:tap=R1,0.2:down=L2,0.55:stick=0.900,0.55:stick=1.-800,'
    '0.55:stick=3.-700,1.1:up=L2,1.2:save=@/throws')
throws = points('throws')
assert len(throws) == 1 and throws[0][2::3] == [126,127,0,2], throws
assert run('0:load=@/throws,0.1:play') != dry

# Reject overlapping spans atomically; the previous song and undo still work.
source = (root/'take').read_text()
line = next(l for l in source.splitlines() if l.startswith('fm livefx '))
(root/'bad').write_text(source.replace(line, line+'\n'+line))
run('0:load=@/take,0:tab=6,0.1:down=SELECT,0.15:tap=R3,0.2:up=SELECT,0.3:load=@/bad,'
    '0.4:save=@/stillclear,0.5:act=UNDO,0.6:save=@/stillundo')
assert not points('stillclear') and points('stillundo') == take

# Click the compact REC FX and CLEAR FX labels; same action as the gamepad.
run(start + '0.01:shot=@/ui.png,0.05:mdown=130.423,0.06:mup,' + move +
    '1.5:save=@/click,1.6:shot=@/recorded.png,1.7:mdown=400.423,1.8:mup,1.9:save=@/erased')
assert points('click') == take and not points('erased')
# Exactly half travel must not trigger beat repeat or tape stop (> 0.5).
run(start + arm + '0.1:play,0.5:stick=2.-500,1.25:stick=2.0,1.4:save=@/half')
assert points('half')[0][10] < 64
assert run('0:load=@/half,0.1:play') == dry
# Offline full mixes also resolve the song-time lane, without opening PERFORM.
for project in ('dry', 'take'):
    run(f'0:load=@/{project},0.05:export=@/{project}.wav')
with wave.open(str(root/'dry.wav')) as a, wave.open(str(root/'take.wav')) as b:
    frames = a.getframerate()
    assert a.readframes(frames//4) == b.readframes(frames//4)
    assert a.readframes(frames//2) != b.readframes(frames//2)
print('Live FX: monitor exact, replay/reload, export, punch, undo/redo, clear, ARRANGE sends, pointer, malformed load OK')
