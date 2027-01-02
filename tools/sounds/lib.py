# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""lib.py : what every instrument of the SAMPLER's library goes through. numpy, scipy, soundfile.

load -> trim -> tune (the pitch is measured, the name only says which note) -> level -> loop or fade -> zones -> one FLAC."""
import os, re, sys
from collections import Counter
import numpy as np, soundfile as sf
from scipy import signal
SR = 44100
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.dirname(os.path.dirname(HERE))
WORK = os.environ.get("SOUNDS_WORK", os.path.join(REPO, "..", "notes", "daw4all-1.3.5-sounds"))      # downloads, outside the sources
SRC = os.path.join(WORK, "src"); OUT = os.environ.get("SOUNDS_OUT", os.path.join(REPO, "port", "daw4all", "sounds"))
NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
def hz(note): return 440 * 2 ** ((note - 69) / 12)
def db(x): return 20 * np.log10(np.maximum(np.abs(x), 1e-9))

# ---- files
def load(path):
    x, sr = sf.read(path, always_2d=True, dtype="float64"); x = x[:, :2]
    if sr != SR: g = np.gcd(sr, SR); x = signal.resample_poly(x, SR // g, sr // g, axis=0)
    return x
def stereo(x): return x if x.ndim == 2 and x.shape[1] == 2 else np.repeat(x.reshape(len(x), -1)[:, :1], 2, axis=1)
def mono(x): return x.mean(axis=1, keepdims=True) if x.ndim == 2 else x[:, None]
def monosafe(x):
    """two microphones far apart cancel on one speaker: line them up, then bring them closer until little is lost"""
    if x.shape[1] < 2: return x
    a, b = x[:2 * SR, 0], x[:2 * SR, 1]; keep = lambda y: np.sqrt((y.mean(axis=1) ** 2).mean() / ((y ** 2).mean() + 1e-15))
    if keep(x[:2 * SR]) > .84: return x
    n = 60; c = signal.correlate(a, b[n:len(a) - n], "valid", "fft"); k = int(np.argmax(c)) - n; r = np.roll(x[:, 1], k); r[:max(k, 0)] = 0; y = np.stack([x[:, 0], r], axis=1)
    for w in np.linspace(0, .8, 17):
        z = np.stack([y[:, 0], y[:, 1] * (1 - w) + y[:, 0] * w], axis=1)
        if keep(z[:2 * SR]) > .8: break
    return z * np.array([1, np.sqrt((x[:, 1] ** 2).mean() / ((z[:, 1] ** 2).mean() + 1e-15))])
def m1(x): return x.mean(axis=1) if x.ndim == 2 else x
def env(x, ms=5):
    n = max(1, int(ms * SR / 1000)); return np.sqrt(np.maximum(signal.oaconvolve(m1(x) ** 2, np.ones(n) / n, "same"), 0) + 1e-14)
def trim(x, thr=-38, pre=.0015):
    a = np.abs(x).max(axis=1); top = a.max()
    if top <= 0: return x
    i = int(np.argmax(a > top * 10 ** (thr / 20))); x = x[max(0, i - int(pre * SR)):].copy(); n = min(len(x), int(pre * SR * .7)); x[:n] *= np.linspace(0, 1, n)[:, None]; return x

# ---- pitch: the note's name gives the pitch class, the recording says which octave and how far off
def f0_near(x, f, cents=70):
    """(fit 0..1, frequency) of the best period within +-cents of f"""
    y = m1(x); a = int(.08 * SR); y = y[a:a + int(.75 * SR)] if len(y) > a + int(.2 * SR) else y; y = signal.sosfilt(signal.butter(2, max(18, f * .5), "hp", fs=SR, output="sos"), y - y.mean()); n = len(y)
    F = np.fft.rfft(y * np.hanning(n), 4 * n); ac = np.fft.irfft(np.abs(F) ** 2); w = np.hanning(n); wa = np.fft.irfft(np.abs(np.fft.rfft(w, 4 * n)) ** 2); ac = ac[:n // 2] / np.maximum(wa[:n // 2], wa[0] * .02); ac /= ac[0]
    k = max(1, int(.25 * n * f / SR)); k = min(k, 24)                                     # several periods away: finer
    best = None
    for m in range(k, 0, -1):
        lo, hi = m * SR / (f * 2 ** (cents / 1200)), m * SR / (f * 2 ** (-cents / 1200)); a, b = int(lo), int(hi) + 2
        if b >= len(ac) - 1 or a < 2: continue
        if m > 1 and hi - lo > .8 * SR / f: continue                                       # wide enough to catch the neighbouring period
        i = a + int(np.argmax(ac[a:b])); d = ac[i - 1] - 2 * ac[i] + ac[i + 1]; p = i + (float(np.clip(.5 * (ac[i - 1] - ac[i + 1]) / d, -.5, .5)) if d < 0 else 0); best = (float(ac[i]), m * SR / p); break
    if not best: return 0., f
    g = best[1]; L = y[:int(1.2 * SR)]; N = 1 << 19; S = np.abs(np.fft.rfft(L * np.hanning(len(L)), N)); a, b = int(g * 2 ** (-30 / 1200) * N / SR), int(g * 2 ** (30 / 1200) * N / SR) + 2       # bars and piano strings: the partials are stretched, the ear follows the lowest
    if b >= len(S) - 2: return best[0], g
    i = a + int(np.argmax(S[a:b])); near = S[i] > .25 * S[int(g * .7 * N / SR):int(g * 12 * N / SR)].max()
    if near and a < i < b - 1: l, c, r = np.log(S[i - 1:i + 2] + 1e-12); g = (i + .5 * (l - r) / (l - 2 * c + r)) * SR / N
    return best[0], g
def octave(items):
    """items [(name's MIDI number, sound)]: the octave shift this set of names needs, by vote"""
    votes = Counter()
    for n, x in items:
        s = []
        for o in (-12, 0, 12, 24):
            if not 20 < n + o < 116: s.append(-1); continue
            fit, _ = f0_near(x, hz(n + o)); half, _ = f0_near(x, hz(n + o + 12)) if n + o < 104 else (0, 0); s.append(fit - .9 * max(half, 0) + (.25 if fit > .8 else 0))
        votes[(-12, 0, 12, 24)[int(np.argmax(s))]] += 1
    return votes
def cents_off(x, note):
    fit, f = f0_near(x, hz(note)); return (int(round(np.clip(1200 * np.log2(f / hz(note)), -70, 70))) if fit > .55 else 0), fit

# ---- loudness as in ITU-R BS.1770, over the part one hears as the note
KW = np.vstack([signal.bilinear_zpk([0, 0], [-240 + 0j, -240 + 0j], 1, SR)[0:0]]) if False else None
def _k():
    b1, a1 = [1.5308412300503478, -2.6509799951547297, 1.1690790799215869], [1, -1.6636551132560204, .7125954280732254]        # 44.1 kHz
    b2, a2 = [1, -2, 1], [1, -1.9891696736297957, .9891990357870394]
    return b1, a1, b2, a2
def kw(x): b1, a1, b2, a2 = _k(); return signal.lfilter(b2, a2, signal.lfilter(b1, a1, x, axis=0), axis=0)
def loud(x, a=0., b=.6):
    """LUFS of the loudest 200 ms between a and b seconds"""
    y = kw(stereo(x)[int(a * SR):int(b * SR) + 1]); p = (y ** 2).sum(axis=1); n = min(len(p), int(.2 * SR))
    if n < 32: return -99.
    c = np.concatenate([[0], np.cumsum(p)]); return float(-.691 + 10 * np.log10((c[n:] - c[:-n]).max() / n + 1e-12))

# ---- loops
def xfade_loop(x, a, b, n, r):
    """bakes the end of the loop a..b into what comes before a; r = how alike the two are"""
    n = int(min(n, a, (b - a) * .5)); t = np.linspace(0, 1, n)[:, None]; f, g = np.cos(t * np.pi / 2), np.sin(t * np.pi / 2); w = 1 / np.sqrt(f * f + g * g + 2 * f * g * max(0, min(1, r)))
    y = x[:b].copy(); y[b - n:b] = (x[b - n:b] * f + x[a - n:a] * g) * w; return np.concatenate([y, y[a:a + 32]])
def find_loop(x, a, b, least=.7):
    """the two moments between a and b seconds that look most alike, far apart. (start, end, likeness)"""
    y = signal.sosfilt(signal.butter(2, 60, "hp", fs=SR, output="sos"), m1(x)); a, b = int(a * SR), min(int(b * SR), len(y) - 1); w = int(.045 * SR); best = (-9, 0, 0, 0); e = env(x, 60); least = max(.35, min(least, (b - a) / SR * .5))
    if b - a < least * SR + 2 * w: return None
    for end in np.linspace(a + (b - a) * .72, b - w, 9).astype(int):
        t = y[end - w:end + w]; lo = max(a, w); hi = end - int(least * SR)
        if hi <= lo + 2: continue
        s = y[lo - w:hi + w]; c = signal.oaconvolve(s, t[::-1], "valid"); p = np.concatenate([[0], np.cumsum(s ** 2)]); p = p[len(t):] - p[:-len(t)]; ncc = c / np.sqrt(p * (t ** 2).sum() + 1e-15)
        k = np.arange(len(ncc)) + lo; lev = np.abs(db(e[k]) - db(e[end])); sc = ncc - .035 * lev + .16 * (end - k) / (b - a); i = int(np.argmax(sc))
        if sc[i] > best[0]: best = (sc[i], k[i], end, float(ncc[i]))
    return (int(best[1]), int(best[2]), best[3]) if best[2] else None
def steady(x):
    """seconds between which a held note is held: after its attack, before it dies away"""
    e = db(env(x, 40)); n = len(e); mid = np.median(e[int(n * .2):max(int(n * .6), int(n * .2) + 1)]); ok = np.where(e > mid - 5)[0]
    if not len(ok): return 0, n / SR
    return ok[0] / SR, ok[-1] / SR
def flatten(x, a, b, amount=1.):
    """evens out a held note's slow swell inside its loop, or the loop pumps"""
    e = env(x, 110); ref = np.median(e[a:b]); g = np.ones(len(x)); s = slice(a, len(x)); g[s] = np.clip((ref / e[s]) ** amount, .4, 2.5); k = int(.06 * SR)
    g = signal.oaconvolve(np.pad(g, (k, k), "edge"), np.hanning(2 * k + 1) / np.hanning(2 * k + 1).sum(), "valid"); return x * g[:len(x), None]

def tone(x, n):
    """loudness of the note itself, its first eight partials: finger, key and breath noise fall outside"""
    f = 440 * 2 ** ((n - 69) / 12); y = m1(x); o = np.zeros(len(y)); w = int(.003 * SR)
    for k in range(1, 9):
        if f * k > SR * .42: break
        o += signal.sosfilt(signal.butter(2, (f * k * .94, min(f * k * 1.06, SR * .45)), "band", fs=SR, output="sos"), y)
    return np.sqrt(signal.oaconvolve(o ** 2, np.ones(w) / w)[:len(o)] + 1e-14)
def late(x, n, first=.6): t = tone(x[:int(first * SR)], n); return float(np.argmax(t > t.max() * .25)) / SR          # seconds until the note is within 12 dB
def on_time(x, n, held):
    """what comes before the note goes: a player hears the key late otherwise. A bow or a breath keeps a little of its start.
    A stroke starts with its knock, which is no tone yet but tells a mallet from a finger: there the first loud moment counts"""
    pre, rise = (.02, .012) if held else (.0025, .001); e = env(x[:int(.4 * SR)], 2); a = int(max(0, (late(x, n) if held else float(np.argmax(e > e.max() * .1)) / SR) - pre) * SR)
    if a < int(.002 * SR): return x
    x = x[a:].copy(); k = int(rise * SR); x[:k] *= (.5 - .5 * np.cos(np.linspace(0, np.pi, k)))[:, None]; return x

# ---- treatment
def sos(x, kind, f, n=2): return signal.sosfilt(signal.butter(n, f, kind, fs=SR, output="sos"), x, axis=0)
def bell(x, f, g, q=1.):
    A = 10 ** (g / 40); w = 2 * np.pi * f / SR; al = np.sin(w) / 2 / q; c = np.cos(w); return signal.lfilter([(1 + al * A) / (1 + al / A), -2 * c / (1 + al / A), (1 - al * A) / (1 + al / A)], [1, -2 * c / (1 + al / A), (1 - al / A) / (1 + al / A)], x, axis=0)
def shelf(x, f, g, high=True):
    A = 10 ** (g / 40); w = 2 * np.pi * f / SR; c = np.cos(w); al = np.sin(w) / 2 * np.sqrt(2); r = 2 * np.sqrt(A) * al; s = 1 if high else -1
    b = [A * ((A + 1) + s * (A - 1) * c + r), -2 * s * A * ((A - 1) + s * (A + 1) * c), A * ((A + 1) + s * (A - 1) * c - r)]; a = [(A + 1) - s * (A - 1) * c + r, 2 * s * ((A - 1) - s * (A + 1) * c), (A + 1) - s * (A - 1) * c - r]; return signal.lfilter(np.array(b) / a[0], np.array(a) / a[0], x, axis=0)
def comp(x, thr=-20, ratio=3, att=4, rel=90):
    """a compressor that looks 2 ms ahead"""
    e = db(np.abs(stereo(x)).max(axis=1)); over = np.maximum(e - thr, 0) * (1 - 1 / ratio); ca, cr = np.exp(-1 / (att * SR / 1000)), np.exp(-1 / (rel * SR / 1000)); g = np.empty(len(over)); s = 0.
    for i, o in enumerate(over.tolist()): s = o + (s - o) * (ca if o > s else cr); g[i] = s
    g = np.concatenate([g[int(.002 * SR):], np.full(min(len(g), int(.002 * SR)), g[-1])])[:len(g)]; return x * (10 ** (-g / 20))[:, None]
def drive(x, g): top = np.abs(x).max() + 1e-9; u = signal.resample_poly(x / top, 4, 1, axis=0); return signal.resample_poly(np.tanh(u * g) / np.tanh(g), 1, 4, axis=0)[:len(x)] * top
def fade(x, out=.02): n = min(len(x), int(out * SR)); x = x.copy(); x[len(x) - n:] *= (np.cos(np.linspace(0, np.pi, n)) * .5 + .5)[:, None]; return x
def room(x, seconds=1.2, wet=.2, bright=5000, seed=1, pre=.012):
    """a plain room: decaying noise, its highs dying first"""
    rng = np.random.default_rng(seed); n = int(seconds * SR); t = np.arange(n) / SR; h = rng.standard_normal((n, 2)) * np.exp(-6.9 * t / seconds)[:, None]; lo = sos(h, "lp", bright * .35); f = np.exp(-5 * t / seconds)[:, None]; h = sos(h, "lp", bright) * f + lo * (1 - f); h = sos(h, "hp", 180); h /= np.sqrt((h ** 2).sum(axis=0))
    h = np.concatenate([np.zeros((int(pre * SR), 2)), h]); y = stereo(x); w = np.stack([signal.oaconvolve(y[:, c], h[:, c]) for c in (0, 1)], axis=1); z = np.zeros_like(w); z[:len(y)] = y; return z + wet * w

# ---- an instrument
def limits(n):                                                             # velocity layers, softest first
    return {1: [(1, 127)], 2: [(1, 84), (85, 127)], 3: [(1, 56), (57, 99), (100, 127)]}[n]
class Inst:
    """zones collect here; write() makes the file and its lines of index.txt"""
    def __init__(s, name, cat, info, p=None, trim=0): s.home = 0; s.name, s.cat, s.info, s.p, s.trim, s.z, s.notes = name, cat, info, dict(p or {}), trim, [], []
    def add(s, x, root, lo=0, hi=127, vlo=1, vhi=127, take=0, cents=0, loop=None): s.z.append(dict(x=x, root=root, lo=lo, hi=hi, vlo=vlo, vhi=vhi, take=take, cents=cents, loop=loop))
    def spread(s, lo=0, hi=127):
        """every root answers for the keys nearest to it"""
        roots = sorted({z["root"] for z in s.z})
        for z in s.z: i = roots.index(z["root"]); z["lo"] = lo if i == 0 else (roots[i - 1] + z["root"]) // 2 + 1; z["hi"] = hi if i == len(roots) - 1 else (z["root"] + roots[i + 1]) // 2
    def file(s): return re.sub(r"[^a-z0-9]+", "-", s.name.lower()).strip("-")
    def write(s, out=OUT):
        os.makedirs(out, exist_ok=True); ch = max(z["x"].shape[1] for z in s.z); at = 0; parts, lines, seen = [], [], {}; gap = np.zeros((64, ch)); rng = np.random.default_rng(5)
        for z in s.z:
            x = np.repeat(z["x"], ch, axis=1)[:, :ch] if z["x"].shape[1] < ch else z["x"]; k = id(z["x"])
            if k not in seen: seen[k] = at; parts += [x, gap]; at += len(x) + 64
            la, lb = z["loop"] or (0, 0); lines.append(f"z {z['lo']} {z['hi']} {z['root']} {z['vlo']} {z['vhi']} {z['take']} {z['cents']} {seen[k]} {len(x)} {la} {lb}")
        y = np.concatenate(parts); top = np.abs(y).max(); assert top < 1.0, (s.name, "over full scale", top)
        q = np.clip(np.round(y * 32767 + (rng.random(y.shape) - rng.random(y.shape)) * (np.abs(y) > 0)), -32768, 32767).astype(np.int16)
        sf.write(os.path.join(out, s.file() + ".flac"), q, SR, format="FLAC", subtype="PCM_16"); s.bytes = q.size * 2
        p = "p " + " ".join(f"{k} {v}" for k, v in sorted(s.p.items())) + "\n" if s.p else ""
        p = (f"k {s.home}\n" if s.home else "") + p
        return f"i {s.file()}|{s.name}|{s.trim}|{s.info}\n{p}" + "\n".join(lines) + "\n"
# the settings by name, as in src/sampler.h and src/song.h
P = {}
def params():
    s = open(os.path.join(REPO, "src", "song.h")).read(); e = re.search(r"enum\s*\{\s*(?:/\*.*?\*/\s*)?P_M1.*?NPARAMS", s, re.S).group(0); e = re.sub(r"/\*.*?\*/|//[^\n]*", "", e, flags=re.S); i = 0
    for w in re.findall(r"(P_\w+)(?:\s*=\s*(\w+))?", e[e.index("P_M1"):]):
        if w[1]: i = int(w[1]) if w[1].isdigit() else P[w[1]]
        P[w[0]] = i; i += 1
    h = open(os.path.join(REPO, "src", "sampler.h")).read()
    for a, b in re.findall(r"(SMP_\w+) = (P_\w+)", h): P[a[4:]] = P[b]
    for a, b in dict(ATTACK="P_ATK", DECAY="P_DEC", SUSTAIN="P_SUS", RELEASE="P_REL", TYPE="P_FTYPE", FATTACK="P_FATK", FDECAY="P_FDCY", FSUSTAIN="P_FSUS", FRELEASE="P_FREL", RATE="P_LFO_RATE", AMOUNT="P_LFO_AMT", DEST="P_LFO_DEST", GLIDE="P_GLIDE", DRIVE="P_DRIVE", FVEL="P_VELF").items(): P[a] = P[b]
params()
def sets(**k): return {P[a]: v for a, v in k.items()}
LOOPED, SHOT, SLICES, MONO, LEGATO = dict(LOOP=64), dict(MODE=64), dict(MODE=127), dict(VOICES=64), dict(VOICES=127)

# ---- from recordings
NOTE = re.compile(r"(?:^|[_ /])([A-Ga-g][#b]?)(-?\d)(?=[_ .vL]|$)")
def note_of(name, rx=None):
    m = (rx or NOTE).search(os.path.splitext(name)[0]); return None if not m else NAMES[m.group(1)[0].upper()] + {"#": 1, "b": -1}.get(m.group(1)[1:], 0) + 12 * (int(m.group(2)) + 1)
LEVEL = -16.5                                                                # LUFS of a note at full velocity
def recorded(name, cat, info, files, layers=("",), held=None, secs=4., step=4, lo=None, hi=None, ch=1, fx=None, oct=None, p=None, level=LEVEL, fit=.0, spread=(0, 127), rx=None, xf=.12, even=.8, notes=None, voice=None):
    """files {file name: path}; layers: what the names of each velocity layer contain, softest first;
    held (start, end) seconds = sustained: loop it there, None = it dies away by itself: cut at secs(note)"""
    I = Inst(name, cat, info, p); raw = []
    for f, path in sorted(files.items()):
        n = notes.get(os.path.splitext(os.path.basename(f))[0]) if notes else note_of(f, rx); l = next((i for i, w in enumerate(layers) if re.search(w, f)), None)
        if n is not None and l is not None and not any(r[0] == n and r[1] == l for r in raw): raw.append((n, l, f, path))
    assert raw, (name, "no files", list(files)[:3]); X = {r[2]: trim(load(r[3]), -25, .012) if held else trim(load(r[3])) for r in raw}
    if oct is None: v = octave([(r[0], X[r[2]]) for r in raw]); oct = v.most_common(1)[0][0]; I.notes.append(f"octave {oct:+d} {dict(v)}")
    raw = [(n + oct, l, f, q) for n, l, f, q in raw if 12 <= n + oct <= 120 and (lo is None or n + oct >= lo) and (hi is None or n + oct <= hi)]
    keep, last = [], -99                                                    # roots not closer than step, and only those with every layer
    have = {}; [have.setdefault(n, {}).setdefault(l, f) for n, l, f, q in raw]; full = [n for n in sorted(have) if len(have[n]) == len(layers)] or sorted(have)
    for n in full:
        if n - last >= step or n == full[-1]: keep.append(n); last = n
    for n in keep:
        for l, (vlo, vhi) in zip(range(len(layers)), limits(len(layers))):
            f = have[n].get(l)
            if f is None: continue
            x = X[f]; c, ok = cents_off(x, n)
            if ok < fit: I.notes.append(f"{f}: pitch unsure {ok:.2f}")
            x = monosafe(stereo(x)) if ch == 2 else monosafe(x).mean(axis=1, keepdims=True)
            if fx: x = fx(x, n, l)
            x = on_time(x, n, held)
            if voice:
                limit = held[1] + 1. if held else (secs(n) if callable(secs) else secs) + .1
                x = voice(name, x[:int(limit * SR)], n, l, c)
            loop = None
            if held:
                a, b = steady(x); a = max(a + .12, held[0]); b = min(b - .05, held[1]); q = None
                if b - a > .3: x = flatten(x, int(a * SR), int(b * SR), even); q = find_loop(x, a, b)
                if q is None: I.notes.append(f"{f}: no loop in {a:.2f}..{b:.2f}"); continue
                la, lb, r = q; x = xfade_loop(x, la, lb, int(xf * SR), r); loop = (la, lb)
                if r < .75: I.notes.append(f"{f}: loop {r:.2f}")
            else: s = secs(n) if callable(secs) else secs; x = fade(x[:int(s * SR)], min(.5 * s, 1.2) if len(x) > s * SR else .03)
            if voice:
                # Measure the played portion, not lead-in, bow windup or room decay.
                confidence, pitch = f0_near(x, hz(n), 90)
                if confidence > .7:
                    c = int(round(1200 * np.log2(pitch / hz(n))))
                if name in ("HOUSE PIANO", "CONCERT PIANO"):
                    # Kawai's lowest sample is A0 (partials at 82/110/165), not A#0.
                    # The next sample's 115/154/192 Hz family beats the stretched high partials.
                    c = {22: -105, 27: -20}.get(n, c)
            g = 10 ** ((level - loud(x, 0, .8 if held else .5)) / 20); top = np.abs(x).max() * g
            I.add(x * (g if top < .97 else .97 / np.abs(x).max()), n, vlo=vlo, vhi=vhi, cents=c, loop=loop)
            if top > 1.4: I.notes.append(f"{f}: {20 * np.log10(top):.1f} dB too peaky for its level")
    if held and "p" and P["LOOP"] not in I.p: I.p[P["LOOP"]] = 64
    I.spread(*spread); return I