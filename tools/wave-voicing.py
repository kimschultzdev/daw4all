#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz, GPL-3.0-or-later
"""Make the new-selection layer. Factory sources and the 8 performance controls stay intact.
Times are ms (Vital stores fourth roots of seconds); cutoff is a MIDI pitch. A zero
cutoff in this table leaves a bypassed filter alone. No new FX or unison voices.
"""
from pathlib import Path
import json,sys
ROOT=Path(__file__).resolve().parents[1]
PATCH={}
def voice(name,a,d,s,r,vel,cut=0,res=0,*,sweep=0,edge=0,**settings):
    assert name not in PATCH
    time=lambda ms:round((ms*.001)**.25,7)
    q=dict(env_1_attack=time(a),env_1_decay=time(d),env_1_sustain=s,env_1_release=time(r),velocity_track=vel)
    if cut:q.update(filter_1_cutoff=cut,filter_1_resonance=res)
    if sweep:q.update(env_2_decay=time(sweep))
    if edge:q.update(filter_1_drive=edge)
    PATCH[name]={**q,**settings}

# 16ths: defined leading edges, bass tail finishes before the next kick. Don't
# randomize the pitch transient. Keep the organ's octave and fifth above the root.
voice('ROLLING BASS',1,151,.17,19,.43,61,.23,sweep=71,edge=4.3,osc_2_level=.47,modulation_5_amount=.314,modulation_6_amount=.065,distortion_drive=7.5,distortion_mix=.72,env_1_decay_power=-1.2)
voice('HARD ACID',1,267,.38,28,.48,70,.82,sweep=129,edge=6.2,osc_2_level=.21,modulation_5_amount=.4,modulation_6_amount=.117,distortion_drive=13,distortion_mix=.78)
voice('ACID LINE',1.3,309,.42,33,.42,60,.76,sweep=161,edge=3.5,modulation_5_amount=.37,distortion_drive=11,distortion_mix=.79)
voice('RUMBLE BASS',2,630,.84,66,.34,71,.17,osc_1_wave_frame=114,osc_2_level=.58,distortion_drive=11.5,distortion_mix=.68)
voice('REVERSE BASS',1,470,.94,30,.38,69,.23,edge=5,osc_2_level=.51,distortion_drive=12,distortion_mix=.81)
voice('FM HOUSE BASS',1.8,376,.37,49,.57,91,.12,sweep=108,osc_1_wave_frame=40,osc_2_level=.48,modulation_5_amount=.33,distortion_drive=4.2)
voice('HOUSE ORGAN BASS',2.2,274,.31,46,.55,102,.14,osc_2_level=.46,osc_3_level=.245)
voice('808 BOOM',1.4,1610,0,156,.36,distortion_drive=10.5,distortion_mix=.69,env_1_decay_power=-1.15)
voice('808 FOLD',1.2,2150,0,86,.45,86,.11,osc_2_level=.54,distortion_mix=.76)
voice('808 GLIDE',1,2450,0,98,.52,94,.13,sweep=49,distortion_drive=20,distortion_mix=.64)
voice('DONK',.8,174,.028,41,.53,69,.62,edge=3.2)
voice('CHIP TRIANGLE BASS',1.3,333,.77,24,.4,104,.07,distortion_drive=7)
voice('FM GROWL',1.5,432,.74,43,.46,87,.32,distortion_drive=10.5)
voice('FORMANT BASS',1.7,366,.77,47,.5,64,.42,osc_2_level=.49,distortion_mix=.78)
voice('LADDER BASS',1.8,375,.63,40,.52,68,.32,edge=4,osc_2_level=.37,osc_2_transpose=0,osc_2_tune=.035)
voice('LOW BRASS SWELL',11,1710,.72,223,.54,54,.18,osc_1_unison_detune=1.1,distortion_drive=5.5)
voice('NEURO BASS',1.4,470,.75,39,.45,81,.38,osc_2_level=.56,distortion_drive=11)
voice('OUTRUN BASS',1.8,386,.58,47,.48,66,.22,osc_2_level=.48,edge=3.5)
voice('REESE BASS',3,710,.81,57,.39,86,.21,osc_1_unison_detune=1.34,osc_2_unison_detune=2.56,osc_2_level=.57,distortion_drive=8.5,distortion_mix=.76)
voice('SUB BASS',2.8,900,.95,49,.39,84,.09,osc_1_wave_frame=49,distortion_drive=7.5,distortion_mix=.61)
voice('WOBBLE',2,404,.79,73,.41,64,.48,distortion_drive=11,distortion_mix=.75)

