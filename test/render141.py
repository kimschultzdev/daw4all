#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.4.1: freeze, bounce, render and audio recording, all through real buttons.
Every check listens to rendered audio or reads the saved song, never the UI text."""
import array, math, os, struct, subprocess, sys, tempfile, wave
from pathlib import Path

BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host")
SOURCE, WAV, SAMPLER, PAD, BOUNCE, FREEZE, UNDUB = range(7)
RATE, BPM = 44100, 120                       # 120 BPM: a bar is exactly two seconds
BAR = 2 * RATE
checks = 0

def ok(cond, what):
    global checks
    checks += 1
    assert cond, what

def read(path):
    """left channel as floats, for 16-bit and float files"""
    d = Path(path).read_bytes(); p = 12; fmt = None
    while p + 8 <= len(d):
        cid, n = d[p:p+4], struct.unpack("<I", d[p+4:p+8])[0]
        if cid == b"fmt ": fmt = struct.unpack("<H", d[p+8:p+10])[0]
        if cid == b"data":
            a = array.array("f" if fmt == 3 else "h", d[p+8:p+8+n])
            return [v if fmt == 3 else v / 32767 for v in a[::2]]
        p += 8 + n + (n & 1)
    raise AssertionError(path)

def peak(x): return max(map(abs, x), default=0)
def rms(x): return math.sqrt(sum(v * v for v in x) / max(1, len(x)))
def apart(a, b):
    """how far b is from a, against a's own level"""
    return rms([x - y for x, y in zip(a, b)]) / max(1e-9, rms(a))

