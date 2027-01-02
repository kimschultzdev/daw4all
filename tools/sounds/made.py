# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""made.py : the instruments nobody recorded: basses, chords, loops, voices cut and layered, effects.

A held synthetic note is built from partials that all fit a whole number of times into its loop, so it repeats without a
seam and without a crossfade. Loops are played on sample4all's own drum kits. M[name] = function that returns an Inst."""
import glob, json, math
from numba import njit
from lib import *
import fetch
from voicing import voice, reflections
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
def phase(f, t, bend=0., tau=.01):
    # Integrated exponential glide, in radians. Pitch always settles on the key.
    return 2*np.pi*f*(t + bend*tau*(1-np.exp(-t/tau)))


def centered(x, crossover=215, width=1.):
    # High-pass just the difference. Never phase-shift or re-saturate the sub.
    return mono(x) + width*sos(x-mono(x), 'hp', crossover, 5)


def strike(t, attack, decay, hold=0):
    return (1-np.exp(-t/attack))*np.exp(-np.maximum(t-hold,0)/decay)


def boom(I, dirty):
    for n in LOW:
        t = T(3. if dirty else 3.4)
        f = hz(n)
        p = phase(f,t,.27,.034)
        p += 2*np.pi*(145 if dirty else 117)*.007*(1-np.exp(-t/.007))
        skin = .27*np.sin(phase(420,t,1.6,.004))*np.exp(-t/.011)
        sub = np.sin(p) * strike(t,.0009,1.03 if dirty else 1.24)
        if dirty:
            # Parallel distortion, short bark followed by clean low sustain.
            grit = sat(sub+skin,6.2,.19)
            edge = bell(sos(grit,'bp',(162,4550)),750,3.2,.72)
            y = .91*sub + edge*(.32+.62*np.exp(-t/.23)) + skin*.82
        else:
            rim = .17*np.sin(2*p)+.115*np.sin(3*p)+.086*np.sin(4*p)
            y = sub + rim*strike(t,.001,.62) + skin*.55
        y = sos(sat(y,1.45 if dirty else 1.16),'hp',17)
        I.add(fade(y[:,None], .46), n)
    level(I, -15 if dirty else -17)


@make("808 BASS", "BASS", "The long 808 kick, tuned: sub with enough edge for small speakers", RELEASE=50, VOICES=64)
def _(I):
    boom(I, False)

@make("DISTORTED 808", "BASS", "808 bass pushed until it growls: trap, phonk, baile funk", RELEASE=44, VOICES=64)
def _(I):
    boom(I, True)

@make("SUB BASS", "BASS", "A sine with a trace of overtones, as long as the key is held", LOOP=64, RELEASE=40, VOICES=127, GLIDE=30)
def _(I):
    def body(n,t):
        p = phase(fit(hz(n),2.),t,.12,.009)
        bite = np.exp(-t/.042)
        return (np.sin(p) + (.145+.15*bite)*np.sin(2*p) + .098*np.sin(3*p)
                + (.054+.17*bite)*np.sin(4*p) + .035*np.sin(5*p)) * (1+.19*bite)
    held(2.,body,lambda t: np.minimum(1,t/.0019),LOW,I,.4)
    level(I,-20)

@make("REESE BASS", "BASS", "Detuned saws beating against each other: drum and bass, techno", LOOP=64, RELEASE=44, VOICES=127, GLIDE=30, CUTOFF=92, RES=18)
def _(I):
    def growl(n,t):
        # Independent sub, beating saw mids and two moving throat resonances.
        # Use whole cycles of drift in four seconds; the initial bite never repeats.
        f = fit(hz(n),4.)
        p = phase(f,t,.14,.011)
        low = np.sin(p) + .24*np.sin(2*p) + .105*np.sin(3*p)
        w = spread_saws(f,t,(-18,-7,0,9,19),4.,n,width=.85)
        drift = .54*np.sin(np.pi*t)+.29*np.sin(1.5*np.pi*t+.5)
        jaw = 440 + 2.8*f + 320*drift + 1700*np.exp(-t/.047)
        throat = flt(w,jaw,.56,'bp') + .44*flt(w,1310-465*drift,.55,'bp')
        rasp = sat(.51*w+throat,1.96,.095)
        mids = sos(flt(rasp,1780+650*drift,.16),'hp',max(145.,f*1.59),4)
        y = low[:,None]*(1+.33*np.exp(-t/.064))[:,None] + .95*centered(mids,310,.84)
        return sos(y,'hp',16)
    held(4.,growl,lambda t: np.minimum(1,t/.0014),LOW,I,.64)
    level(I,-15)

@make("ACID BASS", "BASS", "303-style saw through a resonant filter that snaps shut", RELEASE=30, VOICES=127, GLIDE=36)
def _(I):
    for n in range(24,61,5):
        # Hard front for sixteenth-note psy lines. After the squelch crosses
        # the second harmonic a separate sine keeps the tail's pitch readable.
        t = T(1.5); f = hz(n)
        snap = np.exp(-t/.013)
        saw = osc(f*(1+.12*snap),len(t),'saw',.067)
        cutoff = 97+1.43*f+2680*np.exp(-t/.091)+1840*snap
        squelch = sat(ladder(saw,cutoff,3.43,1.45)*1.57,2.05)
        body = np.sin(phase(f,t,.12,.013)+.38)
        y = .78*sos(squelch,'hp',max(50,.86*f)) + .56*body
        env = strike(t,.00088,.225,.034)*(.78+.22*np.exp(-t/.031))
        I.add(fade((y*env)[:,None],.12),n)
    level(I,-17)

