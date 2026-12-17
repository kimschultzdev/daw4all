"""1.25 metronome: every sound clicks on the beat, volume scales, 0 is silent. Standard library only."""
from array import array
from pathlib import Path
import os, subprocess, sys, tempfile, wave

binary = Path(sys.argv[1]).resolve()
temp = tempfile.TemporaryDirectory(dir='build', prefix='metro-')
root = Path(temp.name)

def peak(snd, vol):
    wav = root / ('c%d-%d.wav' % (snd, vol))
    env = dict(os.environ, D4A_TEST='1', D4A_DEMO='0', D4A_SECONDS='3', D4A_DATA=str(root / 'data'), D4A_WAV=str(wav),
               D4A_SCRIPT='0:new,0:tempo=120,0:clicksnd=%d,0:clickvol=%d,0:click=1,0.5:tap=START,2.5:tap=START' % (snd, vol))
    subprocess.run([binary], env=env, capture_output=True, check=True)
    with wave.open(str(wav)) as w:
        pcm = array('h', w.readframes(w.getnframes()))
    if sys.byteorder != 'little':
        pcm.byteswap()
    return max(map(abs, pcm))

for snd in range(5):
    loud, mid = peak(snd, 10), peak(snd, 5)
    assert loud > 3000 and 0.24 < mid / loud < 0.35, (snd, loud, mid)   # (5/10)^2 = 0.25 .. the limiter
assert peak(0, 0) < 50
print('metronome: OK, 5 sounds, volume scales, 0 = silent')
