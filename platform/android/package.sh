#!/bin/bash
# Build dist/daw4all-<version>-Android.apk (arm64-v8a and x86_64) on an Apple Silicon Mac.
# Needs the tools of platform/android/prepare.sh, in build/android or $ANDROID_TOOLS.
# Signed with $ANDROID_KEYSTORE, a debug keystore. Android only updates an installed app when the
# new APK has the same signature, so keep that file.
set -euo pipefail
cd "$(dirname "$0")/../.."
A=$(cd "${ANDROID_TOOLS:-build/android}" && pwd)
KEY=${ANDROID_KEYSTORE:-$A/debug.jks}
V=$(sed -n 's/^#define D4A_VERSION "\(.*\)"/\1/p' src/daw.h)
IFS=. read -r major minor patch <<< "$V"
CODE=$((major * 10000 + minor * 100 + patch))
W=$PWD/build/pkg/android
rm -rf "$W" && mkdir -p "$W/apk/assets/app" "$W/res/drawable" "$W/java" "$W/classes" "$W/tmp" dist
export TMPDIR="$W/tmp" JAVA_HOME="$A/amazon-corretto-17.jdk/Contents/Home"
export PATH="$JAVA_HOME/bin:$A/android-15:$PATH"
jar="$A/android-35/android.jar"

for abi in ${ABIS:-arm64-v8a x86_64}; do
    sdl=build/sdl-android-$abi
    if [ ! -f "$sdl/libSDL2.so" ]; then
        cmake -S "$A/SDL2-2.32.10" -B "$sdl" -DCMAKE_TOOLCHAIN_FILE="$A/android-ndk-r27d/build/cmake/android.toolchain.cmake" \
            -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-26 -DCMAKE_BUILD_TYPE=Release \
            -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5
        cmake --build "$sdl" --target SDL2 -j"${JOBS:-6}"
    fi
    make -f platform/apps.mk app T=android ABI="$abi" ANDROID_TOOLS="$A" -j"${JOBS:-6}"
    mkdir -p "$W/apk/lib/$abi"
    cp "$sdl/libSDL2.so" "build/app/android-$abi/libmain.so" "$W/apk/lib/$abi/"
    "$A/android-ndk-r27d/toolchains/llvm/prebuilt/darwin-x86_64/bin/llvm-strip" --strip-unneeded "$W/apk/lib/$abi/"*.so
done

cp -r port/daw4all/wave port/daw4all/kits port/daw4all/sounds port/daw4all/samples port/daw4all/licenses port/daw4all/CONTROLS.md port/daw4all/LICENSE \
   port/daw4all/LICENSE.font-barlow.txt "$W/apk/assets/app/"
cp platform/switch/licenses/SDL2-zlib.txt platform/licenses/LLVM-libcxx-Apache-2.0.txt "$W/apk/assets/app/licenses/"
cp -r platform/android/res/. "$W/res/"
cp platform/icons/android-foreground.png "$W/res/drawable/icon_foreground.png"
find "$W" -name '.*' -type f -delete
aapt2 compile --dir "$W/res" -o "$W/res.zip"
aapt2 link -I "$jar" --manifest platform/android/AndroidManifest.xml --version-code "$CODE" --version-name "$V" -o "$W/base.apk" "$W/res.zip"

cp "$A/SDL2-2.32.10/android-project/app/src/main/java/org/libsdl/app/"*.java "$W/java/"
# Android 14+ requires explicit receiver visibility for non-system broadcasts
sed -i.bak 's/mContext.registerReceiver(mUsbBroadcast, filter);/if (android.os.Build.VERSION.SDK_INT >= 33) mContext.registerReceiver(mUsbBroadcast, filter, android.content.Context.RECEIVER_NOT_EXPORTED); else mContext.registerReceiver(mUsbBroadcast, filter);/' "$W/java/HIDDeviceManager.java"
grep -q RECEIVER_NOT_EXPORTED "$W/java/HIDDeviceManager.java"
javac -nowarn -encoding UTF-8 --release 8 -classpath "$jar" -d "$W/classes" "$W/java/"*.java platform/android/Daw4all.java
jar cf "$W/app.jar" -C "$W/classes" .
d8 --min-api 26 --lib "$jar" --output "$W/apk" "$W/app.jar"
(cd "$W/apk" && zip -qrX ../base.apk classes.dex lib assets)
zipalign -P 16 -f 4 "$W/base.apk" "$W/aligned.apk"
if [ ! -f "$KEY" ]; then
    keytool -genkeypair -keystore "$KEY" -alias androiddebugkey -keyalg RSA -keysize 2048 \
        -validity 10950 -storepass android -keypass android -dname 'CN=Android Debug,O=Android,C=US'
fi
out="dist/daw4all-$V-Android.apk"
apksigner sign --ks "$KEY" --ks-pass pass:android --out "$out" "$W/aligned.apk"
rm -f "$out.idsig"
apksigner verify --print-certs "$out" | head -3
zipalign -P 16 -c 4 "$out"
echo "$out"
