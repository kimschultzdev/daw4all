/* SPDX-License-Identifier: GPL-3.0-or-later
 * seq4all: a MIDI sequencer firmware for the M-VAVE FM-1.
 * Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 *
 * s4a_lib.h: the bits of libm and libc the core uses, as its own code. The FM-1's firmware links no libm and its
 * libc has memcpy, memset and memcmp only (fm1-base builds with -fno-builtin, so every call is a real call). The
 * same code runs in the simulator, so a screenshot or a MIDI log there is what the FM-1 does.
 * Only for drawing and the particle physics: nothing here needs more than ~1e-6. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define S4_PI 3.14159265358979f

/* the FM-1's libc has these three and no string.h: declared here (the parentheses keep a computer's string.h macros
 * from expanding them) */
void *(memcpy)(void *d, const void *s, size_t n);
void *(memset)(void *d, int c, size_t n);
int (memcmp)(const void *a, const void *b, size_t n);

/* the main loop and the 1 kHz tick share a little state (the event pool's slots). The FM-1 has one core and no atomic
 * byte operations: a volatile byte, written after a compiler barrier, is the hand-over (an interrupt sees memory in
 * program order on it). The simulator runs both on one thread. */
#define s4_barrier() __asm__ __volatile__("" ::: "memory")

typedef union { float f; uint32_t u; } s4_bits;

static inline float s4_fabsf(float x) { s4_bits b; b.f = x; b.u &= 0x7FFFFFFFu; return b.f; }

/* rounded to the nearest whole number, halves away from zero (as lroundf), for |x| < 2^31 */
static inline int s4_roundi(float x) { return (int)(x >= 0.0f ? x + 0.5f : x - 0.5f); }

/* square root: a first guess from the exponent's bits, three Newton steps, then the nearest of y and its two
 * neighbours (by y*y against x): exact for perfect squares, so (int)s4_sqrtf(25) is 5, never 4 */
static inline float s4_sqrtf(float x)
{
    if (!(x > 0.0f)) return 0.0f;                /* (also NaN) */
    s4_bits b;
    b.f = x;
    b.u = 0x1FBD1DF5u + (b.u >> 1);              /* within ~4 % */
    float y = b.f;
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    s4_bits lo, hi;
    lo.f = hi.f = y;
    lo.u--;
    hi.u++;
    float e = s4_fabsf(y * y - x), el = s4_fabsf(lo.f * lo.f - x), eh = s4_fabsf(hi.f * hi.f - x);
    if (el < e) { y = lo.f; e = el; }
    if (eh < e) y = hi.f;
    return y;
}

/* sine and cosine: x = q pi/2 + r with |r| <= pi/4 (pi/2 in two parts, the first exact in a float), then a short
 * series for each on r (error < 2e-9 there). Exact at the quarter turns: s4_cosf(0) is 1, s4_sinf(0) is 0. */
static inline void s4_sincosf(float x, float *s, float *c)
{
    float n = x * 0.636619772367581f;            /* 2 / pi */
    int q = (int)(n >= 0.0f ? n + 0.5f : n - 0.5f);
    float r = x - (float)q * 1.5703125f;
    r -= (float)q * 4.8382679489661923e-4f;
    float r2 = r * r;
    float sp = 2.7557319223985893e-6f;           /* 1/9! */
    sp = sp * r2 - 1.9841269841269841e-4f;       /* -1/7! */
    sp = sp * r2 + 8.3333333333333333e-3f;       /* 1/5! */
    sp = sp * r2 - 1.6666666666666667e-1f;       /* -1/3! */
    float sr = r + r * r2 * sp;
    float cp = -2.7557319223985893e-7f;          /* -1/10! */
    cp = cp * r2 + 2.4801587301587302e-5f;       /* 1/8! */
    cp = cp * r2 - 1.3888888888888889e-3f;       /* -1/6! */
    cp = cp * r2 + 4.1666666666666667e-2f;       /* 1/4! */
    cp = cp * r2 - 0.5f;
    float cr = 1.0f + r2 * cp;
    switch (q & 3) {
    case 0: *s = sr; *c = cr; break;
    case 1: *s = cr; *c = -sr; break;
    case 2: *s = -sr; *c = -cr; break;
    default: *s = -cr; *c = sr; break;
    }
}
static inline float s4_sinf(float x) { float s, c; s4_sincosf(x, &s, &c); return s; }
static inline float s4_cosf(float x) { float s, c; s4_sincosf(x, &s, &c); return c; }

/* strings: the few the core needs */
static inline size_t s4_strlen(const char *s)
{
    size_t n = 0;
    while (s[n]) n++;
    return n;
}
static inline char *s4_strcpy(char *d, const char *s)
{
    char *r = d;
    while ((*d++ = *s++) != 0) {}
    return r;
}
/* as strncpy: at most n bytes, the rest of the n zeroed; no terminator if s is n long or longer */
static inline char *s4_strncpy(char *d, const char *s, size_t n)
{
    size_t i = 0;
    for (; i < n && s[i]; i++) d[i] = s[i];
    for (; i < n; i++) d[i] = 0;
    return d;
}
static inline char *s4_strcat(char *d, const char *s)
{
    s4_strcpy(d + s4_strlen(d), s);
    return d;
}
