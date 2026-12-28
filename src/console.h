/* daw4all · Kim Schultz · @kimschultz.jpg · kimschultz.com.br
 * SPDX-License-Identifier: GPL-3.0-or-later
 * console.h -- what apps outside PortMaster need done differently.
 *
 * All three are constants, 0 in the handheld build, so `if (D4A_CONSOLE)` costs it nothing:
 *   D4A_CONSOLE       Nintendo Switch and Android: gamepad only, no FN button, no MIDI ports or Link
 *   D4A_APP           no launcher script: a console, or a desktop download (-DD4A_DESKTOP)
 *   D4A_NO_OVERWRITE  rename() does not replace an existing file: Switch, Windows
 * `make console-sim` builds these paths for the desktop: test/console.py runs them there. */
#pragma once

#if defined(__SWITCH__) || defined(__ANDROID__) || defined(D4A_CONSOLE_SIM)
#define D4A_CONSOLE 1
#define FN_KEY "L3"                       /* no FN on the pad: the left stick's click, held */
#else
#define D4A_CONSOLE 0
#define FN_KEY "FN"
#endif
#if D4A_CONSOLE || defined(D4A_DESKTOP)
#define D4A_APP 1
#else
#define D4A_APP 0
#endif
#if D4A_CONSOLE || defined(_WIN32)
#define D4A_NO_OVERWRITE 1
#else
#define D4A_NO_OVERWRITE 0
#endif

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir(p, mode) _mkdir(p)
#endif

void        console_init(void);           /* folders, bundled files, log; sets the D4A_* the launcher sets elsewhere */
void        console_exit(void);
const char *console_home(void);           /* the folder for the user's samples, renders and MIDI files */
int         console_replace(const char *tmp, const char *dst);  /* rename() over an existing file; 0 = done */
void        console_recover(const char *dst);  /* finish a console_replace() that lost power halfway */
void        console_audio_thread(void);   /* call on the audio thread: its own core, above the UI */
