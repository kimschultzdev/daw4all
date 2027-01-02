#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""Plays every WAVE4ALL, SAMPLE4ALL and SAMPLER sound in build/daw4all.host and writes src/levels.h and, for the
SAMPLER, tools/sounds/trim.json and sounds/index.txt: the gain that brings each one to the common level. --check only measures, at the default fader, and prints the result.
Run it after adding sounds, then rebuild. Needs numpy."""
import json, os, re, subprocess, sys, tempfile, wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
ROOT = Path(__file__).resolve().parent.parent
BIN, SR = ROOT / "build/daw4all.host", 44100
CATS = ["SYNTH", "BASS", "KEYS", "PAD", "LEAD", "PLUCK"]
# loudest 400 ms in LUFS and highest peak in dB, both before the fader (its default place is -3.9 dB)
LOUD = dict(SYNTH=-17.5, BASS=-15.5, KEYS=-17.5, PAD=-19.5, LEAD=-16.5, PLUCK=-17, DRUMS=-14.5, HIT=-15.5, SLICES=-15.5, LONG=-17.5)
PEAK = dict(DRUMS=-2.5); PEAK_ELSE = -5.0
# what the SAMPLER's categories are played like
SAMPLER = dict(PIANO="KEYS", ORGAN="KEYS", STRINGS="PAD", BRASS="LEAD", WINDS="LEAD", GUITAR="PLUCK", MALLETS="PLUCK", BASS="BASS", CHORDS="HIT", VOICE="PAD", LOOPS="SLICES", FX="LONG")
ONE = [("AMEN BREAK 1-2", "AMEN BREAK 3-4")]                                  # parts of one take: they follow each other, so they share a level
TMP = Path(tempfile.mkdtemp(prefix="levels-"))

def lfilter(b, a, x):                                 # second order, direct form (no scipy needed)
    y = np.zeros_like(x); x1 = x2 = y1 = y2 = 0.0
    for i, v in enumerate(x.tolist()):
        w = b[0] * v + b[1] * x1 + b[2] * x2 - a[1] * y1 - a[2] * y2; x2, x1, y2, y1 = x1, v, y1, w; y[i] = w
    return y
try: from scipy.signal import lfilter                 # noqa: F811 -- the same, faster
except ImportError: pass
def lufs(a):
    k = np.tan(np.pi * 1681.97 / SR); vh = 10 ** (3.99984 / 20); vb = vh ** .49966; q = .70717; a0 = 1 + k / q + k * k
    c1 = [(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0], [1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]
    k = np.tan(np.pi * 38.1355 / SR); q = .50033; a0 = 1 + k / q + k * k; c2 = [1, -2, 1], [1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]
    e = sum(np.asarray(lfilter(*c2, lfilter(*c1, a[:, c]))) ** 2 for c in (0, 1)); c = np.concatenate([[0], np.cumsum(e)]); n = int(.4 * SR)
    return -0.691 + 10 * np.log10(((c[n:] - c[:-n]) / n).max() + 1e-12)
def notes(cat, up=0):
    """what a player would do with it: (start, length, notes)"""
    if cat == "DRUMS": return [(i * .25, .1, [n]) for i, n in enumerate((36, 42, 38, 42, 36, 36, 39, 46))]
    if cat == "SLICES": return [(i * .12, .1, [36 + pad]) for i, pad in enumerate((3, 10, 1, 14, 8, 2, 11, 5, 9, 15, 6, 0, 13, 7, 4, 12))]
    if cat == "LONG": return [(0, 8, [60 + up])]
    if cat == "BASS": return [(0, .9, [33 + up]), (1.2, .2, [33 + up]), (1.5, .2, [36 + up])]
    if cat == "HIT": return [(0, .9, [48 + up]), (1.2, .2, [48 + up]), (1.5, .2, [48 + up])]
    if cat == "LEAD": return [(0, .9, [60 + up]), (1.2, .2, [67 + up]), (1.5, .2, [65 + up])]
    if cat == "PAD": return [(0, 3, [n + up for n in (48, 55, 60, 64)])]
    return [(s, l, [n + up for n in (52, 57, 60, 64)]) for s, l in ((0, .9), (1.2, .2), (1.5, .2))]
def play(job, fader=50, up=0, raw=True):
    """one sound through the real mixer; fader 50 = -12.04 dB, far from the limiter"""
    tag, plg, cat, row, kind, _ = job; d = TMP / f"{tag}-{up}-{fader}"; d.mkdir(exist_ok=True); w = d / "a.wav"
    (d / "settings.conf").write_text("tour 1\nengine 0\nwavemax 3\n")
    sc = [(0, "new"), (0, "track=1"), (.05, f"sound={plg}/{cat}/{row}"), *([(.08, "trim=0")] if raw else []), (.1, "param=1/23/0"), (.1, "param=1/22/0"), (.1, "master=100/0"), (.1, f"param=1/20/{fader}"), (.35, "peaks")]
    for s, l, ns in notes(kind, up): sc += [(.4 + s, f"noteon={n}/100") for n in ns] + [(.4 + s + l, f"noteoff={n}") for n in ns]
    secs = 9 if kind == "LONG" else 5 if kind == "PAD" else 3; sc.append((secs - .1, "peaks")); sc.sort(key=lambda x: x[0])
    p = subprocess.run([str(BIN)], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(d), D4A_WAV=str(w),
                       D4A_WAVE=str(ROOT / "port/daw4all/wave"), D4A_SOUNDS=str(ROOT / "port/daw4all/sounds"), D4A_KITS=str(ROOT / "port/daw4all/kits"), D4A_SAMPLES=str(ROOT / "port/daw4all/samples"), D4A_SCRIPT=",".join(f"{t:.3f}:{c}" for t, c in sc)))
    name = re.search(r"test: sound (.*?) \| (.*)", p.stderr); pk = re.findall(r"test: peaks (.*)", p.stderr)
    assert p.returncode == 0 and name and "not changed" not in name[2] and len(pk) == 2, p.stderr[-600:]
    with wave.open(str(w)) as f: a = np.frombuffer(f.readframes(f.getnframes()), np.int16).reshape(-1, 2) / 32768
    w.unlink(); return name[2], lufs(a), 20 * np.log10(np.abs(a).max() + 1e-9), float(pk[1].split()[1])
def library(plugins=(0, 2, 3)):
    index = (ROOT / "port/daw4all/sounds/index.txt").read_text().splitlines(); group, last = {}, ""
    for l in index:
        if l.startswith("cat "): last = l[4:]
        elif l.startswith("i "): f = l[2:].split("|"); group[f[1]] = "SLICES" if "SHOUTS" in f[1] else SAMPLER[last]
    d = TMP / "menu"; d.mkdir(exist_ok=True)
    p = subprocess.run([str(BIN)], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="1", D4A_DATA=str(d), D4A_WAVE=str(ROOT / "port/daw4all/wave"), D4A_SCRIPT="0.1:sounds"))
    seen, jobs = set(), []
    for plg, cat, row, eng, pid, name in re.findall(r"test: menu (\d+)/(\d+)/(\d+) \| (\d+) \| (\d+) \| (.*)", p.stderr):
        if int(plg) not in plugins or (plg, name) in seen or (plg == "3" and name not in group): continue      # not the files of the song
        seen.add((plg, name))
        if plg == "3": kind = group[name]
        elif plg == "2": kind = {3:"KEYS", 4:"PLUCK", 5:"BASS", 6:"PAD"}.get(int(pid), "DRUMS")
        elif plg == "0" and int(cat) == 9: kind = "PAD"
        elif plg == "0" and (int(cat) >= 6 or name.endswith(" STAB")): kind = "HIT"
        else: kind = CATS[int(eng)]
        jobs.append((f"{plg}-{cat}-{row}", int(plg), int(cat), int(row), kind, int(pid)))
    # INIT is a template: selectable in ALL, not in one of the styles.
    if 0 in plugins:
        for i, path in enumerate(sorted((ROOT / "port/daw4all/wave").glob("*.w4p"), key=lambda f: f.stem)):
            if ("0", path.stem) not in seen: jobs.append((f"0-0-{i}", 0, 0, i, "SYNTH", i))
    return jobs
def common(fn, jobs):
    with ThreadPoolExecutor(os.cpu_count()) as ex: return list(ex.map(fn, jobs))
def measure(job):
    two = [play(job, 50, u) for u in ((0,) if job[4] in ("DRUMS", "SLICES", "LONG") else (0, 12))]
    # Balance stacked stabs on a single strike but leave room for a player voicing chords.
    peaks = [x[2] for x in two]
    if job[1] == 0 and (job[2] == 6 or two[0][0].endswith(" STAB")):
        peaks += [play((*job[:4], "KEYS", job[5]), 50, u)[2] - 3.5 for u in (0, 12)]  # <= -5.4 dB at fader 80
    return two[0][0], max(x[1] for x in two) + 12.04, max(peaks) + 12.04
def main():
    if "--check" in sys.argv:                         # what the channel meter shows at the default fader
        jobs = library((0, 1, 2, 3)); r = common(lambda j: play(j, 80, 0, False), jobs); hot = 0
        for j, x in sorted(zip(jobs, r), key=lambda q: -q[1][3]):
            hot += x[3] > -4.0; print(f"{x[3]:6.1f} dB  {x[1]:6.1f} LUFS  {j[4]:6} {x[0]}")
        print(f"{len(r)} sounds, {hot} above -4 dB on the channel meter"); return hot
    jobs = library(); r = common(measure, jobs); sa = [0] * 256; wave_, smp, top = {}, {}, 0
    for j, (name, loud, peak) in zip(jobs, r):
        t = max(-40, min(12, round(2 * min(LOUD[j[4]] - loud, PEAK.get(j[4], PEAK_ELSE) - peak))))
        if j[1] == 0: wave_[name] = t
        elif j[1] == 3: smp[name] = t
        else: sa[j[5]] = t; top = max(top, j[5])
    # Keep the six existing slice banks at the approved level, including the joined pair.
    frozen = {"AMEN BREAK 1-2", "AMEN BREAK 3-4", "THINK BREAK", "IMPEACH BREAK", "APACHE BREAK", "FUNKY DRUMMER BREAK"}
    for l in (ROOT / "port/daw4all/sounds/index.txt").read_text().splitlines():
        if l.startswith("i "):
            _, name, trim, _ = l.split("|", 3)
            if name in frozen: smp[name] = int(trim)
    for part in ONE:
        if all(n in smp for n in part): smp.update(dict.fromkeys(part, min(smp[n] for n in part)))
    (ROOT / "src/levels.h").write_text("/* Written by tools/levels.py: do not edit. */\nstatic const struct { const char *name; int8_t trim; } WAVE_TRIM[] = {\n" +
        "".join(f'    {{ "{n}", {t} }},\n' for n, t in sorted(wave_.items())) + "};\nstatic const int8_t SA_TRIM[SA_PRESETS] = { " + ", ".join(map(str, sa[: top + 1])) + " };\n")
    (ROOT / "tools/sounds/trim.json").write_text(json.dumps(smp, indent=0, sort_keys=True) + "\n"); f = ROOT / "port/daw4all/sounds/index.txt"; out = []
    for l in f.read_text().splitlines():
        if l.startswith("i "): a = l.split("|"); a[2] = str(smp[a[1]]); l = "|".join(a)
        out.append(l)
    f.write_text("\n".join(out) + "\n")
    print(f"levels: {len(wave_)} WAVE4ALL, {top + 1} SAMPLE4ALL and {len(smp)} SAMPLER sounds")
if __name__ == "__main__": sys.exit(1 if main() else 0)