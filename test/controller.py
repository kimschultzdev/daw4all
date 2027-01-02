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

# A new SUB track (LITE) -> FN + L3 -> one plugin to the right -> SAMPLE4ALL.
kit = '0:new,0:down=FN,0:tap=L3,0:up=FN,0:tap=RIGHT,'
pcm = run(kit + '0:down=FN,0:tap=A,0:tap=B,0:tap=X,0:tap=R2,0:tap=UP,0:tap=RIGHT,'
          '0:save=@/channel,0:tap=B,0:tap=X,0:tap=L2,0:tap=R3,0:up=FN,'
          '0.4:down=START,0.4:tap=A,0.4:up=START,0.5:tap=START,'
          '0.6:tap=B,0.75:tap=LEFT,0.9:tap=Y,1:tap=R2,1.1:tap=A,1.4:save=@/drums')
assert 'track 0 8 8 1 1 4 5 SUB' in song('channel')          # CLUB KIT, then the next HOUSE kit
assert any(l.startswith('arm 0 1 0') for l in song('channel')) and 'bpm 124.000' in song('channel')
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
assert any(l.startswith('arm 0 0 0') for l in song('mix'))
assert next(line for line in song('mix') if line.startswith('tp 0 ')).split()[2 + 26] == '1'   # P_COMP
assert next(line for line in song('mix') if line.startswith('master ')).split()[6] == "31"
# FN remap through the menu, persistence, a legacy custom map, and the old stock map.
run('0:new,0:down=START,0:tap=X,0:up=START,0:tap=R1,0:tap=R1,0:tap=R1,0:tap=R1,0:tap=R1,'
    '0:tap=LEFT,0:tap=DOWN,0:tap=RIGHT,0:tap=B')
mapping = data / 'mapping.conf'
assert 'fn.A = MUTE' in mapping.read_text()
run('0:new,0:down=FN,0:tap=A,0:up=FN,0:save=@/remap')
assert 'track 0 1 0 1 0 4 5 SUB' in song('remap')
old = '\n'.join(l for l in mapping.read_text().splitlines() if not l.startswith('fn.'))
old = old.replace('start.X = SETTINGS','start.X = LOOP').replace('start.R2 = LOOP','start.R2 = SETTINGS').replace('start.R3 = PANIC','start.R3 = NONE')
mapping.write_text(old.replace('plain.X = ALT','plain.X = MUTE'))
run('0:new,0:tap=X,0:down=FN,0:tap=A,0:up=FN,0:save=@/legacy')
assert any(l.startswith('arm 0 1 0') for l in song('legacy')) and 'track 0 1 0 1 0 4 5 SUB' in song('legacy')
mapping.write_text(old)
run('0:new,0:down=START,0:tap=R2,0:up=START,0:save=@/stock')
assert 'loop 0 1536 1' in song('stock')   # 4 bars at 96 ticks per beat
# SYNTH -> GEN -> DRUMMER, PRINT, then render the printed clip on its own.
pcm = run(kit + '0:tap=R1,0:tap=LEFT,0.5:tap=START,3.9:tap=Y,4:tap=B,4.1:save=@/print', 5)
assert 'gen 0 0 0 0 0 0' in song('print')     # GEN off, and not a WAVE4ALL channel
assert len([l for l in song('print') if l.startswith('n ')]) > 10
loud(pcm[44100:132300])
loud(run('0:load=@/print,0:tap=START')[100:44100])
run('0:load=@/print,0:stop,0:export=@/bounce.wav')
with wave.open(str(root / 'bounce.wav')) as w:
    loud(array('h', w.readframes(44100)))
def bank_values(toggles, name):
    script = ('0:new,0:tab=2,0:syn=2.0,0:param=0/0/64,0:param=0/1/64,'
              + '0:tap=A,' * toggles
              + '0.05:stick=0.900,0.65:stick=0.0,0.7:save=@/' + name + ',0.9:quit')
    run(script, seconds=1, name='bank-' + name)
    line = next(x for x in song(name) if x.startswith('tp 0 '))
    return list(map(int, line.split()[2:]))

