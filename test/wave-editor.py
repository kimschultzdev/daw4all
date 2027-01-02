#!/usr/bin/env python3
"""One WAVE surface: controller, pointer, song and native engine must agree."""
import os, re, subprocess, sys, tempfile
from pathlib import Path

root = Path(__file__).resolve().parent.parent
binary = Path(sys.argv[1]).resolve()
work = tempfile.TemporaryDirectory()
d = Path(work.name)
base = '0:new,0:track=1,0:tab=2,0:sound=0/2/6'
def nav(n):
    return base + ''.join(f',{.03*i:.2f}:tap=DOWN' for i in range(1,n+1))
def run(script, res='720x720'):
    env = dict(os.environ, D4A_TEST='1', D4A_DEMO='0', D4A_DATA=str(d), D4A_CORES='1',
               D4A_RES=res, D4A_SCRIPT=script, D4A_SECONDS='1', D4A_WAV=str(d/'out.wav'))
    proc = subprocess.run([binary], env=env, cwd=root, capture_output=True, text=True, check=True)
    assert 'unknown command' not in proc.stderr, proc.stderr
    return proc.stderr

def edits(name):
    return {int(i):int(v) for i,v in re.findall(r'^fm wave 1 (\d+) (\d+)$', (d/name).read_text(), re.M)}

run(nav(5) + f',0.4:stick=1.1000,0.8:stick=1.0,0.83:save={d}/low,0.9:tap=B,0.93:save={d}/stock')
assert set(edits('low')) == {1} and not edits('stock'), 'OSC 1 level not changed or reset'
def render(name):
    run(f'0:load={d}/{name},0.05:track=1,0.1:noteon=57,0.5:noteoff=57,0.8:save={d}/copy')
    assert edits(name) == edits('copy')
    return (d/'out.wav').read_bytes()[44:]
ref = render('stock')
assert any(ref) and render('stock') == ref != render('low'), 'level edit must be audible after reload'

# Scroll down with the D-pad. Every bank and both columns have hit targets.
for res in ('720x720', '640x480'):
    assert 'control 3500 at' in run(nav(2) + ',0.4:ctl=3500',res), 'reveal the oscillator row at the top'
    for m in range(12):
        path = nav(5 + m//2) + (',0.36:tap=RIGHT' if m%2 else '')
        ids = range(3500 + m*6, 3506 + m*6)
        log = run(path + ''.join(f',0.4:ctl={k}' for k in ids), res)
        for k in ids:
            pos = re.search(fr'control {k} at (\d+) (\d+) (\d+) (\d+)', log)
            assert pos, (res,m,k)
            x,y,w,h = map(int,pos.groups())
            assert x+w < int(res[:3]) and y+h < int(res[-3:]), (res,k,pos.groups())
            if k == 3501:
                x += w//2; y += h//2
                run(path + f',0.5:mdown={x}.{y},0.55:mmove={x}.{y+40},0.6:mup,0.7:save={d}/drag,0.8:mdown={x}.{y}.0.2,0.85:mup,0.9:save={d}/reset',res)
                assert set(edits('drag')) == {1} and not edits('reset'), 'drag and double-click reset'

# Windows 1-4, 2-5, 3-6 and wrap. On a new panel the first axis is POWER.
for steps, expected in ((0,0), (1,1), (2,2), (3,0)):
    path = nav(5) + ''.join(f',{.2+i*.04:.2f}:tap=A' for i in range(steps))
    run(path + f',0.4:stick=0.-1000,0.58:stick=0.0,0.62:save={d}/edit,0.7:act=UNDO,0.8:save={d}/undo')
    assert set(edits('edit')) == {expected} and not edits('undo'), steps
run(nav(5)+f',0.25:tap=A,0.28:tap=A,0.32:tap=RIGHT,0.4:stick=0.-1000,0.58:stick=0.0,0.62:save={d}/edit')
assert edits('edit') == {6:0}
# Aliases must change the original macro, not save a competing override.
run(nav(6)+f',0.3:stick=1.-1000,0.52:stick=1.0,0.6:save={d}/alias')
def macro(name,k=0):
    return int(next(l for l in (d/name).read_text().splitlines() if l.startswith('tp 1 ')).split()[2+k])
assert not edits('alias') and macro('alias') > macro('stock')
# Restore this channel's module values when returning from another plug-in.
run(f'0:load={d}/low,0.1:track=1,0.2:tab=2,0.3:syn=0.0,0.35:tap=RIGHT,0.4:save={d}/lite,0.5:tap=LEFT,0.6:save={d}/back,0.7:tap=DOWN,0.8:tap=RIGHT,0.9:save={d}/next')
assert not edits('lite') and edits('back') == edits('low') and not edits('next')

# No stale focus or edit behind the viewport. The last panel edits the shared macro.
for res in ('720x720','640x480'):
    log = run(nav(10)+',0.52:ctl=3500,0.54:ctl=3560,0.57:tap=RIGHT,0.63:stick=1.-1000,0.77:stick=1.0'+f',0.82:save={d}/verb', res)
    assert 'control 3500 is not there' in log and 'control 3560 at' in log
    assert not edits('verb') and macro('verb',7) > macro('stock',7), 'reverb mix is macro 8'

# Test each signal family on a patch that actually uses it.
run(base.replace('0/2/6', '0/3/8') + f',0.1:save={d}/pad')
assert 'WARM PAD' in (d/'pad').read_text()
for source, slot, val in [('stock',12,127), ('stock',27,0), ('pad',37,12), ('stock',48,127), ('stock',66,0)]:
    raw = (d/source).read_text()
    (d/'variant').write_text(raw.replace('gen 1 ', f'fm wave 1 {slot} {val}\ngen 1 '))
    assert render(source) != render('variant'), (source,slot)
print('WAVE EDITOR: 12 modules, two sizes, edit windows, pointer, undo, aliasing, recall and audio OK')
