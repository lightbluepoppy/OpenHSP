#!/bin/bash
# Fast iteration build: the 100 MB of Elona assets are deliberately left out.
# Data files already live in /data/user/0/tv.hsp/files on the emulator, and
# `adb install -r` keeps them, so only the code needs to travel.
set -e
cd "$(dirname "$0")/src/hsp3dish/android"
SDK=$HOME/Library/Android/sdk
BT=$SDK/build-tools/34.0.0
JH=$HOME/opt/jdk/jdk-21.0.13+9/Contents/Home
AJAR=$SDK/platforms/android-34/android.jar
KS=$HOME/.android/debug.keystore
export JAVA_HOME="$JH"
export PATH="$JH/bin:$PATH"

mkdir -p build/emptyassets build/dex build/javac
$JH/bin/javac -source 8 -target 8 -bootclasspath "$AJAR" -d build/javac \
  app/java/tv/hsp/HspActivity.java 2>/dev/null
$BT/d8 --lib "$AJAR" --min-api 21 --output build/dex build/javac/tv/hsp/*.class

rm -f build/app-unsigned.apk
$BT/aapt package -f -M app/AndroidManifest.xml -A build/emptyassets -I "$AJAR" \
  -F build/app-unsigned.apk

rm -rf build/stage
mkdir -p build/stage/lib/arm64-v8a
cp build/dex/classes.dex build/stage/
cp build/libhsp3dish.so build/stage/lib/arm64-v8a/
cp lib/arm64-v8a/libSDL2*.so build/stage/lib/arm64-v8a/
( cd build/stage && zip -q -r ../app-unsigned.apk classes.dex lib )

$BT/zipalign -f 4 build/app-unsigned.apk build/app-fast-aligned.apk
$BT/apksigner sign --ks "$KS" --ks-pass pass:android --key-pass pass:android \
  --out build/app-fast.apk build/app-fast-aligned.apk
ls -la build/app-fast.apk
