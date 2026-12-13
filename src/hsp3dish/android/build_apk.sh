#!/bin/bash
# Build the hsp3dish + Elona touch-overlay APK (arm64-v8a).
# Native lib via CMake/Ninja, Java via javac/d8, packaged with aapt + apksigner.
set -e
cd "$(dirname "$0")"

export ANDROID_HOME="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
export JAVA_HOME="${JAVA_HOME:-$HOME/opt/jdk/jdk-21.0.13+9/Contents/Home}"
export PATH="$JAVA_HOME/bin:$PATH"

NDK="$ANDROID_HOME/ndk/26.1.10909125"
BT="$ANDROID_HOME/build-tools/36.0.0"
PLATFORM="$ANDROID_HOME/platforms/android-34/android.jar"

echo "== [1/4] native (cmake + ninja) =="
rm -rf build
cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 >/dev/null
ninja -C build hsp3dish

echo "== [2/4] java (javac + d8) =="
rm -rf build/classes build/dex
mkdir -p build/classes build/dex
javac -source 8 -target 8 -bootclasspath "$PLATFORM" -d build/classes \
  app/java/tv/hsp/ui/*.java
"$BT/d8" --lib "$PLATFORM" --min-api 21 --output build/dex build/classes/tv/hsp/ui/*.class

echo "== [3/4] package (aapt) =="
rm -rf build/stage
mkdir -p build/stage/lib/arm64-v8a
cp build/libhsp3dish.so build/stage/lib/arm64-v8a/
cp lib/arm64-v8a/*.so build/stage/lib/arm64-v8a/
cp build/dex/classes.dex build/stage/

"$BT/aapt" package -f -M app/AndroidManifest.xml -A app/assets -I "$PLATFORM" -F build/base.apk
( cd build/stage && \
  "$BT/aapt" add ../base.apk classes.dex && \
  "$BT/aapt" add ../base.apk lib/arm64-v8a/libhsp3dish.so \
      lib/arm64-v8a/libSDL2.so lib/arm64-v8a/libSDL2_image.so \
      lib/arm64-v8a/libSDL2_ttf.so lib/arm64-v8a/libSDL2_mixer.so )

echo "== [4/4] align + sign =="
if [ ! -f debug.keystore ]; then
  keytool -genkeypair -keystore debug.keystore -alias androiddebugkey \
    -storepass android -keypass android -dname "CN=Android Debug,O=Android,C=US" \
    -keyalg RSA -keysize 2048 -validity 10000 >/dev/null 2>&1
fi
"$BT/zipalign" -f 4 build/base.apk build/app-aligned.apk
"$BT/apksigner" sign --ks debug.keystore --ks-pass pass:android \
  --key-pass pass:android --ks-key-alias androiddebugkey \
  --out build/app-signed.apk build/app-aligned.apk

echo "OK -> $(pwd)/build/app-signed.apk"
