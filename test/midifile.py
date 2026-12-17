#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.24 MIDI files.
1. The demo is exported; an independent reader (below, not daw4all's code) checks
   the file: type 1, 96 PPQ, tempo, one named track per channel with notes, every
   note of the song present with its time, length, pitch and velocity.
2. The file is imported into a new song: the same notes come back on new
   channels, cut into clips, at the file's tempo.
3. A swung song is exported with its swing (notes written as they sound).
4. A drum kit channel goes out on MIDI channel 10 and comes back as a kit.
5. A long part (24 bars, 300 notes in one bar) is split into clips that fit."""
import os, struct, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = "build/test/midi"
os.makedirs(D, exist_ok=True)
fails = 0
def fail(msg):
    global fails; fails += 1; print("FAIL:", msg)

def run(script, data="build/test-midi", demo="1"):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO=demo, D4A_SECONDS="1", D4A_DATA=data, D4A_SCRIPT=script)
    r = subprocess.run([BIN], env=env, capture_output=True, text=True)
    return r.stdout + r.stderr

def song_notes(path):
    """(channel, absolute tick, len, pitch, vel) of every MIDI note a .d4a file holds, cut at the clip end"""
    out, clip = [], None
    names, engines = {}, {}
    for line in open(path):
        w = line.split()
        if not w: continue
        if w[0] == "track": names[int(w[1])] = " ".join(w[8:]); engines[int(w[1])] = (int(w[2]), int(w[3]))
        if w[0] == "clip": clip = (int(w[2]), int(w[3]), int(w[4]), int(w[5])) if int(w[3]) == 0 else None   # track, kind, start, len
        if w[0] == "n" and clip:
            t, l, p, v = map(int, w[1:5])
            if t >= clip[3]: continue
            out.append((clip[0], clip[2] + t, min(l, clip[3] - t), p, v))
    return sorted(out), names, engines

def vlq(d, p):
    v = 0
    while True:
        c = d[p]; p += 1; v = v << 7 | (c & 127)
        if not c & 128: return v, p

def read_mid(path):
    d = open(path, "rb").read()
    assert d[:4] == b"MThd"
    fmt, ntr, div = struct.unpack(">HHH", d[8:14])
    p, tracks, tempo = 14, [], None
    while p < len(d):
        cid, n = d[p:p + 4], struct.unpack(">I", d[p + 4:p + 8])[0]
        body, p = d[p + 8:p + 8 + n], p + 8 + n
        if cid != b"MTrk": continue
        q, t, rs, name, on, notes, chans = 0, 0, 0, "", {}, [], set()
        while q < len(body):
            dt, q = vlq(body, q); t += dt
            st = body[q]
            if st & 0x80: q += 1
            else: st = rs
            if st == 0xFF:
                typ = body[q]; ln, q2 = vlq(body, q + 1); data = body[q2:q2 + ln]; q = q2 + ln
                if typ == 3: name = data.decode("latin-1")
                if typ == 0x51: tempo = 60000000 / int.from_bytes(data, "big")
                continue
            rs = st
            a, b = body[q], body[q + 1]; q += 2
            chans.add(st & 15)
            if st & 0xF0 == 0x90 and b: on.setdefault(a, []).append((t, b))
            elif st & 0xF0 in (0x80, 0x90):
                t0, v = on[a].pop(0); notes.append((t0, t - t0, a, v))
        tracks.append((name, sorted(notes), chans))
    return fmt, ntr, div, tempo, tracks

# ---- 1 + 2: the demo out and back in
mid = D + "/demo.mid"
for f in (mid, D + "/demo.d4a", D + "/back.d4a"):
    if os.path.exists(f): os.remove(f)
log = run("0:save=%s/demo.d4a,0.1:midiexport=%s,0.2:new,0.3:midiimport=%s,0.4:notes,0.5:save=%s/back.d4a" % (D, mid, mid, D))
print("\n".join(l.split("] ", 1)[-1] for l in log.splitlines() if "test: midi" in l or "test: notes" in l))
src, src_names, _ = song_notes(D + "/demo.d4a")
fmt, ntr, div, tempo, tracks = read_mid(mid)
print("file: type %d, %d tracks, %d PPQ, %.2f BPM, tracks %s" % (fmt, ntr, div, tempo, [t[0] for t in tracks]))
if (fmt, div) != (1, 96): fail("type %d / %d PPQ" % (fmt, div))
if abs(tempo - 124) > 0.01: fail("tempo %.3f" % tempo)
chans_with_notes = sorted({n[0] for n in src})
if len(tracks) != 1 + len(chans_with_notes): fail("%d tracks for %d channels with notes" % (len(tracks), len(chans_with_notes)))
file_notes = []
for i, (name, notes, chans) in enumerate(tracks[1:]):
    ch = chans_with_notes[i]
    if name != src_names[ch]: fail("track %d named %r, channel is %r" % (i, name, src_names[ch]))
    if len(chans) != 1: fail("track %r uses MIDI channels %s" % (name, chans))
    file_notes += [(ch,) + n for n in notes]
if sorted(file_notes) != src: fail("file notes differ from the song: %d vs %d" % (len(file_notes), len(src)))
else: print("export: %d notes, all present and exact" % len(src))
back, back_names, _ = song_notes(D + "/back.d4a")
# the new song had 4 empty channels: imported ones follow; map them in order
bch = sorted({n[0] for n in back})
remap = dict(zip(bch, chans_with_notes))
back2 = sorted((remap[n[0]], n[1], n[2], n[3], n[4]) for n in back)
if back2 != src: fail("import gave %d notes, the song had %d (or they differ)" % (len(back2), len(src)))
else: print("import: the same %d notes back on %d new channels" % (len(back2), len(bch)))
for c in bch:
    if back_names[c] != src_names[remap[c]]: fail("imported channel named %r, not %r" % (back_names[c], src_names[remap[c]]))

# ---- 3: swing 66 % is written into the file
log = run("0:swing=66,0.1:midiexport=%s/swing.mid" % D)
_, _, _, _, tr = read_mid(D + "/swing.mid")
offs = sorted({n[0] % 48 for t in tr[1:] for n in t[1]})
print("swing 66 %%: note offsets inside each 1/8 = %s" % offs)
if 24 in offs or 32 not in offs: fail("swing not applied (offsets %s)" % offs)

# ---- 4 + 5: a kit on channel 10, and a long busy part, built in a song file
k = ["daw4all 1.2", "name KIT", "bpm 128.000", "key 0 0", "loop 0 1536 0", "tracks 2"]
k += ["track 0 8 0 0 0 0 0 DRUMS", "track 1 0 0 0 0 0 0 LONG"]
k += ["clip 0 0 0 0 1536 -1"] + ["n %d 24 %d 100" % (i * 96, 36 if i % 2 == 0 else 38) for i in range(16)]
k += ["clip 1 1 0 0 6144 -1"] + ["n %d 12 %d 90" % (i * 12, 60 + i % 12) for i in range(32)]   # 32 notes, bar 1
open(D + "/kit.d4a", "w").write("\n".join(k) + "\nend\n")
log = run("0:load=%s/kit.d4a,0.1:midiexport=%s/kit.mid" % (D, D), demo="0")
_, _, _, _, tr = read_mid(D + "/kit.mid")
print("kit export: tracks %s, MIDI channels %s" % ([t[0] for t in tr[1:]], [sorted(c + 1 for c in t[2]) for t in tr[1:]]))
if not tr[1][2] == {9}: fail("the kit is not on MIDI channel 10: %s" % tr[1][2])
if tr[2][2] & {9}: fail("a synth channel went out on channel 10")

# a hand-made type 0 file: drums on 10 + a 24-bar busy line on 1 (300 notes in bar 3)
def trk(events):
    b, last = bytearray(), 0
    for t, msg in sorted(events, key=lambda e: (e[0], e[1][0] & 0xF0 == 0x90)):
        dt = t - last; last = t
        v = [dt & 127]
        while dt > 127: dt >>= 7; v.insert(0, 128 | (dt & 127))
        b += bytes(v) + bytes(msg)
    return b + b"\x00\xff\x2f\x00"
ev = [(0, [0xFF, 0x51, 3, 0x07, 0x27, 0x0E])]            # 500000 us... 0x07270E = 468750 us = 128 BPM
for bar in range(24):
    for s in range(4): ev += [(bar * 1920 + s * 480, [0x99, 36, 110]), (bar * 1920 + s * 480 + 60, [0x89, 36, 0])]
    if bar != 2:
        for s in range(8): ev += [(bar * 1920 + s * 240, [0x90, 48 + s, 80]), (bar * 1920 + s * 240 + 200, [0x80, 48 + s, 0])]
for i in range(300): ev += [(2 * 1920 + i * 6, [0x90, 60 + i % 24, 70]), (2 * 1920 + i * 6 + 5, [0x80, 60 + i % 24, 0])]
data = trk(ev)
open(D + "/type0.mid", "wb").write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 480) + b"MTrk" + struct.pack(">I", len(data)) + data)
log = run("0:new,0.1:midiimport=%s/type0.mid,0.2:notes,0.3:save=%s/type0.d4a" % (D, D), demo="0")
print("\n".join(l.split("] ", 1)[-1] for l in log.splitlines() if "test: midi" in l or "test: notes" in l))
notes, names, engines = song_notes(D + "/type0.d4a")
clips = [l.split() for l in open(D + "/type0.d4a") if l.startswith("clip ")]
kit_ch = [c for c, e in engines.items() if e == (8, 0)]
if len(kit_ch) != 1: fail("channel 10 did not become a CLUB KIT channel: %s" % engines)
nk = sum(1 for n in notes if n[0] in kit_ch)
if nk != 96: fail("%d drum hits, want 96" % nk)
lens = [int(c[5]) // 384 for c in clips]
if max(lens) > 16: fail("a clip of %d bars" % max(lens))
per_clip = {}
for l in open(D + "/type0.d4a"):
    if l.startswith("clip "): cur = l.split()[1]; per_clip[cur] = 0
    elif l.startswith("n "): per_clip[cur] += 1
if max(per_clip.values()) > 192: fail("a clip with %d notes" % max(per_clip.values()))
line = sum(1 for n in notes if n[0] not in kit_ch)
print("type 0: %d clips (%s bars), %d drum hits, %d line notes (300 + 23 x 8 = 484, 108 over 192 in one bar dropped)" % (len(clips), lens, nk, line))
if line != 484 - 108: fail("%d line notes kept, want %d" % (line, 484 - 108))
if "128" not in open(D + "/type0.d4a").read().split("\n")[2]: fail("tempo not taken from the file: %s" % open(D + "/type0.d4a").read().split("\n")[2])

print("midifile: OK" if not fails else "midifile: %d FAILED" % fails)
sys.exit(1 if fails else 0)
