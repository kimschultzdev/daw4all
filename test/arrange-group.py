#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Controller regression: marks follow clip IDs, not cursor coordinates."""
import os
from pathlib import Path
import subprocess
import sys

binary = sys.argv[1] if len(sys.argv) > 1 else './build/daw4all.host'
folder = Path('build/test-arrange-group')
folder.mkdir(parents=True, exist_ok=True)
mark = 'down=A tap=R1 up=A'
pair = f'{mark} tap=RIGHT {mark}'
undo = 'down=SELECT tap=Y up=SELECT'
source = folder / 'input.d4a'
result = folder / 'result.d4a'

def run(commands):
    result.unlink(missing_ok=True)
    script = ','.join(f'{i*.05:.2f}:{cmd}' for i, cmd in enumerate(commands.split()))
    env = dict(os.environ, D4A_TEST='1', D4A_DEMO='0', D4A_SECONDS='2', D4A_DATA=str(folder),
               D4A_SCRIPT=script + ',1.8:save=' + str(result))
    subprocess.run([binary], env=env, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    return result.read_text()

run('new')
empty = result.read_text().split('\nend')[0]
base = 'clip 0 0 0 0 384 -1\nlanes 0 1\nlane 0 4a\nn 0 48 60 90\nclip 1 0 0 384 384 -1\nlanes 0 1\nlane 0 2b\nn 24 48 67 80\n'

def check(commands, clips, notes=None, data=base):
    source.write_text(empty + '\n' + data + 'end\n')
    text = run(f'load={source} track=0 bar=0 {commands}')
    rows = [line.split() for line in text.splitlines()]
    actual = sorted(tuple(map(int, row[2:6])) for row in rows if row and row[0] == 'clip')
    assert actual == clips, (commands, actual, clips)
    if notes is not None:
        actual = [tuple(map(int, row[1:])) for row in rows if row and row[0] == 'n']
        assert actual == notes, (commands, actual)
    return text

original = [(0,0,0,384), (0,0,384,384)]
check(pair + ' tap=A tap=RIGHT tap=DOWN', [(1,0,384,384), (1,0,768,384)])
check(pair + ' tap=A tap=LEFT', original)
check(pair + ' tap=Y', original + [(0,0,768,384), (0,0,1152,384)])
check(pair + ' tap=Y tap=B', original)
check(pair + ' tap=B', [])
check(pair + ' tap=B ' + undo, original)
check(pair + ' ' + mark + ' tap=B', [original[1]])
check(pair + ' down=SELECT tap=UP up=SELECT', original, [(0,48,61,90), (24,48,68,80)])
join = 'down=A tap=L1 up=A'
merged = [(0,0,0,768)]
text = check(pair + ' ' + join, merged, [(0,48,60,90), (408,48,67,80)])
assert 'lane 0 4a' + 'ff'*15 + '2b' in text.lower()
check(pair + ' ' + join + ' ' + undo, original)
check(pair + ' ' + join, original, data=base.replace('lanes 0 1', 'lanes 2 1', 1))
blocked = base + 'clip 2 0 0 1152 384 -1\n'
check(pair + ' tap=Y', original + [(0,0,1152,384)], data=blocked)
check(pair + ' tap=A tap=RIGHT', original + [(0,0,768,384)], data=blocked.replace('1152','768'))
check(pair + ' load=' + str(source) + ' bar=0 tap=B', [original[1]])
# Copy exits the group: B after pasting deletes only the new clip.
check(pair + ' tap=L2 tap=RIGHT tap=R2 tap=B', original)
# Snap and legacy split both go through the real modifier path.
check(pair + ' tap=A down=A down=SELECT tap=X up=SELECT up=A tap=RIGHT',
      [(0,0,96,384), (0,0,480,384)])
check(pair + ' ' + join + ' locate=1 down=A tap=L3 up=A', original)
check(pair + ' tap=A tap=A tap=RIGHT', original)
check(pair + ' down=A tap=DOWN up=A', [(1,0,0,384), (1,0,384,384)])
other = base.replace('clip 1 0', 'clip 1 1')
across = mark + ' tap=DOWN tap=RIGHT ' + mark
check(across + ' ' + join, [(0,0,0,384), (1,0,384,384)], data=other)
check(across + ' tap=A tap=DOWN', [(1,0,0,384), (2,0,384,384)], data=other)
window = base.replace('n 0 48 60 90', 'source 0 768\nregion 0 384 384\nn 0 48 61 90\nn 408 400 60 90')
check(pair + ' ' + join, merged, [(24,360,60,90), (408,48,67,80)], data=window)
full = base.replace('n 0 48 60 90', ''.join(f'n {i % 384} 1 {60 + i // 384} 90\n' for i in range(512)))
check(pair + ' ' + join, original, data=full)
print('ARRANGE: group toggle, move, snap, collision, duplicate, delete, transpose, consolidate, split, undo, load OK')