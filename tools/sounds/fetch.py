# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""fetch.py : downloads the recordings recorded.py asks for, only those, and only from repositories that are CC0-1.0"""
import json, os, re, subprocess, sys, urllib.parse
from concurrent.futures import ThreadPoolExecutor
from recorded import *
SOUND = re.compile(r"\.(wav|flac)$", re.I)
def gh(path): return json.loads(subprocess.run(["gh", "api", path], capture_output=True, text=True, check=True).stdout)
def tree(src):
    f = os.path.join(SRC, src + ".json")
    if not os.path.exists(f):
        repo = SOURCES[src][0]; r = gh(f"repos/{repo}"); lic = (r["license"] or {}).get("spdx_id"); assert lic == "CC0-1.0", (repo, "licence is", lic)
        c = gh(f"repos/{repo}/commits/{r['default_branch']}")["sha"]; t = gh(f"repos/{repo}/git/trees/{c}?recursive=1"); assert not t["truncated"], repo
        json.dump(dict(repo=repo, commit=c, license=lic, files={x["path"]: x["size"] for x in t["tree"] if x["type"] == "blob" and SOUND.search(x["path"])}), open(f, "w"))
    return json.load(open(f))
def wanted(src, rx): return [p for p in tree(src)["files"] if re.search(rx, p)]
def path(src, p): return os.path.join(SRC, src, p)
def asks(): yield from ((s, w) for _, s, w, _, _ in T.values()); yield from ((s, w) for v in SPLIT.values() for s, w, _, _ in v[3]); yield from EXTRA
def get(j):
    src, p, size = j; f = path(src, p)
    if os.path.exists(f) and os.path.getsize(f) == size: return 0
    os.makedirs(os.path.dirname(f), exist_ok=True); t = tree(src); subprocess.run(["curl", "-sSfL", "--retry", "4", "-o", f, f"https://raw.githubusercontent.com/{t['repo']}/{t['commit']}/{urllib.parse.quote(p)}"], check=True)
    assert os.path.getsize(f) == size, (p, os.path.getsize(f), size); return size
if __name__ == "__main__":
    os.makedirs(SRC, exist_ok=True); jobs = {}
    for s, w in asks():
        g = wanted(s, w); print(f"{len(g):4d} {s:9s} {w}" if g else f"NOTHING {s} {w}")
        for p in g: jobs[(s, p)] = tree(s)["files"][p]
    print(len(jobs), "files,", sum(jobs.values()) // 1000000, "MB")
    if "--list" in sys.argv: sys.exit()
    with ThreadPoolExecutor(12) as ex: print("downloaded", sum(ex.map(get, [(s, p, z) for (s, p), z in jobs.items()])) // 1000000, "MB")
