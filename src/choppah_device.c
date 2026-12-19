/* daw4all -- GPL-3.0-or-later
 * Choppah SDK adapter boundary. SDK source is a pinned MPL-2.0 submodule. */
#include "choppah_device.h"
#include <choppah/engine/brk_context.h>
#include <stdlib.h>
#include <string.h>

int choppah_device_selftest(void) {
    size_t bytes = brk_engine_context_size();
    size_t align = brk_engine_context_alignment();
    if (!bytes || !align) return 0;
    void *mem = NULL;
    if (posix_memalign(&mem, align, bytes) != 0 || !mem) return 0;
    memset(mem, 0, bytes);
    brk_engine_context_t *ctx = brk_engine_context_init(mem, bytes);
    if (!ctx) { free(mem); return 0; }
    float out[128];
    memset(out, 0, sizeof out);
    brk_engine_context_render(ctx, out, 128);
    free(mem);
    return 1;
}