# Printed chords should play on ONE finger. Clear the bottom octave for the kick;
# separate pitched noise, the main stab and the delayed answer in time.
voice('GABBER STAB',.8,219,.055,54,.46,81,.24,sweep=108,edge=6.7,osc_1_unison_detune=2.14,osc_1_stereo_spread=.57,osc_2_level=.32,distortion_drive=15.5,distortion_mix=.8,modulation_5_amount=.34,modulation_6_amount=.071,env_1_decay_power=-1.15)
voice('RAVE STAB',1.3,283,.065,91,.47,79,.29,sweep=121,edge=3.6,osc_1_unison_detune=2.95,osc_1_stereo_spread=.66,reverb_dry_wet=.135,modulation_5_amount=.32)
voice('TECHNO STAB',1.1,221,.035,57,.47,78,.34,sweep=93,edge=4.4,env_2_attack=0,env_2_sustain=0,osc_1_stereo_spread=.48,osc_1_unison_detune=2.18,delay_dry_wet=.14,delay_feedback=.26,reverb_dry_wet=.096,modulation_5_amount=.051)
voice('POWER CHORD STAB',1.1,225,.05,63,.48,77,.35,sweep=137,osc_1_unison_detune=1.85,osc_1_stereo_spread=.63,distortion_drive=13,distortion_mix=.78)
voice('MINOR CHORD STAB',1.7,337,.045,138,.52,65,.29,sweep=182,edge=5,osc_1_unison_detune=1.42,osc_1_stereo_spread=.69,delay_dry_wet=.19,delay_feedback=.31)
voice('MELODIC TECHNO PLUCK',1.5,369,.018,154,.56,63,.31,sweep=164,edge=2,osc_1_unison_detune=1.49,delay_dry_wet=.172,delay_feedback=.29)
voice('DEEP HOUSE PLUCK',2.3,363,.033,111,.61,62,.23,sweep=157,edge=2.7,osc_1_unison_detune=1.36,osc_1_stereo_spread=.61,osc_2_level=.425,reverb_dry_wet=.146,modulation_5_amount=.239)
voice('ACID PLUCK',1,233,.12,51,.52,65,.64,sweep=99,distortion_drive=10,delay_dry_wet=.108)
voice('BOLHA PLUCK',.9,185,.01,79,.56,83,.38,sweep=94,delay_dry_wet=.087)
voice('FUTURE PLUCK',1.8,355,.033,121,.5,75,.37,reverb_dry_wet=.164,delay_dry_wet=.127,osc_1_stereo_spread=.77)
voice('KALIMBA',1.1,635,0,225,.7,106,.18,delay_dry_wet=.09)
voice('MARIMBA',1.6,484,0,161,.66,103,.16,reverb_dry_wet=.108)
voice('NYLON PLUCK',1.8,1030,.021,214,.69,74,.16)
voice('HARD SEQUENCE',.8,167,.065,31,.49,65,.42,sweep=64,edge=6.7,osc_2_level=.55,distortion_drive=12,modulation_5_amount=.215,modulation_6_amount=.207)
voice('ARP SPARKLE',1.4,191,.015,71,.46,87,.36,delay_dry_wet=.193,delay_feedback=.29)
voice('BERLIN SEQ',1.5,161,.14,38,.45,71,.44,delay_dry_wet=.149)
voice('CHIP ARP',1,786,.62,35,.37,115,.08,delay_dry_wet=.108)
voice('GATED SAWS',1.6,670,.81,78,.48,88,.23,osc_1_stereo_spread=.73,delay_dry_wet=.134)

