#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/device.h"

int main(void) {
    DeviceRegistry r;
    device_registry_init(&r);
    assert(device_registry_register_builtins(&r) == 10);
    assert(r.count == 10);

    const DeviceDescriptor *wave = device_registry_find(&r, "daw4all.wave4all");
    assert(wave);
    assert(wave->kind == DEVICE_BUILTIN);
    assert(wave->category == DEVICE_INSTRUMENT);
    assert(wave->version == 1);

    const DeviceDescriptor *samples = device_registry_find(&r, "daw4all.samples4all");
    assert(samples && samples->category == DEVICE_INSTRUMENT);
    const DeviceDescriptor *seq = device_registry_find(&r, "daw4all.seq4all");
    assert(seq && seq->category == DEVICE_GENERATOR);
    assert(device_registry_find(&r, "missing.device") == NULL);
    assert(device_registry_builtin_for_engine(&r, 0)->id &&
           !strcmp(device_registry_builtin_for_engine(&r, 0)->id, "daw4all.synth"));
    assert(device_registry_builtin_for_engine(&r, 6)->category == DEVICE_INSTRUMENT);
    assert(device_registry_builtin_for_engine(&r, 99) == NULL);
    assert(!strcmp(device_registry_builtin_for_engine(&r, 9)->id, "choppah.sdk"));

    DeviceDescriptor fx = {
        .id = "com.example.fx", .name = "Example FX", .vendor = "Example",
        .kind = DEVICE_EXTERNAL, .category = DEVICE_EFFECT, .version = 3,
        .param_count = 8
    };
    assert(device_registry_add(&r, &fx) == 0);
    assert(device_registry_find(&r, "com.example.fx")->param_count == 8);
    assert(device_registry_add(&r, &fx) != 0);
    puts("device registry: built-ins and stable external contract OK");
    return 0;
}
