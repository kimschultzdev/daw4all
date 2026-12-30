#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""1.3.4: everything in the handheld binary is compiled with optimisation. sample4all.c once went to the
linker as source, without -O2: a drum hit cost up to 12 % of a core on the R36, while the host was fine."""
import re, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
out = subprocess.run(["make", "-Bn", "aarch64"], cwd=ROOT, capture_output=True, text=True)
assert out.returncode == 0, out.stderr[-500:]
lines = [l for l in out.stdout.replace("\\\n", " ").splitlines() if re.search(r"\.(c|cc|cpp)(\s|$)", l)]
units = [l for l in lines if re.search(r"\s-c\s", l)]
assert len(units) > 30, ("too few compiler calls found", len(units))
bad = [l for l in units if not re.search(r"\s-O[23s]\b", l)] + [l for l in lines if l not in units]
assert not bad, "compiled without optimisation:\n" + "\n".join(l[:200] + " ... " + l[-120:] for l in bad)
assert any("sample4all.c" in l for l in units), "sample4all.c is not compiled by a rule of its own"
print(f"optimised: OK, {len(units)} sources of the handheld build")
