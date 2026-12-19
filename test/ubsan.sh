#!/bin/sh
# UBSan hardening pass. This intentionally rebuilds the host with sanitizer
# flags, runs the full offline suite, then rebuilds the normal host binary.
set -eu
make clean
make host CFLAGS='-O1 -g -fsanitize=undefined -fno-omit-frame-pointer -std=gnu11' \
  CXXFLAGS='-O1 -g -fsanitize=undefined -fno-omit-frame-pointer -std=c++17' \
  LDFLAGS='-fsanitize=undefined'
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 make test
make clean
make host
printf '%s\n' 'ubsan: full offline suite passed'
