# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""recorded.py : the instruments made from recordings. Every source is CC0-1.0 (public domain); SOURCES says which.

T[name] = (category, where from, files wanted, description, how to build it)"""
import re
from lib import *
SOURCES = {                                    # short name: (GitHub repository, who made it)
    "vsco": ("sgossner/VSCO-2-CE", "Versilian Studios: VSCO 2 Community Edition"), "vcsl": ("sgossner/VCSL", "Versilian Community Sample Library"),
    "bassyr": ("freepats/electric-bass-YR", "FreePats: Electric Bass YR"), "guitar": ("freepats/spanish-classical-guitar", "FreePats: Spanish Classical Guitar"),
    "clean": ("freepats/electric-guitar-FSBS-direct", "FreePats: Electric Guitar FSBS"), "dist": ("freepats/electric-guitar-FSBS-dist1", "FreePats: Electric Guitar FSBS, distortion"),
    "lately": ("freepats/lately-bass", "FreePats: Lately Bass"), "accordion": ("freepats/button-accordion-HN", "FreePats: Button Accordion HN"), "hang": ("freepats/hang-D-minor", "FreePats: Hang in D minor"),
    "padchoir": ("freepats/synth-pad-choir", "FreePats: Synth Pad Choir"), "vocal": ("sfzinstruments/legato_vocal_tutorial", "sfzinstruments: legato vocal tutorial"),
    "orks": ("sfzinstruments/karoryfer.272-merry-orks", "Karoryfer Samples: 272 Merry Orks") }
def dies(low, high): return lambda n: float(np.interp(n, [30, 96], [low, high]))        # how long a note rings, low keys to high keys

def bright(x, n, l): x = shelf(bell(sos(x, "hp", 90), 320, -3, .8), 3200, 5); return comp(x, -26, 3.5, 6, 120)
def felt(x, n, l): x = sos(sos(x, "lp", 2600, 2), "lp", 5200, 1); k = int(.009 * SR); x = x.copy(); x[:k] *= np.linspace(.15, 1, k)[:, None]; return shelf(x, 220, 2, False)
def tape(x, n, l):
    t = np.arange(len(x)); rng = np.random.default_rng(n); w = 9 * np.sin(2 * np.pi * .7 * t / SR + n) + 1.6 * np.sin(2 * np.pi * 6.3 * t / SR); at = np.clip(t + w - w[0], 0, len(x) - 1); y = np.stack([np.interp(at, t, x[:, c]) for c in range(x.shape[1])], axis=1)
    y = drive(sos(sos(y, "lp", 6500), "hp", 110), 2.2); return y + sos(rng.standard_normal(y.shape), "bp", (400, 6000)) * np.abs(y).max() * .0022
def dark(f): return lambda x, n, l: sos(x, "lp", f)
def hp(f): return lambda x, n, l: sos(x, "hp", f)

# the key that shows an instrument at its best: the menu and the page play it. Without one it is C4, for a bass C2
HOME = {"VIOLIN SECTION": 74, "CELLO SECTION": 50, "SOLO VIOLIN": 74, "BOWED BASS": 38, "TRUMPET": 67, "MUTED TRUMPET": 67, "TROMBONE": 55, "FRENCH HORN": 53, "FLUTE": 76, "CLARINET": 67, "OBOE": 72, "TENOR SAX": 57, "OCARINA": 76,
        "CLASSICAL GUITAR": 57, "CLEAN GUITAR": 57, "DISTORTED GUITAR": 52, "HARP": 67, "DAN TRANH": 62, "KALIMBA": 67, "MARIMBA": 65, "VIBRAPHONE": 69, "XYLOPHONE": 84, "GLOCKENSPIEL": 91, "HAND CHIMES": 72, "BALAFON": 65, "HANDPAN": 62, "HARMONICA": 72, "ACCORDION": 65}
T = {}
def ins(name, cat, src, want, info, **k): T[name] = (cat, src, want, info, k)
A = r"[A-G][#b]?-?\d"
# ---- PIANO
ins("GRAND PIANO", "PIANO", "vcsl", r"Steinway B/Sus/JHPiano_Sus_Close_.*_vl[24]_rr1", "Steinway grand, close microphones, two strengths of touch", layers=("_vl2", "_vl4"), secs=dies(6, 1.8), step=5, ch=2, p=sets(RELEASE=62))
ins("CONCERT PIANO", "PIANO", "vcsl", r"Grand Piano, Kawai/Sustains/GPiano_sus_.*_v[24]_rr1", "Kawai grand from the player's seat: brighter than GRAND PIANO", layers=("_v2", "_v4"), secs=dies(6, 1.8), step=5, ch=2, p=sets(RELEASE=62))
ins("HOUSE PIANO", "PIANO", "vcsl", r"Grand Piano, Kawai/Sustains/GPiano_sus_.*_v4_rr1", "Compressed bright grand for chord stabs in house and rave", secs=dies(2.6, 1.2), step=5, ch=2, fx=bright, p=sets(RELEASE=48), level=-18)
ins("UPRIGHT PIANO", "PIANO", "vsco", r"Keys/Upright Nr1/UR1_.*_(pp|f)_RR1", "Upright piano, soft and hard touch", layers=("_pp_", "_f_"), secs=dies(5, 1.6), step=5, ch=2, p=sets(RELEASE=60))
ins("FELT PIANO", "PIANO", "vsco", r"Keys/Upright Nr1/UR1_.*_(pp)_RR1", "Soft upright through felt, for ambient and lo-fi", secs=dies(4.5, 1.6), step=5, ch=2, fx=felt, p=sets(RELEASE=70))
ins("TAPE PIANO", "PIANO", "vsco", r"Keys/Upright Nr1/UR1_.*_(mf)_RR", "Upright on worn tape: pitch wobble, hiss, no highs", secs=dies(3.6, 1.4), step=5, ch=2, fx=tape, p=sets(RELEASE=64))
ins("HARPSICHORD", "PIANO", "vcsl", r"Harpsichord, French/Sustains/Harpsi2_Normal_.*_rr1", "French harpsichord", secs=dies(3.6, 1.2), step=5, p=sets(RELEASE=40))
ins("FM PIANO", "PIANO", "vcsl", r"TX81Z/FM Piano/FMPiano_.*_vl[13]", "Yamaha TX81Z electric piano, two strengths", layers=("_vl1", "_vl3"), oct=0, lo=24, secs=dies(4, 1.6), step=5, p=sets(RELEASE=56))
ins("FM CLAV", "PIANO", "vcsl", r"TX81Z/Clavisynth/Clavisynth_.*_vl[13]", "Yamaha TX81Z clavinet: short, percussive", layers=("_vl1", "_vl3"), secs=dies(2.4, 1), step=5, p=sets(RELEASE=36))
# ---- ORGAN
ins("PIPE ORGAN", "ORGAN", "vcsl", r"Pipe Organ/Loud/Rode_Man3Open_", "Church organ, open stops", held=(.6, 3.4), step=5, ch=2, p=sets(RELEASE=70))
ins("SOFT PIPE ORGAN", "ORGAN", "vcsl", r"Pipe Organ/Quiet/NT5_Man3Quiet_.*_rr1", "Church organ, quiet stops", held=(.6, 3.4), step=5, ch=2, p=sets(RELEASE=70))
ins("ACCORDION", "ORGAN", "accordion", r"Button Accordion HN [A-G]", "Button accordion", oct=-12, held=(.4, 3), step=4, p=sets(RELEASE=44, ATTACK=20), rx=re.compile(r"HN ([A-G]#?)(\d)"))
ins("HARMONICA", "ORGAN", "vcsl", r"Super64/Sustains/Vib/", "Chromatic harmonica with vibrato", held=(.4, 3), step=3, p=sets(RELEASE=44))
# ---- STRINGS
CEL, VLA, VLN = r"Cello Section/{}/", r"Viola Section/{}/", r"Violin Section/{}/"
ins("VIOLIN SECTION", "STRINGS", "vsco", r"Violin Section/susVib/VlnEns_susVib_.*_v[12]", "Violins with vibrato, two strengths of bow", layers=("_v1", "_v2"), held=(.7, 4), step=4, ch=2, p=sets(ATTACK=30, RELEASE=78))
ins("CELLO SECTION", "STRINGS", "vsco", r"Cello Section/susvib/susvib_.*_v[13]", "Cellos with vibrato, two strengths of bow", layers=("_v1", "_v3"), held=(.7, 4), step=4, ch=2, p=sets(ATTACK=30, RELEASE=78))
ins("SOLO VIOLIN", "STRINGS", "vsco", r"Solo Violin/Arco Vib/LLVln_ArcoVib_.*_[fp]\.", "One violin with vibrato", layers=("_p", "_f"), held=(.6, 3.5), step=4, p=sets(RELEASE=60))
ins("BOWED BASS", "STRINGS", "vsco", r"Solo Contrabass/SusVib/BKCtbss_SusVib_.*_v[13]", "Double bass with the bow", layers=("_v1", "_v3"), held=(.7, 4), step=4, p=sets(RELEASE=66))
# ---- BRASS
ins("TRUMPET", "BRASS", "vsco", r"Brass/Trumpet/sus/Sum_SHTrumpet_sus_.*_v[13]", "Trumpet, soft and loud", layers=("_v1", "_v3"), held=(.4, 3), step=4, p=sets(RELEASE=50))
ins("MUTED TRUMPET", "BRASS", "vsco", r"Brass/Trumpet/harmonM-sus/.*_v[13]", "Trumpet with a Harmon mute", layers=("_v1", "_v3"), held=(.4, 3), step=4, p=sets(RELEASE=50))
ins("TROMBONE", "BRASS", "vsco", r"Brass/Tenor Trombone/sus/tenortbn_sus_.*_v[12]_1", "Tenor trombone, soft and loud", layers=("_v1", "_v2"), held=(.4, 3), step=4, p=sets(RELEASE=50))
ins("FRENCH HORN", "BRASS", "vsco", r"Brass/F Horn/sus/MOHorn_sus_.*_v[13]_1", "French horn, soft and loud", layers=("_v1", "_v3"), held=(.4, 3), step=4, p=sets(RELEASE=60))
# ---- WINDS
ins("FLUTE", "WINDS", "vsco", r"Woodwinds/Flute/susvib/LDFlute_susvib_.*_v1_1", "Flute with vibrato", held=(.5, 3.2), step=4, p=sets(RELEASE=54))
ins("CLARINET", "WINDS", "vsco", r"Woodwinds/Clarinet/susLong/DCClar_susLong_.*_v[13]_rr1", "Clarinet, soft and loud", fx=lambda x, n, l: trim(x, -16, .012), hi=87, layers=("_v1", "_v3"), held=(.5, 3.2), step=4, p=sets(RELEASE=50))
ins("OBOE", "WINDS", "vsco", r"Woodwinds/Oboe/Vib/Oboe_Vib_.*_v[13]", "Oboe with vibrato, soft and loud", layers=("_v1", "_v3"), held=(.5, 3.2), step=4, p=sets(RELEASE=50))
ins("TENOR SAX", "WINDS", "vcsl", r"Tenor Saxophone/Non-Vibrato/BrettTenor_NV_Main_.*_vl[23]_rr1", "Tenor saxophone, soft and loud", layers=("_vl2", "_vl3"), held=(.4, 3), step=4, p=sets(RELEASE=48))
ins("OCARINA", "WINDS", "vcsl", r"Ocarina, Typical/Sustains/SusVib/", "Clay ocarina: nearly a pure tone", held=(.5, 3), step=3, p=sets(RELEASE=54))
# ---- GUITAR
GTR = re.compile(r"(?:^|/)([A-G]#?)(\d)_s")
ins("CLASSICAL GUITAR", "GUITAR", "guitar", r"samples/[A-G]", "Nylon strings, fingers", lo=38, secs=dies(4.5, 1.8), step=4, p=sets(RELEASE=52))
ins("CLEAN GUITAR", "GUITAR", "clean", r"samples/bridge/[A-G]#?\d_s\d_01", "Electric guitar straight from the pickup", secs=dies(5, 2), step=4, p=sets(RELEASE=46), rx=GTR)
ins("DISTORTED GUITAR", "GUITAR", "dist", r"samples/bridge/[A-G]#?\d_s\d_01", "Electric guitar through distortion", secs=dies(5, 2.4), step=4, p=sets(RELEASE=40), rx=GTR, fx=hp(70))
ins("HARP", "GUITAR", "vcsl", r"Concert Harp/KSHarp_.*_(mf1|f1)", "Concert harp", secs=dies(4.5, 1.8), step=4, ch=2, p=sets(RELEASE=74))
ins("DAN TRANH", "GUITAR", "vcsl", r"Dan Tranh/Normal/.*_f_1", "Vietnamese zither", secs=dies(3.6, 1.8), step=3, p=sets(RELEASE=64))
ins("KALIMBA", "GUITAR", "vcsl", r"Kalimba, Tanzania/.*", "Thumb piano from Tanzania", fx=lambda x, n, l: trim(x, -18, .003), lo=48, hi=90, secs=dies(2.6, 1.4), step=3, p=sets(RELEASE=60))
# ---- MALLETS
ins("MARIMBA", "MALLETS", "vcsl", r"Struck Idiophones/Marimba/Marimba_hit_Outrigger_.*_(soft|loud)_01", "Marimba, soft and hard strokes", layers=("_soft_", "_loud_"), secs=dies(2.6, .9), step=4, ch=2, p=sets(RELEASE=66))
ins("VIBRAPHONE", "MALLETS", "vcsl", r"Vibraphone/Soft Mallets/Vibes_soft_.*_v[12]_rr", "Vibraphone, soft mallets, two strengths", layers=("_v1", "_v2"), secs=dies(4.5, 2.4), step=4, ch=2, p=sets(RELEASE=78))
ins("XYLOPHONE", "MALLETS", "vcsl", r"Xylophone/Medium Mallets/.*_(ff|pp)_01", "Xylophone, soft and hard strokes", layers=("_pp_", "_ff_"), secs=dies(1.6, .8), step=4, p=sets(RELEASE=60))
ins("GLOCKENSPIEL", "MALLETS", "vcsl", r"Struck Idiophones/Glockenspiel/glock_(soft|loud)_", "Glockenspiel: small steel bars", layers=("_soft_", "_loud_"), secs=2.6, step=4, ch=2, p=sets(RELEASE=80))
ins("HAND CHIMES", "MALLETS", "vcsl", r"Hand Chimes/sus_.*_r01_main", "Tuned aluminium tubes: round and pure", secs=dies(4, 2.4), step=4, ch=2, p=sets(RELEASE=88))
ins("BALAFON", "MALLETS", "vcsl", r"Balafon/Traditional Mallet/.*_vl[13]_rr1", "West African xylophone, buzzing gourds", layers=("_vl1", "_vl3"), secs=1.8, step=3, p=sets(RELEASE=60))
ins("HANDPAN", "MALLETS", "hang", r"samples/[A-G]b?\d_0", "Hang tuned in D minor", secs=3.2, step=1, ch=2, p=sets(RELEASE=80))
# ---- BASS
ins("FINGER BASS", "BASS", "bassyr", r"samples/finger/", "Electric bass, fingers", notes=dict(zip("E F F# G G# A A# B C C# D D#".split(), range(28, 40))), oct=0, secs=dies(4, 2.5), step=3, p=sets(RELEASE=36), spread=(0, 127))
ins("UPRIGHT BASS", "BASS", "vsco", r"Solo Contrabass/Pizz/BKCtbss_Pizz_.*_v1_rr1", "Double bass, plucked", secs=dies(3, 1.6), step=3, p=sets(RELEASE=42))
ins("FM BASS", "BASS", "lately", r"samples/", "The FM bass of late eighties house and pop", secs=dies(3, 1.6), step=3, p=sets(RELEASE=36))
# ---- VOICE
ins("SYNTH CHOIR", "VOICE", "padchoir", r"samples/", "Synthetic choir pad", held=(.8, 4.5), step=4, ch=2, p=sets(ATTACK=50, RELEASE=90), xf=.3)

# ---- one keyboard from several sections: (section's files, lowest and highest root it gives)
SPLIT = {
    "STRING ENSEMBLE": ("STRINGS", "Cellos, violas and violins over the whole keyboard", dict(held=(.7, 4), step=4, ch=2, p=sets(ATTACK=40, RELEASE=84)),
        [("vsco", r"Cello Section/susvib/susvib_.*_v3", 0, 55), ("vsco", r"Viola Section/susvib/ViolaEns_susvib_.*_v2", 56, 69), ("vsco", r"Violin Section/susVib/VlnEns_susVib_.*_v2", 70, 127)]),
    "TREMOLO STRINGS": ("STRINGS", "The string section trembling: tension, build-ups", dict(held=(.7, 4), step=4, ch=2, p=sets(ATTACK=30, RELEASE=78)),
        [("vsco", r"Cello Section/trem/.*_v[23]", 0, 55), ("vsco", r"Viola Section/trem/.*_v2", 56, 69), ("vsco", r"Violin Section/Trem/.*_v2", 70, 127)]),
    "SHORT STRINGS": ("STRINGS", "The string section, short bouncing bow", dict(secs=1.1, step=4, ch=2, p=sets(RELEASE=70)),
        [("vsco", r"Cello Section/spic/spic_.*_v2_RR1", 0, 55), ("vsco", r"Viola Section/spic/.*_v2_rr1", 56, 69), ("vsco", r"Violin Section/Spic/.*_v2_rr1", 70, 127)]),
    "PIZZICATO STRINGS": ("STRINGS", "The string section plucked", dict(secs=1.4, step=4, ch=2, p=sets(RELEASE=72)),
        [("vsco", r"Cello Section/pizzT/pizzT_.*_v2_RR1", 0, 55), ("vsco", r"Viola Section/pizz/.*_v2_rr1", 56, 69), ("vsco", r"Violin Section/Pizz/.*_v2_rr1", 70, 127)]),
    "BRASS SECTION": ("BRASS", "Trombones below, trumpets above, held", dict(held=(.4, 3), step=4, ch=1, p=sets(RELEASE=52)),
        [("vsco", r"Brass/Tuba/sus/Tuba3_sus_.*_v3_rr1", 0, 42), ("vsco", r"Brass/Tenor Trombone/sus/tenortbn_sus_.*_v2_1", 43, 59), ("vsco", r"Brass/Trumpet/sus/Sum_SHTrumpet_sus_.*_v3", 60, 127)]),
    "SHORT BRASS": ("BRASS", "Trombones and trumpets, short hits", dict(secs=1., step=4, ch=1, p=sets(RELEASE=56)),
        [("vsco", r"Brass/Tuba/stac/Tuba3_stac_.*_v2_rr1", 0, 42), ("vsco", r"Brass/Tenor Trombone/stac/tenortbn_stac_.*_v3_rr1", 43, 59), ("vsco", r"Brass/Trumpet/stac/Sum_SHTrumpet_stac_.*_v3_rr1", 60, 127)]) }
# files that made.py and sample4all's kits cut up themselves
EXTRA = [("vocal", r"vowel_short/a/.*_rr1"), ("vocal", r"[Ss]ustain|vowel_long|legato_a|vowel_sus"), ("orks", r"misc/|predrop/(all_right|are_you_ready)\."), ("vocal", r"vowel_short/a/.*_rr2"), ("vcsl", r"Gong 1/"), ("vcsl", r"Suspended Cymbal 1/susCymb1_(cresc|hit_f|hit_fff|bow)"), ("vcsl", r"Siren/"), ("vcsl", r"Bell Tree/Stroke"),
         ("vcsl", r"Ocean Drum/"), ("vcsl", r"Timpani 1/Hit/"), ("vcsl", r"Struck Idiophones/(Anvil|Agogo Bells|Cowbells|Guiro|Cabasa|Cajon|Claves|Woodblock|Slapstick|Ratchet|Sleigh Bells|Vibraslap.*|Finger Cymbals|Brake Drum)/"),
         ("vcsl", r"Struck Membranophones/(Bongos|Conga|Darbuka|Frame Drum|Tom 1/Stick|Tom 2/Stick|Snare Drum, Rope Tension/Low|Bass Drum 1)/")]
