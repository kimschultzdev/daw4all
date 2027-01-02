# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""A/B the SAMPLER bank against a frozen sounds/ folder (before levels.py).
/usr/bin/python3 test/sampler-voicing.py BEFORE [--csv FILE] [--only NAME ...]
Tests the delivered samples, not an intermediate float buffer or the mixer.
"""
import argparse, csv, hashlib, sys
from pathlib import Path
import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools/sounds'))
from check import OUT, SR, library, sound, db, loud, m1

# Kept as-is; do not render these for A/B.
FROZEN = {'AMEN BREAK 1-2', 'AMEN BREAK 3-4', 'THINK BREAK',
          'FUNKY DRUMMER BREAK', 'APACHE BREAK', 'IMPEACH BREAK'}

def digest(folder, instrument):
    return hashlib.sha256((folder / (instrument['file'] + '.flac')).read_bytes()).hexdigest()

def rms(y):
    return np.sqrt(np.mean(y*y) + 1e-15)

def mono_loss(x):
    return db(rms(m1(x)) / rms(x))

def similarity(x, y):
    k = min(len(x), len(y))
    a, b = m1(x[:k]), m1(y[:k])
    return float(np.mean(a*b) / (rms(a)*rms(b)))

def probe(x):
    a = m1(x)
    def block(t, dt):
        y = a[round(t*SR):round((t+dt)*SR)]
        return db(rms(y)) if len(y) else -150.
    # Power centroid and speaker-band fraction over the first 600ms.
    f, p = signal.welch(a[:round(.6*SR)], fs=SR, nperseg=4096)
    return dict(start_ms=1000*np.argmax(abs(a) > .05*abs(a).max())/SR,
                peak_db=db(abs(x).max()), mono_db=mono_loss(x),
                max200_lufs=loud(x, 0, len(x)/SR),
                rms_0_40=block(0,.04), rms_80_160=block(.08,.08),
                rms_300_450=block(.30,.15), rms_600_800=block(.6,.2),
                centroid_hz=np.average(f, weights=p),
                above180_db=10*np.log10(p[f>=180].sum()/p.sum()+1e-15))

def mapping(i):
    return [(z['lo'], z['hi'], z['root'], z['vlo'], z['vhi'], z['take'], bool(z['lb'])) for z in i['z']]

def segment(x, z):
    return x[z['at']:z['at']+z['frames']]

def homes(folder):
    out = {}
    for line in (folder / 'index.txt').read_text().splitlines():
        if line.startswith('i '): name = line.split('|')[1]
        if line.startswith('k '): out[name] = int(line[2:])
    return out

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('before', type=Path)
    p.add_argument('--only', nargs='+')
    p.add_argument('--csv', type=Path)
    opt = p.parse_args()
    old, now = library(opt.before), library()
    assert list(old) == list(now) and len(now) == 104 and FROZEN <= set(now)
    assert {p.stem for p in Path(OUT).glob('*.flac')} == {i['file'] for i in now.values()}
    home = homes(opt.before)
    assert home == homes(Path(OUT))
    rows, errors = [], []
    for name in opt.only or now:
        i, j = old[name], now[name]
        for k in ('file','cat','p','info'):
            assert i[k] == j[k], (name, k)
        assert mapping(i) == mapping(j), (name, 'mapping')
        a, b = digest(opt.before, i), digest(Path(OUT), j)
        row = dict(name=name, category=j['cat'], zones=len(j['z']), before_sha256=a, after_sha256=b)
        rows.append(row)
        if name in FROZEN:
            assert a == b and i['z'] == j['z'], (name, 'must not change')
            row.update(status='preserved')
            continue
        sliced = j['p'].get(15) == 127
        if sliced: assert i['z'] == j['z'], (name, 'pad timing')
        X, Y = sound(i, opt.before), sound(j)
        key = home.get(name, 36 if j['cat'] == 'BASS' else 60)
        at = min(range(len(j['z'])), key=lambda q: (abs(j['z'][q]['root']-key), -j['z'][q]['vlo']))
        x, y = segment(X,i['z'][at]), segment(Y,j['z'][at])
        row.update(status='changed' if a != b else 'unchanged', probe_root=j['z'][at]['root'],
                   probe_vlo=j['z'][at]['vlo'], corr=similarity(x, y))
        for label, audio in [('old',x), ('new',y)]:
            row.update({label+'_'+k:round(float(v),3) for k,v in probe(audio).items()})
        corr = []
        for z, w in zip(i['z'], j['z']):
            part = segment(Y,w)
            corr.append(abs(similarity(segment(X,z),part)))
            assert len(part) == w['frames'] and 0 < abs(part).max() < .985
            assert not np.any(Y[w['at']+w['frames']:w['at']+w['frames']+64])
            if sliced:
                for pad in np.array_split(part,16): assert rms(pad) > 1e-4, (name, 'silent slice')
            if j['cat']=='BASS' and part.shape[1] == 2:
                low = signal.sosfilt(signal.butter(6, 135, fs=SR, output='sos'), part, axis=0)
                if mono_loss(low) < -.02: errors.append((name,w['root'],'sub not centered',round(float(mono_loss(low)),3)))
        row['max_abs_corr'] = round(max(corr),7)
        if a == b or max(corr) > .999999: errors.append((name,'unchanged or gain only'))
        if j['cat']=='LOOPS' and row['corr'] < .985: errors.append((name,'mix changed too far',row['corr']))
        if name in ('GABBER STAB','RAVE STAB','FM CLAV') and row['new_rms_300_450'] > row['new_rms_0_40']-12:
            errors.append((name, 'lingering attack'))
    if opt.csv:
        with opt.csv.open('w',newline='') as f:
            writer = csv.DictWriter(f, fieldnames=list(dict.fromkeys(k for row in rows for k in row)))
            writer.writeheader(); writer.writerows(rows)
    for err in errors: print(*err)
    print(len(rows),'presets,',sum(r['zones'] for r in rows),'zones,',sum(r['status']=='changed' for r in rows),
          'changed,',sum(r['status']=='preserved' for r in rows),'preserved,',len(errors),'errors')
    return int(bool(errors))

if __name__ == '__main__': sys.exit(main())
