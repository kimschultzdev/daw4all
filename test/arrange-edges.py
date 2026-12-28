#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise actual ARRANGE controls, serialized windows and rendered audio."""
import array, math, os, subprocess, sys, wave
from pathlib import Path

BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"
D = Path("build/test-arrange-edges").resolve()
D.mkdir(parents=True, exist_ok=True)

def run(script, wav=False, second=3):
    env = dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS="5" if wav else "2",
               D4A_DATA=str(D), D4A_SCRIPT=script)
    if wav:
        env["D4A_WAV"] = str(D / "out.wav")
    subprocess.run([BIN], env=env, capture_output=True, check=True)
    if wav:
        with wave.open(str(D / "out.wav")) as f:
            f.setpos(second * f.getframerate())
            return max(map(abs, array.array("h", f.readframes(f.getframerate() // 2))))

run(f"0:new,0.1:save={D}/empty.d4a")
base = (D / "empty.d4a").read_text().splitlines()

def fixture(clip, loop_start=384):
    lines = ["bpm 120" if l.startswith("bpm ") else f"loop {loop_start} 384 0" if l.startswith("loop ") else l
             for l in base if l != "end"]
    (D / "in.d4a").write_text("\n".join(lines + [clip, "end", ""]))

select = f"0:load={D}/in.d4a,0:track=0,0:bar=0,0:tap=A,"
crop = "0.1:down=SELECT,0.11:tap=R1,0.12:up=SELECT,"
save = f"0.8:save={D}/out.d4a"
rate = 44100
# 16 s source, CUT trims to 2..14 s; +12 plays it in 6 s. Only the
# middle bar (6..10 s in either direction) should be silent.
with wave.open(str(D / "tone.wav"), "wb") as f:
    f.setparams((1, 2, rate, 0, "NONE", ""))
    tone = array.array("h", (int(12000 * math.sin(880 * math.pi * i / rate)) for i in range(rate)))
    f.writeframes(tone * 6 + array.array("h", [0]) * (4 * rate) + tone * 6)

def audio(reverse, loop_start=384):
    fixture(f"sample 0 {D}/tone.wav\nclip 0 0 1 0 1152 0\ned .125 .875 0 0 0 12 0 0 {reverse} 1", loop_start)

for reverse in (0, 1):
    audio(reverse)
    peak = run(select + crop + save + ",0.9:play", True)
    assert peak < 50, (reverse, peak)
    assert run(f"0:load={D}/out.d4a,0.9:play", True) < 50
    assert "clip 0 0 1 384 384 0" in (D / "out.d4a").read_text()
    assert run(select + "0.9:play", True, second=1) > 500  # audible source
print("ARRANGE audio crop: pitched CUT source, both directions, live and reloaded")

left = "0.1:down=A,0.11:tap=L2,0.12:up=A,0.2:tap=RIGHT,0.25:tap=B,"
right = "0.3:down=A,0.31:tap=R2,0.32:up=A,0.4:tap=LEFT,0.45:tap=A,"
restore = ("0.5:down=A,0.51:tap=L2,0.52:up=A,0.55:tap=LEFT,0.56:tap=A,"
           "0.6:down=A,0.61:tap=R2,0.62:up=A,0.65:tap=RIGHT,0.66:tap=B,")
notes = "n 0 12 60 90\nn 744 12 62 90"
fixture("clip 0 0 0 0 768 -1\n" + notes)
run(select + left + right + save)
out = (D / "out.d4a").read_text()
assert "clip 0 0 0 24 720 -1" in out and "region 0 24 720" in out and notes in out, out[-250:]
run(f"0:load={D}/out.d4a,0:track=0,0:bar=1," + restore + save)
out = (D / "out.d4a").read_text()
assert "clip 0 0 0 0 768 -1" in out and notes in out, out[-250:]
print("ARRANGE MIDI: trim both sides, retain notes, restore after reload")

def read_ed():
    return [float(x) for x in next(l for l in (D / "out.d4a").read_text().splitlines() if l.startswith("ed ")).split()[1:]]

for reverse in (0, 1):
    # The first bar is asymmetric: reverse must keep the high source end.
    audio(reverse, loop_start=0)
    assert run(select + crop + save + ",0.9:play", True, second=1) > 500
    expected = (.625, .875) if reverse else (.125, .375)
    assert all(abs(x - y) < .00001 for x, y in zip(read_ed(), expected)), read_ed()
    audio(reverse)
    run(select + left + right + save)
    ed = read_ed()
    assert "clip 0 0 1 24 1104 0" in (D / "out.d4a").read_text()
    assert abs(ed[reverse] - (.859375 if reverse else .140625)) < .00001, ed
    run(f"0:load={D}/out.d4a,0:track=0,0:bar=1," + restore + save)
    ed = read_ed()
    assert "clip 0 0 1 0 1152 0" in (D / "out.d4a").read_text()
    assert abs(ed[0] - .125) < .00001 and abs(ed[1] - .875) < .00001, ed
print("ARRANGE audio: trim left/right and reveal pitched source after reload")

fade_in = ("0.1:down=A,0.11:down=SELECT,0.12:tap=L2,0.13:up=SELECT,0.14:up=A,"
           "0.2:tap=RIGHT,0.23:tap=RIGHT,0.25:tap=A,")
fade_out = ("0.3:down=A,0.31:down=SELECT,0.32:tap=R2,0.33:up=SELECT,0.34:up=A,"
            "0.4:tap=RIGHT,0.45:tap=B,")
audio(0)
run(select + fade_in + fade_out + save)
assert read_ed()[3:5] == [.02, .01], read_ed()
run(select + fade_in + fade_out + "0.6:down=SELECT,0.61:tap=Y,0.62:up=SELECT," + save)
assert read_ed()[3:5] == [.02, 0], read_ed()
print("ARRANGE fades: independent controls, A/B finish, one undo")
