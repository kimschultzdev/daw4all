/* wave4all: built-in wavetables (pure math, no files). Kim Schultz -- GPL-3.0-or-later
 *
 * Vital's frame knob runs 0..256 and the oscillator reads frame min(knob, frames - 1), so a
 * table that sweeps over the whole knob has 257 frames (like Vital's own wavetable editor
 * renders). Each frame is drawn in the time domain, DC removed and normalised to +-1. */
#include "wavetables.h"
#include "wavetable.h"
#include "wave_frame.h"
#include "synth_constants.h"
#include <cmath>
#include <vector>

const char* const W4_TABLE_NAMES[W4_NUM_TABLES] = {
  "INIT SAW", "BASIC SHAPES", "HARMONICS", "PULSE WIDTH", "SYNC SWEEP", "FM SWEEP", "WAVEFOLD"
};

static const int N = vital::WaveFrame::kWaveformSize;
static const float TAU = 6.28318530718f;

/* naive shapes are fine here: Vital band-limits every frame by FFT when it plays it */
static float saw(float p) { return 1.0f - 2.0f * p; }
static float tri(float p) { return p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4; }

static void frame(int table, float t, float* w) {
  for (int i = 0; i < N; ++i) {
    float p = (float)i / N;
    float v = 0.0f;
    switch (table) {
      case W4_BASIC_SHAPES: {   /* sine -> triangle -> saw -> square */
        float s = t * 3.0f; int k = s < 1 ? 0 : s < 2 ? 1 : 2; float f = s - k;
        float sh[4] = { sinf(TAU * p), tri(p), saw(fmodf(p + 0.5f, 1.0f)), p < 0.5f ? 1.0f : -1.0f };
        v = sh[k] + (sh[k + 1] - sh[k]) * f;
        break;
      }
      case W4_HARMONICS: {      /* additive saw, 1 -> 48 harmonics, the newest fading in */
        float h = 1.0f + t * 47.0f;
        for (int k = 1; k <= (int)ceilf(h); ++k) {
          float g = k <= (int)h ? 1.0f : h - (int)h;
          v += g * sinf(TAU * k * p) / k;
        }
        break;
      }
      case W4_PULSE: {          /* pulse width 50 % -> 3 % */
        float pw = 0.5f - t * 0.47f;
        v = p < pw ? 1.0f : -1.0f;
        break;
      }
      case W4_SYNC: {           /* hard-synced saw, slave ratio 1 -> 8 */
        float r = 1.0f + t * 7.0f;
        v = saw(fmodf(p * r, 1.0f));
        break;
      }
      case W4_FM: {             /* 2-op FM, ratio 2, index 0 -> 6 */
        v = sinf(TAU * p + t * 6.0f * sinf(TAU * 2.0f * p));
        break;
      }
      case W4_FOLD: {           /* sine through a wavefolder, drive 1 -> 6 */
        float x = sinf(TAU * p) * (1.0f + t * 5.0f);
        v = sinf(x * 1.5707963f);
        break;
      }
      default:                  /* Vital's init: falling saw, shifted half a cycle */
        v = saw((float)((i + N / 2) % N) / (N - 1.0f) * (N - 1.0f) / N);
        break;
    }
    w[i] = v;
  }
  float dc = 0, peak = 0;
  for (int i = 0; i < N; ++i) dc += w[i];
  dc /= N;
  for (int i = 0; i < N; ++i) { w[i] -= dc; peak = std::max(peak, fabsf(w[i])); }
  if (peak > 0) for (int i = 0; i < N; ++i) w[i] /= peak;
}

void w4_load_table(vital::Wavetable* wt, int table) {
  if (table < 0 || table >= W4_NUM_TABLES) table = W4_INIT_SAW;
  int frames = table == W4_INIT_SAW ? 1 : vital::kNumOscillatorWaveFrames;
  wt->setNumFrames(frames);
  vital::WaveFrame f;
  for (int k = 0; k < frames; ++k) {
    f.clear();
    if (table == W4_INIT_SAW)   /* exactly Vital's WavetableGroup::loadDefaultGroup */
      for (int i = 0; i < N; ++i) f.time_domain[(i + N / 2) % N] = 1.0f - 2.0f * i / (N - 1.0f);
    else
      frame(table, frames > 1 ? (float)k / (frames - 1) : 0.0f, f.time_domain);
    f.toFrequencyDomain();
    wt->loadWaveFrame(&f, k);
  }
  wt->postProcess(0.0f);
}

int w4_table_view(int table, float* out, int points, int max_frames) {
  if (table < 0 || table >= W4_NUM_TABLES) table = W4_INIT_SAW;
  int frames = std::min(max_frames, table == W4_INIT_SAW ? 1 : vital::kNumOscillatorWaveFrames);
  std::vector<float> w(N);
  for (int k = 0; k < frames; ++k) {
    if (table == W4_INIT_SAW)
      for (int i = 0; i < N; ++i) w[(i + N / 2) % N] = 1.0f - 2.0f * i / (N - 1.0f);
    else
      frame(table, frames > 1 ? (float)k / (frames - 1) : 0.0f, w.data());
    for (int i = 0; i < points; ++i) out[k * points + i] = w[(size_t)i * N / points];
  }
  return frames;
}
