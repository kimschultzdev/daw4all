daw4all @VERSION@ -- Linux x86_64
by Kim Schultz  -  @kimschultz.jpg  -  kimschultz.com.br

RUN
  ./daw4all.sh
  ./install-desktop-entry.sh adds it to your applications menu.

NEEDS
  SDL2 2.0.18 or newer (package libsdl2-2.0-0, SDL2 or sdl2):
  Ubuntu 22.04, Debian 12, Fedora 36, SteamOS 3, or newer.

FILES
  Your samples, exports, MIDI files and log.txt:  ~/Music/daw4all
  Songs, recordings and settings:                 ~/.local/share/kimschultz/daw4all

CONTROLS
  Made for a gamepad: Xbox, PlayStation and most USB pads. Buttons go by position,
  like the handheld: right = A, bottom = B, top = X, left = Y, Back = SELECT.
  Keyboard: Z = A, X = B, S = X, A = Y, Q / W = L1 / R1, 1 / 2 = L2 / R2,
  3 / 4 = L3 / R3, arrows = D-pad, Enter or Space = START, Shift = SELECT,
  Tab = FN, Esc quits (the song is saved). The two sticks need a gamepad.
  The mouse works for tabs, knobs and lists. Full list: CONTROLS.md

NOT IN THIS VERSION
  JACK. MIDI uses the raw ALSA ports in /dev/snd.

BUGS AND IDEAS
  Instagram: @kimschultz.jpg. Say what you were doing and attach log.txt.
