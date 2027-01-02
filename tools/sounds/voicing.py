# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""Voice the mic signals before loop search, tail fades and per-key loudness matching.
All delays read backwards (silence before note-on). Keep a common room per section.
"""
import numpy as np
from lib import SR, hz, m1, bell, drive, shelf, room, sos, mono, env


def delay(x, seconds):
    pos = np.arange(len(x)) - seconds * SR
    return np.stack([np.interp(pos, np.arange(len(x)), ch, left=0, right=0) for ch in x.T], axis=1)


def reflections(x, size, amount, cutoff=4200):
    # Direct sound stays at the microphone. Make only the wall reflections narrower.
    wet = room(x, size, 1., cutoff, seed=71, pre=.014)[:len(x)] - x
    return x + amount * (.75 * mono(wet) + .25 * wet if x.shape[1] == 2 else mono(wet))


def voice(name, x, n, layer, cents):
    t = np.arange(len(x))[:, None] / SR
    f = hz(n + cents / 100)
    if name in ('HOUSE PIANO', 'CONCERT PIANO') and n in (22, 27):
        # Stretched high partials mask the hammer's true pitch on the lowest A/D#.
        f = hz(n + (-1.05 if n == 22 else -.20))
        low = sos(x,'lp',455,3)
        x = low + (x-low)*(.22+.78*np.exp(-t/.082))
    hard = float(layer > 0)
    def decay(tau): return np.exp(-t / tau)
    def band(a, b, source=x): return sos(source, 'bp', (a, b))
    def mode(ratio, life, amount, bend=0):
        # A sympathetic string or bar mode. Use the recording's own early level,
        # not its peak: a spike from a pick shouldn't excite the whole body.
        if ratio*f > 14500: return 0.
        power = np.mean(m1(x[:round(.08*SR)])**2)
        phase = ratio*f * (t + bend * .009 * (1-decay(.009)))
        return amount * np.sqrt(2*power) * np.sin(2*np.pi*phase) * decay(life) * (1-decay(.001))

    # Piano: let each hammer have its own hardness and falloff. Room and soundboard
    # are relatively louder for the soft layer, never another chorus on the whole bus.
    if name == 'GRAND PIANO':
        y = x + (.13+.18*hard)*band(1600,7200)*decay(.085)
        y += .12*band(130,420)*(1-decay(.045))*decay(.95)
        return reflections(y, .82, .092-.022*hard)
    if name == 'CONCERT PIANO':
        y = sos(x, 'hp', min(50, .44*hz(n)))
        y += (.12+.26*hard)*band(2100,8400)*decay(.049)
        return reflections(y, 1.12, .11, 6000)
    if name == 'HOUSE PIANO':
        # Parallel bright hammer + detuned short double. The bass keys keep the
        # fundamental; the double lives in the mids and ducks before the next chord.
        y = x + .68 * band(1450,7100)*decay(.07)
        double = delay(band(280,5400), .008 + .0024*np.arange(len(x))/SR)
        y += .35*double[:,::-1]*decay(.27) + mode(2.003, .12, .24)
        y = drive(y, 1.6) * (.11+.89*decay(.34))
        return reflections(y, .42, .10, 5100)
    if name == 'UPRIGHT PIANO':
        return x + (.18+.17*hard)*band(620,2700)*decay(.09) + .15*delay(band(220,1450),.013)*decay(.7)
    if name == 'FELT PIANO':
        felt = sos(x, 'lp', max(1600, 1.6*f))
        return reflections(felt + .38*decay(.032)*(x-felt), .74, .14, 2500)
    if name == 'TAPE PIANO':
        return x + .18*delay(band(200,3200), .077)[:,::-1] * (1-.3*decay(.25))
    if name == 'HARPSICHORD':
        return x + .31*band(1800,8700)*decay(.055) - .14*delay(x,.147/f)*decay(.54)
    if name == 'FM PIANO':
        return x + mode(3.007,.36,.13+.10*hard) + (.07+.17*hard)*band(1300,5100)*decay(.13)
    if name == 'FM CLAV':
        # A pluck near the bridge, then felt on the string. Pickup distance moves
        # a harmonic notch with the key. Shorten the glassy tail, not the initial snap.
        pick = x - .62*delay(x,.185/f)
        y = x*.53 + pick*(.95+.26*hard)*decay(.16)
        y += mode(4.01, .037, .30+.25*hard, .065) + .45*band(880,5200)*decay(.05)
        return sos(drive(y,1.48), 'lp', 7900,4) * (.065+.935*decay(.26))

    if name == 'PIPE ORGAN':
        # Keep the 16-foot stop but bring up the 8-foot registration by letting
        # a one-period reflection reinforce integer partials, not half-partials.
        return reflections(x+.29*delay(x,1/f)+.26*band(1140,4200)*decay(.125),1.38,.10)
    if name == 'SOFT PIPE ORGAN':
        return reflections(x+.13*band(300,1250)*(1-decay(.29)),1.54,.16,3000)
    if name == 'ACCORDION':
        beating = .008 + .00024*np.sin(2*np.pi*2.6*t[:,0])
        return x + .11*delay(band(260,4800),beating)*(1-decay(.09)) + .23*band(970,4500)*decay(.045)
    if name == 'HARMONICA':
        return drive(shelf(x,4800,-2.8) + .19*band(730,2650)*(1-decay(.085)),1.45)

    # Bow contact and section depth; one common space, different direct/room ratios.
    strings = { # rosin gain, rosin time, chest frequency, room, stereo side gain
        'VIOLIN SECTION': (.17,.13,750,.115,.94), 'SOLO VIOLIN': (.26,.085,530,.064,1.),
        'CELLO SECTION': (.22,.18,265,.105,.88), 'BOWED BASS': (.36,.12,155,.065,1.),
        'STRING ENSEMBLE': (.12,.21,410,.16,1.08), 'TREMOLO STRINGS': (.29,.27,620,.136,1.04),
        'SHORT STRINGS': (.50,.072,540,.086,.88)}
    if name in strings:
        rosin, tau, body, wet, width = strings[name]
        y = x + (rosin+.09*hard)*band(1850,6500)*decay(tau)
        y = bell(y,body,1.45,.79) + (width-1)*(x-mono(x))
        if name == 'SHORT STRINGS': y *= .42+.58*decay(.18)
        if name == 'TREMOLO STRINGS': y += .13*delay(band(400,2600),.027)[:,::-1]
        return reflections(y, 1.05, wet)
    if name == 'PIZZICATO STRINGS':
        # Finger releases before the section speaks. The snap is detuned only at
        # the very start. Add a little of the bridge and stagger the back desk.
        snap = mode(2.014,.045,.49,.047) + mode(3.02,.024,.35,.075)
        y = x + snap + .68*band(830,4900)*decay(.072)
        y += .22*delay(band(170,2200),.012)[:,::-1]
        return reflections(y*(.24+.76*decay(.21)),.61,.115)

    reeds = { # air/tongue band, transient, resonance Hz/dB, reflection strength
        'TRUMPET': (2100,6700,.24,1200,1.4,.08), 'MUTED TRUMPET': (920,3300,.29,3500,-2.3,.073),
        'TROMBONE': (660,2650,.25,330,1.5,.09), 'FRENCH HORN': (520,2000,.17,710,1.2,.154),
        'BRASS SECTION': (1300,4600,.28,590,1.4,.114), 'SHORT BRASS': (1200,5600,.40,880,1.7,.125),
        'FLUTE': (4100,9500,.30,1750,1.25,.11), 'CLARINET': (1350,4300,.23,770,1.7,.078),
        'OBOE': (950,3150,.21,3150,-1.8,.094), 'TENOR SAX': (850,3500,.27,580,1.65,.071),
        'OCARINA': (1500,6500,.34,2700,-1.25,.155), 'SOLO VOICE': (2700,7800,.14,910,.94,.084),
        'SHORT VOICE': (880,4600,.22,630,1.32,.112)}
    if name in reeds:
        lo, hi, tong, center, boost, wet = reeds[name]
        y = bell(x,center,boost) + band(lo,hi)*(tong+.11*hard)*decay(.095 if name=='FLUTE' else .052)
        if name == 'SHORT BRASS': y *= .55+.45*decay(.16)
        if name == 'BRASS SECTION': y += .15*delay(band(185,3200),.016)
        if name == 'TENOR SAX': y = drive(y,1.38)
        y = reflections(y,.51 if name.startswith('SHORT') else .89,wet)
        if name == 'OCARINA':
            # Smooth breath flutter on the high notes without losing the onset.
            breath = env(y,51)[:,None]
            ratio = np.median(breath[SR//2:SR*2])/breath
            y *= 1+(np.clip(ratio**.32,.66,1.52)-1)*np.minimum(1,t/.4)
        return y
    if name == 'SYNTH CHOIR':
        wash = reflections(x,1.5,.155,4200)
        return mono(wash)*.32 + .68*wash + .15*band(720,2450)*(1-decay(.41))

    if name == 'CLASSICAL GUITAR':
        return reflections(x+.34*band(1500,5600)*decay(.048)+.15*delay(band(116,450),.006),.56,.074)
    if name == 'CLEAN GUITAR':
        return drive(x - .18*delay(x,.135/f)*decay(.52) + .24*band(2200,5900)*decay(.055),1.26)
    if name == 'DISTORTED GUITAR':
        # Resonant closed cabinet, double mic and a parallel pick before the cab.
        # Keep the low strings tight by damping sustained fret noise between notes.
        pre = bell(x,760,2.1,.81) + .33*band(830,3300)*decay(.075)
        cabinet = sos(drive(pre,1.72), 'lp', 5200,4)
        cabinet = bell(bell(cabinet,125,3.6,1.18),3150,-2.65,1.3)
        close = cabinet + .19*delay(cabinet,.00024) + .18*band(200,1440)*decay(.45)
        mic = sos(close,'lp',7050,4) * (.42+.58*decay(.97))
        # Let the upper fizz die ahead of the string, not as a static filter on the pick.
        body = sos(mic,'lp',2330)
        return body + (mic-body)*(.24+.76*np.exp(-np.maximum(t-.38,0)/.63))
    if name == 'HARP':
        return reflections(x + mode(2.002,.43,.11) + .18*band(1500,4600)*decay(.063),1.16,.135)
    if name == 'DAN TRANH':
        # Keep the take's own pressure bend intact. A second bridge ring, a much
        # shorter tang of metal, and sympathetic strings after the pick lets go.
        pick = .48*band(2150,7700)*decay(.055)
        ring = mode(3.012,.125,.16,.047) + mode(5.04,.042,.125,.035)
        bridge = delay(band(560,3720),.014)*(1-decay(.022))*decay(.46)
        return reflections(x + pick + ring + .32*bridge,.61,.074,5700)
    if name == 'KALIMBA':
        return x + mode(5.94,.051,.21) + .29*delay(band(410,3400),.009)*decay(.24)
    if name == 'MARIMBA':
        # Arch-cut bar: first two overtones near 4 and 10. The yarn knock and
        # higher bar modes die well before the resonator tube. Shorter up the rack.
        life = np.interp(n,[41,72,96],[.54,.28,.14])
        bar = mode(4.012,.108,.21+.15*hard) + mode(10.09,.029,.11+.12*hard)
        wood = band(720,4650)*(.25+.29*hard)*decay(.021)
        body = sos(x,'hp',min(.51*f,95)) + bar + wood
        return reflections(body*(.11+.89*decay(life)),.49,.084)
    if name == 'VIBRAPHONE':
        motor = 1 + .065*(1-decay(.15))*np.sin(2*np.pi*4.24*t)
        return reflections((x+mode(4.005,.31,.12+.08*hard))*motor,.84,.10)
    if name == 'XYLOPHONE':
        return (x + mode(3.015,.058,.24+.13*hard) + .23*band(2400,7800)*decay(.022))*(.38+.62*decay(.21))
    if name == 'GLOCKENSPIEL':
        return reflections(x + mode(2.762,.156,.085+.056*hard),.73,.083,7100)
    if name == 'HAND CHIMES':
        return reflections(x + mode(1.003,.96,.117) + .16*band(1800,6400)*decay(.062),1.14,.108)
    if name == 'BALAFON':
        buzz = drive(band(410,2950),3.1)
        return x + .26*buzz*decay(.145) + mode(3.04,.05,.15+.14*hard)
    if name == 'HANDPAN':
        return reflections(x + mode(2.005,.36,.13)+mode(3.012,.24,.092),1.29,.123)
    if name == 'FINGER BASS':
        return drive(x + .52*band(410,2800)*decay(.072),1.77)*(.34+.66*decay(1.31))
    if name == 'UPRIGHT BASS':
        y = x+.48*band(220,1450)*decay(.108)+mode(3.006,.17,.23,.024)
        return drive(y,1.51)*(.45+.55*decay(.86))
    if name == 'FM BASS':
        y = x + .36*delay(x,1/f)*(1-decay(.021)) + .53*band(520,3250)*decay(.059)
        return drive(y+mode(4.,.061,.25),1.42)*(.25+.75*decay(.49))
    raise KeyError('missing recorded voice: '+name)
