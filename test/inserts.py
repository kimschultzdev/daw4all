"""MIX inserts: pad path, project roundtrip and audible processing."""
from pathlib import Path
import os, subprocess, sys, tempfile

binary = Path(sys.argv[1]).resolve()
tmp = tempfile.TemporaryDirectory(dir='build')
root = Path(tmp.name).resolve()

def run(*events, wav=None):
    script = ','.join(f'{i*.06:.2f}:{s}' for i,s in enumerate(events)).replace('@',str(root))
    env = dict(os.environ, D4A_DATA=str(root/'data'), D4A_TEST='1', D4A_DEMO='0',
               D4A_SECONDS=str(int(len(events)*.06)+2), D4A_SCRIPT=script)
    if wav: env['D4A_WAV'] = str(root/wav)
    p = subprocess.run([binary],env=env,capture_output=True,text=True)
    assert not p.returncode and 'unknown command' not in p.stderr, p.stderr
    return p.stderr

def records(name):
    return [s for s in (root/name).read_text().splitlines() if s.startswith(('fm insert ', 'fm iauto '))]

up = ['tap=UP']*13
editor = ['tab=5',*up,*(['tap=DOWN']*4),'tap=A',*(['tap=UP']*6)]
run('new',*editor,'tap=RIGHT','tap=A','save=@/preset','tap=B','act=UNDO','save=@/undo')
preset = records('preset')
assert preset and preset[0].startswith('fm insert 0 '), preset
assert not records('undo'), records('undo')
run('load=@/preset','save=@/again')
assert records('again') == preset
# User slots are song-wide: save an edited recipe, reload, apply on channel 2.
run('new',*editor,'tap=DOWN','tap=RIGHT','tap=UP','tap=LEFT','tap=Y','save=@/stored')
assert 'fm ipreset 1 ' in (root/'stored').read_text()
run('load=@/stored','tab=5','mix=1.3','tap=A',*(['tap=UP']*6),'tap=LEFT','tap=A','save=@/applied')
assert records('applied')[1] == records('stored')[0].replace('insert 0 ', 'insert 1 ')
# Four simultaneous lanes at independently set points; no serialized listen flag.
down = ['tap=DOWN']
run('new',*editor,*down,'tap=RIGHT',*down,'tap=LEFT','tap=X','locate=1',
    'tap=LEFT','tap=X',*down,'tap=RIGHT',*down,'tap=RIGHT','tap=X',
    *down,'tap=RIGHT','tap=X',*down,'tap=RIGHT','tap=X','tap=Y','save=@/lanes',
    'tap=X','save=@/deleted','tap=B','load=@/lanes','act=UNDO','save=@/reload')
lanes = records('lanes')
assert lanes[0].startswith('fm insert 0 1 125 1 1 33 65 '), lanes
assert len(lanes) == 5 and lanes[1].startswith('fm iauto 0 1 2 0:126 ') and lanes[1].endswith(':125'), lanes
assert records('deleted') == lanes[:-1]
assert records('reload') == lanes
# Compare the same quiet sinusoid through the real stereo audio-clip path.
import wave, math
from array import array
rate = 44100
with wave.open(str(root/'tone.wav'),'wb') as w:
    w.setparams((1,2,rate,0,'NONE',''))
    w.writeframes(array('h',(round(1800*math.sin(2*math.pi*1000*i/rate)) for i in range(rate*2))).tobytes())
run('new','sample=@/tone.wav','param=0/23/0','master=100/0','save=@/base')
base = (root/'base').read_text()
def render(order=0,wet=127,match=0,drive=0,freq=73,gain=112,q=42,lane='',buttons=(),comp=0):
    record = f'fm insert 0 {order} {wet} {match} {drive} 32 64 42 {freq} {gain} {q} 107 64 42\n'
    (root/'probe').write_text(base.replace('track 0 ', record+lane+'track 0 ',1))
    run('load=@/probe',f'param=0/26/{comp}',*buttons,'play',wav='probe.wav')
    with wave.open(str(root/'probe.wav')) as w:
        w.setpos(round(1.5*w.getframerate()))
        pcm = array('h',w.readframes(5000))
    return math.sqrt(sum(x*x for x in pcm)/len(pcm))
dry = render(gain=64)
boost = render()
assert dry > 100 and 2.5 < boost/dry < 3.1, (boost,dry)
assert render(wet=0) == dry
assert abs(render(wet=64) - (dry+boost)/2) < dry*.06
assert abs(render(match=1)-dry) < dry*.12
assert render(freq=50,q=120) < render(freq=50,q=20) < boost
assert render(drive=100,order=0,comp=85) != render(drive=100,order=5,comp=85)
assert render(lane='fm iauto 0 1 1 0:0\n') == dry
assert render(gain=64,lane='fm iauto 0 8 1 0:112\n') == boost
assert render(gain=64,buttons=('tab=5','mix=0.3','tap=A','tap=Y')) < dry*.25
assert abs(render(gain=64,buttons=('tab=5','mix=0.3','tap=A','tap=Y','tap=B'))/dry - 1) < .01
# Reload while listening must never filter the new song.
assert abs(render(gain=64,buttons=('tab=5','mix=0.3','tap=A','tap=Y','load=@/probe'))/dry - 1) < .01
run('new','tab=5','mix=0.3','tap=A','tap=R2','tap=X','tap=L2','tap=RIGHT','tap=X','save=@/step')
assert 'fm iauto 0 5 2 0:65 24:64' in records('step'), records('step')
# Tap the same native hit regions that the editor draws.
import re
log = run('new',*editor,'ctl=2000','ctl=2061','ctl=2062')
def tap(id):
    hit = re.search(fr'control {id} at (\d+) (\d+) (\d+) (\d+)',log)
    assert hit, log[-500:]
    x,y,w,h = map(int,hit.groups())
    return [f'mdown={x+w//2}.{y+h//2}.0','mup']
run('new',*editor,*tap(2000),*tap(2061),*tap(2062),'save=@/tapped')
assert records('tapped') == preset
print('INSERTS OK: controller, undo, save/load, parallel mix, EQ, match, order, audition and automation')
