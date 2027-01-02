"""ARRANGE: placement mute via the physical A-first chord, not channel mute."""
from pathlib import Path
import os, subprocess, sys, tempfile, wave, array

with tempfile.TemporaryDirectory() as td:
    p = Path(td)
    def run(actions):
        script = ','.join(f'{i*.08:.3f}:{x}' for i,x in enumerate(actions.split()))
        env = dict(os.environ, D4A_TEST='1', D4A_DATA=td, D4A_DEMO='0', D4A_SECONDS='3',
                   D4A_WAV=str(p/'out.wav'), D4A_SCRIPT=script)
        r = subprocess.run([sys.argv[1]], env=env, capture_output=True, text=True, check=True)
        assert 'unknown command' not in r.stderr, r.stderr[-500:]
        with wave.open(str(p/'out.wav')) as f:
            return max(map(abs,array.array('h', f.readframes(f.getnframes()))))
    def flags(name):
        rows = [x.split() for x in (p/name).read_text().splitlines() if x.startswith('clip ')]
        return [int(x[7]) if len(x)>7 else 0 for x in rows]
    chord = 'down=A down=SELECT tap=L3 up=SELECT up=A'
    run(f'new tap=A save={p}/base')
    assert flags('base') == [0]
    song = (p/'base').read_text().replace('\nend\n', '\nn 0 36 60 100\nend\n')
    (p/'tone').write_text(song)
    assert run(f'load={p}/tone play') > 40
    run(f'load={p}/tone {chord} save={p}/muted down=SELECT tap=Y up=SELECT save={p}/undo down=SELECT tap=X up=SELECT save={p}/redo')
    assert flags('muted') == [1], 'A then SELECT+L3 did not mute the clip'
    assert flags('undo') == [0] and flags('redo') == [1]
    assert run(f'load={p}/muted midiexport={p}/silent.mid play') < 3
    assert not (p/'silent.mid').exists()
    assert run(f'load={p}/muted {chord} midiexport={p}/one.mid play') > 40
    run(f'load={p}/tone down=A tap=Y up=A {chord} save={p}/linked midiexport={p}/two.mid')
    assert flags('linked') == [0,1], flags('linked')
    assert (p/'one.mid').read_bytes() == (p/'two.mid').read_bytes()
    with wave.open(str(p/'hit.wav'),'wb') as f:
        f.setparams((1,2,44100,0,'NONE','NONE'))
        f.writeframes(array.array('h',[9000,-9000]*22050).tobytes())
    run(f'new sample={p}/hit.wav save={p}/audio {chord} save={p}/quiet')
    assert flags('quiet') == [1]
    assert run(f'load={p}/audio play') > 40
    assert run(f'load={p}/quiet play') < 3
print('CLIP MUTE OK: gamepad, undo, redo, linked copies, MIDI export, audio and MIDI playback')
