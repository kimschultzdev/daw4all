#include "sample_index.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int ext_kind(const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot) return -1;
    char ext[8]; size_t n = strlen(dot + 1);
    if (n >= sizeof ext) return -1;
    for (size_t i = 0; i < n; i++) ext[i] = (char)tolower((unsigned char)dot[1 + i]);
    ext[n] = 0;
    if (!strcmp(ext, "wav")) return SAMPLE_AUDIO_WAV;
    if (!strcmp(ext, "flac")) return SAMPLE_AUDIO_FLAC;
    if (!strcmp(ext, "mp3")) return SAMPLE_AUDIO_MP3;
    return -1;
}
static int contains_ci(const char *haystack, const char *needle) {
    if (!needle[0]) return 1;
    for (; *haystack; haystack++) {
        const char *a = haystack, *b = needle;
        while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; }
        if (!*b) return 1;
    }
    return 0;
}
static int add(SampleIndex *ix, const char *path, const char *name, int kind, long long bytes) {
    if (ix->count == ix->capacity) {
        size_t cap = ix->capacity ? ix->capacity * 2 : 64;
        SampleIndexEntry *p = realloc(ix->entries, cap * sizeof *p);
        if (!p) return -1;
        ix->entries = p; ix->capacity = cap;
    }
    SampleIndexEntry *e = &ix->entries[ix->count++];
    snprintf(e->path, sizeof e->path, "%s", path);
    snprintf(e->name, sizeof e->name, "%s", name);
    e->kind = kind; e->bytes = bytes; e->favorite = 0;
    return 0;
}
void sample_index_init(SampleIndex *ix) { memset(ix, 0, sizeof *ix); }
void sample_index_free(SampleIndex *ix) { free(ix->entries); memset(ix, 0, sizeof *ix); }
static int scan_dir(SampleIndex *ix, const char *root) {
    DIR *d = opendir(root); if (!d) return -1;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char path[1024]; snprintf(path, sizeof path, "%s/%s", root, de->d_name);
        struct stat st; if (stat(path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (scan_dir(ix, path) < 0) { closedir(d); return -1; }
            continue;
        }
        int kind = ext_kind(de->d_name);
        if (kind < 0) continue;
        if (add(ix, path, de->d_name, kind, (long long)st.st_size) < 0) { closedir(d); return -1; }
    }
    closedir(d);
    return 0;
}
int sample_index_scan_recursive(SampleIndex *ix, const char *root) {
    if (!ix || !root || scan_dir(ix, root) < 0) return -1;
    return (int)ix->count;
}
size_t sample_index_count(const SampleIndex *ix) { return ix->count; }
const SampleIndexEntry *sample_index_get(const SampleIndex *ix, size_t i) {
    return i < ix->count ? &ix->entries[i] : NULL;
}
int sample_index_filter(const SampleIndex *ix, const char *query, int kind) {
    int n = 0;
    for (size_t i = 0; i < ix->count; i++) {
        const SampleIndexEntry *e = &ix->entries[i];
        if (kind != SAMPLE_AUDIO_ANY && e->kind != kind) continue;
        if (!contains_ci(e->name, query) && !contains_ci(e->path, query)) continue;
        n++;
    }
    return n;
}
