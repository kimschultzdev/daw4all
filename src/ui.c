/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* ui.c -- all drawing.
 *
 * One font atlas (Barlow Condensed SemiBold + Bold at four sizes picked from
 * the grid unit), every glyph of a frame batched into one geometry call.
 * Knobs and rings are drawn as triangle strips, also batched. The layout
 * comes from g_lay (layout_compute), nothing is placed in fixed pixels.
 *
 * Drawing is cheap by design: nothing is drawn unless something changed
 * (main.c), waveforms come from precomputed peak overviews, and text,
 * knobs and rings are batched into a handful of geometry calls a frame. */
#include "daw.h"
#include "sampler.h"
#include "library.h"
#include "fx.h"
#include "live.h"
#include "lite/lite.h"
#include "wave.h"
#include "../third_party/stb_truetype.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Since 1.23 the drawing code lives in ui/, one file per tab, included here in this
 * order as one translation unit (static helpers stay private; later parts use earlier
 * ones). Primitives, fonts and the layout grid are in base.c. */
#include "ui/base.c"
#include "ui/bars.c"
#include "ui/arrange.c"
#include "ui/roll.c"
#include "ui/synth.c"
#include "ui/matrix.c"
#include "ui/gen.c"
#include "ui/mix.c"
#include "ui/perform.c"
#include "ui/overlays.c"
#include "ui/frame.c"
