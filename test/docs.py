#!/usr/bin/env python3
"""The documents say what the program does: docs/daw4all.json is what it writes itself, docs/song-format.json
knows every line of a saved song, and the guides name every page, effect, theme and shortcut there is."""
import json, os, re, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"; D = Path(tempfile.mkdtemp())
def run(script, **env):
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_SECONDS="1", D4A_DATA=str(D), D4A_SCRIPT=script, **env))
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-900:]
run(f"0:new,0.1:docs={D}/now.json", D4A_DEMO="0")
now, kept = (D / "now.json").read_text(), (ROOT / "docs/daw4all.json").read_text(); J = json.loads(now)
assert now == kept, "docs/daw4all.json is out of date: make docs-json"
assert J["version"] == re.search(r"^VERSION *= *(\S+)", (ROOT / "Makefile").read_text(), re.M)[1], "Makefile and daw.h have different versions"
nums = sorted(s["number"] for s in J["channel_settings"]); n = (ROOT / "src/song.h").read_text(); n = n[n.index("enum { P_M1"):n.index("NPARAMS };")]
assert nums == list(range(len(re.findall(r"\bP_\w+(?=,)", re.sub(r"/\*.*?\*/", "", n, flags=re.S))))), f"the pickers miss or repeat a setting: {nums}"
sounds = {i["name"]: sum(len(c["sounds"]) for c in i["categories"]) for i in J["instruments"]}
print("daw4all.json:", ", ".join(f"{n} {k}" for k, n in sounds.items()), "|", len(J["return_effects"]), "return effects,", len(J["live_effects"]), "live,", len(J["themes"]), "themes")

fmt = {l["tag"]: l for l in json.loads((ROOT / "docs/song-format.json").read_text())["lines"]}
songs = [D / "demo.d4a"] + sorted((ROOT / "test/songs").glob("*.d4a")); run(f"0:demo,0:gen=1/3/0,0.2:save={D}/demo.d4a", D4A_DEMO="1"); seen = set()
free = {"name", "track", "gen", "sample", "gen4all"}                    # they end in text
for f in songs:
    for l in f.read_text().splitlines():
        tag, *rest = l.split(" "); assert tag in fmt, f"{f.name}: '{tag}' is not in song-format.json"; seen.add(tag); d = fmt[tag]
        if f == songs[0] and tag not in free and "then_repeats" not in d and "added_later" not in d: assert len(rest) == len(d["fields"]), (l, d["fields"])
saved = (ROOT / "src/song.c").read_text(); saved = saved[saved.index("int song_save("):saved.index("gen_write(f);")]
tags = {t for s in re.findall(r'"((?:[^"\\]|\\.)*)"', saved) for t in re.findall(r"(?:^|\\n)([a-z][a-z0-9]*)(?= |\\n)", s)} - {"rb", "wb"}
assert tags <= set(fmt), f"song_save writes {sorted(tags - set(fmt))}, not in song-format.json"
print(f"song-format.json: {len(fmt)} kinds of line, {len(seen)} of them met in {len(songs)} songs, {len(tags)} in the code that saves")

guide = (ROOT / "port/daw4all/CONTROLS.md").read_text(); up = guide.upper()
miss = [e["name"] for k in ("return_effects", "live_effects") for e in J[k] if e["name"].upper() not in up and e["name"] != "OFF"]
miss += [t for t in J["themes"] if t.upper() not in up] + [p for p in J["pages"] if p.upper() not in up] + [e["name"] for e in J["gen_engines"] if e["name"].upper() not in up]
keys = up[up.index("## MOUSE AND KEYBOARD"):]
miss += [k["does"] for k in J["keyboard"] if not all(w in keys for w in re.findall(r"\w+", k["keys"].upper()) if len(w) > 1 or w.isalpha())]
assert not miss, f"CONTROLS.md does not name {miss}"
for f in (ROOT / "platform").glob("*/README-*.txt"):                    # packed into the downloads
    t = f.read_text(); assert "H lists every shortcut" in t and "Keyboard: Z = A" not in t, f"{f.name} describes another keyboard layout"
for f in ["README.md", *(str(p.relative_to(ROOT)) for p in (ROOT / "docs").glob("*.md")), "port/daw4all/CONTROLS.md"]:
    for link in re.findall(r"\]\((?!https?:|#|mailto:)([^)#]+)", (ROOT / f).read_text()): assert ((ROOT / f).parent / link).exists(), f"{f}: no {link}"
print("CONTROLS.md names every page, effect, engine, theme and shortcut; links lead somewhere"); print("DOCS OK")
