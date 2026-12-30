# sample4all inside daw4all

A copy of sample4all 1.2 (`sample4all.c`, `sample4all.h`, `sample4all_kits.h`, GPL-3.0-or-later, by Kim
Schultz). The project lives in its own repo, `sample4all/`; change it there and run `make sync`, which
also copies the recorded kits to `port/daw4all/kits/`. `src/kits.c` reads those files.
