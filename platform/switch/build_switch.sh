#!/usr/bin/env bash
# Build the Nintendo Switch homebrew .nro with devkitPro's official image (Docker).
# The tree is copied to a folder under $HOME first: Docker on macOS shares only that by default.
# Objects stay there, so a second build is quick.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
VERSION=$(sed -n 's/^#define D4A_VERSION "\(.*\)"/\1/p' "$ROOT/src/daw.h")
IMAGE=${DEVKITPRO_SWITCH_IMAGE:-devkitpro/devkita64:latest}
WORK=${D4A_SWITCH_WORK:-$HOME/.cache/daw4all-switch}

mkdir -p "$WORK"
rsync -a --delete --exclude /build --exclude /dist --exclude /cross --exclude /shots --exclude .git "$ROOT/" "$WORK/"
docker run --rm -v "$WORK:/src" -w /src "$IMAGE" make -f platform/switch/switch.mk nro -j "${JOBS:-2}"
mkdir -p "$ROOT/build" "$ROOT/dist"
cp "$WORK/build/switch/daw4all.nro" "$ROOT/build/daw4all.nro"
cp "$WORK/build/switch/daw4all.nro" "$ROOT/dist/daw4all-$VERSION-Switch.nro"
echo "dist/daw4all-$VERSION-Switch.nro"
