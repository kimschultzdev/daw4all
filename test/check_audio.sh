#!/bin/sh
# Checks a rendered WAV is real music: not silent, never clipping (the limiter
# holds the peak under -0.5 dB, so |sample| must stay below 31000).
f="$1"
min="${2:-200}"   # mean level below this = too quiet (a sparse loop alone needs less)
[ -f "$f" ] || { echo "check_audio: $f missing"; exit 1; }
od -An -v -t d2 -j 44 "$f" | awk -v min="$min" '
  { for (i = 1; i <= NF; i++) { s = $i < 0 ? -$i : $i; n++; sum += s; if (s > pk) pk = s } }
  END { avg = sum / (n ? n : 1);
        printf "check_audio: %d samples, peak %d, mean level %d\n", n, pk, avg;
        if (avg < min) { print "check_audio: FAIL, too quiet"; exit 1 }
        if (pk >= 31000) { print "check_audio: FAIL, clipping"; exit 1 }
        print "check_audio: OK" }'
