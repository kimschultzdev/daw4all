/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* simd.h -- the few vector operations the LITE voice needs: NEON on the handhelds, SSE2 on Intel.
 * F4 is one register. F8 is two registers doing the same work: the Cortex-A35 runs instructions in
 * order and waits 4 to 8 cycles for each float result, so two independent lanes side by side fill
 * those waits. That is why the filter runs four stereo voices at once, and the oscillators two samples. */
#pragma once
#include <stdint.h>
#if defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>
#define LITE_NEON 1
struct F4 { float32x4_t v; };
struct I4 { int32x4_t v; };
struct U4 { uint32x4_t v; };
static inline F4 f4(float x) { return { vdupq_n_f32(x) }; }
static inline F4 load(const float *p) { return { vld1q_f32(p) }; }
static inline void store(float *p, F4 a) { vst1q_f32(p, a.v); }
static inline F4 operator+(F4 a, F4 b) { return { vaddq_f32(a.v, b.v) }; }
static inline F4 operator-(F4 a, F4 b) { return { vsubq_f32(a.v, b.v) }; }
static inline F4 operator*(F4 a, F4 b) { return { vmulq_f32(a.v, b.v) }; }
static inline F4 mla(F4 a, F4 b, F4 c) { return { vfmaq_f32(a.v, b.v, c.v) }; }        /* a + b * c */
static inline F4 mls(F4 a, F4 b, F4 c) { return { vfmsq_f32(a.v, b.v, c.v) }; }        /* a - b * c */
static inline F4 lim(F4 a, F4 k) { return { vmaxq_f32(vminq_f32(a.v, k.v), vnegq_f32(k.v)) }; }
static inline float hsum(F4 a) { return vaddvq_f32(a.v); }
static inline U4 loadu(const uint32_t *p) { return { vld1q_u32(p) }; }
static inline void storeu(uint32_t *p, U4 a) { vst1q_u32(p, a.v); }
static inline U4 operator+(U4 a, U4 b) { return { vaddq_u32(a.v, b.v) }; }
/* a phase step per sample, 0 .. 2^32 */
static inline U4 to_phase(F4 a) { return { vcvtq_u32_f32(a.v) }; }
static inline F4 clip(F4 a, F4 lo, F4 hi) { return { vmaxq_f32(vminq_f32(a.v, hi.v), lo.v) }; }
/* phase offset in cycles (any size, it wraps) -> 32-bit phase */
static inline U4 cycles(F4 a) { return { vshlq_n_u32(vreinterpretq_u32_s32(vcvtq_s32_f32(vmulq_f32(a.v, vdupq_n_f32(16777216.f)))), 8) }; }
struct W8 { int16x8_t v; };                                   /* how much of frame a and b, per lane: {a, b, a, b} twice */
static inline W8 weights(const int16_t *p) { return { vld1q_s16(p) }; }
/* Four oscillators, one sample. A table row holds {frame a, frame b} as 16-bit pairs, so one 64-bit load
 * gets both frames at both neighbours. The frames are blended first, then the neighbours: 16 bit
 * all the way, like the tables. shift = -(32 - log2 size), fshift = log2 size. Result: -2^30 .. 2^30. */
