/* wave4all: built-in wavetables (pure math, no files). Kim Schultz -- GPL-3.0-or-later */
#pragma once
namespace vital { class Wavetable; }

enum W4Table { W4_INIT_SAW, W4_BASIC_SHAPES, W4_HARMONICS, W4_PULSE, W4_SYNC, W4_FM, W4_FOLD, W4_NUM_TABLES };
extern const char* const W4_TABLE_NAMES[W4_NUM_TABLES];

/* Fill a Vital wavetable (257 frames, or 1 for INIT SAW). Not for the audio thread (it allocates). */
void w4_load_table(vital::Wavetable* wt, int table);
/* the same table for drawing: frames x points values (-1..1), returns the frame count */
int  w4_table_view(int table, float* out, int points, int max_frames);
