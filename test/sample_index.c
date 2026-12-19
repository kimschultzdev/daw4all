#include <assert.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../src/sample_index.h"

int main(void) {
    const char *root = "build/test/sample-index-fixture";
    mkdir("build/test", 0755);
    mkdir(root, 0755);
    mkdir("build/test/sample-index-fixture/Loops", 0755);
    FILE *f = fopen("build/test/sample-index-fixture/Kick.wav", "w"); fputs("x", f); fclose(f);
    f = fopen("build/test/sample-index-fixture/Pad.flac", "w"); fputs("x", f); fclose(f);
    f = fopen("build/test/sample-index-fixture/notes.txt", "w"); fputs("x", f); fclose(f);

    f = fopen("build/test/sample-index-fixture/Loops/Top.wav", "w"); fputs("x", f); fclose(f);

    SampleIndex ix;
    sample_index_init(&ix);
    assert(sample_index_scan_recursive(&ix, root) == 3);
    assert(sample_index_count(&ix) == 3);
    assert(sample_index_filter(&ix, "kick", SAMPLE_AUDIO_ANY) == 1);
    assert(sample_index_filter(&ix, "", SAMPLE_AUDIO_ANY) == 3);
    assert(sample_index_filter(&ix, "flac", SAMPLE_AUDIO_FLAC) == 1);
    sample_index_free(&ix);
    puts("sample index: scan and filter OK");
    return 0;
}
