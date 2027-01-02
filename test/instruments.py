#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.3.5: the SAMPLER's library.
1. the index and the files fit together: nothing missing, nothing left over, every key plays something;
2. every instrument plays at its usual key, at the bottom and at the top; the ones with a loop hold a long note, the
   others end; a released note ends; a break has its 16 slices, one per key from C2;
3. with little memory the instruments nobody plays go again and the ones of the song stay as they were;
4. a missing or damaged file: silence and the name kept in the song, nothing stops, the song keeps it when saved;
5. a song finds its instrument by name, also in a library with another order; exported right after loading it is there."""
import array, os, re, shutil, struct, subprocess, sys, wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "build/daw4all.host"); LIB = ROOT / "port/daw4all/sounds"
D = ROOT / "build/test-instruments"; shutil.rmtree(D, ignore_errors=True); D.mkdir(parents=True)
def run(tag, script, secs=3, **env):
    d = D / tag; d.mkdir(exist_ok=True); w = d / "a.wav"
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, **{"D4A_TEST": "1", "D4A_DEMO": "0", "D4A_SECONDS": str(secs), "D4A_DATA": str(d), "D4A_WAV": str(w), "D4A_SOUNDS": str(LIB), "D4A_SCRIPT": script.replace("@", str(d)), **env}))
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-800:]
    with wave.open(str(w)) as f: return p.stderr, array.array("h", f.readframes(f.getnframes()))
def part(x, a, b): return x[int(a * 44100) * 2: int(b * 44100) * 2]
def rms(x): return (sum(v * v for v in x[::3]) / max(1, len(x[::3]))) ** .5
DRY = "0.02:param=0/22/0,0.02:param=0/23/0,"

# 1
L, cat = {}, None
for l in (LIB / "index.txt").read_text().splitlines():
    if l.startswith("cat "): cat = l[4:]
    elif l.startswith("i "): f, n, trim, info = l[2:].split("|"); assert n not in L and len(n) < 32 and info and len(info) < 120, n; I = L[n] = dict(file=f, cat=cat, z=[], p={})
    elif l.startswith("p "): v = list(map(int, l[2:].split())); I["p"] = dict(zip(v[::2], v[1::2]))
    elif l.startswith("z "): I["z"].append(list(map(int, l[2:].split())))
files = {p.stem for p in LIB.glob("*.flac")}; assert files == {i["file"] for i in L.values()}, files ^ {i["file"] for i in L.values()}
assert len(L) >= 88 and len({i["cat"] for i in L.values()}) == 12, len(L)
def frames(f): b = (LIB / (f + ".flac")).read_bytes()[:42]; q = int.from_bytes(b[18:26], "big"); return q & (1 << 36) - 1                     # STREAMINFO
for n, i in L.items():
    total = frames(i["file"]); assert i["z"], n
    for lo, hi, root, vlo, vhi, take, cents, at, fr, la, lb in i["z"]: assert 0 <= lo <= hi <= 127 and 1 <= vlo <= vhi <= 127 and at + fr <= total and (not lb or la < lb <= fr), (n, at)
    for v in (1, 64, 127): assert all(any(z[0] <= k <= z[1] and z[3] <= v <= z[4] for z in i["z"]) for k in range(128)), (n, "keys without a sound at velocity", v)
print(f"INDEX: {len(L)} instruments in 12 categories, {sum(len(i['z']) for i in L.values())} recordings, {sum(p.stat().st_size for p in LIB.glob('*.flac')) / 1e6:.0f} MB")

# 2
err, _ = run("menu", "0:new,0:sounds", 1); menu = {m[2]: m[1] for m in re.finditer(r"menu (3/\d+/\d+) \| \d+ \| \d+ \| (.+)", err) if not m[1].startswith("3/0/")}; assert set(L) <= set(menu), set(L) - set(menu)
def plays(n):
    i = L[n]; key = 36 if i["cat"] == "BASS" else 60; p = i["p"]; sliced = p.get(15, 0) * 3 // 128 == 2; tag = re.sub(r"\W", "_", n); s = f"0:new,0:track=0,0:sound={menu[n]}," + DRY
    if sliced:
        x = run(tag, s + ",".join(f"{.1 + k * .25:.2f}:noteon={36 + pad}/110" for k, pad in enumerate((3,10,1,14,8,2,11,5,9,15,6,0,13,7,4,12))), 5)[1]; q = [rms(part(x, .1 + k * .25, .3 + k * .25)) for k in range(16)]
        assert min(q) > 15, (n, "a slice is silent", [round(v) for v in q]); return "slices"
    held = p.get(2, 0) * 3 // 128 > 0 and p.get(15, 0) * 3 // 128 == 0; lo, hi = min(z[2] for z in i["z"]), max(z[2] for z in i["z"])
    x = run(tag, s + f"0.1:noteon={key}/100,5.5:noteoff={key},8.5:noteon={lo}/100,8.9:noteoff={lo},10:noteon={hi}/100,10.4:noteoff={hi}", 12)[1]
    assert rms(part(x, .1, 1.1)) > 60 or i["cat"] == "FX" and rms(part(x, .1, 5)) > 30, (n, "too quiet", rms(part(x, .1, 1.1))); assert rms(part(x, 8.5, 9.2)) > 15 and rms(part(x, 10, 10.6)) > 8, (n, "silent at an end", rms(part(x, 8.5, 9.2)), rms(part(x, 10, 10.6)))
    if held:
        a, b = rms(part(x, 1.5, 3)), rms(part(x, 4, 5.4)); assert b > .25 * a, (n, "a held note dies", a, b)
        assert rms(part(x, 8, 8.4)) < .25 * b, (n, "a released note goes on", b, rms(part(x, 8, 8.4)))
    assert max(abs(v) for v in x) < 32000, (n, "clips"); return "held" if held else "struck"
def safe(n):
    try: return plays(n)
    except AssertionError as e: return "BAD " + str(e)[-400:]
with ThreadPoolExecutor(6) as ex: kinds = list(ex.map(safe, L))
assert not any(k[:3] == "BAD" for k in kinds), "\n".join(k for k in kinds if k[:3] == "BAD")
print(f"SOUND: {kinds.count('held')} hold a note, {kinds.count('struck')} ring out, {kinds.count('slices')} have 16 slices; none silent at either end")

# 3
names = [n for n in L if n not in ("GRAND PIANO",)][:30]
walk = f"0:new,0:track=0,0:sound={menu['GRAND PIANO']},{DRY}0:track=1," + ",".join(f"{.1 + i * .05:.2f}:sound={menu[n]}" for i, n in enumerate(names)) + ",2:track=0,2.2:noteon=60/110,2.4:noteon=48/60"
few, lots = run("few", walk, 4, D4A_SOUNDMEM="30"), run("lots", walk, 4, D4A_SOUNDMEM="2000")
assert few[0].count("leaves the memory") > 10 and "GRAND PIANO leaves" not in few[0] and "leaves the memory" not in lots[0], few[0].count("leaves the memory")
assert part(few[1], 2.1, 3.9) == part(lots[1], 2.1, 3.9) and rms(part(few[1], 2.2, 2.6)) > 60, "an instrument of the song changed"
print("MEMORY: unused instruments make room, the ones of the song stay")

# 4
bad = D / "bad"; shutil.copytree(LIB, bad); g = bad / (L["GRAND PIANO"]["file"] + ".flac"); c = bad / (L["CLARINET"]["file"] + ".flac"); g.write_bytes(g.read_bytes()[:90000]); c.unlink()
for n in ("GRAND PIANO", "CLARINET"):
    err, x = run("bad", f"0:new,0:track=0,0:sound={menu[n]},{DRY}0.1:noteon=60/110,0.5:tab=2,0.6:save=@/s.d4a,0.7:load=@/s.d4a,0.8:noteon=62/100,0.9:save=@/t.d4a", 2, D4A_SOUNDS=str(bad)); t = (D / "bad/t.d4a").read_text()
    assert rms(x) < 3 and re.search(rf"^arm 0 .* {n}$", t, re.M), (n, rms(x))
# 5
run("mk", f"0:new,0:track=0,0:sound={menu['CLARINET']},{DRY}0.1:save=@/s.d4a", 1); song = D / "mk/s.d4a"; play = "0.3:noteon=65/100"; here = run("here", f"0:load={song},{play}", 2)[1]; assert rms(part(here, .3, 1.5)) > 60
text = (LIB / "index.txt").read_text(); blocks = re.split(r"(?m)^(?=cat )", text); other = D / "other"; shutil.copytree(LIB, other); (other / "index.txt").write_text(blocks[0] + "".join(reversed(blocks[1:])))
assert run("there", f"0:load={song},{play}", 2, D4A_SOUNDS=str(other))[1] == here, "the song plays another instrument when the library changes its order"
none = run("none", f"0:load={song},{play},1:save=@/u.d4a", 2, D4A_SOUNDS=str(D / "nowhere"), D4A_WAVE=str(ROOT / "port/daw4all/wave")); shutil.rmtree(other); shutil.rmtree(bad)
run("clip", f"0:new,0:track=0,0:sound={menu['CLARINET']},0:tab=3,0.05:gen=0/3/0,0.2:play,4.5:tap=Y,4.8:save=@/c.d4a", 5); run("export", f"0:load={D}/clip/c.d4a,0:export=@/bounce.wav", 1)
with wave.open(str(D / "export/bounce.wav")) as f: assert rms(array.array("h", f.readframes(44100 * 4))) > 60, "exported without its instrument"
print("SONGS: found by name in any order, a missing file is kept by name, exports have their instruments")
shutil.rmtree(D); print("INSTRUMENTS OK")
