#!/bin/bash
# Build and pack a desktop download into dist/: platform/package.sh windows|linux|macos
set -euo pipefail
cd "$(dirname "$0")/.."
T=$1
V=$(sed -n 's/^#define D4A_VERSION "\(.*\)"/\1/p' src/daw.h)
SDL=SDL2-2.32.10
SDL_URL=https://github.com/libsdl-org/SDL/releases/download/release-2.32.10
P=build/pkg/$T
fetch() {   # url folder sha256 : download once, check, unpack into the folder
    local file="$2/${1##*/}"
    mkdir -p "$2"
    [ -f "$file" ] || curl -fL --retry 3 -o "$file" "$1"
    echo "$3  $file" | shasum -a 256 -c -
    tar xzf "$file" -C "$2"
}
contents() {   # the app's own files, into $1
    cp -r port/daw4all/wave port/daw4all/kits port/daw4all/sounds port/daw4all/samples port/daw4all/licenses "$1/"
    cp port/daw4all/CONTROLS.md port/daw4all/LICENSE port/daw4all/LICENSE.font-barlow.txt "$1/"
    cp platform/switch/licenses/SDL2-zlib.txt "$1/licenses/"
    if [ $T != macos ]; then cp platform/licenses/LLVM-libcxx-Apache-2.0.txt "$1/licenses/"; fi
    if [ $T = windows ]; then cp platform/licenses/mingw-w64.txt "$1/licenses/"; fi
    find "$1" -name '.*' -type f -delete
}
rm -rf "$P" && mkdir -p "$P" dist
case $T in
windows)
    [ -d "cross/windows/$SDL" ] || fetch "$SDL_URL/SDL2-devel-2.32.10-mingw.tar.gz" cross/windows 83a5d74012311edc3c0d40ea6faecbe57ad692aa033fa5dc273cc937e3938ff2
    make -f platform/apps.mk app T=windows -j"${JOBS:-6}"
    mkdir "$P/daw4all" && contents "$P/daw4all"
    cp build/app/windows/daw4all.exe "$P/daw4all/"
    # Notepad on older Windows needs CRLF
    sed -e "s/@VERSION@/$V/" -e 's/$/\r/' platform/windows/README-Windows.txt > "$P/daw4all/README-Windows.txt"
    out="dist/daw4all-$V-Windows-x64.zip"
    rm -f "$out" && (cd "$P" && zip -qrX "../../../$out" daw4all)
    ;;
linux)
    make -f platform/apps.mk app T=linux -j"${JOBS:-6}"
    mkdir "$P/daw4all" && contents "$P/daw4all"
    cp build/app/linux/daw4all.x86_64 "$P/daw4all/daw4all"
    cp platform/linux/*.sh platform/icons/daw4all.png "$P/daw4all/"
    sed "s/@VERSION@/$V/" platform/linux/README-Linux.txt > "$P/daw4all/README-Linux.txt"
    chmod 755 "$P/daw4all/daw4all" "$P/daw4all/"*.sh
    out="dist/daw4all-$V-Linux-x86_64.tar.gz"
    COPYFILE_DISABLE=1 tar --uid 0 --gid 0 --no-xattrs -C "$P" -czf "$out" daw4all
    ;;
macos)
    lib=libSDL2-2.0.0.dylib
    work=build/sdl-macos
    if [ ! -f "$work/$lib" ]; then
        src=${SDL_SOURCE:-build/$SDL}
        [ -f "$src/CMakeLists.txt" ] || fetch "$SDL_URL/$SDL.tar.gz" build 5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
        cmake -S "$src" -B "$work" '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64' \
            -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
            -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF -DSDL_TESTS=OFF -DSDL_HIDAPI_LIBUSB=OFF \
            -DSDL_JACK=OFF -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_PIPEWIRE=OFF -DSDL_PULSEAUDIO=OFF
        cmake --build "$work" --target SDL2 -j"${JOBS:-6}"
    fi
    make -f platform/apps.mk app T=macos -j"${JOBS:-6}"
    for arch in arm64 x86_64; do
        app="$P/$arch/daw4all.app"; c="$app/Contents"
        mkdir -p "$c/MacOS" "$c/Resources" "$c/Frameworks"
        contents "$c/Resources"
        cp platform/icons/daw4all.icns "$c/Resources/"
        sed "s/@VERSION@/$V/" platform/macos/Info.plist > "$c/Info.plist"
        plutil -lint -s "$c/Info.plist"
        lipo build/app/macos/daw4all -thin $arch -output "$c/MacOS/daw4all"
        lipo "$work/$lib" -thin $arch -output "$c/Frameworks/$lib"
        strip -x "$c/MacOS/daw4all"
        codesign --force -s - "$c/Frameworks/$lib"
        codesign --force -s - "$app"
        codesign --verify --deep --strict "$app"
        name=$([ $arch = arm64 ] && echo AppleSilicon || echo Intel)
        out="dist/daw4all-$V-macOS-$name.zip"
        rm -f "$out" && ditto -c -k --norsrc --keepParent "$app" "$out"
        if [ $arch = arm64 ]; then echo "$out"; fi
    done
    ;;
*) echo "usage: $0 windows|linux|macos"; exit 2 ;;
esac
echo "$out"
