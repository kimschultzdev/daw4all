/* daw4all -- GPL-3.0-or-later
 * Choppah SDK adapter boundary. The SDK itself remains MPL-2.0. */
#pragma once

/* Initializes the pinned CHOPPAH context-only engine, renders silence, and
 * releases caller-owned state. Returns 1 on success. This is the adapter gate;
 * song/audio integration is intentionally not hidden behind this probe. */
int choppah_device_selftest(void);
int choppah_device_init(void);
void choppah_device_shutdown(void);
void choppah_device_note_on(int track, int note, int velocity);
void choppah_device_note_off(int track, int note);
void choppah_device_all_off(void);
int choppah_device_render(int track, float *left, float *right, int frames);
