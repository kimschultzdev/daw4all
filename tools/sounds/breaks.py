# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""breaks.py : the classic breaks, played again. Nothing here comes from the records: the patterns are the ones GEN BREAKBEAT
has (third_party/seq4all/core/breaks.c), the drums are CC0 recordings (Virtuosity Drums, Big Rusty Drums) of real drummers
at up to 36 strengths, mixed small, squeezed and put on tape. Needs ../sample4all/tools/kits and its downloads.

Two bars each, sixteen slices of an eighth. A slice starts on its hit: a hit may come late, never early, or the slice before gets its click."""
import os, re, sys
from made import *
KITS = os.path.join(REPO, "..", "sample4all", "tools", "kits"); os.environ.setdefault("KITS_WORK", os.path.join(REPO, "..", "notes", "daw4all-1.3.4-drums"))
sys.path.append(KITS)                                                        # last: lib, build, check and fetch are the ones here
import dsp, recs
FS, OS = dsp.FS, dsp.OS

# ---- the patterns of GEN BREAKBEAT: {name: (bpm, {"k": "x.x.", "s": .., "h": .., "r": .., "p": ..})}
def table():
    c = open(os.path.join(REPO, "third_party/seq4all/core/breaks.c")).read(); c = c[c.index("BRK[] = {"):c.index("#define NBRK")]; o = {}
    c = re.sub(r"B4\(([^)]*)\)", lambda m: '"' + "".join(re.findall(r'"([^"]*)"', m[1])) + '"', c)
    for m in re.finditer(r'\{"([A-Z &-]+)", "[^"]*", (\d+), \d+,\s*([^}]*)\}', c): o[m[1]] = (int(m[2]), dict(zip("kshrtp", (a.strip().strip('"') if '"' in a else "" for a in m[3].split(",")))))
    return o
GEN = table()

# ---- one drummer, one room: v = 1 to 9; the strength picks another recording, not only another volume
def snare(v, t, semis=0): x = recs.virt("snare", f"center_vl{int(np.clip(round(v * 4) - t % 3, 1, 36))}", .55, snaremic=1, mid=.6, oh=.7, room=.6); return dsp.pitch(x, semis) if semis else x
def tight(v, t, semis=0): x = recs.rusty("tight", int(np.clip(round(v * .67), 1, 6)), 1 + t % 4, .45, top=1, oh=.7, btm=.6); return dsp.pitch(x, semis) if semis else x
def kick(v, t, semis=0): x = recs.virt("kick", f"snoff_vl{4 if v > 7 else 3}_rr{1 + t % 4}", .5, kickmic=1, mid=.6, oh=.6, room=.6); return dsp.pitch(x, semis) if semis else x
def bigkick(v, t, semis=0): x = recs.rusty("kick", int(np.clip(round(v * 1.5), 1, 14)), 1 + t % 4, .5, kick=1, oh=.8); return dsp.pitch(x, semis) if semis else x
def hat(v, t, kind="closed"): return dsp.hp(recs.virt("hh", f"{kind}_vl{int(np.clip(round(v / 2.2), 1, 4))}_rr{1 + t % (3 if kind == 'open' else 4)}", .7 if kind == "open" else .4, oh=1, mid=.6, snaremic=.35), 260, 2)
def ride(v, t): return dsp.hp(recs.virt("ride", f"ride_vl{3 if v > 5 else 2}_rr{1 + t % 4}", 1.6, oh=1, mid=.7, room=.6), 240, 2)
def crash(v, t): return dsp.eq(recs.virt("crash", f"crash_vl3_rr{1 + t % 4}", 2.6, oh=1, mid=.4), ("hp", 300, 2), ("pk", 2300, -7, .6), ("hs", 6500, 5))
def tamb(v, t): return dsp.hp(recs.perc("tambourine", f"Tamb1_Shake_rr{1 + t % 10}", .25, close=1, oh=.6), 1200, 2)
def bongo(hl): return lambda v, t: recs.perc("bongoh" if hl == "H" else "bongol", f"Bongo{hl}_Hit1_v{3 if v > 6 else 2}_rr{1 + t % 8}", .4, close=1, oh=.6)
def heard(x): return loud(signal.resample_poly(x, 1, OS, axis=0), 0, .15)

def play(bpm, rows, swing=54, seed=1, order=None, spread=22):
    """rows: (sound, dB, pattern, choke). Digits = strength, o = open hat, C = crash. order: which bars, one after another"""
    r = np.random.default_rng(seed); six = 60 / bpm / 4; bars = max(len(p) for _, _, p, _ in rows) // 16; order = order or list(range(bars)) * 3; n = int(round(len(order) * 16 * six * FS)); o = np.zeros((n + 3 * FS, 2)); feel = np.maximum(0, r.normal(.0012, .0011, len(order) * 16))
    for f, gain, pat, choke in rows:
        q = np.zeros_like(o); turn = 0
        for b, bar in enumerate(order):
            for i, c in enumerate(pat[bar * 16:bar * 16 + 16]):
                if c == ".": continue
                v = {"o": 7, "C": 9}.get(c) or int(c); g = {"o": lambda v, t: hat(v, t, "open"), "C": crash}.get(c, f); x = g(v, turn); turn += 1
                at = int(((b * 16 + i) * six + (six * (swing - 50) / 50 if i % 2 else 0) + feel[b * 16 + i] + abs(r.normal(0, .0007))) * FS)
                want = gain - spread * (1 - v / 9) + r.normal(0, .5) + (1 if c == "C" else 2 if c == "o" else 0); x = x * 10 ** ((want - heard(x)) / 20)
                if choke: e = int(.004 * FS); q[at:at + e] *= np.linspace(1, 0, e)[:, None]; q[at + e:] = 0                       # the foot closes, the stick lands
                q[at:at + len(x)] += x[:len(q) - at]
        o += q
    return o[:n], int(round(32 * six * FS))
EDGES = (30, 90, 250, 600, 1500, 4000, 8000, 16000)
def tone(x, want, most=9):
    """seven wide bells towards the balance wanted, dB per band under the loudest one"""
    for _ in range(3):
        m = dsp.mono(x)[::OS]; f, p = signal.welch(m, SR, nperseg=4096); have = np.array([10 * np.log10(p[(f >= a) & (f < b)].sum() + 1e-15) for a, b in zip(EDGES, EDGES[1:])]); d = np.array(want) - have; d -= np.median(d)
        for g, a, b in zip(np.clip(.6 * d, -most, most), EDGES, EDGES[1:]): x = dsp.f_(x, "pk", (a * b) ** .5, .8, g)
    return x
def record(x, seed, want, size=.5, wet=-13, drive=1.6, top=10500, squeeze=2.5, width=.25, flat=.8):
    """two microphones in a small room, a compressor that breathes, tape. Nearly mono, as it was"""
    x = dsp.wet(x, dsp.room(size, seed, .9, .5, .003, 8000), wet, 160, 7500); m = dsp.mono(x)[:, None]; x = m + (x - m) * width
    x = tone(dsp.eq(x, ("hp", 42, 2)), want); x = dsp.comp(dsp.punch(x, 2, -4), -13, squeeze, 14, 160); x = dsp.limit(dsp.norm(x), .5, ms=1.5); x = tone(dsp.tape(x, seed, drive, top, -54, 2), want, 6)
    return dsp.lp(dsp.tanh(dsp.limit(dsp.norm(x), flat, ms=1.5) / flat, 1.15), 16000, 2)          # the cutting engineer's limiter
def cut(x, starts, two):
    """bars out of the take, all with the same gain, so that they follow each other without a step"""
    y = signal.resample_poly(x, 1, OS, axis=0); k = int(round(two / OS)); P_ = [y[int(round(s / OS)):][:k] for s in starts]; g = 10 ** ((-14 - np.mean([loud(p, 0, k / SR) for p in P_])) / 20); g = min(g, .96 / max(np.abs(p).max() for p in P_)); return [p * g for p in P_]
DONE, FIRST = {}, []
def both(key, fn):
    if key not in DONE: DONE[key] = fn()
    return DONE[key]
def preset(name, info, bpm, get): 
    def fill(I): x = get(); I.add(x, 60, loop=(0, len(x) - 1)); I.p.update(sets(MODE=127, CUT=32, RELEASE=60, VOICES=64)); I.info += f". {bpm} BPM, two bars in 16 slices from C2"
    make(name, "LOOPS", info)(fill); FIRST.append(name)
def same(name, **rows):
    """my strengths on GEN's positions"""
    for k, mine in rows.items(): assert [c != "." for c in mine] == [c != "." for c in GEN[name][1][k]], (name, k, "another pattern than GEN BREAKBEAT")

