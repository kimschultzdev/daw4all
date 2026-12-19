"""Gamepad and sound regression tests. Uses only Python's standard library."""
from array import array
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import wave

binary = Path(sys.argv[1]).resolve()
temp = tempfile.TemporaryDirectory(dir='build', prefix='controller-')
root = Path(temp.name)
data = root / 'data'
samples = root / 'samples'
samples.mkdir()
(samples / 'My Pluck.wav').write_bytes(Path('port/daw4all/samples/PLUCK.wav').read_bytes())

def run(script, seconds=2, name='test'):
    output = root / (name + '.wav')
    env = dict(os.environ, D4A_DATA=str(data), D4A_TEST='1', D4A_DEMO='0',
               D4A_SAMPLES=str(samples), D4A_WAV=str(output), D4A_SECONDS=str(seconds),
               D4A_SCRIPT=script.replace('@', str(root)))
    result = subprocess.run([binary], env=env, capture_output=True, text=True)
    if result.returncode or 'unknown command' in result.stderr or 'runtime error:' in result.stderr:
        raise RuntimeError(result.stderr)
    with wave.open(str(output)) as w:
        assert w.getframerate() == 44100
        pcm = array('h', w.readframes(w.getnframes()))
        if sys.byteorder != 'little':
            pcm.byteswap()
        return pcm[::2]

def song(name):
    return (root / name).read_text().splitlines()

def loud(pcm):
    assert max(pcm) > 400 and min(pcm) < -400
    assert max(map(abs, pcm)) < 31000

# A new SUB track -> FN + L3 -> bank left twice -> SAMPLE4ALL.
kit = '0:new,0:down=FN,0:tap=L3,0:up=FN,0:tap=LEFT,0:tap=LEFT,0:plug=8/0,'
pcm = run(kit + '0:down=FN,0:tap=A,0:tap=B,0:tap=X,0:tap=R2,0:tap=UP,0:tap=RIGHT,'
          '0:save=@/channel,0:tap=B,0:tap=X,0:tap=L2,0:tap=R3,0:up=FN,'
          '0.4:down=START,0.4:tap=A,0.4:up=START,0.5:tap=START,'
          '0.6:tap=B,0.75:tap=LEFT,0.9:tap=Y,1:tap=R2,1.1:tap=A,1.4:save=@/drums')
assert 'track 0 8 1 1 1 4 5 SUB' in song('channel')
assert 'arm 0 1 0' in song('channel') and 'bpm 124.000' in song('channel')
assert {int(line.split()[3]) for line in song('drums') if line.startswith('n ')} == {36,42,38,63}
loud(pcm[26500:40000])
# A gamepad-only sample replacement and two save/load cycles, followed by restore.
run(kit + '0:tap=X,0:tap=A,0:tap=DOWN,0:tap=A,0.1:save=@/custom,0.2:load=@/custom,'
    '0.3:save=@/reloaded,0.4:tap=DOWN,0.4:tap=B,0.5:save=@/restored')
for name in ('custom','reloaded'):
    assert 'sample4all 0 0 5 0' in song(name)
    assert any(line.endswith('My Pluck.wav') for line in song(name))
assert not any(line.startswith('sample4all ') for line in song('restored'))
# Holding A must not arm the strip. Navigate past both FX returns to MASTER.
run('0:new,0:tap=L1,0:tap=L1,0:down=A,0:tap=RIGHT,0:up=A,0:tap=LEFT,'
    '0:down=A,0:tap=RIGHT,0:up=A,0:save=@/mix')
assert 'arm 0 0 0' in song('mix')
assert next(line for line in song('mix') if line.startswith('tp 0 ')).split()[2 + 26] == '1'   # P_COMP
assert next(line for line in song('mix') if line.startswith('master ')).split()[6] == "31"
# FN remap through the menu, persistence, a legacy custom map, and the old stock map.
run('0:new,0:down=START,0:tap=X,0:up=START,0:tap=R1,0:tap=R1,0:tap=R1,'
    '0:tap=LEFT,0:tap=DOWN,0:tap=RIGHT,0:tap=B')
mapping = data / 'mapping.conf'
assert 'fn.A = MUTE' in mapping.read_text()
run('0:new,0:down=FN,0:tap=A,0:up=FN,0:save=@/remap')
assert 'track 0 1 0 1 0 4 5 SUB' in song('remap')
old = '\n'.join(l for l in mapping.read_text().splitlines() if not l.startswith('fn.'))
old = old.replace('start.X = SETTINGS','start.X = LOOP').replace('start.R2 = LOOP','start.R2 = SETTINGS').replace('start.R3 = PANIC','start.R3 = NONE')
mapping.write_text(old.replace('plain.X = ALT','plain.X = MUTE'))
run('0:new,0:tap=X,0:down=FN,0:tap=A,0:up=FN,0:save=@/legacy')
assert 'arm 0 1 0' in song('legacy') and 'track 0 1 0 1 0 4 5 SUB' in song('legacy')
mapping.write_text(old)
run('0:new,0:down=START,0:tap=R2,0:up=START,0:save=@/stock')
assert 'loop 0 1536 1' in song('stock')   # 4 bars at 96 ticks per beat
# SYNTH -> GEN -> DRUMMER, PRINT, then render the printed clip on its own.
pcm = run(kit + '0:tap=R1,0:tap=LEFT,0.5:tap=START,3.9:tap=Y,4:tap=B,4.1:save=@/print', 5)
assert 'gen 0 0 0 0' in song('print')
assert len([l for l in song('print') if l.startswith('n ')]) > 10
loud(pcm[44100:132300])
loud(run('0:load=@/print,0:tap=START')[100:44100])
run('0:load=@/print,0:stop,0:export=@/bounce.wav')
with wave.open(str(root / 'bounce.wav')) as w:
    loud(array('h', w.readframes(44100)))
# On the first block, a new kit must already play its kick. Short gates are one-shots.
pcm = run('0:new,0:plug=8/0,0:tab=6,0:tap=L2,0:tap=B,0.1:down=FN,0.1:tap=R1,0.1:up=FN')
loud(pcm[100:5000])
temp.cleanup()
print('Controller OK: layers, presets, recording, imports, mixer, mapping migration, PRINT and playback')
