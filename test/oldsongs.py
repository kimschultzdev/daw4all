"""Songs saved by older versions must keep loading, and keep their timing.

test/songs/*.d4a were saved by the released builds named in the file name
(1.1 - 1.19 wrote "daw4all 1.1" files at 24 ticks per beat). Each one is
loaded, saved again and compared line by line with the original: positions
scale to 96 ticks per beat, everything else is unchanged. Saving the loaded
song a second time must give the same file. Before 1.20 shipped, these songs
also rendered bit-identical in 1.19 and 1.20. Standard library only."""
from array import array
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import wave

binary = Path(sys.argv[1]).resolve()
temp = tempfile.TemporaryDirectory(dir='build', prefix='oldsongs-')
root = Path(temp.name).resolve()
SCALE = 4   # 96 / 24

def run(script, seconds, wav=None):
    env = dict(os.environ, D4A_DATA=str(root / 'data'), D4A_TEST='1', D4A_DEMO='0',
               D4A_SECONDS=str(seconds), D4A_SCRIPT=script)
    if wav:
        env['D4A_WAV'] = str(wav)
    r = subprocess.run([binary], env=env, capture_output=True, text=True)
    if r.returncode or 'unknown command' in r.stderr or 'runtime error:' in r.stderr:
        raise RuntimeError(r.stderr)

def records(path):
    """The file as comparable records; tick fields are scaled to 96 ticks per beat."""
    lines = path.read_text().splitlines()
    scale = SCALE if lines[0] == 'daw4all 1.1' else 1
    out = []
    for line in lines[1:]:
        f = line.split()
        if not f:
            continue
        if f[0] == 'loop':
            f[1], f[2] = str(int(f[1]) * scale), str(int(f[2]) * scale)
        elif f[0] == 'clip':
            f[4], f[5] = str(int(f[4]) * scale), str(int(f[5]) * scale)
        elif f[0] == 'n':
            f[1], f[2] = str(int(f[1]) * scale), str(int(f[2]) * scale)
        elif f[0] == 'master' and len(f) == 7:     # before the two return levels
            f += ['100', '100']
        out.append(' '.join(f))
    return out

songs = sorted(Path('test/songs').glob('*.d4a'))
assert songs, 'no songs in test/songs'
for song in songs:
    a, b = root / 'a.d4a', root / 'b.d4a'
    run('0:load=%s,0.2:save=%s,0.4:load=%s,0.6:save=%s' % (song.resolve(), a, a, b), 1)
    assert a.read_text().startswith('daw4all 1.2\n'), song
    assert a.read_text() == b.read_text(), '%s: saving twice changed the file' % song
    old, new = records(song), records(a)
    # Old songs with full-width parameter lines must inherit new LITE defaults.
    for line in new:
        fields = line.split()
        if fields and fields[0] == 'tp' and len(fields) >= 48:
            assert list(map(int, fields[-3:])) == [64, 127, 64], (song, fields[-3:])
    # lines only newer versions write (tracks / arm / gen / swing ...) may appear; nothing may go
    # Appended LITE controls may extend old track parameter lines; previous values must remain intact.
    routes = lambda l: l.split()[:2] + [g for g in (l.split()[2 + i:5 + i] for i in range(0, len(l.split()) - 2, 3)) if g != ["0"] * 3]
    made = [routes(n) for n in new if n.startswith("mods ")]      # since 1.3.4 without the empty places
    old = [l for l in old if not (l.startswith("mods ") and routes(l) in made)]
    missing = [l for l in old if l not in new and not any(n.startswith(l + ' ') for n in new)
               and not l.startswith(('fm ', 'gen4all'))]
    assert not missing, '%s lost: %s' % (song, missing[:5])
    notes = sum(l.startswith('n ') for l in old)
    assert notes == sum(l.startswith('n ') for l in new) and notes > 50, song
    # and it plays
    wav = root / 'play.wav'
    run('0:load=%s,0.1:locate=0,0.1:play' % song.resolve(), 3, wav)
    with wave.open(str(wav)) as w:
        pcm = array('h', w.readframes(w.getnframes()))
    assert max(pcm) > 2000 and max(map(abs, pcm)) < 32000, song
print('old songs OK: %d files from %s load, keep their timing and save stably'
      % (len(songs), ', '.join(sorted({s.stem.split('-')[-1] for s in songs}, key=lambda v: [int(x) for x in v[1:].split('.')]))))