# ---- AMEN: four bars. The ride never stops, the second snare comes late in bars three and four, one crash
A = dict(k="9.7.......87...." "9.7.......87...." "9.7.......8....." "..8.......8.....", s="....9..4.3..9..4" "....9..3.4..9..5" "....9..4.3....8." ".4..9..4.3....8.", r="8.6.8.6.8.6.8.6." * 3 + "8.6.8.6.8.C.7.6.")
same("AMEN", **A)
def amen():
    bpm = GEN["AMEN"][0]; x, two = play(bpm, [(lambda v, t: kick(v, t, 1), -3, A["k"], 0), (lambda v, t: snare(v, t, 4), 0, A["s"], 0), (ride, -10, A["r"], 0)], 55, 11, [0, 1, 0, 1, 2, 3])
    return cut(record(x, 1969, (-5, 0, -2, -5, -4, -5, -12), .55, -13, 1.9, 10500, 3), (two, 2 * two), two)
preset("AMEN BREAK 1-2", "Bars 1 and 2 of the 1969 beat, replayed", 136, lambda: both("amen", amen)[0])
preset("AMEN BREAK 3-4", "Bars 3 and 4 with the crash, replayed", 136, lambda: both("amen", amen)[1])
def two_bars(name, rows, swing, seed, **k):
    x, two = play(GEN[name][0], rows, swing, seed); return cut(record(x, seed, **k), (two,), two)[0]
