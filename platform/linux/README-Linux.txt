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
  Mouse and keyboard work as in other DAWs: click, drag and wheel, Space plays,
  Ctrl+Z undoes, Ctrl+S saves, F1 to F7 open the pages. H lists every shortcut.
  SETTINGS > THEME > KEYBOARD brings back the button layout of 1.3 (Z = A, X = B).
  Ctrl+Q quits; the song is saved. Full list: CONTROLS.md

NOT IN THIS VERSION
  JACK. MIDI uses the raw ALSA ports in /dev/snd.

BUGS AND IDEAS
  Instagram: @kimschultz.jpg. Say what you were doing and attach log.txt.