with tempfile.TemporaryDirectory() as td:
    T = Path(td)

    def run(cmds, secs=3, **env):
        """cmds: one a tick of 80 ms, or (time, cmd)"""
        at, out = 0.0, []
        for c in cmds:
            if isinstance(c, tuple): at, c = c
            out.append(f"{at:.3f}:{c}"); at += .08
        e = dict(os.environ, D4A_TEST="1", D4A_DATA=td, D4A_DEMO="0", D4A_SECONDS=str(secs),
                 D4A_WAV=str(T / "out.wav"), D4A_SCRIPT=",".join(out), **env)
        r = subprocess.run([BIN], env=e, capture_output=True, text=True)
        assert r.returncode == 0 and "unknown command" not in r.stderr, r.stderr[-800:]
        return r.stderr

    def rows(name, tag): return [l.split() for l in (T / name).read_text().splitlines() if l.split()[0] == tag]
    def clips(name): return rows(name, "clip")
    def frozen(name): return [int(c[8]) if len(c) > 8 else 0 for c in clips(name)]
    def dubs(name): return [len(c) - 10 if len(c) > 10 else 0 for c in clips(name)]
    def files(name): return {int(s[1]): " ".join(s[2:]) for s in rows(name, "sample")}

    def page(row, *then):
        """START + X, R1 R1 to RENDER, down to the row: as a player gets there"""
        return ["down=START", "tap=X", "up=START", "tap=R1", "tap=R1"] + ["tap=DOWN"] * row + list(then)

    def song(name, notes, loop="0 384 0", more="", tracks=None):
        """one clip of one bar on a LITE channel with these notes"""
        if not (T / "blank").exists(): run(["new", f"tempo={BPM}", "tap=A", f"save={T}/blank"])
        s = (T / "blank").read_text()
        s = "\n".join("loop " + loop if l.startswith("loop ") else l for l in s.splitlines())
        s = s.replace("\nend", "\n" + "\n".join("n " + n for n in notes) + more + "\nend\n")
        (T / name).write_text(s.rstrip("\n") + "\n")
        return f"load={T}/{name}"

    def listen(load, secs=5, pre=()):
        run([load, *pre, (.5, "locate=0"), (.6, "play")], secs)
        return read(T / "out.wav")[int(.6 * RATE):]

    # ---- FREEZE: same sound, same place, notes kept ----
    riff = ["0 48 45 110", "96 48 57 90", "192 48 52 120", "288 90 64 100"]
    base = song("riff", riff)
    live = listen(base)
    run([base, *page(FREEZE, "tap=A", "tap=B"), f"save={T}/ice", "down=SELECT", "tap=Y", "up=SELECT", f"save={T}/undo",
         "down=SELECT", "tap=X", "up=SELECT", f"save={T}/redo"], 5)
    ok(frozen("ice") == [BPM * 100] and clips("ice")[0][3] == "1", clips("ice"))
    ok(rows("ice", "n") == rows("riff", "n"), "freezing lost notes")
    ok(frozen("undo") == [0] and clips("undo")[0][3] == "0" and not files("undo"), "undo did not thaw")
    ok(frozen("redo") == [BPM * 100], "redo did not freeze")
    cold = listen(f"load={T}/ice")
    ok(peak(live) > .02, "the riff is silent")
    ok(abs(rms(cold) / rms(live) - 1) < .05, f"frozen level {rms(cold):.4f}, live {rms(live):.4f}")
    step = RATE // 20
    env = lambda x: [rms(x[i:i+step]) for i in range(0, 4 * RATE, step)]
    ok(apart(env(live), env(cold)) < .08, f"frozen envelope is {apart(env(live), env(cold)):.3f} off")
    tail_live, tail = rms(live[BAR:BAR + RATE // 4]), rms(cold[BAR:BAR + RATE // 4])
    ok(tail_live > 1e-3 and .7 < tail / tail_live < 1.4, f"the release past the clip: live {tail_live:.5f}, frozen {tail:.5f}")
    # the strip stays live: volume down = silence
    ok(peak(listen(f"load={T}/ice", pre=["param=0/20/0"])) < .002, "the fader does not reach a frozen clip")
    run([f"load={T}/ice", *page(FREEZE, "tap=A", "tap=B"), f"save={T}/thaw"], 4)
    ok(frozen("thaw") == [0] and rows("thaw", "n") == rows("riff", "n") and clips("thaw") == clips("riff"), clips("thaw"))
    # editing a frozen clip is refused, moving and muting are not
    run([f"load={T}/ice", "down=A", "tap=RIGHT", "up=A", "tap=LEFT", f"save={T}/edit"])
    ok(clips("edit") == clips("ice"), "a frozen clip was resized")
    run([f"load={T}/ice", "tap=A", "tap=RIGHT", "tap=A", f"save={T}/move"])
    ok(int(clips("move")[0][4]) > 0 and frozen("move") == [BPM * 100], "a frozen clip did not move")
    # another tempo, or the file gone: the notes play
    run([f"load={T}/ice", "tempo=130", f"save={T}/tempo"])
    ok(frozen("tempo") == [0] and clips("tempo")[0][3] == "0", "tempo change kept stale audio")
    gone = (T / "ice").read_text().replace(next(iter(files("ice").values())), str(T / "gone.wav").replace("gone", "freeze-gone"))
    (T / "lost").write_text(gone)
    ok(peak(listen(f"load={T}/lost")) > .02, "a lost freeze file is silent")
    run([f"load={T}/lost", f"save={T}/lost2"])
    ok(frozen("lost2") == [0] and not files("lost2"), "a lost freeze file stays in the song")
    run([f"load={T}/ice", f"midiexport={T}/ice.mid", f"load={T}/riff", f"midiexport={T}/riff.mid"])
    ok((T / "ice.mid").read_bytes() == (T / "riff.mid").read_bytes(), "MIDI export skips frozen clips")
    # freezing over and over reuses places in the pool
    run([base] + page(FREEZE) + ["tap=A"] * 121 + ["tap=B", f"save={T}/many"], 14)
    ok(frozen("many") == [BPM * 100] and len(files("many")) == 1, "the 61st freeze found no place in the pool")

    # ---- BOUNCE IN PLACE ----
    run([base, *page(BOUNCE, "tap=A", "tap=B"), f"save={T}/bounce"], 4)
    c = clips("bounce")[0]
    ok(c[3] == "1" and frozen("bounce") == [0] and not rows("bounce", "n"), c)
    b = listen(f"load={T}/bounce")
    ok(abs(rms(b) / rms(live) - 1) < .05, "bounce changed the level")
    again = listen(f"load={T}/bounce")
    ok(apart(b, again) < 1e-6, "a bounced clip does not play the same twice")

    # ---- EXPORT: marked clips only; the loop range exactly, whatever the loop switch says ----
    (T / ".." ).resolve()
    renders = T.parent / "renders"
    before = set(renders.glob("*")) if renders.exists() else set()
    def new_file():
        f = sorted(set(renders.glob("*")) - before); ok(len(f) == 1, f"files written: {f}")
        x = read(f[0]); f[0].unlink(); return x
    two = song("two", ["0 48 45 110"], "384 384 1", "\nclip 1 0 0 384 384 -1\nlanes 4 1\nn 0 48 57 110\nclip 2 1 0 0 384 -1\nlanes 4 1\nn 192 48 45 120")
    run([two, *page(WAV, "tap=A")], 3)
    x = new_file()
    ok(len(x) == BAR + 2 * RATE, f"one clip: {len(x)} frames")
    ok(peak(x[:RATE // 2]) > .01, "the clip is not in its own export")
    solo = song("solo", ["0 48 45 110"])
    run([solo, *page(WAV, "tap=A")], 3); y = new_file()
    ok(abs(rms(x) / rms(y) - 1) < .1, "another clip sounds in the export")
    run([two, *page(SOURCE, "tap=A", "tap=DOWN", "tap=A")], 3)
    x = new_file()
    ok(len(x) == BAR and peak(x[:RATE // 2]) > .01, f"loop range: {len(x)} frames, want {BAR}")
    run([two, f"export={T}/all.wav"])
    x = read(T / "all.wav")
    ok(peak(x[4 * BAR:]) < .001, "a song export goes round the loop")

    # ---- TO SAMPLER, TO DRUM PAD ----
    run([base, *page(SAMPLER, "tap=A"), f"save={T}/smp"], 4)
    tr = rows("smp", "track")
    ok(len(tr) == 5 and tr[4][-1] == "RESAMPLE", tr)
    ok(len(files("smp")) == 1 and "resample-" in next(iter(files("smp").values())), files("smp"))
    run([f"load={T}/smp", "track=4", (.5, "noteon=60/110")], 2)
    ok(peak(read(T / "out.wav")[RATE // 2:]) > .01, "the new SAMPLER is silent")
    run([base, *page(SAMPLER, "tap=A", "tap=B"), "down=SELECT", "tap=Y", "up=SELECT", f"save={T}/smpu"], 4)
    ok(len(rows("smpu", "track")) == 4, "one undo must take the channel back")
    run([base, *page(PAD, "tap=RIGHT", "tap=A"), f"save={T}/pad"], 4)
    sl = rows("pad", "sample4all")
    ok(len(rows("pad", "track")) == 5 and len(sl) == 1 and sl[0][1] == "4" and sl[0][3] == "6", sl)
    run([f"load={T}/pad", "track=0", *page(PAD, "tap=RIGHT", "tap=RIGHT", "tap=A"), f"save={T}/pad2"], 4)
    sl = rows("pad2", "sample4all")
    ok(len(rows("pad2", "track")) == 5 and {s[3] for s in sl} == {"6", "7"}, "the second pad went somewhere else")

    # ---- RECORD: the armed channels, one file each ----
    duo = song("duo", ["0 90 45 110"], "0 384 0", "\nclip 1 1 0 0 384 -1\nlanes 4 1\nn 192 90 57 110")
    src = "\n".join((" ".join(l.split()[:7] + ["3"] + l.split()[8:]) if l.startswith("master ") else
                     " ".join(l.split()[:2] + ["1"] + l.split()[3:]) if l.split()[0] == "arm" and l.split()[1] in "01" else l)
                    for l in (T / "duo").read_text().splitlines())
    (T / "duo").write_text(src + "\n")
    run([duo, "down=START", "tap=A", "up=START", (1, "play"), (3.5, "stop"), (3.8, f"save={T}/chan")], 4)
    tr, cl = rows("chan", "track"), clips("chan")
    ok(len(tr) == 6 and all(t[4] == "1" for t in tr[4:]) and len(cl) == 4, (tr, cl))
    fs = files("chan"); a, b = (read(fs[int(c[6])]) for c in cl[2:])
    ok(peak(a[:RATE // 2]) > .01 and peak(b[:int(.9 * RATE)]) < 1e-3 and peak(b[RATE:int(1.5 * RATE)]) > .01, "the channels are not apart")
    solo0 = listen(duo, pre=["solo=0"])
    part = [l if not l.startswith("track ") else " ".join(l.split()[:4] + [str(int(l.split()[1] != "4"))] + l.split()[5:]) for l in (T / "chan").read_text().splitlines()]
    (T / "part").write_text("\n".join(part) + "\n")
    ok(abs(rms(listen(f"load={T}/part")[:BAR]) / rms(solo0[:BAR]) - 1) < .15, "the recorded channel is not as loud as the channel")

    # ---- OVERDUB: takes are layers; the first recording never changes ----
    def rec_src(name, n, loop=None):
        s = [" ".join(l.split()[:7] + [str(n)] + l.split()[8:]) if l.startswith("master ") else l for l in (T / name).read_text().splitlines()]
        if loop: s = ["loop " + loop if l.startswith("loop ") else l for l in s]
        (T / name).write_text("\n".join(s) + "\n")
    with wave.open(str(T / "bed.wav"), "wb") as f:
        f.setparams((2, 2, RATE, 0, "NONE", "NONE"))
        f.writeframes(array.array("h", [v for i in range(2 * BAR) for v in [int(3000 * math.sin(i * 2 * math.pi * 110 / RATE))] * 2]).tobytes())
    run(["new", f"tempo={BPM}", f"sample={T}/bed.wav", f"save={T}/bed"])
    rec_src("bed", 2, "0 384 1")
    bed = f"load={T}/bed"
    take = [(.5, "down=START"), "tap=A", "up=START", (1, "play"), (1 + 2 * 2 + 1, "stop")]       # two and a half turns of a one-bar loop
    run([bed, *take, (6.5, f"save={T}/dub1"), *page(UNDUB, "tap=A", "tap=B"), f"save={T}/dub0",
         "down=SELECT", "tap=Y", "up=SELECT", f"save={T}/dub1u"], 9, D4A_INPUT_TONE="1000")
    ok(dubs("dub1") == [1] and dubs("dub0") == [0] and dubs("dub1u") == [1], (clips("dub1"), clips("dub0")))
    ok(clips("dub1")[0][:7] == clips("bed")[0][:7] and len(clips("dub1")) == 1, "the first recording was changed")
    d = read(files("dub1")[int(clips("dub1")[0][10].split(":")[0])])
    ok(abs(len(d) - BAR) < 200, f"the take is {len(d)} frames, one turn is {BAR}")
    ok(.2 < peak(d) <= .8, peak(d))
    def tone(x, hz):
        n = len(x); return 2 * math.hypot(sum(v * math.cos(2 * math.pi * hz * i / RATE) for i, v in enumerate(x)), sum(v * math.sin(2 * math.pi * hz * i / RATE) for i, v in enumerate(x))) / n
    with_dub, without = (listen(f"load={T}/{n}")[RATE // 10:RATE // 10 + 4410] for n in ("dub1", "dub0"))
    ok(tone(with_dub, 1000) > .03 and tone(without, 1000) < .002, "the overdub is not heard, or stays after removing it")
    ok(abs(tone(with_dub, 110) / tone(without, 110) - 1) < .25, "the overdub replaced the first recording")
    # trimming the start keeps the take in place; over a MIDI clip it goes to a new channel
    late = (T / "dub1").read_text()
    ok(clips("dub1")[0][10].endswith(":0"), clips("dub1"))
    run([f"load={T}/dub1", "down=A", "tap=L2", "up=A", "tap=RIGHT", "tap=A", f"save={T}/trim"])
    ok(clips("trim")[0][10].endswith(":-24"), clips("trim"))
    rec_src("solo", 2, "0 384 0")
    run([solo, (.5, "down=START"), "tap=A", "up=START", (1, "play"), (2, "stop"), (2.5, f"save={T}/new")], 3, D4A_INPUT_TONE="1000")
    ok(len(rows("new", "track")) == 5 and len(clips("new")) == 2 and rows("new", "n") == rows("solo", "n"), clips("new"))

    # ---- a broken file is refused, not half loaded ----
    for bad in (":0", "99:0", "0:x", "0:999999"):
        (T / "bad").write_text(late.replace(clips("dub1")[0][10], bad, 1))
        run([base, f"load={T}/bad", f"save={T}/kept"])
        ok(rows("kept", "n") == rows("riff", "n"), f"loaded a clip with overdub {bad}")

print(f"RENDER OK: {checks} checks: freeze, bounce, export, sampler, pad, channel recording, overdubs")
