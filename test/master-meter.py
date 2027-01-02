#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Measure the output of the actual mixer and check BS.1770 reference tones."""
import os, subprocess, sys, tempfile, re
from pathlib import Path
root = Path(__file__).resolve().parents[1]
binary = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as d:
    for demo in ('0','1'):
        env = dict(os.environ,D4A_TEST='1',D4A_DATA=d,D4A_DEMO=demo,D4A_SECONDS='4',D4A_SCRIPT=('0:play' if demo=='1' else '0:new')+',0.1:lufs,3.5:lufs')
        p = subprocess.run([binary],cwd=root,env=env,capture_output=True,text=True,check=True)
        levels = list(map(int,re.findall(r'test: LUFS-M x10 (-?\d+)',p.stderr)))
        assert len(levels)==2 and levels[0]==-990, ('missing master meter or premature value',levels)
        assert (-700 < levels[1] < 0) if demo=='1' else levels[1]==-990,levels
    probe = Path(d)/'meter'
    subprocess.run(['cc','-std=c11','-O2','-I',str(root/'src'),'-x','c','-','-lm','-o',str(probe)],input=r"""
#include <math.h>
#include <stdlib.h>
#include <stdatomic.h>
#include "master_meter.h"
int main(void) {
    int rates[] = {32000,44100,48000,96000};
    for(int i=0;i<4;++i) {
        int r=rates[i]; loud_init(r);
        for(int j=0;j<r;j++) { float x=0.1f*sin(6283.185307179586*j/r); loud_push(x,x); }
        if(abs(master_lufs10()+200)>2) return 1;
        for(int j=0;j<r;j++) loud_push(0.1f*sin(6283.185307179586*j/r),0);
        if(abs(master_lufs10()+230)>2) return 2;
        for(int j=0;j<r;j++) loud_push(0,0);
        if(master_lufs10()!=-990) return 3;
    }
}
""",text=True,check=True)
    subprocess.run([probe],check=True)
print('MASTER METER OK: silence, song, stereo and mono 1 kHz at four rates')