@make("ORGAN BASS", "BASS", "The hollow organ bass of house and UK garage", RELEASE=34)
def _(I):
    for n in LOW:
        t = T(1.8); p = phase(hz(n),t,.033,.009)
        # The key contact and percussion give way to hollow 8- and 2 2/3-foot bars.
        bars = np.sin(p) + .58*np.sin(3*p)*np.exp(-t/.38) + .27*np.sin(2*p)*np.exp(-t/.18)
        mallet = (.42*np.sin(4*p) + .18*np.sin(6*p) + .13*np.sin(9*p))*np.exp(-t/.074)
        contact = .106*osc(1620,len(t),'sq')*np.exp(-t/.004)
        y = sat(bars+mallet+contact,1.23)*strike(t,.0012,.51,.043)
        I.add(fade(y[:,None],.26),n)
    level(I,-18)

@make("DONK BASS", "BASS", "FM pipe hit on the offbeat: hard house, hardbass, gabber", RELEASE=30)
def _(I):
    for n in range(30,73,6):
        t = T(.55); f = hz(n); p = phase(f,t,.64,.008)
        mod = np.sin(2.01*p)*(3.93*np.exp(-t/.023)+.92*np.exp(-t/.082))
        pipe = np.sin(p+mod)+.29*np.sin(4.07*p)*np.exp(-t/.032)
        clack = np.sin(phase(1140,t,.72,.005))*np.exp(-t/.009)
        y = sat(pipe+.28*clack,1.78)*strike(t,.00066,.088,.022)
        I.add(fade(y[:,None],.075),n)
    level(I,-16)

@make("HOOVER BASS", "BASS", "Low hoover: pulse saws and a sub that swoop into the note", LOOP=64, RELEASE=46, VOICES=127, GLIDE=40)
def _(I):
    held(2.,lambda n,t: hoover(n,t,2.,bass=True),lambda t: np.minimum(1,t/.0018),LOW,I,.75)
    level(I,-16)


# ---- CHORDS
def hoover(n,t,sec,bass=False):
    # PWM and deep detune above a centred anchor. No octave fold on bass keys.
    f = fit(hz(n),sec)
    p = phase(f,t,-.24 if bass else -.38,.039 if bass else .064)
    layers = np.zeros((len(t),2))
    for i, (octave,delta,pan) in enumerate(((1,-1.,.69),(1,1.,-.69),(2,1.5,.51),(2,-1.5,-.51))):
        g = f*octave+delta
        cycles = phase(g,t,-.24 if bass else -.38,.039 if bass else .064)/(2*np.pi)
        pulse = .45+.29*np.sin(2*np.pi*(1+i%2*.5)*t+i)
        tab = table(int(15200/g)); a = np.empty_like(t); b = np.empty_like(t)
        _read(tab,cycles+.16*i,a); _read(tab,cycles+.16*i+pulse,b)
        layers += (a-.83*b)[:,None]*[1-pan,1+pan]/octave
    bark = 2900*np.exp(-t/.066) + 2100+1.52*f + 420*np.sin(3*np.pi*t)
    top = flt(sat(layers*.27,1.65),bark,.31)
    top = sos(top,'hp',max(147,1.48*f) if bass else max(110,1.45*f),4)
    anchor = np.sin(p)+.22*np.sin(2*p)+.145*np.sin(3*p)
    wet = centered(top,310 if bass else 222,.78)
    return wet + anchor[:,None]*(1.16 if bass else .89)

KEYS = list(range(36, 85, 6))
@make("HOOVER", "CHORDS", "The rave hoover: one key, one swoop. Hard techno, gabber, jungle", LOOP=64, RELEASE=60, VOICES=127, GLIDE=44)
def _(I):
    held(2.,lambda n,t: hoover(n,t,2.),lambda t: np.minimum(1,t/.002),KEYS,I,.92)
    level(I,-16)

def chord(I, steps, voice, sec, keys=KEYS, lufs=-17, tail=None):
    for n in keys: x = sum(voice(n + s, T(sec), i) for i, s in enumerate(steps)); I.add(fade(tail(x) if tail else x, .25), n)
    level(I, lufs)
@make("RAVE STAB", "CHORDS", "Minor chord off a twelve-bit sampler, early nineties", RELEASE=48)
def _(I):
    def rave(n,t,i):
        f = hz(n)
        brass = spread_saws(f,t,(-9,0,8),0,n+i,width=.69)
        reed = osc(f*(1+.08*np.exp(-t/.011)),len(t),'sq',.09*i)[:,None]
        sweep = .9*f + 410 + 6150*np.exp(-t/(.072+.006*i))
        y = flt(brass*.78+reed*.56,sweep,.45)
        return y*strike(t,.0012,.129,.03)[:,None]*(1-.075*i)
    def rack(x):
        bit = crush(sat(x/np.max(abs(x)),2.3),29000)
        return room(centered(sos(bit,'lp',8900,3),184),.61,.13,5300)[:len(x)]
    chord(I,(0,7,12,15,19),rave,1.1,tail=rack)

