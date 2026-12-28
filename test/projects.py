"""Project safety and controller workflows. Run with ./build/daw4all.host."""
import os, subprocess, sys, tempfile, wave
from array import array
from pathlib import Path

binary = Path(sys.argv[1]).resolve()
temp = tempfile.TemporaryDirectory(dir='build', prefix='projects-')
root = Path(temp.name)
projects = root / 'data/projects'
samples = root / 'samples'
samples.mkdir()

def run(script):
    env = dict(os.environ, D4A_DATA=str(root/'data'), D4A_TEST='1', D4A_DEMO='0',
               D4A_SAMPLES=str(samples), D4A_WAV=str(root/'out.wav'), D4A_SECONDS='1',
               D4A_SCRIPT=script.replace('@', str(root))+',0.5:quit')
    result = subprocess.run([binary], env=env, capture_output=True, text=True)
    assert not result.returncode and 'unknown command' not in result.stderr, result.stderr

run('0:new,0:save=@/base')
base = (root/'base').read_text().replace('name SONG', 'name KEEP')
(root/'good').write_text(base)
for bad in ['daw4all 1.2\nname LOST\n', 'daw4all 1.2\nend\n',
            base.replace('KEEP', 'LOST').replace('bpm 124.000', 'bpm nan'),
            base.replace('KEEP', 'LOST').replace('tracks 4', 'tracks 5'),
            base.replace('KEEP', 'LOST').replace('bpm 124.000', 'bpm 120oops'),
            base.replace('KEEP', 'LOST').replace('gen4all 53344144', 'gen4all 00000000'),
            base.replace('end\n', 'clip 0 -1 0 0 384 -1\nend\n')]:
    (root/'bad').write_text(bad)
    run('0:load=@/good,0:save=@/before,0:load=@/bad,0:save=@/after')
    assert (root/'before').read_bytes() == (root/'after').read_bytes(), bad[:100]

# Offline pool entries retain their numeric identity, even through another import.
ref = 'sample 7 missing drums.wav'
clip = 'clip 0 0 1 0 384 7'
pad = 'sample4all 0 0 0 7'
(root/'offline').write_text(base.replace('end\n', f'{ref}\n{pad}\n{clip}\nend\n'))
(samples/'Fixed.wav').write_bytes(Path('port/daw4all/samples/PLUCK.wav').read_bytes())
run('0:load=@/offline,0:save=@/one,0:load=@/one,0:sample=@/samples/Fixed.wav,0:save=@/two')
assert {ref, pad, clip} <= set((root/'two').read_text().splitlines())

# Replacing a known-good project saves the previous revision, not a damaged primary.
primary = projects/'autosave.d4a'
backup = projects/'autosave.d4a.bak'
primary.write_text(base)
run('0:new,0:save=@/data/projects/autosave.d4a')
assert backup.exists() and backup.read_text() == base
run('0:save=@/data/projects/autosave.d4a')
assert backup.read_text() == base, 'identical save rotated backup'
primary.write_text('daw4all 1.2\nname BROKEN\n')
run('0:save=@/recovered,0:save=@/data/projects/autosave.d4a')
assert backup.read_text() == base
assert 'name KEEP' in (root/'recovered').read_text(), (root/'recovered').read_text()[:90]

# Settings > Song: name editor, named load and browser relink.
def row(i):
    return '0:overlay=settings,' + '0:tap=DOWN,' * i

run('0:new,' + row(20) + '0:tap=A,0:save=@/restore')
assert 'name KEEP' in (root/'restore').read_text()
run('0:new,' + row(18) + '0:tap=A,0:tap=UP,0:tap=A')
named = projects/'PROJECT-TONG.d4a'
assert named.exists() and 'name TONG' in named.read_text()
run('0:new,' + row(19) + '0:tap=A,0:save=@/named')
assert 'name TONG' in (root/'named').read_text()
run('0:load=@/offline,' + row(21) + '0:tap=A,0:tap=A,0:tap=DOWN,0:tap=A,0:save=@/fixed')
fixed = (root/'fixed').read_text().splitlines()
assert {f'sample 7 {samples}/Fixed.wav', clip, pad} <= set(fixed)
run('0:load=@/fixed,0:save=@/again,0.1:locate=0,0.1:play')
with wave.open(str(root/'out.wav')) as audio:
    assert max(map(abs, array('h', audio.readframes(audio.getnframes())))) > 400

assert (root/'again').read_bytes() == (root/'fixed').read_bytes()
# A failed decode cannot silently rebind the clip or pad.
(samples/'Fixed.wav').write_bytes(b'not audio')
run('0:load=@/offline,' + row(21) + '0:tap=A,0:tap=A,0:tap=DOWN,0:tap=A,0:save=@/failed')
assert {ref, pad, clip} <= set((root/'failed').read_text().splitlines())
print('Projects OK: rejected loads, offline references, backup recovery, named save/load, relink')
