#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.24 MIDI clock, offline (test mode's virtual clock; D4A_MIDILOG lists every
message MIDI OUT would send with the time it is due).
SEND: position + start, 24 even pulses per beat, the same through a loop wrap,
      stop; a locate while playing sends stop / position / continue; MIDI OUT
      clip notes land on the pulses and get their note-offs.
FOLLOW: a simulated master at 128 BPM: start, tempo, position lock, stop,
        song position + continue, a tempo change to 100."""
import os, subprocess, sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
fails = 0
def fail(m):
    global fails; fails += 1; print("FAIL:", m)

def run(script, secs, log=None):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="1", D4A_SECONDS=str(secs), D4A_DATA="build/test-clock", D4A_SCRIPT=script)
    if log: env["D4A_MIDILOG"] = log
    r = subprocess.run([BIN], env=env, capture_output=True, text=True)
    return r.stdout + r.stderr

def msgs(path):
    out = []
    for l in open(path):
        w = l.split()
        out.append((float(w[0]), [int(x, 16) for x in w[1:]]))
    return out

# ---- SEND: demo at 124 BPM, track 1 (SUB) sends MIDI, play bar 1 for 3 s, locate to bar 5, stop
LOG = "build/test/clock-send.txt"
run("0:midiclock=1,0:track=0,0:plug=7/0,0.5:locate=0,0.5:play,2.0:locate=4,3.5:stop", 4.5, LOG)
m = msgs(LOG)
rt = [(t, b) for t, b in m if b[0] >= 0xF2]
first = [b for t, b in rt[:2]]
print("SEND starts with:", " ".join("%02X" % b[0] + ("(%d)" % (b[1] | b[2] << 7) if b[0] == 0xF2 else "") for b in first))
if first != [[0xF2, 0, 0], [0xFA]]: fail("start sequence %s" % first)
pulses = [t for t, b in m if b == [0xF8]]
seg1 = [t for t in pulses if t < 1.99]
gaps = [b - a for a, b in zip(seg1, seg1[1:])]
want = 60 / (124 * 24)
print("pulses before the locate: %d, gap %.4f-%.4f ms (want %.4f)" % (len(seg1), min(gaps) * 1000, max(gaps) * 1000, want * 1000))
if max(abs(g - want) for g in gaps) > 0.0001: fail("uneven pulses")
if abs(len(seg1) - 1.5 / want) > 2: fail("%d pulses in 1.5 s" % len(seg1))
reloc = [b for t, b in rt if 1.99 < t < 2.1 and b[0] != 0xF8]
print("locate to bar 5 sends:", reloc)
if reloc != [[0xFC], [0xF2, 64, 0], [0xFB]]: fail("locate sequence %s" % reloc)
if [b for t, b in rt if b == [0xFC]][-1:] != [[0xFC]] or rt[-1][1] != [0xFC]: fail("no stop at the end")
if any(b == [0xF8] for t, b in m if t > 3.52): fail("pulses after stop")
ons = [t for t, b in m if b[0] & 0xF0 == 0x90 and b[2] > 0]
offs = [t for t, b in m if b[0] & 0xF0 == 0x80 or (b[0] & 0xF0 == 0x90 and b[2] == 0)]
print("MIDI OUT (SUB): %d note-ons, %d note-offs" % (len(ons), len(offs)))
if not ons: fail("no MIDI OUT notes")
on_grid = sum(1 for t in ons if t < 1.99 and min(abs(t - p) for p in seg1) < 0.0002)
print("note-ons on a pulse: %d of %d" % (on_grid, sum(1 for t in ons if t < 1.99)))
if on_grid != sum(1 for t in ons if t < 1.99): fail("notes are off the clock")
early_offs = [t for t in offs if t < 1.99]
if len(early_offs) < len([t for t in ons if t < 1.9]) - 1: fail("clip notes without note-offs (%d ons, %d offs)" % (len(ons), len(early_offs)))

# loop wrap: a 1-bar loop, the pulses stay even across the wrap
LOG2 = "build/test/clock-loop.txt"
run("0:midiclock=1,0.2:act=LOOP,0.5:locate=0,0.5:play,4.5:stop", 5, LOG2)
p2 = [t for t, b in msgs(LOG2) if b == [0xF8]]
g2 = [b - a for a, b in zip(p2, p2[1:])]
print("loop on: %d pulses, gap %.4f-%.4f ms" % (len(p2), min(g2) * 1000, max(g2) * 1000))
if max(abs(g - want) for g in g2) > 0.0001: fail("pulses jump at the loop wrap")

# ---- FOLLOW: master at 128 from t=0, start at 1.0, stop 4.5, position bar 5 at 5.0, continue 5.5, 100 BPM from 7.0
script = ("0:midiclock=2,0:extclock=128,1.0:extstart,1.5:mstate,2.0:mstate,3.0:mstate,4.0:mstate,4.5:extstop,4.6:mstate,"
          "5.0:extspp=64,5.1:mstate,5.5:extcont,6.5:mstate,7.0:extclock=100,8.5:mstate,9:mstate")
log = run(script, 9.2)
st = {}
for l in log.splitlines():
    if "test: mstate" in l:
        kv = dict(x.split("=") for x in l.split("mstate ")[1].split())
        st[round(float(kv["t"]), 2)] = (float(kv["tick"]), float(kv["bpm"]), int(kv["playing"]))
per = 60 / (128 * 24)
t_down = 1.0 + per - (1.0 % per) if 1.0 % per > 1e-9 else 1.0   # the first pulse after start
for t in (1.5, 2.0, 3.0, 4.0):
    tick, bpm, pl = st[t]
    want_t = (t - t_down) * 128 / 60 * 96
    print("FOLLOW t=%.1f: tick %.2f (master %.2f, %.1f ms), %.3f BPM, playing %d" % (t, tick, want_t, (tick - want_t) / 96 * 60 / 128 * 1000, bpm, pl))
    if not pl or abs(bpm - 128) > 0.05 or abs(tick - want_t) > 2.5: fail("not locked at t=%.1f" % t)
if st[4.6][2]: fail("did not stop with the master")
print("stop: playing %d; position bar 5: tick %.1f" % (st[4.6][2], st[5.1][0]))
if abs(st[5.1][0] - 1536) > 0.01: fail("song position pointer ignored")
tick, bpm, pl = st[6.5]
t_cont = 5.5 + per - (5.5 % per)
want_t = 1536 + (6.5 - t_cont) * 128 / 60 * 96
print("continue: tick %.2f at 6.5 s (master %.2f)" % (tick, want_t))
if not pl or abs(tick - want_t) > 2.5: fail("continue from bar 5 not locked")
print("tempo change to 100: %.3f BPM after 1.5 s, %.3f after 2 s" % (st[8.5][1], st[9.0][1]))
if abs(st[9.0][1] - 100) > 0.1: fail("tempo change not followed")

# a jittery master (+-3 ms on every pulse, like USB / WiFi MIDI) at 122 BPM, loop off
S = "0:midiclock=2,0:act=LOOP,0:extjitter=3,0:extclock=122,1.0:extstart," + ",".join("%.1f:mstate" % (2 + i * 0.5) for i in range(17))
log = run(S, 10.5)
per = 60 / (122 * 24); t_down = (int(1.0 / per) + 1) * per
errs, bpms = [], []
for l in log.splitlines():
    if "test: mstate" in l:
        kv = dict(x.split("=") for x in l.split("mstate ")[1].split())
        t, tick = float(kv["t"]), float(kv["tick"])
        errs.append((tick - (t - t_down) * 122 / 60 * 96) / 96 * 60 / 122 * 1000); bpms.append(float(kv["bpm"]))
print("jittery master (+-3 ms): position error %.2f..%.2f ms, tempo %.2f..%.2f BPM" % (min(errs), max(errs), min(bpms), max(bpms)))
if max(abs(e) for e in errs) > 1.5 or max(abs(b - 122) for b in bpms) > 0.3: fail("does not hold a jittery clock")

print("midiclock: OK" if not fails else "midiclock: %d FAILED" % fails)
sys.exit(1 if fails else 0)
