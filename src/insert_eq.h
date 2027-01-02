/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
#pragma once
#include <math.h>
/* Shared log controls and topology-preserving peaking filter coefficients.
 * The monitor takes the unity-peak band-pass output instead of the bell. */
static inline float ins_hz(float v) { return 20.f * exp2f(9.8f * v / 127); }
static inline float ins_db(float v) { return (v - 64.f) * .1875f; }
static inline float ins_q(float v) { return .25f * exp2f(5.f * v / 127); }
typedef struct { float g, k, gain; } InsBell;
static inline InsBell ins_bell(float f, float db, float q, int rate) {
    float a = exp2f(db * .0830482f);
    return (InsBell){ tanf(3.14159265f * fminf(.45f, f / rate)), 1 / (a * q), a*a - 1 };
}
