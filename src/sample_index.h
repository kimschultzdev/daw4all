#pragma once
#include <stddef.h>

enum { SAMPLE_AUDIO_ANY, SAMPLE_AUDIO_WAV, SAMPLE_AUDIO_FLAC, SAMPLE_AUDIO_MP3 };

typedef struct {
    char path[1024];
    char name[256];
    int kind;
    long long bytes;
    int favorite;
} SampleIndexEntry;

typedef struct {
    SampleIndexEntry *entries;
    size_t count;
    size_t capacity;
} SampleIndex;

void sample_index_init(SampleIndex *ix);
void sample_index_free(SampleIndex *ix);
int sample_index_scan_recursive(SampleIndex *ix, const char *root);
size_t sample_index_count(const SampleIndex *ix);
int sample_index_filter(const SampleIndex *ix, const char *query, int kind);
const SampleIndexEntry *sample_index_get(const SampleIndex *ix, size_t i);
