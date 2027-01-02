# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""check.py [NAME ...] [-v] : reads the finished files back and says what is wrong with them.

octave: partials between those of the note (too high) or only every second one there (too low); tuning; level from key to
key; the seam of every loop; silence before the attack; clipping, DC, a mono sum that loses the sound."""
import sys
from lib import *
def library(out=OUT):
    L, cat = {}, None
    for l in open(os.path.join(out, "index.txt")):
        l = l.rstrip("\n")
        if l.startswith("cat "): cat = l[4:]
        elif l.startswith("i "): a = l[2:].split("|"); I = L[a[1]] = dict(file=a[0], name=a[1], cat=cat, trim=int(a[2]), info=a[3], p={}, z=[])
        elif l.startswith("p "): v = list(map(int, l[2:].split())); I["p"] = dict(zip(v[::2], v[1::2]))
        elif l.startswith("z "): I["z"].append(dict(zip("lo hi root vlo vhi take cents at frames la lb".split(), map(int, l[2:].split()))))
    return L
def sound(I, out=OUT): x, sr = sf.read(os.path.join(out, I["file"] + ".flac"), always_2d=True); assert sr == SR; return x
def partials(x, f):
    """how much lies between the partials of f, and how much on its odd ones"""
    y = m1(x)[int(.05 * SR):int(1.3 * SR)]; n = len(y); F = np.abs(np.fft.rfft(y * np.hanning(n), 4 * SR)) ** 2; w = max(6, int(f * .035 * 4))
    e = lambda k: F[max(0, int(k * f * 4) - w):int(k * f * 4) + w + 1].max() if k * f < 9000 else 0.
    full = [e(k) for k in range(1, 9)]; half = [e(k - .5) for k in range(1, 7)]; return sum(half) / (sum(full) + 1e-20), sum(full[::2]) / (sum(full) + 1e-20)
NOT_TUNED = {"LOOPS", "FX"}
def check(I):
    X = sound(I); bad, info = [], []; Q = [X[z["at"]:z["at"] + z["frames"]] for z in I["z"]]; tuned = I["cat"] not in NOT_TUNED and len({z["root"] for z in I["z"]}) > 1 and I["cat"] != "CHORDS"
    if tuned:
        P_ = [partials(x, hz(z["root"])) for x, z in zip(Q, I["z"])]; h, o = np.median([p[0] for p in P_]), np.median([p[1] for p in P_])
        if h > .12: bad.append(f"an octave too high? {h:.2f} between the partials")
        if o < .04: bad.append(f"an octave too low? only {o:.3f} on odd partials")
        off = []
        for x, z in zip(Q, I["z"]):
            fit, f = f0_near(x, hz(z["root"]), 90); c = 1200 * np.log2(f / hz(z["root"])) - z["cents"]
            if fit > .7 and abs(c) > 9: off.append(f"{z['root']}:{c:+.0f}")
        if off: bad.append("cents off " + " ".join(off))
    for v in sorted({z["vlo"] for z in I["z"]}):
        w = [(z["root"], loud(x, 0, .8)) for x, z in zip(Q, I["z"]) if z["vlo"] == v]; l = np.array([q[1] for q in w])
        if np.ptp(l) > 5 and len(l) > 1: bad.append(f"level from key to key {l.min():.0f}..{l.max():.0f} LUFS (quiet: {[q[0] for q in w if q[1] < np.median(l) - 3]})")
    hiss = []
    for x, z in zip(Q, I["z"]):
        t = f"{z['root']}/{z['vlo']}"
        if np.abs(x).max() > .985: bad.append(f"{t} at full scale")
        if abs(x.mean()) > .01: bad.append(f"{t} DC {x.mean():.3f}")
        a = np.abs(x).max(axis=1); s = np.argmax(a > a.max() * .05) / SR
        if s > .06 and I["cat"] not in ("FX",): bad.append(f"{t} starts after {s * 1000:.0f} ms")
        if x.shape[1] == 2:
            r = np.sqrt((m1(x) ** 2).mean() / ((x ** 2).mean() + 1e-15))
            if r < .45: bad.append(f"{t} loses {-20 * np.log10(r):.0f} dB in mono")
        q = sos(x[int(.05 * SR):-int(.35 * SR)], "hp", 9000) if len(x) > SR else x[:0]
        if len(q) > SR // 4 and not z["lb"]: c = (q ** 2).mean(axis=1)[:len(q) // 4410 * 4410].reshape(-1, 4410).mean(axis=1).min(); hiss.append((10 * np.log10(c + 1e-14), t))
        if z["lb"] and I["cat"] != "LOOPS":
            la, lb = z["la"], z["lb"]; y = np.concatenate([x[lb - 2205:lb], x[la:la + 2205]]); d = np.abs(np.diff(y, 2, axis=0)).max(axis=1); near = d[2205 - 12:2205 + 10].max(); far = np.percentile(np.concatenate([d[:2100], d[2310:]]), 99.9)
            if near > far * 1.6 + 2e-4: bad.append(f"{t} clicks at the loop, {near / far:.1f}x")
            e = db(env(np.concatenate([x[la:lb]] * 2), 60))[2000:-2000]; w = np.percentile(e, 97) - np.percentile(e, 3)
            if w > 7 and I["cat"] not in ("FX",): bad.append(f"{t} pumps {w:.0f} dB in its loop")
            if I["cat"] not in ("FX",) and (lb - la) / SR < .4: bad.append(f"{t} loop of {(lb - la) / SR:.2f} s")
        elif I["cat"] != "LOOPS" and np.abs(x[-200:]).max() > .02: bad.append(f"{t} is cut off")
    if hiss and max(hiss)[0] > -66 and I["cat"] not in ("FX", "CHORDS"): bad.append(f"never quieter than {max(hiss)[0]:.0f} dB above 9 kHz at {max(hiss)[1]}: hiss?")
    return bad
if __name__ == "__main__":
    L = library(); want = [a for a in sys.argv[1:] if a != "-v"] or list(L); n = 0
    for k in want:
        b = check(L[k]); n += len(b)
        if b or "-v" in sys.argv: print(f"{L[k]['cat']:8s} {k:18s}", "; ".join(b[:6]) + (f" (+{len(b) - 6})" if len(b) > 6 else ""))
    print(n, "remarks on", len(want), "instruments")
