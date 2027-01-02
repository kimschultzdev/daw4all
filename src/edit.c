/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* edit.c -- what the buttons do. The pad (input.c) turns buttons into
 * actions; do_action() here gives each action its meaning on the tab that
 * is showing. Also: recording (notes, stick automation, audio), the sample
 * browser and the settings pages (save / load, export, pad + MIDI mapping).
 *
 * Conventions, the same on every tab so the hands learn them once:
 *   d-pad           move the cursor
 *   hold A + d-pad  change the thing under the cursor (left/right fine, up/down coarse)
 *   A               make / select / toggle       B  delete / reset
 *   X               the tab's "other" function   Y  listen
 *   L1 / R1         tabs                         L2 / R2  zoom (pads on PERFORM)
 *   hold SELECT     editing layer                hold START  project layer
 *
 * Every change to the song goes through undo_push() first and is made
 * between song_lock() / song_unlock() (see song.h). */
#include "daw.h"
#include "sampler.h"
#include "library.h"
#include "fx.h"
#include "live.h"
#include "wave.h"
#include "midiclock.h"
#include <dirent.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* Since 1.23 the code lives in edit/, one file per tab or job, included here in this
 * order. They stay one translation unit: a part may use any static helper or variable
 * from the parts before it, and nothing new is exported. Add new code to the part it
 * belongs to; a helper two tabs need goes in common.c. */
#include "edit/common.c"
#include "edit/tour.c"
#include "edit/lanes.c"
#include "edit/arrange.c"
#include "edit/roll.c"
#include "edit/cut.c"
#include "edit/synth.c"
#include "edit/mix.c"
#include "edit/matrix.c"
#include "edit/gen.c"
#include "edit/perform.c"
#include "edit/record.c"
#include "edit/browser.c"
#include "edit/render.c"
#include "edit/slice.c"
#include "edit/settings.c"
#include "edit/actions.c"
#include "edit/pointer.c"
#include "edit/keys.c"
#include "edit/frame.c"
