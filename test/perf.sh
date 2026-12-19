#!/bin/sh
# Host benchmark regression guard. The threshold is intentionally conservative:
# the R36 target is measured separately with port/daw4all/bench.sh.
set -eu
out=$(D4A_TEST=1 D4A_BENCH=5 D4A_DEMO=1 ./build/daw4all.host 2>&1)
printf '%s\n' "$out"
rate=$(printf '%s\n' "$out" | sed -n 's/.*(\([0-9][0-9.]*\)x realtime).*/\1/p' | tail -1)
[ -n "$rate" ] || { echo 'perf: benchmark did not report realtime factor' >&2; exit 1; }
awk -v r="$rate" 'BEGIN { if (r < 20) { printf "perf: %.1fx is below 20x threshold\n", r; exit 1 } printf "perf: %.1fx realtime (threshold 20x)\n", r }'