@make("HOUSE CHORD", "CHORDS", "Minor ninth on soft keys: deep house", RELEASE=60)
def _(I):
    def velvet(n,t,i):
        # A tine and a quiet reed. Delay inner voices by a few ms like fingers
        # on keys; allow the ninth and low root to hang over the damped middle.
        u = np.maximum(0,t-(0,.004,.002,.006,.009)[i])
        f = hz(n); p = 2*np.pi*f*u
        mod = (1.12*np.exp(-u/.16)+.17)*np.sin(p)
        tine = np.sin(p+mod)+.21*np.sin(p*4.012)*np.exp(-u/.089)
        reed = np.sin(p*.998)+.39*np.sin(3*p+.22)
        y = .85*tine+.29*reed*(1-np.exp(-u/.04))
        sustain = (.71,.40,.42,.53,.69)[i]
        y = flt(y,630+1.32*f+2840*np.exp(-u/.116),.25)*strike(u,.0014,sustain)
        pan = (0.,-.34,.28,-.21,.39)[i]
        return y[:,None]*[1-pan,1+pan]*(1-.064*i)
    def keys(x):
        y = centered(x,187)
        return room(sat(y*.36,1.72,.07),1.13,.104,3800)[:len(y)]
    chord(I,(0,3,7,10,14),velvet,2.4,lufs=-18,tail=keys)

@make("TECHNO CHORD", "CHORDS", "Minor seventh, detuned saws behind a dark filter: Detroit, dub techno", RELEASE=66)
def _(I):
    def steel(n,t,i):
        f = hz(n)
        wave = spread_saws(f,t,(-8,0,7),0,n+i,width=.57)
        wave += .27*osc(f,len(t),'sq',.17*i)[:,None]
        fc = .88*f+317+3260*np.exp(-t/.095)+620*np.exp(-((t-.207)/.069)**2)
        edge = flt(wave,fc,.54)+.27*flt(wave,fc*1.57,.67,'bp')
        return edge*strike(t,.0013,.21,.024)[:,None]
    def chamber(x):
        hot = centered(sos(sat(.34*x,2.1,.13),'hp',76),190)
        slap = np.zeros_like(x); k = int(.116*SR)
        slap[k:] = sos(hot[:-k,::-1],'bp',(370,2380))
        return room(hot+.18*slap,1.23,.174,3650)[:len(x)]
    chord(I,(0,3,7,10),steel,1.9,tail=chamber)

@make("DUB CHORD", "CHORDS", "A short minor chord with its echoes in it", RELEASE=86)
def _(I):
    def smoke(n,t,i):
        f = hz(n); w = spread_saws(f,t,(-6,0,6),0,n+i,width=.53)
        sweep = f*.94 + 215 + 3400*np.exp(-t/.051)*(1-.66*np.exp(-t/.005))
        return flt(w,sweep,.52)*strike(t,.0017,.084)[:,None]
    def echo(x):
        out = np.zeros((int(3.6*SR),2)); tape = centered(x,175)
        for k in range(7):
            a = int(k*.375*SR); b = a+len(tape)
            out[a:b] += tape if k%2==0 else tape[:,::-1]
            band = sos(tape,'bp',(203+42*k,3520-307*k))
            tape = .59*sat(band*.56,1.78,.058)
        return room(out,1.68,.19,3500)[:len(out)]
    chord(I,(0,3,7,10),smoke,.5,tail=echo,lufs=-18,keys=list(range(36,80,7)))

@make("TRANCE CHORD", "CHORDS", "Seven wide saws per note, plucked: trance, hardstyle", RELEASE=72)
def _(I):
    def prism(n,t,i):
        f = hz(n)
        saw = spread_saws(f,t,(-21,-12,-5,0,6,14,22),0,n+i)
        # Bright psy pluck crossing a narrow moving notch. Only the tail opens
        # into a broad stereo bed; the first few cycles stay phase-coherent.
        glass = np.sin(phase(f,t,.045,.009)+1.3*np.sin(phase(3*f,t))*np.exp(-t/.025))
        y = saw - .62*flt(saw,750+4950*np.exp(-t/.124),.65,'bp')
        y = flt(y,710+f+8900*np.exp(-t/(.128+.018*i)),.33)
        return (y+.59*glass[:,None]*np.exp(-t/.066)[:,None])*strike(t,.001,.28,.017)[:,None]
    def sky(x):
        y = centered(sos(x,'hp',93),207)
        return room(y,1.37,.172,6700)[:len(x)]
    chord(I,(0,3,7,12),prism,1.8,tail=sky)

@make("GABBER STAB", "CHORDS", "Power chord crushed by a guitar amp: gabber, industrial", RELEASE=40)
def _(I):
    for n in KEYS:
        # A dipped power fifth, a raspy moving formant and a short pitched
        # metal knock through separate paths. Hard stop before the next beat.
        t = T(.95); f = hz(n); bend = 1+.38*np.exp(-t/.009)-.029*np.exp(-t/.046)
        detune = .0035+.007*np.exp(-t/.069)
        stack = np.zeros((len(t),2))
        for i, (ratio, weight) in enumerate(((1.,1.),(1.4983,.85),(2.,.58))):
            for sign in (-1,1):
                freq = f*ratio*bend*(1+sign*detune)
                y = osc(freq,len(t),'saw',i*.18+.034*sign)
                stack += y[:,None]*[1+sign*.52,1-sign*.52]*weight
        throat = flt(stack,605+1780*np.exp(-t/.064)+.49*f,.73,'bp')
        hot = sat(.29*stack+.72*throat,3.7,.18)
        cab = flt(sos(hot,'hp',121),1140+.92*f+6500*np.exp(-t/.115),.33)
        cab = bell(cab,1730,2.75,.85)
        bite = np.sin(phase(2.02*f,t,.55,.009)+1.72*np.sin(phase(930,t,.67,.009)))
        root = np.sin(phase(f,t,.16,.009))
        y = centered(cab,260) + (.58*root + .46*bite*np.exp(-t/.024))[:,None]
        gate = strike(t,.00065,.099,.048)/(1+np.exp((t-.245)/.014))
        direct = sat(y*.68,1.73)*gate[:,None]
        space = room(direct,.57,.144,4150,pre=.026)[:len(t)]
        I.add(fade(sos(space,'hp',51),.16),n)
    level(I,-15)

