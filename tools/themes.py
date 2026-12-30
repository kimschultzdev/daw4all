#!/usr/bin/env python3
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
"""src/ui/themes.json -> src/ui/themes.h, and the check that everything stays readable in every theme.
--check only checks, and that themes.h is up to date."""
import json, sys
from pathlib import Path
UI = Path(__file__).resolve().parent.parent / "src/ui"
KEYS = "bg panel panel2 line line2 text dim faint accent play warn rec mute solo info purple pink green edit_bg edit_fg proj_bg proj_fg".split()
def lum(h): return sum(w * (x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4) for w, x in zip((.2126, .7152, .0722), (int(h[k:k + 2], 16) / 255 for k in (1, 3, 5))))
def contrast(a, b): a, b = sorted((lum(a), lum(b)), reverse=True); return (a + .05) / (b + .05)
#        what     on       at least (WCAG: 4.5 = body text, 3 = large text and controls)
RULES = [("text", "panel", 9), ("text", "panel2", 8), ("dim", "panel", 4.5), ("faint", "panel", 2.6), ("accent", "panel", 3.4), ("play", "panel", 3), ("rec", "panel", 3), ("warn", "panel", 2.9), ("edit_fg", "edit_bg", 4.5), ("proj_fg", "proj_bg", 4.5)]
def main():
    themes = json.loads((UI / "themes.json").read_text())["themes"]; bad = []
    for t in themes:
        bad += [f"{t['name']}: {a} on {b} is {contrast(t[a], t[b]):.1f}, needs {r}" for a, b, r in RULES if contrast(t[a], t[b]) < r]
        bad += [f"{t['name']}: channel colour {i + 1} on panel is {contrast(c, t['panel']):.1f}, needs 2.8" for i, c in enumerate(t["track"]) if contrast(c, t["panel"]) < 2.8]
        assert len(t["track"]) == 16 and len(t["cat"]) == 8 and len(t["name"]) <= 12, t["name"]
    h = "/* Written by tools/themes.py from themes.json: do not edit. */\n#define NTHEMES %d\nstatic const char *const THEME_NAME[NTHEMES] = { %s };\nstatic const ThemeDef THEME_DEFS[NTHEMES] = {\n" % (len(themes), ", ".join(f'"{t["name"]}"' for t in themes))
    c = lambda v: ", ".join("0x" + x[1:] for x in v)
    for t in themes: h += f"    {{   /* {t['name']} */\n        {c(t[k] for k in KEYS[:10])},\n        {c(t[k] for k in KEYS[10:18])},\n        {c(t[k] for k in KEYS[18:])},\n        {{ {c(t['track'][:8])},\n          {c(t['track'][8:])} }},\n        {{ {c(t['cat'])} }}\n    }},\n"
    h += "};\n/* the order SETTINGS goes through them: dark, then light */\nstatic const unsigned char THEME_ORDER[NTHEMES] = { %s };\n" % ", ".join(str(i) for i in sorted(range(len(themes)), key=lambda i: (lum(themes[i]["bg"]) > .3, i)))
    if "--check" in sys.argv: bad += [] if (UI / "themes.h").read_text() == h else ["themes.h is older than themes.json: run tools/themes.py"]
    else: (UI / "themes.h").write_text(h)
    print("\n".join(bad) if bad else f"themes: {len(themes)}, all readable"); return bool(bad)
if __name__ == "__main__": sys.exit(main())
