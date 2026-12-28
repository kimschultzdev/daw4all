"""Physical R2 + sticks; verify edits in the serialized project, not UI strings."""
import os, subprocess, sys, tempfile
from pathlib import Path

with tempfile.TemporaryDirectory(dir='build') as tmp:
    root = Path(tmp).resolve()
    def run(seq, want):
        events = ['0:new']
        for i, action in enumerate(seq.split()):
            if '=' not in action: action = 'tap=' + action
            events.append(f'{(i+1)*.08:.3f}:{action}')
        events.append('3.8:save=' + str(root/'result'))
        env = dict(os.environ, D4A_TEST='1', D4A_DEMO='0', D4A_DATA=str(root),
                   D4A_SECONDS='4', D4A_SCRIPT=','.join(events))
        p = subprocess.run([sys.argv[1]], env=env, capture_output=True, text=True, check=True)
        assert 'unknown command' not in p.stderr, p.stderr
        starts = [int(l.split()[4]) for l in (root/'result').read_text().splitlines() if l.startswith('clip ')]
        assert starts == want, (seq, starts, want)

    hold = 'down=R2 stick=0.0 stick=1.0 '
    end = 'up=R2 RIGHT A'
    finer = 'stick=0.900 stick=0.0 '
    auto = 'stick=1.-900 stick=1.0 '
    triplet = 'stick=2.900 stick=2.0 '
    free = 'stick=3.900 stick=3.0 '
    for n in range(1,7):
        run(hold + finer*n + end, [384 >> n])
    run(hold + finer*3 + triplet + end, [32])
    run(hold + finer*3 + triplet + 'stick=2.-900 stick=2.0 ' + end, [48])
    run(hold + free + end, [1])
    run(hold + free + 'stick=3.-900 stick=3.0 ' + end, [384])
    run(hold + auto + 'up=R2 zoom=0 RIGHT A', [192])
    run(hold + auto + 'up=R2 zoom=5 RIGHT A', [24])
    run(hold + finer + 'up=R2 zoom=5 RIGHT A', [192])
    run(hold + finer*2 + auto + 'stick=1.900 stick=1.0 up=R2 zoom=5 RIGHT A', [96])
    run(hold + finer + 'stick=0.-900 stick=0.0 ' + end, [384])
    run(hold + auto + finer + 'up=R2 zoom=5 RIGHT A', [12])
    run(hold + free + 'up=R2 RIGHT ' + hold + 'stick=3.-900 stick=3.0 ' + end, [384])
    run('A A ' + hold + finer*2 + 'up=R2 RIGHT', [96])
    run('A L2 RIGHT ' + hold + finer + 'up=R2 RIGHT R2', [0,576])
    run('down=SELECT down=R2 stick=0.0 stick=1.0 stick=2.900 stick=2.0 up=R2 up=SELECT RIGHT A', [384])
    print('R2 grid: fixed, adaptive, triplet, snap off/on, movement, paste, SELECT isolation OK')
