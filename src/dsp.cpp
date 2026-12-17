/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* dsp.cpp -- offline audio tools for samples and audio clips (never on the audio thread).
 *
 *   dsp_resample  sinc resampling by David Bryant's audio-resampler (BSD-3-Clause,
 *                 third_party/audio-resampler): samples at another rate, and clips that are
 *                 pitched like a turntable, without the dull / aliased sound of linear steps.
 *   dsp_stretch   time-stretch + pitch-shift by Signalsmith Stretch (MIT, third_party/
 *                 signalsmith-stretch): key lock, STRETCH and WARP (a loop fitted to the
 *                 song tempo when it lands in ARRANGE).
 * Both run once, when a sample loads or a clip's edits change; playback just copies the
 * result, so the R36 pays nothing while playing. */
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

extern "C" {
#include "../third_party/audio-resampler/resampler.h"
}
#include "signalsmith-stretch/signalsmith-stretch.h"

extern "C" float *dsp_resample(const float *in, int n, double speed, int *out_n) {
    /* speed 2 = twice as fast (half as long), like the old linear resample() */
    *out_n = 0;
    if (!in || n < 4 || speed <= 0) return nullptr;
    int m = (int)(n / speed);
    if (m < 1) return nullptr;
    double ratio = 1.0 / speed;                        /* output samples per input sample */
    double lowpass = ratio < 1.0 ? ratio * 0.95 : 0.95;   /* below the new Nyquist when going down */
    /* 64 taps x 256 filters, interpolated, Blackman-Harris; "process and flush" with endpoint
     * extrapolation aligns the output with the input (no filter delay, no click at the ends) */
    Resample *r = resampleInit(2, 64, 256, lowpass, SUBSAMPLE_INTERPOLATE | BLACKMAN_HARRIS | INCLUDE_LOWPASS | EXTRAPOLATE_ENDPOINTS);
    if (!r) return nullptr;
    float *o = (float *)calloc((size_t)2 * (m + 64), sizeof(float));
    if (!o) { resampleFree(r); return nullptr; }
    ResampleResult res = resampleProcessAndFlushInterleaved(r, in, n, o, m + 64, ratio);
    int got = (int)res.output_generated;
    resampleFree(r);
    if (got > m) got = m;
    while (got < m) { o[2 * got] = o[2 * got + 1] = 0; got++; }   /* the tail the filter still held */
    *out_n = got;
    return o;
}

extern "C" float *dsp_stretch(const float *in, int n, double time_ratio, double semis, int rate, int *out_n) {
    /* time_ratio 2 = twice as long; semis = pitch shift (key lock keeps the length) */
    *out_n = 0;
    if (!in || n < 64 || time_ratio <= 0.05) return nullptr;
    int m = (int)lround(n * time_ratio);
    if (m < 64) return nullptr;
    signalsmith::stretch::SignalsmithStretch<float> st;
    st.presetDefault(2, (float)rate);
    st.setTransposeSemitones((float)semis);
    std::vector<std::vector<float>> ins(2, std::vector<float>(n)), outs(2, std::vector<float>(m));
    for (int i = 0; i < n; ++i) { ins[0][i] = in[2 * i]; ins[1][i] = in[2 * i + 1]; }
    if (!st.exact(ins, n, outs, m)) return nullptr;
    float *o = (float *)malloc(sizeof(float) * 2 * m);
    if (!o) return nullptr;
    for (int i = 0; i < m; ++i) {
        float l = outs[0][i], r = outs[1][i];
        o[2 * i] = std::isfinite(l) ? l : 0; o[2 * i + 1] = std::isfinite(r) ? r : 0;
    }
    *out_n = m;
    return o;
}
