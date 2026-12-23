/* daw4all · Kim Schultz · @kimschultz.jpg · kimschultz.com.br
 * SPDX-License-Identifier: GPL-3.0-or-later
 * console.h -- what a game console (Nintendo Switch homebrew) needs done differently.
 *
 * D4A_CONSOLE is a constant 0 or 1, so `if (D4A_CONSOLE)` costs the other builds nothing.
 * `make console-sim` builds these paths for the desktop: test/console.py runs them there. */
#pragma once

#if defined(__SWITCH__) || defined(D4A_CONSOLE_SIM)
#define D4A_CONSOLE 1
#define FN_KEY "L3"                       /* no FN on the pad: the left stick's click, held */
#else
#define D4A_CONSOLE 0
#define FN_KEY "FN"
#endif

void        console_init(void);           /* folders, bundled files, log; sets the D4A_* the launcher sets elsewhere */
void        console_exit(void);
const char *console_home(void);           /* the app's folder on the card */
int         console_replace(const char *tmp, const char *dst);  /* rename() over an existing file; 0 = done */
void        console_recover(const char *dst);  /* finish a console_replace() that lost power halfway */
void        console_audio_thread(void);   /* call on the audio thread: its own core, above the UI */
