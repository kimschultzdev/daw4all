#!/bin/bash
# PORTMASTER: daw4all bench.sh
# daw4all bench -- no window, no audio device: renders the demo through the
# engine as fast as possible and runs every preset. Kim: run this from Ports,
# then send ports/daw4all-bench/bench.txt and presets.txt.
DIR="$(cd "$(dirname "$0")" && pwd)"
GAMEDIR="$DIR/daw4all"
OUT="$DIR/daw4all-bench"
BIN="$GAMEDIR/daw4all.$(uname -m)"
[ -x "$BIN" ] || BIN="$GAMEDIR/daw4all.aarch64"
mkdir -p "$OUT"
cd "$GAMEDIR" || exit 1
echo "daw4all bench $(date)" > "$OUT/bench.txt"
echo "device: $(uname -m), $(cat /etc/os-release 2>/dev/null | head -1)" >> "$OUT/bench.txt"
echo "cpu governor: $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null)" >> "$OUT/bench.txt"
echo "cpu max: $(cat /sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq 2>/dev/null)" >> "$OUT/bench.txt"
D4A_TEST=1 D4A_DEMO=1 D4A_DATA="$OUT/data" D4A_RES=720x720 D4A_BENCH=30 \
  "$BIN" >> "$OUT/bench.txt" 2>&1
echo "exit: $?" >> "$OUT/bench.txt"
# 1.15: the same demo with WAVE on 1, 2 and 3 channels, and with a GEN channel
for W in 1 2 3; do
  D4A_TEST=1 D4A_DEMO=1 D4A_DATA="$OUT/data" D4A_RES=720x720 D4A_BENCH=20 D4A_ENGINE=1 D4A_WAVEMAX=$W \
    "$BIN" 2>&1 | grep "bench:" >> "$OUT/bench.txt"
done
D4A_TEST=1 D4A_DEMO=1 D4A_DATA="$OUT/data" D4A_RES=720x720 D4A_BENCH=20 D4A_GEN=1 \
  "$BIN" 2>&1 | grep "bench:" >> "$OUT/bench.txt"
D4A_TEST=1 D4A_DEMO=1 D4A_DATA="$OUT/data" D4A_BENCH=30 D4A_KIT=1 \
  "$BIN" 2>&1 | grep "bench:" >> "$OUT/bench.txt"
D4A_PLUGTEST=1 "$BIN" > "$OUT/presets.txt" 2>&1
echo "exit: $?" >> "$OUT/presets.txt"
tail -1 "$OUT/bench.txt"
echo "written: $OUT/bench.txt, $OUT/presets.txt"
