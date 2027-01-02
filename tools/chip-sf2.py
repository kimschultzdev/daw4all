#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""Writes GAME CHIPS.sf2: instruments in the manner of the sound chips in old consoles, every wave computed here.
Nothing is taken from a game, a console or another SoundFont. The file it writes is CC0-1.0.

  python3 tools/chip-sf2.py OUT.sf2"""
import math, random, struct, sys
RATE = 44100
START, END, LA, LB, VIB, FC, PAN, VDELAY, VHZ, ATT, HOLD, DEC, SUS, REL, INST, KEYS, VELS, GAIN, COARSE, FINE, SAMPLE, MODES, SCALE, ROOT = 0, 1, 2, 3, 6, 8, 17, 23, 24, 34, 35, 36, 37, 38, 41, 43, 44, 48, 51, 52, 53, 54, 56, 58
tc = lambda s: max(-12000, round(1200 * math.log2(max(s, .001))))

samples, instruments, presets = [], [], []
def sample(name, pcm, root, loop=None, cents=0, rate=RATE):
    top = max(1e-9, max(abs(x) for x in pcm)); samples.append((name, [int(round(x / top * 27000)) for x in pcm], root, loop, cents, rate)); return len(samples) - 1

def cycle(name, f, notes, harmonics=True):
    """one wave at several pitches, each with only the harmonics that fit: no aliasing when it is played near its root"""
    out = []
    N = 2048; table = [f(i / N) for i in range(N)]; mean = sum(table) / N
    re = [2 / N * sum((table[i] - mean) * math.cos(2 * math.pi * h * i / N) for i in range(N)) for h in range(1, 65)]
    im = [2 / N * sum((table[i] - mean) * math.sin(2 * math.pi * h * i / N) for i in range(N)) for h in range(1, 65)]
    for k, n in enumerate(notes):
        hz = 440 * 2 ** ((n - 69) / 12); turns = max(1, round(hz / 55)); length = round(RATE / hz * turns)
        exact = RATE * turns / length; cents = round(1200 * math.log2(hz / exact)); most = min(64, int(15500 / hz))
        one = [sum(re[h - 1] * math.cos(2 * math.pi * h * turns * i / length) + im[h - 1] * math.sin(2 * math.pi * h * turns * i / length) for h in range(1, most + 1)) for i in range(length)]
        lo = 0 if k == 0 else notes[k - 1] + 7; hi = 127 if k == len(notes) - 1 else n + 6
        out.append((sample(f"{name} {n}"[:20], one + one[:8], n, (0, length), cents), lo, hi))
    return out

def inst(name, zones): instruments.append((name, zones)); return len(instruments) - 1
def preset(name, bank, prog, layers): presets.append((name, bank, prog, layers))
def env(a=.001, d=.001, s=0, r=.06, hold=.001): return {ATT: tc(a), HOLD: tc(hold), DEC: tc(d), SUS: round(s * 10), REL: tc(r)}
def melodic(name, prog, waves, e, extra=None, layers=({},), loop=1):
    i = inst(name, [{KEYS: lo | hi << 8, MODES: loop, SAMPLE: s, **e, **(extra or {})} for s, lo, hi in waves])
    preset(name, 0, prog, [{**g, INST: i} for g in layers])

pulse = lambda d: lambda x: 1. if x < d else -1.
steps = lambda f, n, q: lambda x: round(f(int(x * n) / n) * q) / q
NOTES = (36, 48, 60, 72, 84, 96)
sq50, sq25, sq12 = (cycle(f"SQ{d}", pulse(d / 100 if d != 12 else .125), NOTES) for d in (50, 25, 12))
tri = cycle("TRI", steps(lambda x: 4 * abs(x - .5) - 1, 32, 7.5), NOTES)
saw = cycle("SAW", steps(lambda x: 2 * x - 1, 16, 7), NOTES)
def table(vals): return lambda x: vals[int(x * len(vals)) % len(vals)] / 7.5 - 1
organ = cycle("WAVE ORGAN", table([round(7.5 + 3.4 * math.sin(2 * math.pi * i / 32) + 2.4 * math.sin(4 * math.pi * i / 32) + 1.6 * math.sin(8 * math.pi * i / 32)) for i in range(32)]), NOTES)
voice = cycle("WAVE VOICE", table([round(7.5 + 4.2 * math.sin(2 * math.pi * i / 32) + 2.9 * math.sin(6 * math.pi * i / 32 + .7) * math.cos(math.pi * i / 32)) for i in range(32)]), NOTES)
def fm(ratio, index, fb=0.): return lambda x: math.sin(2 * math.pi * x + index * math.sin(2 * math.pi * ratio * x + fb * math.sin(2 * math.pi * ratio * x)))

def fm_hit(name, ratio, i0, i1, fall, ring, notes, second=None):
    """a note of two-operator FM whose brightness dies away, then loops on one clean turn"""
    out = []
    for k, n in enumerate(notes):
        hz = 440 * 2 ** ((n - 69) / 12); per = round(RATE / hz * 4); hz2 = RATE * 4 / per; total = per * max(3, math.ceil(ring * RATE / per)); pcm = []
        for i in range(total + per + 8):
            t = min(i, total) / RATE; idx = i1 + (i0 - i1) * math.exp(-t / fall) if i < total else i1
            if i >= total - per: w = min(1, (i - total + per) / per); idx = idx * (1 - w) + i1 * w
            ph = 2 * math.pi * hz2 * i / RATE; x = math.sin(ph + min(idx, 9000 / hz2 / ratio) * math.sin(ph * ratio))
            if second: x = .7 * x + .3 * math.exp(-t / second[1]) * math.sin(ph * second[0]) * (1 - min(1, max(0, (i - total + per) / per)))
            pcm.append(x)
        lo = 0 if k == 0 else notes[k - 1] + 7; hi = 127 if k == len(notes) - 1 else n + 6
        out.append((sample(f"{name} {n}"[:20], pcm, n, (total, total + per), round(1200 * math.log2(hz / hz2))), lo, hi))
    return out

vib = lambda cents, hz, delay: {VIB: cents, VHZ: round(1200 * math.log2(hz / 8.176)), VDELAY: tc(delay)}
melodic("Hero Square", 0, sq50, env(r=.08), vib(14, 5.5, .25))
melodic("Hero Square 25%", 1, sq25, env(r=.08), vib(14, 5.5, .25))
melodic("Thin Pulse 12%", 2, sq12, env(r=.08), vib(12, 6, .25))
melodic("Square Pluck", 3, sq50, env(d=.9, s=60, r=.12))
melodic("Coin Bell", 4, sq25, env(d=1.6, s=90, r=.5), layers=({GAIN: 60}, {COARSE: 12, GAIN: 110}))
melodic("Wide Duo", 5, sq25, env(r=.10), layers=({PAN: -500, FINE: -7}, {PAN: 500, FINE: 7}))
melodic("Power Fifth", 6, sq50, env(r=.07), layers=({GAIN: 60}, {COARSE: 7, GAIN: 90}))
melodic("Dungeon Triangle", 7, tri, env(r=.05))
melodic("Triangle Bass", 8, tri, env(d=2.5, s=14, r=.05), layers=({COARSE: -12},))
melodic("Boss Saw", 9, saw, env(r=.07), vib(10, 5.8, .3))
melodic("Boss Saw Stack", 10, saw, env(r=.10), layers=({PAN: -420, FINE: -9, GAIN: 50}, {PAN: 420, FINE: 9, GAIN: 50}, {COARSE: -12, GAIN: 80}))
melodic("Pocket Organ", 11, organ, env(r=.07))
melodic("Pocket Choir", 12, voice, env(a=.09, r=.35), vib(16, 5, .2), layers=({PAN: -350, FINE: -5}, {PAN: 350, FINE: 5}))
melodic("Save Room Pad", 13, tri, env(a=.5, r=1.2), layers=({PAN: -400, FINE: -6}, {PAN: 400, FINE: 6}, {COARSE: 12, GAIN: 140}))
FMN = (36, 48, 60, 72, 84)
melodic("16-Bit Slap Bass", 14, fm_hit("FMSLAP", 1, 7.5, .9, .07, .5, FMN, (4, .03)), env(d=2.2, s=40, r=.06))
melodic("16-Bit Growl Bass", 15, fm_hit("FMGROWL", .5, 4.5, 2.2, .22, .6, FMN), env(d=5, s=12, r=.06))
melodic("16-Bit E. Piano", 16, fm_hit("FMEP", 1, 1.9, .25, .5, 1.3, FMN, (14, .09)), env(d=6, s=60, r=.35))
melodic("16-Bit Brass", 17, cycle("FMBRASS", fm(1, 2.6, .8), NOTES), env(a=.045, d=1.2, s=5, r=.10), vib(9, 5.5, .35), layers=({FINE: -4, PAN: -200}, {FINE: 4, PAN: 200}))
melodic("16-Bit Lead", 18, cycle("FMLEAD", fm(2, 1.9, .9), NOTES), env(r=.09), vib(18, 6, .2))
melodic("16-Bit Bell", 19, fm_hit("FMBELL", 3.5, 3.2, .05, .7, 1.6, (48, 60, 72, 84)), env(d=5.5, s=96, r=1.))
melodic("Ice Level", 20, fm_hit("FMICE", 7, 2.2, .1, .16, .9, (48, 60, 72, 84)), env(d=3.5, s=80, r=.8), layers=({PAN: -300}, {PAN: 300, FINE: 8}))

rnd = random.Random(1986)
def lfsr(n, every, tap=1, seed=1):
    r, out, x = seed, [], 1.
    for i in range(n):
        if int((i + 1) / every) != int(i / every): bit = (r ^ r >> tap) & 1; r = r >> 1 | bit << 14; x = 1. if r & 1 else -1.
        out.append(x)
    return out
def hit(name, n, f): return sample(name, [f(i / RATE, i) * min(1, (n - i) / 200) for i in range(n)], 60)
def sweep(f0, f1, fall, ring, n, wave):
    ph, out = 0., []
    for i in range(n): t = i / RATE; ph += (f0 + (f1 - f0) * math.exp(-t / fall)) / RATE; out.append(wave(ph % 1) * math.exp(-t / ring) * min(1, (n - i) / 200))
    return out
tw = steps(lambda x: 4 * abs(x - .5) - 1, 32, 7.5); na, nb, nc = lfsr(RATE * 2, 1.2), lfsr(RATE * 2, 2.9, seed=77), lfsr(RATE * 2, 4.5, tap=6, seed=5)
kit = [(36, sample("Kick", sweep(48, 420, .035, .11, 13000, tw), 60), 0), (35, sample("Deep Kick", sweep(40, 300, .05, .18, 20000, tw), 60), 0),
       (38, hit("Snare", 9000, lambda t, i: nb[i] * math.exp(-t / .055) + .4 * tw(t * 190 % 1) * math.exp(-t / .03)), 0), (40, hit("Snare 2", 12000, lambda t, i: na[i] * math.exp(-t / .08)), 0),
       (39, hit("Clap", 9000, lambda t, i: nb[i] * (math.exp(-(t % .011) / .004) if t < .033 else math.exp(-(t - .033) / .05))), 0), (37, hit("Rim", 2600, lambda t, i: (1 if t * 1700 % 1 < .25 else -1) * math.exp(-t / .009)), 0),
       (42, hit("Hat", 2600, lambda t, i: na[i] * math.exp(-t / .013)), -200), (44, hit("Pedal Hat", 1800, lambda t, i: na[i] * math.exp(-t / .008)), -200), (46, hit("Open Hat", 15000, lambda t, i: na[i] * math.exp(-t / .09)), -200),
       (49, hit("Crash", 52000, lambda t, i: na[i] * math.exp(-t / .33)), 200), (51, hit("Ride", 24000, lambda t, i: (.5 * nc[i] + .5 * na[i]) * math.exp(-t / .14)), 250), (56, hit("Metal", 12000, lambda t, i: nc[i] * math.exp(-t / .07)), 150),
       (54, hit("Coin", 22000, lambda t, i: (1 if (988 if t < .07 else 1319) * t % 1 < .25 else -1) * (1 if t < .07 else math.exp(-(t - .07) / .12))), 0), (70, hit("Tick", 1500, lambda t, i: nc[i] * math.exp(-t / .006)), 120)]
for n, f in ((41, 70), (43, 88), (45, 104), (47, 128), (48, 155), (50, 190)): kit.append((n, sample(f"Tom {n}", sweep(f, f * 2.6, .05, .12, 13000, tw), 60), (n - 45) * 40))
kit += [(63, sample("Jump", sweep(900, 180, .09, .13, 11000, pulse(.25)), 60), 0), (75, sample("Laser", sweep(120, 2400, .07, .11, 11000, pulse(.5)), 60), 0), (57, hit("Explosion", 60000, lambda t, i: lfsr_low[i] * math.exp(-t / .38)), 0)] if (lfsr_low := lfsr(RATE * 2, 13, seed=33)) else []
i = inst("8-Bit Kit", [{KEYS: n | n << 8, PAN: p, ROOT: n, SAMPLE: s, **env(r=.05)} for n, s, p in sorted(kit)]); preset("8-Bit Kit", 128, 0, [{INST: i}])

def chunk(i, d): return i + struct.pack("<I", len(d)) + d + b"\0" * (len(d) & 1)
nm = lambda s: s.encode()[:19].ljust(20, b"\0")
smpl, shdr = b"", b""
for name, pcm, root, loop, cents, rate in samples:
    at = len(smpl) // 2; smpl += struct.pack(f"<{len(pcm)}h", *pcm) + b"\0" * 92
    a, b = loop or (0, 0); shdr += nm(name) + struct.pack("<IIIIIBbHH", at, at + len(pcm), at + a, at + b, rate, root, max(-99, min(99, cents)), 0, 1)
shdr += nm("EOS") + b"\0" * 26
def zones(list_, head, tail):
    h, bag, gen = b"", b"", b""; nb = ng = 0
    for row in list_:
        h += head(row, nb)
        for z in row[-1]:
            bag += struct.pack("<HH", ng, 0); nb += 1
            for k in sorted(z, key=lambda k: (k != KEYS, k != VELS, k in (SAMPLE, INST), k)): gen += struct.pack("<HH", k, z[k] & 0xffff); ng += 1
    return h + tail(nb), bag + struct.pack("<HH", ng, 0), gen + b"\0" * 4
phdr, pbag, pgen = zones(presets, lambda r, n: nm(r[0]) + struct.pack("<HHHIII", r[2], r[1], n, 0, 0, 0), lambda n: nm("EOP") + struct.pack("<HHHIII", 0, 0, n, 0, 0, 0))
ihdr, ibag, igen = zones(instruments, lambda r, n: nm(r[0]) + struct.pack("<H", n), lambda n: nm("EOI") + struct.pack("<H", n))
info = b"INFO" + chunk(b"ifil", struct.pack("<HH", 2, 1)) + chunk(b"isng", b"EMU8000\0") + chunk(b"INAM", b"GAME CHIPS\0") + chunk(b"IENG", b"Kim Schultz\0") + chunk(b"ICOP", b"CC0-1.0, every wave computed by tools/chip-sf2.py\0")
pdta = b"pdta" + b"".join(chunk(i, d) for i, d in ((b"phdr", phdr), (b"pbag", pbag), (b"pmod", b"\0" * 10), (b"pgen", pgen), (b"inst", ihdr), (b"ibag", ibag), (b"imod", b"\0" * 10), (b"igen", igen), (b"shdr", shdr)))
body = b"sfbk" + chunk(b"LIST", info) + chunk(b"LIST", b"sdta" + chunk(b"smpl", smpl)) + chunk(b"LIST", pdta)
open(sys.argv[1], "wb").write(chunk(b"RIFF", body)); print(f"{sys.argv[1]}: {len(presets)} presets, {len(samples)} samples, {len(body) >> 10} KB")