# ---- THINK: dry and quick, a tambourine on top
H = dict(k="9.....8...8..7..9.....8...8.....", s="....9..4.3..9.......9..4.3..9.49", h="8.6.8.6.8.6.8.6.8.6.8.6.8.6.8.o.")
same("THINK", **H)
preset("THINK BREAK", "The 1972 beat with tambourine, replayed", 110, lambda: two_bars("THINK", [(lambda v, t: kick(v, t, 2), -3, H["k"], 0), (lambda v, t: tight(v, t, 5), 0, H["s"], 0), (hat, -9, H["h"], 1), (tamb, -10, "6.5.9.5.6.5.9.5." * 2, 0)], 57, 1972, want=(-4, 0, -4, -6, -5, -5, -9), size=.3, wet=-16, drive=1.5, top=12500, flat=.6))
# ---- FUNKY DRUMMER: sixteenths on the hat, ghosts between the backbeats
F = dict(k="9.7.......8..7..9.7.......8..7..", s="....9..3.4.39..4....9..4.3.39..4", h="8465846o846584658465846o84658465")
same("FUNKY DRUMMER", **F)
preset("FUNKY DRUMMER BREAK", "The 1970 beat with ghost notes, replayed", 100, lambda: two_bars("FUNKY DRUMMER", [(kick, -3, F["k"], 0), (lambda v, t: snare(v, t, 2), 0, F["s"], 0), (hat, -8, F["h"], 1)], 55, 1970, want=(-3, 0, -3, -6, -6, -6, -10), size=.35, wet=-15, drive=1.5, top=12000, flat=.65))
# ---- APACHE: big room, bongos all the way
Q = dict(k="9.....7...9.....9.....7.8.9.....", s="....9.......9.......9.......9...", h="8.5.7.5.8.5.7.5.8.5.7.5.8.5.7.5.", p="7..8..6.7..8..6.7..8..6.7..8..6.")
same("APACHE", **Q); B_ = GEN["APACHE"][1]["p"]; HI, LO = ("".join(c if g == w else "." for c, g in zip(Q["p"], B_)) for w in "xy")
preset("APACHE BREAK", "The 1973 beat with bongos, replayed", 118, lambda: two_bars("APACHE", [(bigkick, -3, Q["k"], 0), (lambda v, t: snare(v, t, 1), 0, Q["s"], 0), (lambda v, t: hat(v, t, "half"), -11, Q["h"], 1), (bongo("H"), -5, HI, 0), (bongo("L"), -4, LO, 0)], 52, 1973, want=(-4, 0, -2, -4, -4, -6, -10), size=.9, wet=-12, drive=1.4, top=12500, width=.4, flat=.7))
# ---- IMPEACH: slow, fat, loose hats
Z = dict(k="9.......8.9.....9.......8.9...7.", s="....9.......9.......9.......9...", h="8.6.8.6.8.6.8.6o8.6.8.6.8.6.8.6.")
same("IMPEACH", **Z)
preset("IMPEACH BREAK", "A slow, fat beat from 1973, replayed", 96, lambda: two_bars("IMPEACH", [(lambda v, t: bigkick(v, t, -1), -1, Z["k"], 0), (lambda v, t: tight(v, t, -1), 0, Z["s"], 0), (lambda v, t: hat(v, t, "half"), -9, Z["h"], 1)], 58, 1974, want=(0, 0, -3, -6, -6, -8, -15), size=.5, wet=-14, drive=2.0, top=9500, squeeze=3))
