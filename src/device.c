#include <string.h>
#include "device.h"

DeviceRegistry g_device_registry;

static const DeviceDescriptor BUILTINS[] = {
    {"daw4all.lite",       "Lite",       "daw4all", DEVICE_BUILTIN, DEVICE_INSTRUMENT, 1, 8},
    {"daw4all.wave4all",   "wave4all",   "daw4all", DEVICE_BUILTIN, DEVICE_INSTRUMENT, 1, 8},
    {"daw4all.samples4all","samples4all","daw4all", DEVICE_BUILTIN, DEVICE_INSTRUMENT, 1, 8},
    {"daw4all.seq4all",    "seq4all",    "daw4all", DEVICE_BUILTIN, DEVICE_GENERATOR,  1, 8},
    {"daw4all.midi-out",   "MIDI Out",   "daw4all", DEVICE_BUILTIN, DEVICE_INSTRUMENT, 1, 0},
    {"daw4all.sampler",    "Sampler",    "daw4all", DEVICE_BUILTIN, DEVICE_INSTRUMENT, 1, 8},
    {"daw4all.synth",      "Synth",      "daw4all", DEVICE_BUILTIN, DEVICE_INSTRUMENT, 1, 8},
    {"daw4all.bass",       "Bass",       "daw4all", DEVICE_BUILTIN, DEVICE_INSTRUMENT, 1, 8},
    {"daw4all.pad",        "Pad",        "daw4all", DEVICE_BUILTIN, DEVICE_INSTRUMENT, 1, 8},
    {"choppah.sdk",        "CHOPPAH",     "Laurens Profittlich", DEVICE_EXTERNAL, DEVICE_INSTRUMENT, 1, 8}
};

void device_registry_init(DeviceRegistry *registry) {
    if (registry) registry->count = 0;
}

int device_registry_add(DeviceRegistry *registry, const DeviceDescriptor *descriptor) {
    if (!registry || !descriptor || !descriptor->id || !descriptor->id[0] ||
        registry->count >= DEVICE_REGISTRY_MAX || device_registry_find(registry, descriptor->id))
        return -1;
    registry->items[registry->count++] = *descriptor;
    return 0;
}

const DeviceDescriptor *device_registry_find(const DeviceRegistry *registry, const char *id) {
    if (!registry || !id) return NULL;
    for (int i = 0; i < registry->count; i++)
        if (!strcmp(registry->items[i].id, id)) return &registry->items[i];
    return NULL;
}

const DeviceDescriptor *device_registry_builtin_for_engine(const DeviceRegistry *registry, int engine) {
    static const char *ids[] = {
        "daw4all.synth", "daw4all.bass", "daw4all.synth", "daw4all.pad",
        "daw4all.synth", "daw4all.synth", "daw4all.sampler", "daw4all.midi-out", "daw4all.samples4all", "choppah.sdk"
    };
    if (engine < 0 || engine >= (int)(sizeof ids / sizeof ids[0])) return NULL;
    return device_registry_find(registry, ids[engine]);
}

int device_registry_register_builtins(DeviceRegistry *registry) {
    int added = 0;
    for (unsigned i = 0; i < sizeof(BUILTINS) / sizeof(BUILTINS[0]); i++)
        if (device_registry_add(registry, &BUILTINS[i]) == 0) added++;
    return added;
}