@make("SYNTHWAVE BRASS", "CHORDS", "Eighties polysynth brass, one key at a time, held", LOOP=64, RELEASE=64, ATTACK=8)
def _(I):
    def brass(n,t):
        f = fit(hz(n),2.)
        saw = spread_saws(f,t,(-7,0,7),2.,n,width=.81)
        pulse = osc(f,len(t),'sq',.06)[:,None]
        open_up = (1-np.exp(-t/.023))*np.exp(-t/.174)
        cutoff = 721+f*2.2+3980*open_up+235*np.sin(3*np.pi*t)
        # Keep the beating oscillators above the fundamental: at high notes
        # their offsets otherwise put the whole brass section in and out of phase.
        core = .53*pulse + .61*osc(f,len(t),'saw',.06)[:,None]
        return centered(flt(sos(saw,'hp',f*1.45,4)+core,cutoff,.28),175)
    held(2.,brass,lambda t: np.minimum(1,t/.009),KEYS,I,1.6)
    level(I,-19,.05,.8)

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
        y = d[0][:len(o)]; o[:len(y)] += y / np.abs(y).max() * 1.4; t = T(1.3)
        attack = o + .32*sos(o,'bp',(950,4200))*np.exp(-t/.046)[:,None]
        hit = sat(attack/np.abs(attack).max(),1.86)*strike(t,.00084,.32,.025)[:,None]
        hall = room(centered(hit,174),1.24,.21,4650,pre=.028)[:len(t)]
        I.add(fade(sos(crush(hall,30000),'lp',8500),.27),n)
    level(I, -16)
@make("PIANO CHORD", "CHORDS", "Minor seventh on the bright house piano", RELEASE=54)
def _(I):
    P_ = notes_from("vcsl", r"Grand Piano, Kawai/Sustains/GPiano_sus_.*_v4_rr1")
    def v(n,t,i):
        delay = (0,75,130,225,311)[i]
        y = pitched(P_,n)[:len(t)-delay]
        out = np.zeros((len(t),2)); out[delay:delay+len(y)] = y
        hammer = out+.54*sos(out,'bp',(1100,5350))*np.exp(-t/.053)[:,None]
        return hammer * np.exp(-t/(.44+.044*i))[:,None]
    def stage(x):
        y = comp(shelf(bell(sos(x/np.abs(x).max(),'hp',84),305,-3,.8),3100,3.6),-24,4,6,95)
        return room(centered(y,192),.66,.11)[:len(x)]
    chord(I,(0,3,7,10,12),v,1.8,lufs=-16,tail=stage)

# ---- VOICE
@make("SOLO VOICE", "VOICE", "One singer, a long aah", LOOP=64, RELEASE=70, ATTACK=14)
def _(I):
    J = recorded(I.name, I.cat, I.info, dict(src("vocal", r"vowel_sustain/a/")), voice=voice, held=(.5, 3.4), step=3, xf=.2, oct=-12, fx=lambda x, n, l: sos(x, "hp", 90)); I.z, I.notes = J.z, J.notes
