#!/bin/sh
# daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
# SPDX-License-Identifier: GPL-3.0-or-later
# Copy the engines from their own repos (next to daw4all) into third_party/.
# Each repo is the source of truth: change the engine there, then run `make sync`.
set -e
cd "$(dirname "$0")/.."
ROOT=..
for r in seq4all wave4all sample4all; do
  [ -d "$ROOT/$r" ] || { echo "sync: $ROOT/$r not found (clone it next to daw4all)"; exit 1; }
done
TP=third_party
# seq4all: the engine and its drawing code, without app.c (the FM-1 shell; daw4all's src/gen.c replaces it)
for f in "$ROOT"/seq4all/src/core/*.c "$ROOT"/seq4all/src/core/*.h; do
  [ "$(basename "$f")" = app.c ] || cp "$f" "$TP/seq4all/core/"
done
rsync -a --delete "$ROOT/seq4all/src/ui/" "$TP/seq4all/ui/"
# wave4all: Vital's synthesis engine (without its test references), the shim, pffft, wavetables
rsync -a --delete --exclude reference "$ROOT/wave4all/engine/vital/" "$TP/wave4all/vital/"
rsync -a --delete "$ROOT/wave4all/engine/shim/" "$TP/wave4all/shim/"
rsync -a --delete "$ROOT/wave4all/third_party/pffft/" "$TP/wave4all/pffft/"
cp "$ROOT/wave4all/engine/pffft_unit.c" "$ROOT/wave4all/engine/vital_unity.cpp" \
   "$ROOT/wave4all/src/wavetables.cpp" "$ROOT/wave4all/src/wavetables.h" "$TP/wave4all/"
# sample4all
cp "$ROOT/sample4all/src/sample4all.c" "$ROOT/sample4all/src/sample4all.h" "$ROOT/sample4all/src/sample4all_kits.h" "$TP/sample4all/"
# These original recordings belong to the daw4all song reader, not to the current kit bank.
rsync -a --delete --exclude '/1.3.4/' "$ROOT/sample4all/kits/" port/daw4all/kits/
v() { sed -n "s/^VERSION = //p" "$ROOT/$1/Makefile"; }
cat > "$TP/ENGINES" <<EOV
seq4all $(v seq4all) $(git -C "$ROOT/seq4all" rev-parse --short HEAD)
wave4all $(v wave4all) $(git -C "$ROOT/wave4all" rev-parse --short HEAD)
sample4all $(v sample4all) $(git -C "$ROOT/sample4all" rev-parse --short HEAD)
EOV
cat "$TP/ENGINES"
git status --short -- "$TP" | sed 's/^/sync: /'
echo "sync: done. Run make test, then commit."
