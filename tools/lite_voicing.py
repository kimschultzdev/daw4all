# daw4all -- Copyright (C) 2026 Kim Schultz, GPL-3.0-or-later
"""1.3.5 LITE patch notes. Compiled to channel defaults, not DSP. No extra voices.
Rows specify attack, decay, sustain %, release, and initial filter frequency.
Keep old JSON, category order and oscillator identities; projects store their own tp.
"""
from copy import deepcopy
SHAPE={
    'INIT':(2,540,87,115,18000), 'SUPERSAW':(4,790,77,259,8700),
    'DREAM BRASS':(39,790,73,344,410), 'FUTURE CHORD':(2,580,51,240,545),
    'ORGAN':(3,154,93,49,6900), 'GLASS BELL':(2,1700,0,930,15100),
    'WOBBLE':(2,450,89,71,475), 'SWEEP':(127,1350,83,643,7300),
    'PWM SYNTH':(5,822,75,232,1960), 'DETUNE STAB':(1,283,6,87,680),
    'GATED SYNTH':(2,704,85,105,3100), 'HOOVER SAW':(4,601,78,142,4800),
    'SYNC SWEEP':(3,683,69,185,6400), 'HARMONIC SWEEP':(77,1330,86,650,8010),
    'FOLD SYNTH':(2,622,61,183,2780), 'FIFTH STACK':(2,713,63,226,1770),
    'SINE SUB':(3,850,97,48,1570), 'REESE':(3,710,82,63,1370),
    'SYNTHWAVE BASS':(2,409,55,61,766), 'HOUSE BASS':(2,295,33,46,981),
    'ACID':(1,309,43,33,349), 'GROWL':(2,507,74,49,1850),
    'PLUCK BASS':(1,170,6,23,479), 'DRIVE BASS':(2,404,62,52,1250),
    '808 LONG':(2,1740,0,172,2820), 'RUMBLE':(3,540,79,68,391),
    'FM BASS':(1,358,46,47,6900), 'HARD BASS':(1,251,32,33,1190),
    'DONK':(1,206,0,47,7100), 'NEURO BASS':(2,644,83,54,1010),
    'RUBBER BASS':(2,395,27,57,960), 'REED BASS':(2,347,36,55,1150),
    'E.PIANO':(2,1820,2,319,2930), 'LOFI KEYS':(4,1540,9,313,1280),
    'CLAV':(1,383,0,33,1040), 'ORGAN KEYS':(2,193,89,58,4810),
    'BELL KEYS':(2,1960,0,848,14600), 'SOFT KEYS':(8,1530,19,382,1390),
    'FUTURE KEYS':(2,747,21,244,724), 'GLASS KEYS':(2,1410,0,617,7650),
    'DUB CHORD':(2,472,5,254,555), 'CHIP KEYS':(2,326,37,30,14500),
    'TREMOLO KEYS':(3,1590,14,367,2280), 'HARD STAB':(1,226,5,65,843),
    'HARPSICHORD':(1,923,0,72,319), 'VIBRAPHONE':(2,1960,0,682,15400),
    'TOY PIANO':(1,561,0,181,356), 'HOUSE PIANO':(1,1160,3,151,2080),
    'WARM PAD':(303,1910,79,1080,796), 'STRINGS':(133,1390,81,607,3020),
    'GLASS PAD':(412,1730,77,1420,5950), 'DARK DRONE':(531,2310,89,1730,295),
    'SWEEP PAD':(348,1790,83,1260,4910), 'CHOIR':(216,1610,82,823,4030),
    'SHIMMER':(436,2100,79,1540,515), 'AIR PAD':(451,1990,79,1390,1380),
    'SLOW SWEEP PAD':(292,1740,86,1380,320), 'TAPE PAD':(288,1720,78,1030,1100),
    'FORMANT DRIFT':(434,1900,82,1300,3470), 'INDUSTRIAL PAD':(161,1770,86,677,1250),
    'PHASER PAD':(297,1690,83,1040,1020), 'OCTAVE PAD':(245,1730,79,981,1190),
    'FM PAD':(371,1750,78,1110,4820), 'REVERSE PAD':(1850,729,0,275,402),
    'SAW LEAD':(2,610,73,115,3090), 'SQUARE LEAD':(2,522,76,82,3290),
    'SYNC LEAD':(3,653,72,110,5930), 'SUPERSAW LEAD':(4,707,81,163,7510),
    'SINE LEAD':(6,809,88,134,4530), 'VIBRATO LEAD':(13,659,82,129,2700),
    'ACID LEAD':(1,415,55,42,475), 'OCTAVE LEAD':(2,573,74,104,3450),
    'FUNK LEAD':(1,331,43,54,1730), 'PWM LEAD':(3,606,79,123,3810),
    'WHISTLE LEAD':(16,608,89,121,6400), 'SCREECH':(2,406,62,56,1680),
    'FLUTE LEAD':(22,415,82,112,3060), 'FOLD LEAD':(3,626,75,96,4600),
    'VOWEL LEAD':(4,672,81,106,4730), 'FM LEAD':(2,535,71,93,6350),
    'SINE PLUCK':(2,553,0,294,14500), 'NYLON':(2,936,0,219,780),
    'BELL PLUCK':(2,1180,0,576,15100), 'KOTO':(1,715,0,235,940),
    'MUTED PLUCK':(1,177,0,65,414), 'MARIMBA':(2,481,0,188,4340),
    'FUTURE PLUCK':(2,493,1,229,504), 'DIGITAL':(1,466,0,202,1880),
    'TECHNO PLUCK':(1,289,2,118,447), 'CHIP PLUCK':(1,212,0,71,14300),
    'WOOD PLUCK':(1,292,0,124,3020), 'METAL PLUCK':(1,360,0,151,2120),
    'TRANCE PLUCK':(2,347,2,152,843), 'FM PLUCK':(1,442,0,196,13500),
    'KALIMBA':(2,791,0,298,5860), 'HARP':(2,1370,0,605,1230),
}
# Attack brightness and body do not have to decay together. Values in this table
# override the shared macros, not the stored song data.
ACCENT={
    'PLUCK BASS':dict(filter_env=[1,78,0,26],sub=6,drive=37),
    'HOUSE BASS':dict(filter_env=[2,132,4,58],drive=29,sub=9),
    'ACID':dict(filter_env=[1,125,0,47],drive=51,glide=31),
    'ACID LEAD':dict(filter_env=[1,153,0,55],glide=28),
    'HARD BASS':dict(filter_env=[1,68,5,33],drive=78,pitch_env=24,detune=7),
    'HARD STAB':dict(filter_env=[1,86,2,71],drive=64,detune=33,width=71),
    'DETUNE STAB':dict(filter_env=[1,121,0,79],detune=32,width=71),
    'DUB CHORD':dict(filter_env=[3,173,0,277],detune=19,width=72,chorus=15,noise=2.3,drive=26),
    'HOUSE PIANO':dict(filter_env=[1,215,5,138],pitch_env=2,detune=6,width=58,drive=16),
    'TECHNO PLUCK':dict(filter_env=[1,88,0,70],drive=38,detune=11,width=38),
    'TRANCE PLUCK':dict(filter_env=[2,117,1,88],width=71,detune=24),
    'RUMBLE':dict(noise=8.2,drive=68), 'SINE SUB':dict(glide=11,drive=18),
    'REESE':dict(width=26,detune=25), 'NEURO BASS':dict(width=19),
    'HOOVER SAW':dict(detune=41,width=78), 'SCREECH':dict(filter_env=[1,121,9,48]),
    'CHIP PLUCK':dict(drive=9), 'FUTURE PLUCK':dict(filter_env=[2,146,0,124]),
}
def selection(bank,item):
    p=deepcopy(item);n=p['name'];a,d,s,r,hz=SHAPE[n]
    p['amp']=[a,d,s,r]; f=p['filter'];f['cutoff']=hz
    if f.get('env'):
        if bank in ('PLUCK','KEYS'):f['vel']=min(65,f.get('vel',30)+7)
        if bank=='BASS':f['vel']=min(46,f.get('vel',30))
    if bank=='PAD':
        if 'width' in p:p['width']=min(p['width'],82)
        if 'chorus' in p:p['chorus']=round(.8*p['chorus'])
    if bank=='BASS' and 'width' in p:p['width']=min(p['width'],28)
    p.update(ACCENT.get(n,{}))
    if n=='RUMBLE':p['lfo1'].update(step='1/4',amount=63)
    if n=='DUB CHORD':f.update(res=32,env=32)
    if n=='ACID':f.update(res=71,env=52)
    if n=='PLUCK BASS':f.update(res=17,env=52,vel=32)
    if n=='TECHNO PLUCK':p['osc2'].update(level=8.1)
    if n=='HOOVER SAW':p['pitch_env']=18
    # These already voice intervals internally. Match a single key, not an extra triad.
    gain={'HARD STAB':1.56,'DUB CHORD':1.45,'DETUNE STAB':1.27,'FUTURE CHORD':1.32}.get(n)
    if gain:
        for o in ('osc1','osc2'):
            if o in p:p[o]['level']=round(p[o]['level']*gain,2)
    return p