#!/usr/bin/env python3
"""A selection opts into the new voicing; old songs and custom WAVE files must not."""
import os, re, subprocess, sys, tempfile, wave, shutil
from pathlib import Path
R=Path(__file__).resolve().parents[1]; B=Path(sys.argv[1]).resolve(); W=R/'port/daw4all/wave'
def run(script, folder=W):
    w=d/'a.wav'
    env=dict(os.environ,D4A_TEST='1',D4A_DEMO='0',D4A_SECONDS='3',D4A_DATA=str(d),D4A_WAVE=str(folder),D4A_WAV=str(w),D4A_SCRIPT=script.replace('@',str(d)))
    p=subprocess.run([B],cwd=R,env=env,capture_output=True,text=True,timeout=30)
    assert p.returncode==0 and 'not changed' not in p.stderr and 'unknown command' not in p.stderr,p.stderr[-700:]
    with wave.open(str(w)) as f:
        f.setpos(4410); b=f.readframes(2*44100); assert any(b),'silent test';return b

def arm(f):return re.search(r'^arm 1 (.*)$',(d/f).read_text(),re.M)[1].split()
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp); play=',0.1:track=1,0.25:noteon=48/108,0.42:noteoff=48,0.75:noteon=51/85,1.2:noteoff=51'
    row=sorted(p.stem for p in W.glob('*.w4p')).index('GABBER STAB')
    pick=f'0:new,0:track=1,0:sound=0/0/{row},0.05:save=@/new'
    run(pick+play)
    assert arm('new')[4:]==['1'],'new WAVE selection did not store its bank'
    s=(d/'new').read_text(); (d/'old').write_text(re.sub(r'^(arm 1 \d \d 1 -?\d+) 1$',r'\1',s,flags=re.M))
    def reopen(name,folder=W):return run(f'0:load=@/{name},0.05:save=@/out'+play,folder)
    a=reopen('new');assert arm('out')==arm('new') and a==reopen('out')
    b=reopen('old');assert arm('old')==arm('out') and a!=b,'a pre-1.3.5 GABBER STAB used the new voice'
    # Identical name but a user's edited file. A trailing whitespace is enough to break factory identity.
    user=d/'wave';user.mkdir(); f=W/'GABBER STAB.w4p'; (user/f.name).write_bytes(f.read_bytes()+b'\n')
    assert reopen('new',user)==b,'factory override leaked into custom sound'
    run('0:new,0:track=1,0:sound=2/0/8,0.05:save=@/kit'+play)
    assert arm('kit')[4:]==['1'],'new kit did not store its bank'
    s=(d/'kit').read_text();(d/'oldkit').write_text(re.sub(r'^(arm 1 \d \d 1 -?\d+) 1$',r'\1',s,flags=re.M))
    play=',0.1:track=1,0.25:noteon=36/110,0.7:noteon=49/100,0.9:noteon=38/110'
    assert reopen('kit')!=reopen('oldkit'),'old kit should use original 1.3.4 audio'
    assert arm('out')==arm('oldkit')
    print('VOICING OK: new, old, round trip, same-name user patch, prior kit')