# Three steps expose the first six controls, two more LEVEL 1 .. NOISE; A wraps, and focus changes reset to step 1.
first = bank_values(False, 'knobs-1-4')
second = bank_values(1, 'knobs-2-5')
third = bank_values(2, 'knobs-3-6')
fourth, fifth = bank_values(3, 'knobs-7-10'), bank_values(4, 'knobs-9-12')
assert fourth[8] != first[8] and fourth[0] == 64, (fourth[8], first[8])          # LEVEL 1
assert fifth[7] != first[7] and fifth[8] == first[8], (fifth[7], first[7])       # UNISON
back = bank_values(5, 'knobs-wrap-to-1-4')
assert first[0] > 64 and first[1] == 64, (first[0], first[1])
assert second[0] == 64 and second[1] > 64, (second[0], second[1])
assert third[0] == 64 and third[1] == 64 and third[2] > 64, (third[0], third[1], third[2])
assert back[0] > 64 and back[1] == 64, (back[0], back[1])
# Appended LITE parameters survive a save/load round trip without perturbing old indices.
run('0:new,0:param=0/43/17,0:param=0/44/33,0:param=0/45/96,0.1:save=@/new-params,'
    '0.2:load=@/new-params,0.3:save=@/new-params-roundtrip,0.4:quit', seconds=1, name='new-params')
params_a = list(map(int, next(x for x in song('new-params') if x.startswith('tp 0 ')).split()[2:]))
params_b = list(map(int, next(x for x in song('new-params-roundtrip') if x.startswith('tp 0 ')).split()[2:]))
assert params_a == params_b and params_a[43:46] == [17, 33, 96], (params_a[43:46], params_b[43:46])
run('0:new,0:tab=2,0:syn=2.0,0:param=0/4/64,0:param=0/5/64,0:tap=A,0:tap=RIGHT,'
    '0.05:stick=0.900,0.65:stick=0.0,0.7:save=@/knobs-focus-reset,0.9:quit',
    seconds=1, name='bank-focus-reset')
filter_line = next(x for x in song('knobs-focus-reset') if x.startswith('tp 0 '))
filter_params = list(map(int, filter_line.split()[2:]))
assert filter_params[4] > 64 and filter_params[5] == 64, (filter_params[4], filter_params[5])
# On the first block, a new kit must already play its kick. Short gates are one-shots.
pcm = run('0:new,0:plug=8/0,0:tab=6,0:tap=L2,0:tap=B,0.1:down=FN,0.1:tap=R1,0.1:up=FN')
loud(pcm[100:5000])
# SELECT + D-pad on GEN transposes its output by octaves; both values survive save/load.
gen_octaves = ('0:new,0:tab=3,0:gen=0/1/0,0:down=SELECT,0:tap=UP,0:up=SELECT,'
               '0.1:save=@/gen-octave-up,0.2:down=SELECT,0.2:tap=DOWN,0.2:up=SELECT,'
               '0.3:save=@/gen-octave-down,0.4:load=@/gen-octave-up,0.5:save=@/gen-octave-roundtrip,0.6:quit')
run(gen_octaves, seconds=1, name='gen-octaves')
up_line = next(l for l in song('gen-octave-up') if l.startswith('gen 0 '))
down_line = next(l for l in song('gen-octave-down') if l.startswith('gen 0 '))
assert up_line.split()[5] == '1', up_line
assert down_line.split()[5] == '0', down_line
assert next(l for l in song('gen-octave-roundtrip') if l.startswith('gen 0 ')) == up_line
# Printed GEN notes themselves move by one octave, not just the displayed setting.
base_print = '0:new,0:tab=3,0:gen=0/1/0,0:play,3.9:tap=Y,4.2:save=@/gen-print-base,4.4:quit'
up_print = ('0:new,0:tab=3,0:gen=0/1/0,0:down=SELECT,0:tap=UP,0:up=SELECT,'
            '0:play,3.9:tap=Y,4.2:save=@/gen-print-up,4.4:quit')
run(base_print, seconds=5, name='gen-print-base')
run(up_print, seconds=5, name='gen-print-up')
base_notes = [int(l.split()[3]) for l in song('gen-print-base') if l.startswith('n ')]
up_notes = [int(l.split()[3]) for l in song('gen-print-up') if l.startswith('n ')]
assert base_notes and len(base_notes) == len(up_notes), (base_notes, up_notes)
assert all(min(n + 12, 127) == u for n, u in zip(base_notes, up_notes)), (base_notes, up_notes)
# Holding SELECT on GEN keeps GEN semantics: Y prints what the generator has played.
gen_select = '0:new,0:tab=3,0:gen=0/1/0,0:play,4:down=SELECT,4:tap=Y,4:up=SELECT,4.5:save=@/gen-select-print,4.8:quit'
run(gen_select, seconds=5, name='gen-select-print')
assert any(l.startswith('n ') for l in song('gen-select-print')), 'SELECT+Y on GEN should print generated notes'

temp.cleanup()
print("Controller OK: layers, presets, recording, imports, mixer, mapping migration, synth knob banks, GEN SELECT, PRINT and playback")
