# Native controller paths only: no scripted tab or cursor jumps.
import os, subprocess, tempfile, sys
from pathlib import Path
with tempfile.TemporaryDirectory(dir='build') as tmp:
    root = Path(tmp).resolve()
    def run(seq):
        script = '0:new,' + ','.join('%.2f:%s' % ((i+1)*.07, x if '=' in x else 'tap='+x) for i,x in enumerate(seq.split()))
        p = subprocess.run([sys.argv[1]],env=dict(os.environ,D4A_TEST='1',D4A_DEMO='0',D4A_DATA=str(root),D4A_SECONDS='4',D4A_SCRIPT=script.replace('@',str(root))),capture_output=True,text=True,check=True)
        assert 'unknown command' not in p.stderr,p.stderr
    def starts(file):
        return [int(l.split()[4]) for l in (root/file).read_text().splitlines() if l.startswith('clip ')]
    run('A A L2 RIGHT shot=@/preview.png R2 save=@/pair down=SELECT Y save=@/single X save=@/redo up=SELECT')
    assert starts('pair') == [0,384] and starts('single') == [0] and starts('redo') == [0,384]
    for i,step in enumerate([96,48,24,384],1):
        run('A A down=A down=SELECT '+'X '*i+'up=SELECT up=A RIGHT save=@/grid A A save=@/again')
        assert starts('grid') == starts('again') == [step], (step,starts('grid'),starts('again'))
    run('A A L2 B save=@/cancel')
    assert starts('cancel') == [0]
    run('A A down=A R1 up=A L2 RIGHT R2 B save=@/release')
    assert starts('release') == [0], 'paste left source marked for deletion'
    run('A A L2 RIGHT down=R2 save=@/one save=@/two save=@/three up=R2 save=@/held R2 save=@/tap')
    assert starts('held') == [0] and starts('tap') == [0,384]
    run('A down=L2 save=@/one save=@/two save=@/three up=L2 RIGHT R2 save=@/fx')
    assert starts('fx') == [0], 'holding FX copied a clip'
    print('ARRANGE: copy releases selection, paste/undo/redo, snap x4, preview cancel OK')
