# seq4all core inside daw4all

A snapshot of seq4all's engine (`src/core`, `src/ui`, GPL-3.0-or-later, by Kim Schultz)
used by daw4all's GEN channels. `app.c` (the FM-1 shell) is left out; daw4all's
`src/gen.c` takes its place. Lines changed for daw4all are marked `daw4all:` (clock.c:
the event's source engine, and `clock_follow*` so daw4all's playhead drives the pulses).
