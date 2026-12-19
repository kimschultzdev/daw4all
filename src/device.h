/* daw4all internal device contract.
 *
 * This is deliberately smaller than any plug-in ABI. UI, song files and the
 * audio host refer to stable IDs; platform adapters can later implement the
 * same descriptor for VST3/AU without leaking their SDK types into the core.
 */
#pragma once

typedef enum {
    DEVICE_BUILTIN = 0,
    DEVICE_EXTERNAL = 1
} DeviceKind;

typedef enum {
    DEVICE_INSTRUMENT = 0,
    DEVICE_GENERATOR = 1,
    DEVICE_EFFECT = 2
} DeviceCategory;

typedef struct {
    const char *id;          /* stable, namespaced identifier */
    const char *name;        /* display name */
    const char *vendor;
    DeviceKind kind;
    DeviceCategory category;
    int version;
    int param_count;
} DeviceDescriptor;

#define DEVICE_REGISTRY_MAX 64

typedef struct {
    DeviceDescriptor items[DEVICE_REGISTRY_MAX];
    int count;
} DeviceRegistry;

extern DeviceRegistry g_device_registry;
void device_registry_init(DeviceRegistry *registry);
int device_registry_add(DeviceRegistry *registry, const DeviceDescriptor *descriptor);
const DeviceDescriptor *device_registry_find(const DeviceRegistry *registry, const char *id);
const DeviceDescriptor *device_registry_builtin_for_engine(const DeviceRegistry *registry, int engine);
int device_registry_register_builtins(DeviceRegistry *registry);
