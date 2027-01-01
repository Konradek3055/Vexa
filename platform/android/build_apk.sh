#!/bin/bash
# Builds the editor as an app for Android phones (ARM64): platform/android/build_apk.sh [out.apk]
# Needs: ANDROID_NDK, BUILD_TOOLS (folder with aapt2, d8, zipalign, apksigner), PLATFORM (folder with android.jar), JDK 17+, cmake, ninja.
# PLAYERS: a folder with windows-x64.exe and linux-x64, so that games for PCs can be exported too.
# KEYSTORE, KEYSTORE_PASS, KEY_ALIAS and KEY_PASS sign it for a release; without them a throwaway key is made, good for trying it out.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=$(realpath -m "${1:-vxengine.apk}")
WORK=${WORK:-$ROOT/build-apk}
APP=$ROOT/platform/android/app
: "${ANDROID_NDK:?}" "${BUILD_TOOLS:?}" "${PLATFORM:?}"
ABIS=${ABIS:-arm64-v8a}                                  # also: "arm64-v8a x86_64" (emulators)
mkdir -p "$WORK"
VERSION_NAME=${VERSION_NAME:-$(head -1 "$ROOT/VERSION")}

if [ -z "${SIGN_ONLY:-}" ]; then                            # SIGN_ONLY=1 signs what was built before, so the build itself never sees the key
for abi in $ABIS; do
cmake -S "$ROOT" -B "$WORK/$abi" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=$abi -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_static -DVXE_APP=ON ${CMAKE_EXTRA:-} > "$WORK/cmake.log" || { tail -20 "$WORK/cmake.log"; exit 1; }
cmake --build "$WORK/$abi" --target vxapp
done

rm -rf "$WORK/apk" "$WORK/classes" "$WORK/res" "$WORK/gen"
mkdir -p "$WORK/classes" "$WORK/res" "$WORK/gen" "$WORK/apk/assets/examples"
for abi in $ABIS; do mkdir -p "$WORK/apk/lib/$abi"; "$ANDROID_NDK"/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip -o "$WORK/apk/lib/$abi/libvxapp.so" "$WORK/$abi/libvxapp.so"; done

# the examples and templates; the first line of the list changes with their contents
cp -r "$ROOT/assets/vx/." "$WORK/apk/assets/examples"; rm -rf "$WORK/apk/assets/examples/language"
(cd "$WORK/apk/assets/examples" && files=$(find . -type f | sed 's|^\./||' | LC_ALL=C sort) && echo "$files" | tr '\n' '\0' | xargs -0 cat | sha256sum | cut -c1-32 && echo "$files") > "$WORK/apk/assets/examples.txt"

# the players of the PCs, for games exported on a phone; the packages for PCs carry this APK and find them in it
if [ -n "${PLAYERS:-}" ]; then mkdir -p "$WORK/apk/assets/players"; for f in windows-x64.exe linux-x64; do [ ! -f "$PLAYERS/$f" ] || cp "$PLAYERS/$f" "$WORK/apk/assets/players/"; done; fi

cp "$ROOT/third_party/LICENCES.txt" "$WORK/apk/assets/"

"$BUILD_TOOLS/aapt2" compile --dir "$APP/res" -o "$WORK/res/res.zip"
# the same once more as protocol buffers: what an app bundle for Google Play is made of (src/app/bundle.cpp)
"$BUILD_TOOLS/aapt2" link --proto-format -I "$PLATFORM/android.jar" --manifest "$APP/AndroidManifest.xml" -o "$WORK/proto.apk" "$WORK/res/res.zip"
mkdir -p "$WORK/apk/assets/players/bundle"; (cd "$WORK/apk/assets/players/bundle" && python3 -m zipfile -e "$WORK/proto.apk" .)
"$BUILD_TOOLS/aapt2" link -I "$PLATFORM/android.jar" --manifest "$APP/AndroidManifest.xml" --java "$WORK/gen" -A "$WORK/apk/assets" \
    ${VERSION_CODE:+--version-code "$VERSION_CODE" --replace-version} ${VERSION_NAME:+--version-name "$VERSION_NAME"} -0 vxp -0 glb -o "$WORK/base.apk" "$WORK/res/res.zip"
javac -nowarn --release 11 -classpath "$PLATFORM/android.jar" -d "$WORK/classes" $(find "$APP/java" "$WORK/gen" -name '*.java') 2>&1 | grep -v "^warning\|^Note" || true
(cd "$WORK" && "$BUILD_TOOLS/d8" --release --min-api 26 --lib "$PLATFORM/android.jar" --output apk $(find classes -name '*.class'))
(cd "$WORK/apk" && zip -q ../base.apk classes.dex && zip -q -0 ../base.apk $(find lib -name '*.so'))     # not packed: the system maps it from the APK
"$BUILD_TOOLS/zipalign" -f -p 4 "$WORK/base.apk" "$WORK/aligned.apk"
fi
if [ -z "${KEYSTORE:-}" ]; then
    KEYSTORE=$WORK/try.keystore KEY_ALIAS=try KEYSTORE_PASS=trying KEY_PASS=trying
    [ -f "$KEYSTORE" ] || keytool -genkeypair -keystore "$KEYSTORE" -alias try -storepass trying -keypass trying -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=VX Engine" 2> /dev/null
fi
export KEYSTORE_PASS KEY_PASS                            # through the environment: a command line can be seen by others
"$BUILD_TOOLS/apksigner" sign --ks "$KEYSTORE" --ks-key-alias "$KEY_ALIAS" --ks-pass env:KEYSTORE_PASS --key-pass env:KEY_PASS --out "$OUT" "$WORK/aligned.apk"
"$BUILD_TOOLS/apksigner" verify "$OUT"
ls -l "$OUT" | awk '{print "APK:", $5, $9}'