@make("VOICE ENSEMBLE", "VOICE", "Eight singers, a wide aah", LOOP=64, RELEASE=86, ATTACK=44)
def _(I):
    V = [(z["root"], z) for z in recorded("x", "x", "x", dict(src("vocal", r"vowel_sustain/a/")), held=(.5, 3.4), step=2, xf=.2, oct=-12).z]; sec = 4.
    for n in range(36, 73, 5):
        o = np.zeros((int((sec + 1.6) * SR), 2)); rng = np.random.default_rng(n)
        for k in range(8):
            r, z = sorted(V, key=lambda q: abs(q[0] - n - rng.normal(0, 1.5)))[0]; la, lb = z["loop"]; c = rng.uniform(-14, 14); step = 2 ** ((n - r + (c - z["cents"]) / 100) / 12); t = np.arange(len(o)); pos = 1800 + rng.integers(0, 9000) + step * (t + 14 * np.sin(2 * np.pi * rng.uniform(4.2, 5.8) * t / SR + k)); pos = np.where(pos > lb, la + (pos - la) % (lb - la), pos); i = pos.astype(int); f = pos - i; y = z["x"][i, 0] * (1 - f) + z["x"][np.minimum(i + 1, len(z["x"]) - 1), 0] * f; p = k / 7 * 1.8 - .9; o += np.stack([y * (1 - p) ** .5, y * (1 + p) ** .5], axis=1)
        o = centered(sos(o,'hp',102),250,.89)
        seconds = np.arange(len(o))/SR
        formant = 820 + 175*np.sin(2*np.pi*.25*seconds)
        o += .22*flt(o,formant,.45,'bp')
        o = room(o,1.63,.172,5200,pre=.023)[:len(o)] * np.minimum(1,seconds/.026)[:,None]
        o = flatten(o, SR // 2, len(o), .83); a, b = int(1.2 * SR), int((sec + 1.2) * SR); I.add(xfade_loop(o, a, b, int(.7 * SR), 0), n, loop=(a, b))
    level(I, -20, .3, 1.5)
@make("SHORT VOICE", "VOICE", "One singer, short aah, two takes that alternate", RELEASE=60)
def _(I):
    for take in (1, 2):
        J = recorded(I.name, I.cat, I.info, dict(src("vocal", rf"vowel_short/a/.*_rr{take}")), voice=voice, secs=.9, step=3, oct=-12, fx=lambda x, n, l: sos(x, "hp", 90))
        for z in J.z: z["take"] = take - 1
        I.z += J.z; I.notes += J.notes
SHOUTS = ["hey_rr1", "go_rr1", "oi_rr1", "oh_rr1", "ugh_rr1", "argh_rr1", "hey_rr2", "go_rr2", "numbers_one", "numbers_two", "numbers_three", "numbers_four", "ay_rr1", "ey_rr1", "all_right", "are_you_ready"]
def shouts(fx):
    slot = int(1.5 * SR); o = np.zeros((slot * 16, 2)); F = dict((os.path.splitext(f)[0], p) for f, p in src("orks", r"misc/|predrop/(all_right|are_you_ready)\."))
    for i, s in enumerate(SHOUTS): x = trim(stereo(load(F[s])), -30)[:slot - 400]; x = fx(comp(sos(x / np.abs(x).max(), "hp", 110), -20, 4, 3, 80)); x = fade(x[:slot - 400], .05); o[i * slot:i * slot + len(x)] = x * min(10 ** ((-14 - loud(x)) / 20), .95 / np.abs(x).max())
    return o
@make("FM BELL", "MALLETS", "Glassy FM bell: eighties, ambient, trance", RELEASE=88)
def _(I):
    for n in range(48,97,6):
        t = T(3.4); f = hz(n); p = phase(f,t)
        # A stable fundamental and two imperfectly tuned vibrating planes.
        # Reduce modulation depth high up the keyboard to keep the sidebands in band.
        depth = min(1.,950/f)
        body = np.sin(p + depth*1.65*np.exp(-t/.25)*np.sin(p*2.716))*strike(t,.00087,1.1)
        rim = np.sin(p*2.003 + depth*.93*np.exp(-t/.11)*np.sin(4.28*p))*strike(t,.00046,.54)
        glint = np.sin(p*5.39)*strike(t,.00031,.125)
        x = body[:,None] + rim[:,None]*[.48,.34] + glint[:,None]*[.14,.24]
        I.add(fade(room(x,1.51,.132,6500)[:len(t)],.77),n)
    level(I,-20)

@make("SHOUTS", "VOICE", "HEY, GO, OI, ONE TWO THREE FOUR: sixteen shouts, one per key from C2", MODE=127, CUT=32, RELEASE=60)
def _(I):
    def gang(x):
        consonants = sos(x,'bp',(1560,5600))*np.exp(-np.arange(len(x))/.108/SR)[:,None]
        return reflections(x+.31*consonants,.42,.105,5100)
    I.add(shouts(gang),60)

@make("ROBOT SHOUTS", "VOICE", "The same sixteen shouts through a ring modulator and distortion", MODE=127, CUT=32, RELEASE=60)
def _(I):
    def bot(x):
        t = np.arange(len(x))/SR
        ring = np.sin(phase(59,t,.42,.072))
        carrier = sat(x*(.29+.71*ring)[:,None]/np.max(abs(x)),3.79)
        vowel = flt(carrier,760+530*np.exp(-t/.138),.62,'bp')
        return sos(carrier+.73*vowel+.19*x/np.max(abs(x)),'bp',(185,5400))
    I.add(shouts(bot),60)


# ---- LOOPS: patterns on sample4all's kits. One character per sixteenth: 1-9 how hard, . nothing, r a roll of thirty-seconds, t of triplets
def kit(name):
    h = open(os.environ.get("SOUNDS_KITS_HEADER", os.path.join(REPO, "third_party/sample4all/sample4all_kits.h"))).read(); hits = [tuple(map(int, a)) for a in re.findall(r"\{(\d+),(\d+),(\d+),(\d+),(\d+)\}", h[:h.index("KIT_AT")])]; at = [[int(v) for v in r.split(",")] for r in re.findall(r"\{\s*([\d, ]+?)\s*\}", h[h.index("KIT_AT"):h.index("KIT_FRAMES")])]
    c = open(os.path.join(REPO, "third_party/sample4all/sample4all.c")).read(); names = re.findall(r'\{\s*"([A-Z0-9 \-]+)"', c[c.index("sa_presets["):])[:len(at)]; pads = re.findall(r'"([A-Z. ]+)"', c[c.index("sa_pad_names["):c.index(";", c.index("sa_pad_names["))]); k = names.index(name); x, _ = sf.read(os.path.join(os.environ.get("SOUNDS_KITS", os.path.join(REPO,"port/daw4all/kits")), name + ".flac"), always_2d=True); K = {}
    if sum(row[4] for row in hits[at[k][0]:at[k][-1]]) != len(x):
        raise ValueError(f"{name}: SOUNDS_KITS and SOUNDS_KITS_HEADER do not match")
    for p, pad in enumerate(pads):
        for l, t, _, a, n in hits[at[k][p]:at[k][p + 1]]: K.setdefault(pad, {}).setdefault(l, []).append(x[a:a + n])
    return K
# Small fader moves (dB), not new patterns. Keep the RNG, articulations,
# choke points, swing, tempo, slot boundaries and original bus intact.
BALANCE = {
    'ROOM BREAK':      {'SNARE': .27, 'O.HAT': -.28},
    'JUNGLE BREAK':    {'RIDE': -.32, 'SNARE': .21},
    'HIP HOP BREAK':   {'KICK': .19, 'C.HAT': -.34},
    'LO-FI BREAK':     {'RIM': .31, 'SHAKE': -.27},
    'HOUSE TOPS':      {'SHAKE': .23, 'O.HAT': -.32},
    'GARAGE LOOP':     {'RIM': .32, 'C.HAT': -.22},
    'TECHNO TOPS':     {'RIM': .34, 'RIDE': -.30},
    'HARD TECHNO LOOP':{'RIM': .32, 'RIDE': -.33, 'KICK': .13},
    'GABBER LOOP':     {'CLAP': .35, 'O.HAT': -.32},
    'BAILE FUNK LOOP': {'CONGA': .34, 'CLAP': -.23},
    'TRAP HATS':       {'RIM': .31, 'C.HAT': -.21},
    'PERCUSSION LOOP': {'CONGA': .24, 'TAMB': -.30},
    'SYNTHWAVE LOOP':  {'TOM M': .28, 'TOM L': .33, 'C.HAT': -.25},
}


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
        o += q * gain * 10**(BALANCE[I.name].get(pad,0)/20)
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
loops("HIP HOP BREAK", "Dusty, late, heavy", 88, 1, [((D_, "KICK", 1.1), "9..4..8...8....."), ((D_, "SNARE", .95), "....9......29..."), ((D_, "C.HAT", .5), "8.5.7.5.835.75.."), ((D_, "O.HAT", .4), "..............6.")], swing=60, glue=2.8)
loops("LO-FI BREAK", "Soft drums on tape", 78, 1, [((L_, "KICK", 1), "8......5.7......"), ((L_, "RIM", .8), "....7.......8..."), ((L_, "C.HAT", .5), "6.4.6.4.6.4.6.44"), ((L_, "SHAKE", .3), "3535353535353535")], swing=62, fx=lambda x: sos(x, "lp", 8500))
loops("HOUSE TOPS", "Hats, claps and shaker, no kick", 124, 1, [((H_, "O.HAT", .7), "..8...8...8...8."), ((H_, "C.HAT", .5), "6.363.636.363.63"), ((H_, "CLAP", .9), "....8.......8..."), ((H_, "SHAKE", .4), "4353435343534353")], swing=55)
loops("GARAGE LOOP", "Two-step with a skip in it", 132, 1, [((H_, "KICK", 1), "9.........8....."), ((H_, "SNARE", .8), "....8.......8..."), ((H_, "RIM", .5), ".......5.3.....4"), ((H_, "C.HAT", .55), "..75.37..57.6.73"), ((H_, "O.HAT", .45), "..............6.")], swing=62)
loops("TECHNO TOPS", "Hats, ride and rim for a rolling kick, no kick", 136, 1, [((T_, "O.HAT", .7), "..8...8...8...8."), ((T_, "C.HAT", .5), "5474547454745474"), ((T_, "RIDE", .45), "6...6...6...6..."), ((T_, "RIM", .5), "...6..5....6...5"), ((T_, "CLAP", .6), "....7.......7...")])
loops("HARD TECHNO LOOP", "Distorted kick, clanging tops", 150, 1, [(("HARD TECHNO", "KICK", 1.15), "9...9...9...9..."), (("HARD TECHNO", "O.HAT", .5), "..8...8...8...8."), (("HARD TECHNO", "C.HAT", .35), ".5.5.5.5.5.5.5.5"), (("HARD TECHNO", "RIDE", .4), "7.7.7.7.7.7.7.7."), (("HARD TECHNO", "RIM", .4), "...6..6..6..6..6")], glue=2.6)
loops("GABBER LOOP", "Kick on every beat, no mercy", 180, 1, [(("GABBER", "KICK", 1.2), "9...9...9...9.9."), (("GABBER", "O.HAT", .4), "..8...8...8...8."), (("GABBER", "CLAP", .45), "....7.......7...")], glue=2.4)
loops("BAILE FUNK LOOP", "The Rio beat", 130, 1, [(("BAILE FUNK", "KICK", 1.1), "9.....8...8....."), (("BAILE FUNK", "SNARE", .8), "...8..8....8..8."), (("BAILE FUNK", "CONGA", .7), "..5..6..5..6.65."), (("BAILE FUNK", "C.HAT", .35), "6.6.6.6.6.6.6.6."), (("BAILE FUNK", "CLAP", .6), "....7.......7...")], glue=2.6)
loops("TRAP HATS", "Rolling hats and a snare, no kick", 142, 1, [((C_, "C.HAT", .8), "8.6.84rr8.64t.88"), ((C_, "O.HAT", .5), "......6........."), ((C_, "SNARE", .9), "........9......."), ((C_, "RIM", .5), "...5......5..5..")])
loops("PERCUSSION LOOP", "Congas, clave, shaker and tambourine", 122, 1, [(("HAND PERC", "CONGA", 1), "7..46.4.7..47.65"), (("HAND PERC", "TOM L", .8), "..6....5..6....."), (("HAND PERC", "CLAVE", .5), "7..7..7...7.7..."), (("HAND PERC", "SHAKE", .5), "6464646464646464"), (("HAND PERC", "TAMB", .4), "....6.......6...")], swing=53, wet=.08)
loops("SYNTHWAVE LOOP", "Gated snare and big toms", 104, 1, [(("SYNTHWAVE", "KICK", 1.1), "9...9...9...9..."), (("SYNTHWAVE", "SNARE", .95), "....9.......9..."), (("SYNTHWAVE", "C.HAT", .45), "7.5.7.547.547.5."), (("SYNTHWAVE", "TOM M", .6), ".............7.."), (("SYNTHWAVE", "TOM L", .6), "..............77")], wet=.08)

# ---- FX
def shot(I, x, lufs=-16, sec=None): x = stereo(x); x = fade(x[:int(sec * SR)] if sec else x, .3); I.add(x * min(10 ** ((lufs - loud(x, 0, len(x) / SR)) / 20), .96 / np.abs(x).max()), 60)
def white(n, seed): return np.random.default_rng(seed).standard_normal((n, 2)) * .3
@make("NOISE RISER", "FX", "Eight seconds of noise and saws that climb into the drop", MODE=64)
def _(I):
    t = T(8); u = t/8; f = 90*2**(u*4.5)
    stack = sum(osc(f*d,len(t),'saw',k*.3)[:,None]*pan for k,(d,pan) in
                enumerate(((1,[1,.6]),(1.012,[.6,1]),(1.498,[.7,.7]))))
    air = flt(white(len(t),1),340*2**(u*5.1),.58,'bp')
    pulse = np.sin(2*np.pi*np.cumsum(3.5*2**(u*2.3))/SR)
    flutter = 1-.24*u*(1+pulse)
    motor = flt(stack*.17,314*2**(u*5.25),.34)
    motor -= .54*flt(motor,810+2200*u+450*pulse,.62,'bp')
    rise = centered(motor+2.47*air,242) * ((.082+u**1.39)*flutter)[:,None]
    shot(I,room(rise,1.32,.17,6100)[:len(t)])

@make("DOWNLIFTER", "FX", "Five seconds of falling noise after the drop", MODE=64)
def _(I):
    t = T(5.); u = t/5
    gust = flt(white(len(t),2),9500*2**(-u*6),.47)
    wind = flt(gust,347+4210*np.exp(-t/.82),.56,'bp')
    motor = osc(510*2**(-u*4),len(t),'saw')*strike(t,.003,1.19)
    wash = (gust+.61*wind)*((1-u)**1.27*np.minimum(1,t/.002))[:,None]
    shot(I,room(centered(wash,236)+.24*motor[:,None],2.,.25,4900)[:int(5.5*SR)])

@make("IMPACT", "FX", "Low boom, crack and a long hall", MODE=64)
def _(I):
    t = T(5.)
    # An impact has more than a sub tail: the leading fracture, a pitched
    # shell, two wall slaps and the CC0 gong disappearing into a dark hall.
    boom = np.sin(phase(39,t,3.3,.039))*strike(t,.0012,.66)
    skin = np.sin(phase(93,t,2.2,.014))*strike(t,.00046,.19)
    noise = white(len(t),3)
    crack = flt(noise,420+10600*np.exp(-t/.031),.21)*strike(t,.0005,.062)[:,None]
    steel = sum(np.sin(phase(f,t,.083,.008))*strike(t,.0007,d) for f,d in
                ((326,.072),(487,.123),(877,.032),(1430,.045)))
    front = 1.46*crack+(.63*skin+.17*steel)[:,None]
    gong = trim(stereo(load(src('vcsl',r'Gong 1/gong_fff')[0][1])))[:len(t)]
    late = np.zeros_like(front)
    late[:len(gong)] = gong/np.max(abs(gong))*.49
    for when,pan in ((.049,[.27,.15]),(.086,[.08,.195])):
        k = int(SR*when); late[k:] += front[:-k]*pan
    wash = room(front+late,3.87,.36,4650,pre=.023)[:len(t)]
    y = centered(wash,185)+.86*sat(boom,1.58)[:,None]
    shot(I,sos(y,'hp',22),-14)

@make("SUB DROP", "FX", "A sine falling out of the speakers", MODE=64)
def _(I):
    t = T(3.2); p = phase(29,t,4.57,.48)
    weight = np.sin(p)*strike(t,.002,1.54)
    colour = (.18*np.sin(2*p)+.155*np.sin(3*p)+.11*np.sin(5*p))*strike(t,.0014,.71)
    shot(I,sos(sat(weight+colour,1.6),'hp',18)[:,None],-18)

@make("REVERSE CYMBAL", "FX", "A cymbal backwards: two seconds up to the beat", MODE=64)
def _(I):
    x = trim(stereo(load(src('vcsl',r'Suspended Cymbal 1/susCymb1_hit_fff')[0][1])))[:int(2.4*SR)]
    # Feed the forward strike to the room first: reflected air leads into the hit.
    y = fade(reflections(x,.84,.18,8400),.76)[::-1].copy()
    y *= np.linspace(.73,1,len(y))[:,None]
    y[-155:] *= np.linspace(1,0,155)[:,None]
    I.add(y*.8/np.max(abs(y)),60)

@make("CYMBAL SWELL", "FX", "A cymbal rolled louder and louder", MODE=64)
def _(I):
    x = trim(stereo(load(src('vcsl',r'susCymb1_cresc_4s')[0][1])),-50)
    # Let the original roll open up while the reflections recede.
    y = reflections(x,1.5,.16,7600)
    y += .13*sos(x,'hp',5200)*np.minimum(1,np.arange(len(x))/(3.6*SR))[:,None]
    shot(I,y,sec=8)

@make("GONG", "FX", "A large gong", MODE=64)
def _(I):
    x = trim(stereo(load(src('vcsl',r'Gong 1/gong_f\.')[0][1])))[:8*SR]
    bloom = 1-np.exp(-np.arange(len(x))/(.29*SR))
    hall = room(x,2.16,.185,3750,pre=.042)[:len(x)]
    shot(I,centered(x+(hall-x)*bloom[:,None],192),sec=8)

@make("SIREN", "FX", "Rave siren, round and round while the key is held", LOOP=64, RELEASE=60)
def _(I):
    def horn(n,t):
        # Fit the mean pitch and modulate its instantaneous frequency around
        # it. Both cycles close exactly, including the amp and cabinet motion.
        sweep = -np.cos(2*np.pi*t)
        freq = fit(hz(n)*1.32,2.) + .32*hz(n)*sweep
        pulse = osc(freq,len(t),'sq',top=9400)
        edge = osc(freq*2,len(t),'saw',.12,top=8100)
        amp = flt(pulse+.26*edge,1660+2.1*freq+630*sweep,.42)
        return room(sat(amp,1.64)[:,None],.44,.136,3700)[:len(t)]
    held(2.,horn,lambda t: np.minimum(1,t/.003),[48,60,72],I,2.)
    level(I,-15)

@make("LASER", "FX", "Falling zap", MODE=64)
def _(I):
    t = T(.7); p = phase(146,t,51.,.038)
    zap = np.sin(p + .98*np.sin(p*.5)*np.exp(-t/.082))*strike(t,.00047,.119)
    ping = np.sin(phase(817,t,2.48,.026))*strike(t,.00048,.057)
    beam = zap[:,None]+ping[:,None]*[.18,.29]
    k = int(.082*SR); beam[k:] += .23*sos(beam[:-k,::-1],'bp',(500,3900))
    shot(I,room(beam,.61,.17)[:SR])

@make("VINYL NOISE", "FX", "Crackle and rumble under everything, for as long as the key is held", LOOP=64, RELEASE=70)
def _(I):
    rng = np.random.default_rng(9); n = 8 * SR; x = sos(rng.standard_normal((n, 2)), "bp", (500, 5000)) * .006 + sos(rng.standard_normal((n, 1)), "lp", 60) * .05
    for a, k in ((.09, 700), (.35, 60), (.8, 9)):
        for i in rng.integers(0, n - 400, k): m = int(rng.uniform(8, 90)); x[i:i + m] += (np.exp(-np.arange(m) / (m / 5)) * rng.choice((-1, 1)) * a * rng.uniform(.2, 1))[:, None] * rng.uniform(.5, 1, 2)
    # Rotation brings a scuffed patch back under the stylus.
    t = np.arange(n)/SR
    x *= (1+.25*np.cos(2*np.pi*t/1.8)**8)[:,None]
    x += .0024*sos(rng.standard_normal((n,1)),'bp',(180,1200))
    a, b = SR, 7 * SR + SR // 2; x = sos(x, "lp", 8600); I.add(xfade_loop(x, a, b, SR // 2, 0) * .8 / np.abs(x).max(), 60, loop=(a, b)); level(I, -26, 0, 5)
@make("OCEAN", "FX", "Waves out of an ocean drum, going round", LOOP=64, RELEASE=100, ATTACK=70)
def _(I):
    x = trim(stereo(load(src('vcsl',r'OceanDrum_Sus_1')[0][1])),-50)
    b = min(len(x)-100,11*SR); a = int(2.2*SR)
    foam = flt(x,3700+1650*np.sin(2*np.pi*np.arange(len(x))/(5.4*SR)),.18,'hp')
    x = reflections(x+.17*foam,1.31,.127,5400)
    I.add(xfade_loop(x,a,b,2*SR,0),60,loop=(a,b))
    level(I,-18,0,8)

@make("DARK DRONE", "FX", "A low cluster that never sits still", LOOP=64, RELEASE=100, ATTACK=80)
def _(I):
    def rumble(n,t):
        # Eight seconds of common phase. A slow moving fifth, rough bowed edge
        # and a breathing formant bed above a stationary, centred fundamental.
        f = fit(hz(n),8.); u = 2*np.pi*t/8
        p = 2*np.pi*f*t
        floor = (.72+.084*np.sin(u))*np.sin(p) + .27*np.sin(2*p+.33*np.sin(2*u))
        fifth = np.sin(phase(fit(f*1.501,8.),t)+.46*np.sin(3*u))*(.22+.18*np.sin(2*u+.7))
        bowed = spread_saws(f,t,(-12,-5,0,6,11),8.,n,width=.81)
        rasp = flt(bowed,418+2*f+210*np.sin(2*u)+82*np.sin(3*u),.64,'bp')
        breath = flt(bowed,930+316*np.cos(u+.8),.72,'bp')
        sky = sat(1.21*rasp+.63*breath,1.79)
        sky = centered(sos(sky,'hp',188),265,.82)
        return (floor+fifth)[:,None]+sky*(.19+.094*np.sin(3*u+.74))[:,None]
    held(8.,rumble,lambda t: np.minimum(1,t/.017),[36,48,60],I,.4)
    level(I,-17,0,8)
