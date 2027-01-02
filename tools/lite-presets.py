#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""src/lite/presets.json (the sounds in Hz, ms and %) -> src/lite/presets.h (knob positions 0..127).
Songs store a sound's place in its bank: add sounds at the end of a bank, never in between."""
import json, math, re, sys
from lite_voicing import selection
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
BANKS = ["SYNTH", "BASS", "KEYS", "PAD", "LEAD", "PLUCK"]
def names(var, f):
    t = (ROOT / f).read_text(); return re.findall(r'"([^"]*)"', t[t.index(var):].split("{", 1)[1].split("}", 1)[0])
TABLES, FILTERS = names("LT_NAME[", "src/lite/tables.h"), re.findall(r'"([^"]*)"', re.search(r"lite_filter_name\[LITE_FILTERS\] = \{(.*?)\};", (ROOT / "src/lite/voice.h").read_text(), re.S)[1])
DESTS, SHAPES, STEPS = (names(v, "src/lite/lite.cpp") for v in ("lite_dest_name[", "lite_shape_name[", "lite_step_name[]"))
k = lambda v: max(0, min(127, int(round(v))))
pct = lambda v: k(v * 1.27)
hz = lambda f: k(127 * math.log(max(f, 30) / 30) / math.log(600))
ms = lambda t: k(127 * math.log(max(t, 1)) / math.log(4000))
rate = lambda f: k(127 * math.log2(max(f, .05) / .05) / 8.643856)
pick = lambda name, of: k((of.index(name) + .5) * 127 / len(of))
def knobs(s):
    """one preset -> {parameter: 0..127}; anything left out is off or neutral"""
    o1, o2, f, a, fe = s["osc1"], s.get("osc2"), s["filter"], s["amp"], s.get("filter_env")
    p = dict(P_M1=round(TABLES.index(o1["table"]) * 127 / (len(TABLES) - 1)), P_M2=pct(o1["pos"]), P_LEVEL1=pct(o1["level"]), P_PITCH2=64)
    if o2: p.update(P_M3=round(TABLES.index(o2["table"]) * 127 / (len(TABLES) - 1)), P_M4=pct(o2["pos"]), P_LEVEL2=pct(o2["level"]), P_PITCH2=64 + o2.get("pitch", 0))
    p.update(P_M8=k((s.get("unison", 1) - .5) * 127 / 7.99), P_DETUNE=pct(s.get("detune", 0)), P_WIDTH=pct(s.get("width", 0)), P_SUB=pct(s.get("sub", 0)), P_NOISE=pct(s.get("noise", 0)),
             P_DRIVE=pct(s.get("drive", 0)), P_FM=pct(s.get("fm", 0)), P_CHORUS=pct(s.get("chorus", 0)), P_GLIDE=pct(s.get("glide", 0)), P_PENV=pct(s.get("pitch_env", 0)), P_POSENV=pct(s.get("pos_env", 0)))
    p.update(P_M5=127 if f["cutoff"] >= 18000 else hz(f["cutoff"]), P_M6=pct(f.get("res", 0)), P_M7=pct(f.get("env", 0)), P_FKEY=pct(f.get("key", 50)), P_VELF=pct(f.get("vel", 0)), P_FTYPE=pick(f.get("type", "LP 24"), FILTERS))
    p.update(P_ATK=ms(a[0]), P_DEC=ms(a[1]), P_SUS=pct(a[2]), P_REL=ms(a[3]), P_ADEPTH=127, P_FCURVE=64)
    if fe: p.update(P_FATK=ms(fe[0]), P_FDCY=max(1, ms(fe[1])), P_FSUS=pct(fe[2]), P_FREL=ms(fe[3]))
    for l, q in (("lfo1", ("P_LFO_RATE", "P_LFO_AMT", "P_LFO_DEST", "P_LFO_SHAPE")), ("lfo2", ("P_LFO2_RATE", "P_LFO2_AMT", "P_LFO2_DEST", "P_LFO2_SHAPE"))):
        x = s.get(l)
        if not x: continue
        if "step" in x: p["P_LSYNC"] = 127; r = pick(x["step"], STEPS)
        else: r = rate(x["hz"])
        p.update(zip(q, (r, pct(x["amount"]), pick(x["dest"], DESTS), pick(x.get("shape", "SINE"), SHAPES))))
    if "P_LFO_RATE" not in p: p["P_LFO_RATE"] = 60
    return p
def main():
    d = json.loads((ROOT / "src/lite/presets.json").read_text()); n = {len(d[b]) for b in BANKS}
    assert len(n) == 1, n
    o = ["/* Written by tools/lite-presets.py from presets.json and lite_voicing.py. */", f"#define NLITE {n.pop()}",
         "static const struct { const char *name; uint8_t p[NPARAMS]; } LITE_PRE[6][NLITE] = {"]
    for b in BANKS:
        o.append(f"[ENG_{b}] = {{")
        for s in d[b]:
            assert len(s["name"]) < 24 and not (("lfo1" in s and "lfo2" in s) and ("step" in s["lfo1"]) != ("step" in s["lfo2"])), s["name"]
            o.append(f'    {{ "{s["name"]}", {{ ' + ", ".join(f"[{a}]={v}" for a, v in knobs(selection(b,s)).items() if v) + " } },")
        o.append("},")
    (ROOT / "src/lite/presets.h").write_text("\n".join(o + ["};", ""]))
    print("lite-presets:", len(BANKS) * len(d["SYNTH"]), "sounds")
if __name__ == "__main__": main()