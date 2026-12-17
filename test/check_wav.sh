#!/bin/sh
# Checks the smoke-test WAV: 16-bit stereo; at 120 BPM, 2 s of play = 4 clicks.
# Counts click onsets (|sample| over 3000 after 0.2 s of quiet) with od + awk.
f="$1"
[ -f "$f" ] || { echo "check_wav: $f missing"; exit 1; }
n=$(od -An -v -t d2 -j 44 "$f" | awk '
  { for (i = 1; i <= NF; i += 2) { s = $i < 0 ? -$i : $i; k++;
      if (s > 3000) { if (k - last > 8820) { c++; first = first ? first : k } last = k } } }
  END { print c + 0 }')
if [ "$n" -eq 4 ]; then echo "check_wav: OK, 4 clicks"; else echo "check_wav: FAIL, $n clicks (want 4)"; exit 1; fi