# Hard percussion: the distortion hears the pitch dive, not a steady square.
voice('GABBER KICK',.65,446,0,84,.42,101,.14,sweep=46,edge=3,osc_1_wave_frame=24,modulation_5_amount=.485,modulation_6_amount=.222,distortion_drive=22.2,distortion_mix=.836,env_1_decay_power=-.82,sample_level=.013)
voice('INDUSTRIAL HIT',.9,322,0,119,.51,91,.283,sweep=62,sample_level=.155,distortion_drive=12.6,distortion_mix=.81)
voice('NOISE HAT',.62,72,0,31,.66,115,.17)
voice('NOISE SNARE',.8,158,0,76,.57,99,.13,reverb_dry_wet=.085)
voice('SINE KICK',.8,311,0,73,.47,distortion_drive=9,distortion_mix=.73,osc_1_random_phase=0,osc_1_phase=0)
voice('ZAP TOM',.9,271,0,87,.56)

# Solo leads keep their glide; narrow the initial swarm, leave space for drums.
voice('HARDCORE HOOVER',1.8,410,.71,86,.41,104,.18,sweep=157,osc_1_unison_detune=4.24,osc_2_level=.61,osc_2_stereo_spread=.38,distortion_drive=10.5,chorus_dry_wet=.213)
voice('HOOVER',4,490,.78,148,.44,106,.23,osc_1_unison_detune=3.97,distortion_drive=6.8)
voice('SCREECH LEAD',1.6,318,.65,49,.52,87,.691,sweep=173,distortion_drive=10,distortion_mix=.77)
voice('SCREAMER',2.6,420,.7,51,.44,89,.61,distortion_drive=15,distortion_mix=.8)
voice('ANTHEM LEAD',4,834,.87,186,.44,103,.18,delay_dry_wet=.157,osc_1_stereo_spread=.81)
voice('AUTOMOTIVO LEAD',1.3,272,.71,51,.53,98,.35,distortion_drive=8.4)
voice('CHIP LEAD',1.4,390,.87,24,.39)
voice('FAT MONO LEAD',3,601,.82,73,.48,97,.21,delay_dry_wet=.118)
voice('FUNK FLUTE',18,522,.74,103,.63,96,.1,reverb_dry_wet=.13)
voice('GLIDE LEAD',8.5,608,.84,157,.47,103,.29,reverb_dry_wet=.13,delay_dry_wet=.152)
voice('NEON LEAD',6,710,.82,163,.47,93,.23,delay_dry_wet=.172)
voice('SUPERSAW',5,769,.84,284,.43,111,.16,osc_1_stereo_spread=.79,osc_1_unison_detune=2.78)
voice('SYNC LEAD',2.4,503,.74,81,.48,109,.26,delay_dry_wet=.14)
voice('WHISTLE',34,653,.82,166,.52,reverb_dry_wet=.17)

