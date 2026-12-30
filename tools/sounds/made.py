# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""made.py : the instruments nobody recorded: basses, chords, loops, voices cut and layered, effects.

A held synthetic note is built from partials that all fit a whole number of times into its loop, so it repeats without a
seam and without a crossfade. Loops are played on sample4all's own drum kits. M[name] = function that returns an Inst."""
import glob, json, math
from numba import njit
from lib import *
import fetch
M = {}
def make(name, cat, info, **p):
    def deco(f):
        def run():
            I = Inst(name, cat, info, sets(**p)); f(I); [z.update(x=np.asarray(z["x"]).reshape(len(z["x"]), -1)) for z in I.z]
            if any(z["root"] != I.z[0]["root"] for z in I.z): I.spread()
            return I
        M[name] = (cat, run); return f
    return deco
def level(I, lufs=LEVEL, a=0, b=.6):
    """every note as loud as the others, without going over the top"""
    for z in I.z:
        x = z["x"] = np.asarray(z["x"]).reshape(len(z["x"]), -1); g = 10 ** ((lufs - loud(x, a, b)) / 20); top = np.abs(x).max(); z["x"] = x * min(g, .97 / top)
def T(s): return np.arange(int(round(s * SR))) / SR

# ---- sources and filters
def table(k, kind="saw"):
    n = np.arange(1, k + 1); a = {"saw": 1 / n, "sq": np.where(n % 2, 1 / n, 0), "tri": np.where(n % 2, (-1.) ** ((n - 1) // 2) / n ** 2, 0)}[kind]; a = a * np.cos(.5 * np.pi * n / (k + 1)) ** .3; F = np.zeros(4097, complex); F[1:k + 1] = -.5j * a; return np.fft.irfft(F, 8192) * 8192
@njit(cache=True)
def _read(tab, ph, out):
    n = len(tab)
    for i in range(len(ph)): q = (ph[i] - math.floor(ph[i])) * n; k = int(q); f = q - k; out[i] = tab[k % n] * (1 - f) + tab[(k + 1) % n] * f
def osc(f, n, kind="saw", ph=0., top=18000):
    f = np.full(n, float(f)) if np.isscalar(f) else f; p = ph + np.concatenate([[0], np.cumsum(f[:-1])]) / SR; o = np.empty(n); _read(table(max(1, min(4000, int(top / f.max()))), kind), p, o); return o
@njit(cache=True)
def _svf(x, fc, k, mode, sr):
    a = b = 0.; o = np.empty_like(x)
    for i in range(len(x)):
        g = math.tan(math.pi * min(fc[i], sr * .45) / sr); h = 1 / (1 + g * (g + k)); v3 = x[i] - b; v1 = h * a + g * h * v3; v2 = b + g * v1; a = 2 * v1 - a; b = 2 * v2 - b; o[i] = v2 if mode == 0 else v1 * k if mode == 1 else x[i] - k * v1 - v2
    return o
def flt(x, fc, res=0., mode="lp"):
    fc = np.full(len(x), float(fc)) if np.isscalar(fc) else fc; k = 1.414 * (1 - res) + .06; f = lambda y: _svf(np.ascontiguousarray(y), fc, k, {"lp": 0, "bp": 1, "hp": 2}[mode], SR); return f(x) if x.ndim == 1 else np.stack([f(x[:, c]) for c in range(x.shape[1])], axis=1)
@njit(cache=True)
def _ladder(x, fc, r, g, sr):
    s0 = s1 = s2 = s3 = 0.; o = np.empty_like(x)
    for i in range(len(x)):
        c = 1 - math.exp(-2 * math.pi * min(fc[i], sr * .4) / sr); u = math.tanh(g * x[i] - r * s3); s0 += c * (u - math.tanh(s0)); s1 += c * (math.tanh(s0) - math.tanh(s1)); s2 += c * (math.tanh(s1) - math.tanh(s2)); s3 += c * (math.tanh(s2) - math.tanh(s3)); o[i] = s3
    return o
def ladder(x, fc, r=3., g=1.): u = signal.resample_poly(x, 4, 1); return signal.resample_poly(_ladder(u, np.interp(np.arange(len(u)) / 4, np.arange(len(fc)), fc), r, g, SR * 4.), 1, 4)[:len(x)]
def fit(f, sec): return max(1, round(f * sec)) / sec                          # the nearest pitch that fits the loop
def sat(x, g, bias=0.): u = signal.resample_poly(x, 4, 1, axis=0); return signal.resample_poly((np.tanh(u * g + bias) - np.tanh(bias)) / np.tanh(g), 1, 4, axis=0)[:len(x)]
def adsr(n, a, d, s): t = np.arange(n) / SR; return np.minimum(1, t / max(a, 1e-4)) * (s + (1 - s) * np.exp(-np.maximum(t - a, 0) / d))
def held(sec, make_loop, attack, notes, I, pre=.6):
    """make_loop(note, t) is periodic with sec; its first pre seconds get attack(t) on top, then it goes round"""
    for n in notes: t = T(pre + sec + .1); x = np.asarray(make_loop(n, t)); x = x.reshape(len(x), -1); x = x * attack(t)[:, None]; a = int(pre * SR); b = a + int(sec * SR); I.add(x[:b + 32], n, loop=(a, b), cents=int(round(1200 * np.log2(fit(hz(n), sec) / hz(n)))))
def crush(x, rate=24000, bits=12): k = SR / rate; i = (np.arange(len(x)) // k * k).astype(int); return np.round(x[i] * 2 ** (bits - 1)) / 2 ** (bits - 1)
def spread_saws(f, t, cents, sec, seed=0, kind="saw", width=1.):
    rng = np.random.default_rng(seed); o = np.zeros((len(t), 2)); m = len(cents)
    for i, c in enumerate(cents): s = osc(fit(f * 2 ** (c / 1200), sec) if sec else f * 2 ** (c / 1200), len(t), kind, rng.random()); p = (i / (m - 1) * 2 - 1) * width * (-1) ** i if m > 1 else 0; o += np.stack([s * (1 - p) ** .5, s * (1 + p) ** .5], axis=1)
    return o / m ** .5

# ---- BASS
LOW = [24, 30, 36, 42, 48, 54, 60]
@make("808 BASS", "BASS", "The long 808 kick, tuned: sub with enough edge for small speakers", RELEASE=50, VOICES=64)
def _(I):
    for n in LOW:
        t = T(3.4); f = hz(n) * (1 + 2.2 * np.exp(-t / .009) + .22 * np.exp(-t / .05)); x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 1.35) * np.minimum(1, t / .0008); I.add(fade(sos((sat(x, 1.9, .18) + .25 * sat(x, 5) * np.exp(-t / .5))[:, None], "lp", 3800), .4), n)
    level(I, -17)
@make("DISTORTED 808", "BASS", "808 bass pushed until it growls: trap, phonk, baile funk", RELEASE=44, VOICES=64)
def _(I):
    for n in LOW: t = T(3.); f = hz(n) * (1 + 2.6 * np.exp(-t / .010) + .25 * np.exp(-t / .05)); x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 1.6); y = sat(x, 7, .35)[:, None]; y = bell(sos(y, "lp", 5200), 700, 4, .7) * np.exp(-t / 1.9)[:, None]; I.add(fade(sos(y, "hp", 22), .3), n)
    level(I, -15)
@make("SUB BASS", "BASS", "A sine with a trace of overtones, as long as the key is held", LOOP=64, RELEASE=40, VOICES=127, GLIDE=30)
def _(I): held(2., lambda n, t: sum(a * np.sin(2 * np.pi * fit(hz(n), 2.) * k * t) for k, a in ((1, 1), (2, .13), (3, .09), (4, .03))), lambda t: np.minimum(1, t / .003), LOW, I, .2); level(I, -20)
@make("REESE BASS", "BASS", "Detuned saws beating against each other: drum and bass, techno", LOOP=64, RELEASE=44, VOICES=127, GLIDE=30, CUTOFF=92, RES=18)
def _(I):
    def f(n, t): w = spread_saws(hz(n), t, (-17, -5, 6, 16), 4., n, width=.8); m = 1 + .45 * np.sin(2 * np.pi * .5 * t); w = flt(np.concatenate([w[-SR // 2:], w]), np.concatenate([np.full(SR // 2, 900.), hz(n) * 9 * m + 300]), .25)[SR // 2:]; s = np.sin(2 * np.pi * fit(hz(n), 4.) * t); return sat(sos(w, "hp", 95) * .8 + s[:, None] * .55, 1.6)
    held(4., f, lambda t: np.minimum(1, t / .004), LOW, I, .2); level(I, -15)
@make("ACID BASS", "BASS", "303-style saw through a resonant filter that snaps shut", RELEASE=30, VOICES=127, GLIDE=36)
def _(I):
    for n in range(24, 61, 5): t = T(1.5); f = hz(n); x = osc(f, len(t), "saw"); y = ladder(x, 160 + f * 1.2 + 3400 * np.exp(-t / .16), 3.65, 1.5); y = sat(y * 1.6, 2.4); I.add(fade((sos(y[:, None], "hp", 38) * adsr(len(t), .002, .55, .05)[:, None]), .2), n)
    level(I, -17)
@make("ORGAN BASS", "BASS", "The hollow organ bass of house and UK garage", RELEASE=34)
def _(I):
    for n in LOW: t = T(1.8); f = hz(n); x = sum(a * np.sin(2 * np.pi * f * k * t) * np.exp(-t / d) for k, a, d in ((1, 1, 1.2), (2, .75, .7), (3, .42, .4), (4, .3, .25), (6, .18, .14), (8, .14, .08))); x += .22 * np.sin(2 * np.pi * f * 5 * t) * np.exp(-t / .02); I.add(fade(sat(x, 1.3)[:, None] * adsr(len(t), .0015, .9, .2)[:, None], .3), n)
    level(I, -18)
@make("DONK BASS", "BASS", "FM pipe hit on the offbeat: hard house, hardbass, gabber", RELEASE=30)
def _(I):
    for n in range(30, 73, 6): t = T(.55); f = hz(n); m = np.sin(2 * np.pi * f * 2.01 * t) * (5.5 * np.exp(-t / .028) + .8 * np.exp(-t / .12)); x = np.sin(2 * np.pi * f * t * 1. + 9 * (1 - np.exp(-t / .012)) + m); I.add(fade(sat(x * np.exp(-t / .13), 2.2)[:, None], .1), n)
    level(I, -16)
@make("HOOVER BASS", "BASS", "Low hoover: pulse saws and a sub that swoop into the note", LOOP=64, RELEASE=46, VOICES=127, GLIDE=40)
def _(I): held(2., lambda n, t: hoover(n, t, 2.), lambda t: np.minimum(1, t / .003), LOW, I, .5); level(I, -16)

# ---- CHORDS
def hoover(n, t, sec):
    """the Alpha Juno trick: a saw with pulses cut out of it, an octave of sub, chorus, and a pitch that swoops up at first"""
    f = fit(hz(n), sec); bend = 1 - .28 * np.exp(-t / .06); o = np.zeros((len(t), 2)); w = 2 * np.pi / sec
    for c, (det, ph) in enumerate(((0., 0.), (.0, .5))):
        for k, d in ((1, 0), (1, 1.5), (1, -1.5), (2, 1.)):
            g = fit(f * k, sec) + d; p = np.cumsum(g * bend) / SR + ph * .37 * k; m = .5 + .32 * np.sin(w * round(1.5 * sec) * t + c * 2 + k); s = np.empty(len(t)); q = np.empty(len(t)); tab = table(max(1, int(17000 / (g + 2)))); _read(tab, p, s); _read(tab, p + m, q); o[:, c] += (s - q) * (.8 if k == 1 else .4)
    sub = np.sin(2 * np.pi * np.cumsum(fit(f / 2, sec) * bend) / SR) if n > 40 else 0; return sat(sos(o, "hp", 60) * .35 + np.asarray(sub).reshape(-1, 1) * .35, 2.2)
KEYS = list(range(36, 85, 6))
@make("HOOVER", "CHORDS", "The rave hoover: one key, one swoop. Hard techno, gabber, jungle", LOOP=64, RELEASE=60, VOICES=127, GLIDE=44)
def _(I): held(2., lambda n, t: room(hoover(n, t, 2.), .7, .10)[:len(t)] if False else hoover(n, t, 2.), lambda t: np.minimum(1, t / .003), KEYS, I, .5); level(I, -16)
def chord(I, steps, voice, sec, keys=KEYS, lufs=-17, tail=None):
    for n in keys: x = sum(voice(n + s, T(sec), i) for i, s in enumerate(steps)); I.add(fade(tail(x) if tail else x, .25), n)
    level(I, lufs)
@make("RAVE STAB", "CHORDS", "Minor chord off a twelve-bit sampler, early nineties", RELEASE=48)
def _(I): chord(I, (0, 7, 12, 15, 19), lambda n, t, i: flt(spread_saws(hz(n), t, (-9, 0, 8), 0, n + i), 700 + 5200 * np.exp(-t / .11), .35) * adsr(len(t), .002, .22, .10)[:, None], 1.1, tail=lambda x: crush(sat(x / np.abs(x).max(), 2.4), 27000) * .8)
@make("HOUSE CHORD", "CHORDS", "Minor ninth on soft keys: deep house", RELEASE=60)
def _(I): chord(I, (0, 3, 7, 10, 14), lambda n, t, i: (np.sin(2 * np.pi * hz(n) * t + 1.4 * np.exp(-t / .3) * np.sin(2 * np.pi * hz(n) * t)) + .22 * np.exp(-t / .05) * np.sin(2 * np.pi * hz(n) * 7 * t))[:, None] * adsr(len(t), .002, .75, .08)[:, None] * [1 - .25 * (i % 2), .75 + .25 * (i % 2)], 2.4, lufs=-18, tail=lambda x: room(x, 1., .12)[:len(x)])
@make("TECHNO CHORD", "CHORDS", "Minor seventh, detuned saws behind a dark filter: Detroit, dub techno", RELEASE=66)
def _(I): chord(I, (0, 3, 7, 10), lambda n, t, i: flt(spread_saws(hz(n), t, (-7, 7), 0, n + i, width=.7), 500 + 2400 * np.exp(-t / .2), .3) * adsr(len(t), .003, .35, .05)[:, None], 1.9, tail=lambda x: room(x, 1.5, .22, 3500)[:len(x)])
@make("DUB CHORD", "CHORDS", "A short minor chord with its echoes in it", RELEASE=86)
def _(I):
    def echo(x):
        o = np.zeros((int(3.6 * SR), 2)); y = x
        for k in range(7): a = int(k * .375 * SR); b = min(len(o), a + len(y)); o[a:b] += y[:b - a] if k % 2 else y[:b - a, ::-1]; y = sos(sos(y * .68, "lp", 2600), "hp", 200)
        return room(o, 1.8, .18, 3000)[:len(o)]
    chord(I, (0, 3, 7, 10), lambda n, t, i: flt(spread_saws(hz(n), t, (-6, 6), 0, n + i, width=.5), 300 + 2300 * np.exp(-t / .07), .45) * adsr(len(t), .002, .08, 0)[:, None], .5, tail=echo, lufs=-18, keys=list(range(36, 80, 7)))
@make("TRANCE CHORD", "CHORDS", "Seven wide saws per note, plucked: trance, hardstyle", RELEASE=72)
def _(I): chord(I, (0, 3, 7, 12), lambda n, t, i: flt(spread_saws(hz(n), t, (-22, -13, -6, 0, 7, 14, 23), 0, n + i), 900 + 9500 * np.exp(-t / .22), .15) * adsr(len(t), .002, .4, .08)[:, None], 1.8, tail=lambda x: room(sos(x, "hp", 110), 1.2, .14)[:len(x)])
@make("GABBER STAB", "CHORDS", "Power chord crushed by a guitar amp: gabber, industrial", RELEASE=40)
def _(I): chord(I, (0, 7, 12), lambda n, t, i: spread_saws(hz(n), t, (-11, 0, 12), 0, n + i, width=.5) * adsr(len(t), .001, .3, .25)[:, None], .95, lufs=-15, tail=lambda x: bell(sos(sos(sat(bell(x / np.abs(x).max(), 900, 6, .8), 9, .2), "lp", 5600), "hp", 70), 2300, 4))
@make("SYNTHWAVE BRASS", "CHORDS", "Eighties polysynth brass, one key at a time, held", LOOP=64, RELEASE=64, ATTACK=8)
def _(I): held(2., lambda n, t: flt(spread_saws(hz(n), t, (-7, 7), 2., n, width=.8), hz(n) * 2.2 + 900 + (2600 + hz(n)) * np.exp(-t / .22) * (1 - np.exp(-t / .03)), .1), lambda t: np.minimum(1, t / .012), KEYS, I, 1.6); level(I, -19, .05, .8)
def src(name, rx): return sorted((os.path.basename(p), fetch.path(name, p)) for p in fetch.wanted(name, rx))
def pitched(items, note):
    """the recording nearest to a note, moved onto it"""
    n, x = min(items, key=lambda q: abs(q[0] - note)); r = 2 ** ((note - n) / 12); k = np.arange(0, len(x) - 1, r); i = k.astype(int); f = (k - i)[:, None]; return x[i] * (1 - f) + x[i + 1] * f
def notes_from(name, rx, ch=2):
    X = [(note_of(f), monosafe(trim(stereo(load(p))))) for f, p in src(name, rx)]; o = octave(X).most_common(1)[0][0]; return [(n + o, x[:3 * SR]) for n, x in X]
@make("ORCHESTRA HIT", "CHORDS", "Strings, brass and timpani in one blow, straight from 1985", RELEASE=60)
def _(I):
    s = notes_from("vsco", r"Cello Section/spic/spic_.*_v2_RR1") + notes_from("vsco", r"Violin Section/Spic/.*_v2_rr1"); b = notes_from("vsco", r"Tenor Trombone/stac/tenortbn_stac_.*_v3_rr1") + notes_from("vsco", r"Brass/Trumpet/stac/Sum_SHTrumpet_stac_.*_v3_rr1"); d = [trim(stereo(load(src("vcsl", r"Timpani 1/Hit/Timpani3_Hit_v[345]_rr1")[-1][1])))]
    for n in KEYS[:-1]:
        o = np.zeros((int(1.3 * SR), 2))
        for w, g, st in ((s, 1., (-12, 0, 7, 12, 15, 24)), (b, .8, (-12, 0, 7, 12))):
            for q in st:
                if 28 < n + q < 98: y = pitched(w, n + q)[:len(o)]; o[:len(y)] += y / (np.abs(y).max() + 1e-9) * g
        y = d[0][:len(o)]; o[:len(y)] += y / np.abs(y).max() * 1.4; o = room(sat(o / np.abs(o).max(), 1.8), 1.1, .16)[:len(o)] * np.exp(-T(1.3) / .55)[:, None]; I.add(fade(crush(o, 30000), .3), n)
    level(I, -16)
@make("PIANO CHORD", "CHORDS", "Minor seventh on the bright house piano", RELEASE=54)
def _(I):
    P_ = notes_from("vcsl", r"Grand Piano, Kawai/Sustains/GPiano_sus_.*_v4_rr1")
    def v(n, t, i): y = pitched(P_, n)[:len(t)]; o = np.zeros((len(t), 2)); o[:len(y)] = y; return o
    chord(I, (0, 3, 7, 10, 12), v, 1.8, lufs=-16, tail=lambda x: comp(shelf(bell(sos(x / np.abs(x).max(), "hp", 100), 300, -4, .8), 3000, 5), -24, 4, 5, 110))

# ---- VOICE
@make("SOLO VOICE", "VOICE", "One singer, a long aah", LOOP=64, RELEASE=70, ATTACK=14)
def _(I):
    J = recorded("x", "x", "x", dict(src("vocal", r"vowel_sustain/a/")), held=(.5, 3.4), step=3, xf=.2, oct=-12, fx=lambda x, n, l: sos(x, "hp", 90)); I.z, I.notes = J.z, J.notes
@make("VOICE ENSEMBLE", "VOICE", "Eight singers, a wide aah", LOOP=64, RELEASE=86, ATTACK=44)
def _(I):
    V = [(z["root"], z) for z in recorded("x", "x", "x", dict(src("vocal", r"vowel_sustain/a/")), held=(.5, 3.4), step=2, xf=.2, oct=-12).z]; sec = 4.
    for n in range(36, 73, 5):
        o = np.zeros((int((sec + 1.6) * SR), 2)); rng = np.random.default_rng(n)
        for k in range(8):
            r, z = sorted(V, key=lambda q: abs(q[0] - n - rng.normal(0, 1.5)))[0]; la, lb = z["loop"]; c = rng.uniform(-14, 14); step = 2 ** ((n - r + (c - z["cents"]) / 100) / 12); t = np.arange(len(o)); pos = 1800 + rng.integers(0, 9000) + step * (t + 14 * np.sin(2 * np.pi * rng.uniform(4.2, 5.8) * t / SR + k)); pos = np.where(pos > lb, la + (pos - la) % (lb - la), pos); i = pos.astype(int); f = pos - i; y = z["x"][i, 0] * (1 - f) + z["x"][np.minimum(i + 1, len(z["x"]) - 1), 0] * f; p = k / 7 * 1.8 - .9; o += np.stack([y * (1 - p) ** .5, y * (1 + p) ** .5], axis=1)
        o = room(sos(o, "hp", 110), 1.4, .2, 6000)[:len(o)]; o = flatten(o, SR // 2, len(o), .8); a, b = int(1.2 * SR), int((sec + 1.2) * SR); I.add(xfade_loop(o, a, b, int(.7 * SR), 0), n, loop=(a, b))
    level(I, -20, .3, 1.5)
@make("SHORT VOICE", "VOICE", "One singer, short aah, two takes that alternate", RELEASE=60)
def _(I):
    for take in (1, 2):
        J = recorded("x", "x", "x", dict(src("vocal", rf"vowel_short/a/.*_rr{take}")), secs=.9, step=3, oct=-12, fx=lambda x, n, l: sos(x, "hp", 90))
        for z in J.z: z["take"] = take - 1
        I.z += J.z; I.notes += J.notes
SHOUTS = ["hey_rr1", "go_rr1", "oi_rr1", "oh_rr1", "ugh_rr1", "argh_rr1", "hey_rr2", "go_rr2", "numbers_one", "numbers_two", "numbers_three", "numbers_four", "ay_rr1", "ey_rr1", "all_right", "are_you_ready"]
def shouts(fx):
    slot = int(1.5 * SR); o = np.zeros((slot * 16, 2)); F = dict((os.path.splitext(f)[0], p) for f, p in src("orks", r"misc/|predrop/(all_right|are_you_ready)\."))
    for i, s in enumerate(SHOUTS): x = trim(stereo(load(F[s])), -30)[:slot - 400]; x = fx(comp(sos(x / np.abs(x).max(), "hp", 110), -20, 4, 3, 80)); x = fade(x[:slot - 400], .05); o[i * slot:i * slot + len(x)] = x * min(10 ** ((-14 - loud(x)) / 20), .95 / np.abs(x).max())
    return o
@make("FM BELL", "MALLETS", "Glassy FM bell: eighties, ambient, trance", RELEASE=88)
def _(I):
    for n in range(48, 97, 6): t = T(3.4); f = hz(n); I.add(fade(room((np.sin(2 * np.pi * f * t + 2.4 * np.exp(-t / .5) * np.sin(2 * np.pi * f * 3.5 * t)) * np.exp(-t / 1.1) + .45 * np.sin(2 * np.pi * f * 2 * t + 1.3 * np.exp(-t / .22) * np.sin(2 * np.pi * f * 7.02 * t)) * np.exp(-t / .6))[:, None], 1.4, .12)[:len(t)] * np.minimum(1, t / .0008)[:, None], .8), n)
    level(I, -20)
@make("SHOUTS", "VOICE", "HEY, GO, OI, ONE TWO THREE FOUR: sixteen shouts, one per key from C2", MODE=127, CUT=32, RELEASE=60)
def _(I): I.add(shouts(lambda x: x), 60)
@make("ROBOT SHOUTS", "VOICE", "The same sixteen shouts through a ring modulator and distortion", MODE=127, CUT=32, RELEASE=60)
def _(I): I.add(shouts(lambda x: sos(sat(x * (.35 + .65 * np.sin(2 * np.pi * 58 * np.arange(len(x)) / SR))[:, None] / np.abs(x).max(), 5), "bp", (190, 5200))), 60)

# ---- LOOPS: patterns on sample4all's kits. One character per sixteenth: 1-9 how hard, . nothing, r a roll of thirty-seconds, t of triplets
def kit(name):
    h = open(os.path.join(REPO, "third_party/sample4all/sample4all_kits.h")).read(); hits = [tuple(map(int, a)) for a in re.findall(r"\{(\d+),(\d+),(\d+),(\d+),(\d+)\}", h[:h.index("KIT_AT")])]; at = [[int(v) for v in r.split(",")] for r in re.findall(r"\{\s*([\d, ]+?)\s*\}", h[h.index("KIT_AT"):h.index("KIT_FRAMES")])]
    c = open(os.path.join(REPO, "third_party/sample4all/sample4all.c")).read(); names = re.findall(r'\{\s*"([A-Z0-9 \-]+)"', c[c.index("sa_presets["):])[:len(at)]; pads = re.findall(r'"([A-Z. ]+)"', c[c.index("sa_pad_names["):c.index(";", c.index("sa_pad_names["))]); k = names.index(name); x, _ = sf.read(os.path.join(REPO, "port/daw4all/kits", name + ".flac"), always_2d=True); K = {}
    for p, pad in enumerate(pads):
        for l, t, _, a, n in hits[at[k][p]:at[k][p + 1]]: K.setdefault(pad, {}).setdefault(l, []).append(x[a:a + n])
    return K
def loop(I, bpm, bars, parts, swing=50, pitch=1., fx=None, kits=None, glue=2.2, cut=None, wet=.0, seed=3):
    rng = np.random.default_rng(seed); six = 60 / bpm / 4; n = int(round(bars * 16 * six * SR)); o = np.zeros((n + 3 * SR, 2)); K = {}
    for (kn, pad, gain), pat in parts:
        k = K.setdefault(kn, kit(kn))[pad]; pat = pat.replace(" ", ""); pat = pat * (bars * 16 // len(pat)); q = np.zeros_like(o); last = 0; turn = 0
        for i, c in enumerate(pat):
            if c == ".": continue
            v = 7 if c in "rt" else int(c); hits = [(0, v)] if c not in "rt" else [(j / (2 if c == "r" else 3), v - (j > 0)) for j in range(2 if c == "r" else 3)]
            for d, v in hits:
                at = int(((i + d) * six + (six * (swing - 50) / 50 if i % 2 else 0) + rng.normal(0, .0011)) * SR); at = max(at, 0); L = sorted(k); l = k[L[min(len(L) - 1, int(v / 10 * len(L)))]]; x = l[turn % len(l)]; turn += 1
                if pitch != 1: s = np.arange(0, len(x) - 1, pitch); j = s.astype(int); f = (s - j)[:, None]; x = x[j] * (1 - f) + x[j + 1] * f
                if "HAT" in pad: e = max(0, at); q[e:e + 60] *= np.linspace(1, 0, min(60, len(q) - e))[:, None]; q[e + 60:] = 0             # a hat cuts the one before
                q[at:at + len(x)] += x[:len(q) - at] * (v / 9) ** 1.5
        o += q * gain
    o[:3 * SR] += o[n:]; o = o[:n]                                          # what rings over the end belongs to the beginning
    three = np.concatenate([o, o, o]); three = three / np.abs(three).max()
    if fx: three = fx(three)
    if wet: three = room(three, .5, wet, 7000)[:len(three)]
    if glue: three = sat(comp(three, -16, 3, 8, 90), glue)
    x = three[n:2 * n]; g = 10 ** ((-14 - loud(x, 0, bars * 16 * six)) / 20); I.add(x * min(g, .96 / np.abs(x).max()), 60, loop=(0, n - 1)); I.p.update(sets(MODE=127, CUT=32 if cut is None else cut, RELEASE=60)); I.info += f". {bpm} BPM, one slice per key from C2"
def loops(name, info, bpm, bars, parts, **k): make(name, "LOOPS", info)(lambda I: loop(I, bpm, bars, parts, **k))
A_, D_, L_, H_, T_, R_, C_ = "ACOUSTIC ROOM", "DUST KIT", "LO-FI TAPE", "DEEP HOUSE", "TECHNO STEEL", "TECHNO RUMBLE", "TRAP CRISP"
loops("ROOM BREAK", "Funk break played in a room", 102, 1, [((A_, "KICK", 1), "9.7...4...85...."), ((A_, "SNARE", .9), "....9.13.2.29..3"), ((A_, "C.HAT", .55), "8.6.8.6.8.6.8..."), ((A_, "O.HAT", .5), "..............7.")], swing=54, wet=.10)
loops("JUNGLE BREAK", "Fast break, sped up and crushed", 168, 1, [((A_, "KICK", 1), "9.8.......87...."), ((A_, "SNARE", 1), "....9..5.4..9..6"), ((A_, "RIDE", .5), "8.5.8.5.8.5.8.5."), ((A_, "C.HAT", .4), ".3...3.4.3.4...3")], pitch=1.26, swing=52, fx=lambda x: crush(shelf(x, 4000, 3), 26000), glue=3.2)
loops("HIP HOP BREAK", "Dusty, late, heavy", 88, 1, [((D_, "KICK", 1.1), "9..4..8...8....."), ((D_, "SNARE", .95), "....9......29..."), ((D_, "C.HAT", .5), "8.5.7.5.8.5.75.."), ((D_, "O.HAT", .4), "..............6.")], swing=60, glue=2.8)
loops("LO-FI BREAK", "Soft drums on tape", 78, 1, [((L_, "KICK", 1), "8......5.7......"), ((L_, "RIM", .8), "....7.......8..."), ((L_, "C.HAT", .5), "6.4.6.4.6.4.6.44"), ((L_, "SHAKE", .3), "3535353535353535")], swing=62, fx=lambda x: sos(x, "lp", 8500))
loops("HOUSE TOPS", "Hats, claps and shaker, no kick", 124, 1, [((H_, "O.HAT", .7), "..8...8...8...8."), ((H_, "C.HAT", .5), "6.363.636.363.63"), ((H_, "CLAP", .9), "....8.......8..."), ((H_, "SHAKE", .4), "4353435343534353")], swing=55)
loops("GARAGE LOOP", "Two-step with a skip in it", 132, 1, [((H_, "KICK", 1), "9.........8....."), ((H_, "SNARE", .8), "....8.......8..."), ((H_, "RIM", .5), ".......5.3.....4"), ((H_, "C.HAT", .55), "..75.37..57.6.73"), ((H_, "O.HAT", .45), "..............6.")], swing=62)
loops("TECHNO TOPS", "Hats, ride and rim for a rolling kick, no kick", 136, 1, [((T_, "O.HAT", .7), "..8...8...8...8."), ((T_, "C.HAT", .5), "5474547454745474"), ((T_, "RIDE", .45), "6...6...6...6..."), ((T_, "RIM", .5), "...6..5....6...5"), ((T_, "CLAP", .6), "....7.......7...")])
loops("HARD TECHNO LOOP", "Distorted kick, clanging tops", 150, 1, [(("HARD TECHNO", "KICK", 1.15), "9...9...9...9..."), (("HARD TECHNO", "O.HAT", .5), "..8...8...8...8."), (("HARD TECHNO", "C.HAT", .35), ".5.5.5.5.5.5.5.5"), (("HARD TECHNO", "RIDE", .4), "7.7.7.7.7.7.7.7."), (("HARD TECHNO", "RIM", .4), "...6..6..6..6..6")], glue=2.6)
loops("GABBER LOOP", "Kick on every beat, no mercy", 180, 1, [(("GABBER", "KICK", 1.2), "9...9...9...9.9."), (("GABBER", "O.HAT", .4), "..8...8...8...8."), (("GABBER", "CLAP", .45), "....7.......7...")], glue=2.4)
loops("BAILE FUNK LOOP", "The Rio beat", 130, 1, [(("BAILE FUNK", "KICK", 1.1), "9.....8...8....."), (("BAILE FUNK", "SNARE", .8), "...8..8....8..8."), (("BAILE FUNK", "CONGA", .7), "..5..6..5..6.65."), (("BAILE FUNK", "C.HAT", .35), "6.6.6.6.6.6.6.6."), (("BAILE FUNK", "CLAP", .6), "....7.......7...")], glue=2.6)
loops("TRAP HATS", "Rolling hats and a snare, no kick", 142, 1, [((C_, "C.HAT", .8), "8.6.8.rr8.6.t.88"), ((C_, "O.HAT", .5), "......6........."), ((C_, "SNARE", .9), "........9......."), ((C_, "RIM", .5), "...5......5..5..")])
loops("PERCUSSION LOOP", "Congas, clave, shaker and tambourine", 122, 1, [(("HAND PERC", "CONGA", 1), "7..46.4.7..47.65"), (("HAND PERC", "TOM L", .8), "..6....5..6....."), (("HAND PERC", "CLAVE", .5), "7..7..7...7.7..."), (("HAND PERC", "SHAKE", .5), "6464646464646464"), (("HAND PERC", "TAMB", .4), "....6.......6...")], swing=53, wet=.08)
loops("SYNTHWAVE LOOP", "Gated snare and big toms", 104, 1, [(("SYNTHWAVE", "KICK", 1.1), "9...9...9...9..."), (("SYNTHWAVE", "SNARE", .95), "....9.......9..."), (("SYNTHWAVE", "C.HAT", .45), "7.5.7.5.7.5.7.5."), (("SYNTHWAVE", "TOM M", .6), ".............7.."), (("SYNTHWAVE", "TOM L", .6), "..............77")], wet=.08)

# ---- FX
def shot(I, x, lufs=-16, sec=None): x = stereo(x); x = fade(x[:int(sec * SR)] if sec else x, .3); I.add(x * min(10 ** ((lufs - loud(x, 0, len(x) / SR)) / 20), .96 / np.abs(x).max()), 60)
def white(n, seed): return np.random.default_rng(seed).standard_normal((n, 2)) * .3
@make("NOISE RISER", "FX", "Eight seconds of noise and saws that climb into the drop", MODE=64)
def _(I): t = T(8); u = t / 8; f = 90 * 2 ** (u * 4.5); s = sum(osc(f * d, len(t), "saw", k * .3)[:, None] * p for k, (d, p) in enumerate(((1, [1, .6]), (1.012, [.6, 1]), (1.498, [.7, .7])))); x = flt(white(len(t), 1), 300 * 2 ** (u * 5.3), .5, "bp") * 2.2 + flt(s * .16, 200 * 2 ** (u * 6), .2); shot(I, room(x * ((.05 + u ** 1.7) * (1 - .35 * u * (.5 + .5 * np.sin(2 * np.pi * np.cumsum(4 * 2 ** (u * 2)) / SR))))[:, None], 1.5, .15)[:len(t)])
@make("DOWNLIFTER", "FX", "Five seconds of falling noise after the drop", MODE=64)
def _(I): t = T(5.); u = t / 5; x = flt(white(len(t), 2), 9000 * 2 ** (-u * 6), .35) + .4 * osc(500 * 2 ** (-u * 4), len(t), "saw")[:, None] * np.exp(-t / 1.4)[:, None] * .5; shot(I, room(x * ((1 - u) ** 1.3)[:, None], 2., .2)[:int(5.5 * SR)])
@make("IMPACT", "FX", "Low boom, crack and a long hall", MODE=64)
def _(I): t = T(4.5); b = np.sin(2 * np.pi * np.cumsum(34 + 90 * np.exp(-t / .05)) / SR) * np.exp(-t / .8); c = flt(white(len(t), 3), 200 + 6000 * np.exp(-t / .08), .1) * np.exp(-t / .12)[:, None]; g = trim(stereo(load(src("vcsl", r"Gong 1/gong_fff")[0][1])))[:len(t)]; y = sat(b, 2.5)[:, None] + c; y[:len(g)] += g / np.abs(g).max() * .35; shot(I, room(y, 3.2, .35, 4500)[:int(5 * SR)], -14)
@make("SUB DROP", "FX", "A sine falling out of the speakers", MODE=64)
def _(I): t = T(3.2); f = 28 + 130 * np.exp(-t / .55); shot(I, sat(np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 1.6) * np.minimum(1, t / .004), 2.2)[:, None], -18)
@make("REVERSE CYMBAL", "FX", "A cymbal backwards: two seconds up to the beat", MODE=64)
def _(I): x = trim(stereo(load(src("vcsl", r"Suspended Cymbal 1/susCymb1_hit_fff")[0][1])))[:int(2.4 * SR)]; x = fade(x, .8)[::-1].copy(); n = 200; x[-n:] *= np.linspace(1, 0, n)[:, None]; I.add(x * .8 / np.abs(x).max(), 60)
@make("CYMBAL SWELL", "FX", "A cymbal rolled louder and louder", MODE=64)
def _(I): shot(I, trim(stereo(load(src("vcsl", r"susCymb1_cresc_4s")[0][1])), -50), sec=8)
@make("GONG", "FX", "A large gong", MODE=64)
def _(I): shot(I, trim(stereo(load(src("vcsl", r"Gong 1/gong_f\.")[0][1]))), sec=8)
@make("SIREN", "FX", "Rave siren, round and round while the key is held", LOOP=64, RELEASE=60)
def _(I): held(2., lambda n, t: sat(room(osc(hz(n) * (1.32 + .32 * np.sin(2 * np.pi * 1. * t - 1.5708)), len(t), "sq", top=9000)[:, None], .4, .1)[:len(t)], 1.5), lambda t: np.minimum(1, t / .004), [48, 60, 72], I, 2.); [z.update(loop=(2 * SR, 4 * SR)) for z in I.z]; seam(I); level(I, -15)
def seam(I):
    """for loops whose pitch moves: the phase does not close by itself"""
    for z in I.z: a, b = z["loop"]; z["x"] = xfade_loop(np.asarray(z["x"]).reshape(len(z["x"]), -1), a, b, 1200, .3)
@make("LASER", "FX", "Falling zap", MODE=64)
def _(I): t = T(.7); f = 140 + 7800 * np.exp(-t / .045); shot(I, room((np.sin(2 * np.pi * np.cumsum(f) / SR + .8 * np.sin(2 * np.pi * np.cumsum(f * .5) / SR)) * np.exp(-t / .16))[:, None], .6, .12)[:SR])
@make("VINYL NOISE", "FX", "Crackle and rumble under everything, for as long as the key is held", LOOP=64, RELEASE=70)
def _(I):
    rng = np.random.default_rng(9); n = 8 * SR; x = sos(rng.standard_normal((n, 2)), "bp", (500, 5000)) * .006 + sos(rng.standard_normal((n, 1)), "lp", 60) * .05
    for a, k in ((.09, 700), (.35, 60), (.8, 9)):
        for i in rng.integers(0, n - 400, k): m = int(rng.uniform(8, 90)); x[i:i + m] += (np.exp(-np.arange(m) / (m / 5)) * rng.choice((-1, 1)) * a * rng.uniform(.2, 1))[:, None] * rng.uniform(.5, 1, 2)
    a, b = SR, 7 * SR + SR // 2; x = sos(x, "lp", 9000); I.add(xfade_loop(x, a, b, SR // 2, 0) * .8 / np.abs(x).max(), 60, loop=(a, b)); level(I, -26, 0, 5)
@make("OCEAN", "FX", "Waves out of an ocean drum, going round", LOOP=64, RELEASE=100, ATTACK=70)
def _(I): x = trim(stereo(load(src("vcsl", r"OceanDrum_Sus_1")[0][1])), -50); b = min(len(x) - 100, 11 * SR); a = int(2.2 * SR); I.add(xfade_loop(x, a, b, 2 * SR, 0), 60, loop=(a, b)); level(I, -18, 0, 8)
@make("DARK DRONE", "FX", "A low cluster that never sits still", LOOP=64, RELEASE=100, ATTACK=80)
def _(I):
    def f(n, t):
        o = np.zeros((len(t), 2)); rng = np.random.default_rng(n)
        for k in range(18): g = fit(hz(n) * (1, 1.5, 2, 3, 4.02, 5, 6.7)[k % 7] * 2 ** (rng.normal(0, 9) / 1200), 8.); r = rng.integers(1, 5) / 8; p = rng.uniform(0, 6.28, 3); o += np.sin(2 * np.pi * g * t + p[0])[:, None] * (.5 + .5 * np.sin(2 * np.pi * r * t + p[1]))[:, None] * [1 + math.sin(p[2]), 1 - math.sin(p[2])] / (1 + k % 7) ** .8
        return sat(o * .35, 1.6)
    held(8., f, lambda t: np.minimum(1, t / .01), [36, 48, 60], I, .1); level(I, -17, 0, 4)
