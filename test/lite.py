#!/usr/bin/env python3
"""The LITE synthesizer on its own (the library is built here): every note ends when it should whatever
its length and start, nothing clicks or blows up, and the result does not depend on the block size."""
import ctypes as C, re, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; lib = Path(tempfile.mkdtemp()) / "lite.so"
subprocess.run(f"${{CXX:-c++}} -O2 -std=c++17 -fno-math-errno -shared -fPIC -o '{lib}' src/lite/lite.cpp", shell=True, check=True, cwd=ROOT)
L = C.CDLL(str(lib)); L.lite_render.argtypes = [C.c_int, C.c_void_p, C.c_void_p, C.c_int, C.c_void_p, C.c_double]; L.lite_note_on.argtypes = [C.c_int] * 6 + [C.c_void_p]
src = (ROOT / "src/song.h").read_text(); body = re.sub(r"/\*.*?\*/", "", src[src.index("enum { P_M1"):src.index("NPARAMS };")], flags=re.S)
ID = {n.strip(): i for i, n in enumerate(body.replace("enum {", "").split(",")) if n.strip()}; F = C.c_float * len(ID); SR = 44100
L.lite_plan(SR); L.lite_work()
def params(**k):
    p = F(); d = dict(P_M1=1 * 127 / 24, P_M5=127, P_LEVEL1=60, P_SUS=127, P_REL=10, P_ADEPTH=127, P_FCURVE=64, P_PITCH2=64); d.update(k)
    for n, v in d.items(): p[ID[n]] = v / 127
    return p
def play(p, notes, n, block=128, mono=0):
    """notes = [(start, gate, pitch)] in samples"""
    L.lite_all_off(-1, 1); l, r = (C.c_float * (n + 256))(), (C.c_float * (n + 256))(); at = 0; ev = sorted(notes)
    while at < n:
        while ev and ev[0][0] < at + block: s, g, k = ev.pop(0); L.lite_note_on(0, k, 100, s - at, g, mono, p)
        L.lite_render(0, C.addressof(l) + 4 * at, C.addressof(r) + 4 * at, block, p, 124.0); at += block
    return l, r
peak = lambda x, a, b: max(abs(v) for v in x[a:b])

# all gates 200 .. 263 with four starts, mono and poly: silent 20 ms after the end
p = params(); bad = []
for mono in (0, 1):
    for start in (0, 5, 16, 77):
        for gate in range(200, 264):
            l, _ = play(p, [(start, gate, 69)], 2048, mono=mono); assert peak(l, start, start + gate) > .05
            if peak(l, start + gate + 882, 2048) > 5e-3 or L.lite_voices(-1): bad.append((mono, start, gate))
assert not bad, (len(bad), bad[:5])
print("GATES: 512 notes of 200-263 samples all end on time")
# two notes a sixteenth apart stay two notes
l, _ = play(p, [(8820, 1852, 84), (16096, 1852, 84)], 26460, mono=1)
assert peak(l, 12000, 16000) < 5e-3 < .05 < peak(l, 16200, 17800) and peak(l, 19500, 26000) < 5e-3
# every filter, table and extreme: finite and bounded, and the same in blocks of 128 and 64
hot = 0
for ty in range(9):
    for res in (0, 127):
        q = params(P_M1=(3 + ty) * 127 / 24, P_M3=(14 + ty) * 127 / 24, P_LEVEL2=60, P_M8=127, P_DETUNE=90, P_WIDTH=127, P_FTYPE=(ty + .5) * 127 / 9, P_M6=res, P_M5=70, P_M7=80, P_DRIVE=127, P_FM=60 if ty % 2 else 0,
                   P_LFO_AMT=127, P_LFO_RATE=110, P_LFO_DEST=0, P_CHORUS=127, P_SUB=60, P_NOISE=60, P_DEC=60, P_SUS=60)
        N = [(i * 1500, 1200, 36 + 7 * i) for i in range(6)]
        a, b = play(q, N, 12288), play(q, N, 12288, block=64)
        top = peak(a[0], 0, 12288); hot = max(hot, top); assert top == top and top < 8, (ty, res, top)
        assert max(abs(x - y) for x, y in zip(a[0], b[0])) < 1e-4 * max(top, 1), (ty, res)
print(f"EXTREMES: 18 settings stay finite (loudest {hot:.2f}) and do not depend on the block size"); print("LITE OK")
