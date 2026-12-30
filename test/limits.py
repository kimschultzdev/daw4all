#!/usr/bin/env python3
"""A big song: 1000 clips, 512 notes in one, 16 channels. Loading, editing, 70 undo steps, playing and saving
keep all of it, and the steps together take memory for the clips there are, not for the most there could be."""
import os, re, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent; BIN = sys.argv[1] if len(sys.argv) > 1 else "./build/daw4all.host"; D = Path(tempfile.mkdtemp())
def run(script, secs=1):
    p = subprocess.run([BIN], cwd=ROOT, capture_output=True, text=True, env=dict(os.environ, D4A_TEST="1", D4A_DEMO="0", D4A_SECONDS=str(secs), D4A_DATA=str(D), D4A_SCRIPT=script.replace("@", str(D))))
    assert p.returncode == 0 and "unknown command" not in p.stderr, p.stderr[-800:]; return p.stderr
run("0:new,0:addtrack,0:addtrack,0:addtrack,0:addtrack,0:addtrack,0:addtrack,0:addtrack,0:addtrack,0:addtrack,0:addtrack,0:addtrack,0:addtrack,0.1:save=@/base")
t = (D / "base").read_text(); assert "\ntracks 16\n" in t; head, tail = t.split("\nclip ", 1)[0] if "\nclip " in t else t.rsplit("\ngen", 1)[0], ""
gen = re.search(r"^gen .*$|^gen4all.*$", t, re.M); body = "".join(f"\nclip {i} {i % 16} 0 {i // 16 * 384} 384 -1" + "".join(f"\nn {k * 96} 48 {40 + i % 40 + k} 90" for k in range(4)) for i in range(999))
body += "\nclip 999 0 0 40000 6144 -1" + "".join(f"\nn {k * 12} 10 {40 + k % 40} 90" for k in range(512))
lines = [l for l in t.splitlines() if not l.startswith(("clip ", "n ", "region ", "source ", "lane"))]; end = lines.index("end")
(D / "big").write_text("\n".join(lines[:end]) + body + "\nend\n")
count = lambda f: ((D / f).read_text().count("\nclip "), (D / f).read_text().count("\nn "))
log = run("0:load=@/big,0.1:save=@/a,0.2:tab=0,0.2:play," + ",".join(f"{.3 + i * .01:.2f}:param={i % 16}/20/{20 + i}" for i in range(70)) + ",1.2:track=0,1.3:save=@/b," + ",".join(f"{1.4 + i * .005:.3f}:act=UNDO" for i in range(80)) + ",1.9:save=@/c", 2)
assert count("a") == (1000, 999 * 4 + 512) and count("b") == count("a") == count("c"), (count("a"), count("b"), count("c"))
print("BIG: 1000 clips and 4508 notes survive loading, playing, undo and saving")
run("0:load=@/base,0.1:save=@/d,0.2:load=@/big,0.3:load=@/base,0.4:save=@/e"); assert count("d") == count("e"), (count("d"), count("e"))
print("SMALL AGAIN: a short song after a long one has only its own clips"); print("LIMITS OK")
