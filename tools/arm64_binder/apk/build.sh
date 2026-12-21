#!/usr/bin/env bash
# Build an isolated test APK with a disposable signing identity, outside Soong.
set -euo pipefail
umask 077
src=$(dirname "$(realpath "$0")")
top=$(realpath "${1:?AOSP root}")
host=$(realpath "${2:?AOSP out directory}")/host/linux-x86/bin
out=$(realpath -m "${3:?new APK output path}")
test ! -e "$out"
export JAVA_HOME=$top/prebuilts/jdk/jdk21/linux-x86
export PATH=$JAVA_HOME/bin:$PATH
cc=${ANDROID_NDK_HOME:?set NDK r30}/toolchains/llvm/prebuilt/linux-x86_64/bin
sdk=$top/prebuilts/sdk
jar=$sdk/current/public/android.jar
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cd "$tmp"
mkdir -p lib/arm64-v8a
"$cc/aarch64-linux-android29-clang" -shared -fPIC -O2 -Wall -Werror -Wl,-z,defs \
    "$src/ping.c" -lbinder_ndk -o lib/arm64-v8a/libbinderprobe.so
javac --release 17 -classpath "$jar" -d . "$src/Probe.java"
java -cp "$sdk/tools/linux/lib/d8.jar" com.android.tools.r8.D8 --min-api 29 --lib "$jar" org/ps4/binderprobe/Probe.class
"$host/aapt2" link --manifest "$src/AndroidManifest.xml" -I "$jar" -o base.apk
zip -q base.apk classes.dex lib/arm64-v8a/libbinderprobe.so
"$host/zipalign" 4 base.apk aligned.apk
keytool -genkeypair -alias probe -keystore test.p12 -storepass disposable \
    -dname CN=Probe -keyalg RSA -keysize 2048 -validity 30
signer=$sdk/tools/linux/lib/apksigner.jar
java -jar "$signer" sign --ks test.p12 --ks-pass pass:disposable --out signed.apk aligned.apk
java -jar "$signer" verify signed.apk
"$host/aapt2" dump badging signed.apk | grep -Fx "native-code: 'arm64-v8a'"
cp --no-clobber signed.apk "$out"
