#!/bin/sh
# Adds daw4all to your applications menu (for this user only).
# Run it again after moving this folder; delete the .desktop file to remove it.
here="$(cd "$(dirname "$0")" && pwd)"
apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
mkdir -p "$apps"
cat > "$apps/daw4all.desktop" <<EOD
[Desktop Entry]
Type=Application
Name=daw4all
Comment=Music workstation
Exec="$here/daw4all.sh"
Icon=$here/daw4all.png
Terminal=false
Categories=AudioVideo;Audio;Music;
EOD
chmod 644 "$apps/daw4all.desktop"
echo "Added: $apps/daw4all.desktop"