static inline F4 fetch(const int16_t *const tab[4], U4 ph, I4 shift, I4 fshift, W8 w01, W8 w23) {
    const uint32x4_t idx = vshlq_u32(ph.v, shift.v), t = vshrq_n_u32(vshlq_u32(ph.v, fshift.v), 1);
    const int16x8_t f = vreinterpretq_s16_u32(veorq_u32(vsriq_n_u32(t, t, 16), vdupq_n_u32(32767)));           /* {1 - f, f}, 15 bits */
    const uint64_t i01 = vgetq_lane_u64(vreinterpretq_u64_u32(idx), 0), i23 = vgetq_lane_u64(vreinterpretq_u64_u32(idx), 1);
#define AT(k, i) vld1_s16((const int16_t *)((const uint32_t *)(const void *)tab[k] + (i)))
    const int16x8_t q01 = vcombine_s16(AT(0, (uint32_t)i01), AT(1, i01 >> 32)), q23 = vcombine_s16(AT(2, (uint32_t)i23), AT(3, i23 >> 32));
#undef AT
    const int16x8_t y = vpaddq_s16(vqrdmulhq_s16(q01, w01.v), vqrdmulhq_s16(q23, w23.v));                      /* the two neighbours of each lane */
    return { vcvtq_f32_s32(vpaddq_s32(vmull_s16(vget_low_s16(y), vget_low_s16(f)), vmull_high_s16(y, f))) };
}
static inline I4 loadi(const int32_t *p) { return { vld1q_s32(p) }; }
static inline I4 i4(int x) { return { vdupq_n_s32(x) }; }
/* the sum of each into p[0], p[1] */
static inline void store_sums(float *p, F4 l, F4 r) { float32x4_t x = vpaddq_f32(l.v, r.v); vst1_f32(p, vget_low_f32(vpaddq_f32(x, x))); }
/* lanes 0 1 | 2 3 */
static inline void store_pairs(float *p, float *q, F4 a) { vst1_f32(p, vget_low_f32(a.v)); vst1_f32(q, vget_high_f32(a.v)); }
#else
#include <emmintrin.h>
struct F4 { __m128 v; };
struct I4 { int32_t v[4]; };
struct U4 { __m128i v; };
static inline F4 f4(float x) { return { _mm_set1_ps(x) }; }
static inline F4 load(const float *p) { return { _mm_loadu_ps(p) }; }
static inline void store(float *p, F4 a) { _mm_storeu_ps(p, a.v); }
static inline F4 operator+(F4 a, F4 b) { return { _mm_add_ps(a.v, b.v) }; }
static inline F4 operator-(F4 a, F4 b) { return { _mm_sub_ps(a.v, b.v) }; }
static inline F4 operator*(F4 a, F4 b) { return { _mm_mul_ps(a.v, b.v) }; }
static inline F4 mla(F4 a, F4 b, F4 c) { return a + b * c; }
static inline F4 mls(F4 a, F4 b, F4 c) { return a - b * c; }
static inline F4 lim(F4 a, F4 k) { return { _mm_max_ps(_mm_min_ps(a.v, k.v), _mm_sub_ps(_mm_setzero_ps(), k.v)) }; }
static inline float hsum(F4 a) { float x[4]; store(x, a); return x[0] + x[1] + x[2] + x[3]; }
static inline U4 loadu(const uint32_t *p) { return { _mm_loadu_si128((const __m128i *)p) }; }
static inline void storeu(uint32_t *p, U4 a) { _mm_storeu_si128((__m128i *)p, a.v); }
static inline U4 operator+(U4 a, U4 b) { return { _mm_add_epi32(a.v, b.v) }; }
static inline U4 to_phase(F4 a) { float x[4]; uint32_t u[4]; store(x, a); for (int i = 0; i < 4; i++) u[i] = (uint32_t)(int64_t)x[i]; return loadu(u); }
static inline F4 clip(F4 a, F4 lo, F4 hi) { return { _mm_max_ps(_mm_min_ps(a.v, hi.v), lo.v) }; }
static inline U4 cycles(F4 a) { return { _mm_slli_epi32(_mm_cvttps_epi32(_mm_mul_ps(a.v, _mm_set1_ps(16777216.f))), 8) }; }
struct W8 { __m128i v; };
static inline W8 weights(const int16_t *p) { return { _mm_loadu_si128((const __m128i *)p) }; }
static inline F4 fetch(const int16_t *const tab[4], U4 ph, I4 shift, I4 fshift, W8 w01, W8 w23) {
    uint32_t p[4]; int16_t f[8]; __m128i q[4];
    storeu(p, ph);
    for (int k = 0; k < 4; k++) {
        q[k] = _mm_loadl_epi64((const __m128i *)(const void *)(tab[k] + 2 * (p[k] >> -shift.v[k])));
        const int x = (int)((p[k] << fshift.v[k]) >> 17); f[2 * k] = (int16_t)(32767 - x); f[2 * k + 1] = (int16_t)x;
    }
    const __m128i half = _mm_set1_epi32(1 << 14);
    const __m128i lo = _mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpacklo_epi64(q[0], q[1]), w01.v), half), 15), hi = _mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpacklo_epi64(q[2], q[3]), w23.v), half), 15);
    return { _mm_cvtepi32_ps(_mm_madd_epi16(_mm_packs_epi32(lo, hi), _mm_loadu_si128((const __m128i *)(const void *)f))) };
}
static inline I4 loadi(const int32_t *p) { return { { p[0], p[1], p[2], p[3] } }; }
static inline I4 i4(int x) { return { { x, x, x, x } }; }
static inline void store_sums(float *p, F4 l, F4 r) { p[0] = hsum(l); p[1] = hsum(r); }
static inline void store_pairs(float *p, float *q, F4 a) { _mm_storel_pi((__m64 *)(void *)p, a.v); _mm_storeh_pi((__m64 *)(void *)q, a.v); }
#endif

struct F8 { F4 a, b; };
static inline F8 f8(float x) { return { f4(x), f4(x) }; }
static inline F8 load8(const float *p) { return { load(p), load(p + 4) }; }
static inline void store8(float *p, F8 x) { store(p, x.a); store(p + 4, x.b); }
static inline F8 operator+(F8 x, F8 y) { return { x.a + y.a, x.b + y.b }; }
static inline F8 operator-(F8 x, F8 y) { return { x.a - y.a, x.b - y.b }; }
static inline F8 operator*(F8 x, F8 y) { return { x.a * y.a, x.b * y.b }; }
static inline F8 mla(F8 x, F8 y, F8 z) { return { mla(x.a, y.a, z.a), mla(x.b, y.b, z.b) }; }
static inline F8 mls(F8 x, F8 y, F8 z) { return { mls(x.a, y.a, z.a), mls(x.b, y.b, z.b) }; }
static inline F8 lim(F8 x, F8 k) { return { lim(x.a, k.a), lim(x.b, k.b) }; }
/* x - 4/27 x^3, clipped at +-1.5: a tanh without a division */
template <class V> static inline V soft(V x, V k15, V c427) { x = lim(x, k15); return mls(x, x * x * x, c427); }