# Keys, strings and slow sounds. The key-on and the bloom are separate gestures.
voice('CHORUS POLY KEYS',3.2,987,.51,243,.59,81,.19,chorus_dry_wet=.32)
voice('FELT KEYS',3.1,2240,0,369,.72,74,.08,sample_level=.022,reverb_dry_wet=.145,osc_1_stereo_spread=.45)
voice('FM KEYS',2,967,.13,305,.66,106,.19)
voice('FUNK CLAV',.85,192,.074,35,.69,86,.36,edge=3)
voice('GLASS BELL',2.1,1662,0,963,.63,117,.13,reverb_dry_wet=.174,delay_dry_wet=.087,osc_1_stereo_spread=.58)
voice('HOUSE ORGAN',1.9,231,.8,42,.46,reverb_dry_wet=.084)
voice('POLY BRASS',18,682,.71,143,.55,74,.16)
voice('TINE E-PIANO',1.5,1850,.16,253,.71,111,.14)
voice('CHORUS PWM PAD',236,1730,.78,1080,.36,89,.24,chorus_dry_wet=.285)
voice('DARK DRONE',752,2640,.91,2460,.29,68,.31,reverb_dry_wet=.29)
voice('GLASS PAD',586,1690,.77,1700,.39,111,.24,reverb_dry_wet=.26)
voice('OVERTONE DRONE',735,2100,.86,1820,.34,83,.55,reverb_dry_wet=.276,osc_1_stereo_spread=.68)
voice('PUMP PAD',26,1020,.89,501,.38,87,.2,reverb_dry_wet=.181)
voice('SMEAR PAD',517,1670,.82,1680,.37,94,.13,reverb_dry_wet=.287)
voice('STRING MACHINE',172,1330,.85,882,.43,100,.23)
voice('TRANCE PAD',393,1870,.82,1520,.41,98,.3,reverb_dry_wet=.241,osc_1_stereo_spread=.82)
voice('WARM PAD',464,1522,.79,1340,.39,86,.2,reverb_dry_wet=.218)
voice('BOWED STRING',81,1180,.77,285,.61,64,.8,reverb_dry_wet=.163)
voice('FOLD BEAST',2.8,394,.83,68,.49,98,.39,distortion_drive=7.1)
voice('METAL COMB',1.5,691,.18,314,.53,76,.72,reverb_dry_wet=.157)
voice('SPECTRAL DRIFT',161,1850,.81,1184,.38,105,.23,reverb_dry_wet=.239)
voice('ALARM',2.1,694,.78,83,.41,96,.27,distortion_drive=9.5)
voice('DOWNLIFTER',3.3,3520,0,725,.34,64,.31,reverb_dry_wet=.279)
voice('DUB SIREN',3,1630,.85,163,.44,106,.31,reverb_dry_wet=.163,delay_dry_wet=.307,delay_feedback=.51)
voice('LASER ZAP',.8,211,0,73,.53,delay_dry_wet=.182)
voice('NOISE RISER',1870,1630,.89,409,.32,56,.32,reverb_dry_wet=.21)
voice('SHEPARD RISER',403,1690,.86,626,.33,77,.22,reverb_dry_wet=.236)
voice('INIT',1.8,1000,1,74,.27)  # keep the oscillator and signal path neutral

def fingerprint(data):
    x=14695981039346656037
    for b in data:x=((x^b)*1099511628211)&0xffffffffffffffff
    return x

def build():
    lines=['/* tools/wave-voicing.py: only applied at load, never per sample. */',
           'static const struct { const char *name; uint64_t id; const char *values; } VOICING[] = {']
    for n,params in sorted(PATCH.items()):
        data=(ROOT/'port/daw4all/wave'/(n+'.w4p')).read_bytes(); patch=json.loads(data); orig=patch['settings']; v=dict(params)
        if patch['preset_style']=='Bass':
            for j in (1,2,3):
                key='osc_%d_'%j
                if not orig[key+'on']:continue
                if orig[key+'transpose']<0:v.setdefault(key+'transpose',0)
                v[key+'random_phase']=0
                v[key+'stereo_spread']=min(orig[key+'stereo_spread'],.15 if n=='REESE BASS' else .09)
        assert not set(v)-set(orig),(n,set(v)-set(orig))
        for k in v:
            if k.startswith('modulation_'):assert orig['modulations'][int(k.split('_')[1])-1]['source'],(n,k)
        v={k:t for k,t in v.items() if t!=orig[k]}
        assert len(v)>=2,n
        if n=='TECHNO STAB':
            # The stock stab modulates cutoff randomly but has no attack sweep.
            assert len(orig['modulations'])==5
            v.update(modulations=orig['modulations']+[dict(source='env_2',destination='filter_1_cutoff')],modulation_6_amount=.203)
        lines.append('    { "%s", %dULL, R"mix(%s)mix" },'%(n,fingerprint(data),json.dumps(v,separators=(',',':'))))
    return '\n'.join(lines+['};',''])
if __name__=='__main__':
    out=ROOT/'src/wave_bank.h'; text=build()
    if '--check' in sys.argv:assert text==out.read_text(),'rebuild src/wave_bank.h'
    else:out.write_text(text)
    print(len(PATCH),'factory voicings')
