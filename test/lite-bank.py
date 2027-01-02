#!/usr/bin/env python3
"""The factory default layer must reach the actual channel. Existing songs store all LITE parameters."""
import os, sys, subprocess, tempfile, json, re, runpy
from pathlib import Path
R=Path(__file__).resolve().parents[1]; bin=Path(sys.argv[1]).resolve()
sys.path.insert(0,str(R/'tools'))
raw=json.loads((R/'src/lite/presets.json').read_text()); functions=runpy.run_path(str(R/'tools/lite-presets.py'));knobs=functions['knobs']
# Immutable baseline on disk, not a second copy of today's defaults.
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp);missed=[]
    for cat,bank in enumerate(functions['BANKS'],1):
        cmds=['0:new','0:track=1']
        for row in range(len(raw[bank])):
            cmds.extend((f'{row*.05:.3f}:sound=1/{cat}/{row}',f'{row*.05+.015:.3f}:save={d}/{cat}-{row}'))
        env=dict(os.environ,D4A_TEST='1',D4A_DEMO='0',D4A_DATA=tmp,D4A_SECONDS='2',D4A_SCRIPT=','.join(cmds))
        p=subprocess.run([bin],cwd=R,env=env,text=True,capture_output=True,timeout=30);assert p.returncode==0,p.stderr[-500:]
        for row,item in enumerate(raw[bank]):
            t=(d/f'{cat}-{row}').read_text();meta=re.search(r'^track 1 (.*)$',t,re.M)[1].split(); assert (int(meta[0]),int(meta[1]))==(cat-1,row)
            v=list(map(int,re.search(r'^tp 1 (.*)$',t,re.M)[1].split()));orig=knobs(item)
            if sum(v[i]!=orig[k] for i,k in [(4,'P_M5'),(16,'P_ATK'),(17,'P_DEC'),(18,'P_SUS'),(19,'P_REL')])<2:missed.append(item['name'])
            if item['name']=='PLUCK BASS': assert v[19]<=functions['ms'](40),'psy bass release overlaps a short sixteenth'
    assert not missed, missed
print('LITE BANK OK: all six banks keep their slots; new envelopes reach the channel')