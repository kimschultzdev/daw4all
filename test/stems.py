#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.24 stem export: the demo's stems are float WAVs of the right length, silent
channels have no file, and the stems added up match the MIX that the same
pass wrote (the MIX also has the master compressor and limiter, so this is a
correlation, not a bit match)."""
import os, struct, subprocess, sys, math, shutil

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
OUT = "build/test/stems"

def read_wav(path):
    d = open(path, "rb").read()
    assert d[:4] == b"RIFF" and d[8:12] == b"WAVE", path
    p, fmt, data = 12, None, None
    while p + 8 <= len(d):
        cid, n = d[p:p + 4], struct.unpack("<I", d[p + 4:p + 8])[0]
        body = d[p + 8:p + 8 + n]
        if cid == b"fmt ": fmt = struct.unpack("<HHIIHH", body[:16])
        if cid == b"data": data = body
        p += 8 + n + (n & 1)
    tag, ch, rate, _, _, bits = fmt
    assert ch == 2, path
    if tag == 3 and bits == 32: return rate, struct.unpack("<%df" % (len(data) // 4), data)
    if tag == 1 and bits == 16: return rate, [v / 32767.0 for v in struct.unpack("<%dh" % (len(data) // 2), data)]
    raise AssertionError("format %d/%d in %s" % (tag, bits, path))

def main():
    shutil.rmtree(OUT, ignore_errors=True)
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="1", D4A_SECONDS="1", D4A_DATA="build/test-stems",
               # LEAD gets some delay so FX A has a stem; master at -12 dB, compressor off: the
               # limiter stays out of the way and the MIX is soft(the stems' sum x 0.25) + 16-bit rounding
               D4A_SCRIPT="0:param=2/22/60,0:master=50/0,0.1:stems=" + OUT)
    log = subprocess.run([BIN], env=env, capture_output=True, text=True).stdout + ""
    files = sorted(os.listdir(OUT))
    print("stems:", ", ".join(files))
    fails = 0
    need = ["MIX.wav", "FX A DELAY.wav", "FX B REVERB.wav", "01 SUB.wav", "08 AUDIO.wav"]
    for n in need:
        if n not in files: print("FAIL: missing", n); fails += 1
    rate, mix = read_wav(os.path.join(OUT, "MIX.wav"))
    total = [0.0] * len(mix)
    for f in files:
        if f == "MIX.wav": continue
        r, x = read_wav(os.path.join(OUT, f))
        if r != rate or len(x) != len(mix): print("FAIL: %s is %d samples at %d Hz, MIX %d at %d" % (f, len(x), r, len(mix), rate)); fails += 1; continue
        if max(abs(v) for v in x[::7]) < 1e-5: print("FAIL: %s is silent but was kept" % f); fails += 1
        for i in range(0, len(x)): total[i] += x[i]
    mv = (50 / 100.0) ** 2
    soft = lambda x: 1.0 if x > 1.5 else -1.0 if x < -1.5 else x - x * x * x * (4.0 / 27)   # the master's soft clip (audio.c)
    err = max(abs(soft(total[i] * mv) - mix[i]) for i in range(len(mix)))
    sc = sum(total[i] * mix[i] for i in range(0, len(mix), 3)) / math.sqrt(sum(v * v for v in total[::3]) * sum(v * v for v in mix[::3]))
    print("stems x %.2f vs MIX: largest difference %.5f (%.1f dB below full scale), correlation %.6f" % (mv, err, 20 * math.log10(max(err, 1e-9)), sc))
    if err > 0.0005 or sc < 0.9999: print("FAIL: the stems do not add up to the mix"); fails += 1
    print("stems: OK" if not fails else "stems: %d FAILED" % fails)
    return 1 if fails else 0

sys.exit(main())
