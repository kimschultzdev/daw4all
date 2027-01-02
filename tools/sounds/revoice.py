# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""Offline in-place rebuild; never register replays or use the shared index cache."""
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import json, re
import fetch, made
from recorded import T, SPLIT, SRC, OUT, SOURCES


def cached(source):
    obj = json.loads((Path(SRC) / (source + '.json')).read_text())
    if obj['license'] != 'CC0-1.0' or obj['repo'] != SOURCES[source][0]:
        raise ValueError('expected local CC0 recordings: ' + source)
    return obj


def render(task):
    name, instrument = task
    fetch.tree = cached                       # no gh or curl fallback
    return instrument(name)


def update(names, instrument):
    index = Path(OUT) / 'index.txt'
    sections = re.split(r'(?=^(?:cat|i) )', index.read_text(), flags=re.M)
    existing = {s.split('|')[1]: i for i, s in enumerate(sections) if s.startswith('i ')}
    eligible = T.keys() | SPLIT.keys() | made.M.keys()
    want = names or [name for name in existing if name in eligible]
    unknown = set(want) - (eligible & existing.keys())
    if unknown:
        raise ValueError('not an editable instrument: ' + str(unknown))
    with ProcessPoolExecutor(2) as pool:
        jobs = iter(want)
        pending = [pool.submit(render, (name, instrument)) for name in [next(jobs, None) for _ in range(2)] if name]
        while pending:
            inst = pending.pop(0).result()
            next_job = next(jobs, None)
            if next_job:
                pending.append(pool.submit(render, (next_job, instrument)))
            idx = existing[inst.name]
            old = sections[idx]
            rows = [line.split()[1:7] for line in old.splitlines() if line.startswith('z ')]
            layout = [[str(z[k]) for k in ('lo','hi','root','vlo','vhi','take')] for z in inst.z]
            if rows != layout or not old.startswith('i ' + inst.file() + '|'):
                raise ValueError('zone layout changed: ' + inst.name)
            inst.trim = int(old.split('|')[2])
            sections[idx] = inst.write()
            index.write_text(''.join(sections))
            print(inst.name, len(layout), 'zones', flush=True)
    print(len(want), 'rebuilt of', len(existing))
