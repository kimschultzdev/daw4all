/* daw4all -- GPL-3.0-or-later
 * Choppah SDK adapter boundary. The SDK itself remains MPL-2.0. */
#pragma once

/* Initializes the pinned CHOPPAH context-only engine, renders silence, and
 * releases caller-owned state. Returns 1 on success. This is the adapter gate;
 * song/audio integration is intentionally not hidden behind this probe. */
int choppah_device_selftest(void);
