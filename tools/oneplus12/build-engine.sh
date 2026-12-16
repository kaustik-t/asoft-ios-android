#!/bin/sh
# Build the rooted CPH2581 variant from the published asoft-hosted C sources.
set -eu
: "${NDK:?Set NDK to the Android NDK directory}"
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
fetch() {
    mkdir -p "$3"
    curl --fail --location --retry 3 "https://codeload.github.com/$1/tar.gz/$2" -o "$work/source.tar.gz"
    tar -xzf "$work/source.tar.gz" -C "$3" --strip-components=1
}
fetch alpersamur3/asoft-hosted af739c6c98c68dc20a7429ae6aa9293ef10efcaf "$work/src"
fetch Droid-VM/virglrenderer 7e17c8e814e963912fc1e4e737137a31b5efa027 "$work/src/engine/external/virglrenderer"
cd "$work/src"
git apply "$here/network.patch" "$here/audio.patch"
case $(uname -s) in Darwin) host=darwin-x86_64 ;; *) host=linux-x86_64 ;; esac
host=${NDK_HOST:-$host}
make -C engine/runtime/xnuhost -j2 NDK="$NDK" NDK_HOST="$host" SLIRP="$work/no-slirp" build/android/xnuhost
out="$here/../../app/src/oneios/jniLibs/arm64-v8a"
mkdir -p "$out"
"$NDK/toolchains/llvm/prebuilt/$host/bin/llvm-strip" -o "$work/libxnuhost_oneplus12.so" engine/runtime/xnuhost/build/android/xnuhost
cp "$work/libxnuhost_oneplus12.so" "$out/"
make -C engine/runtime/bridges/camera -j2 NDK="$NDK" NDK_HOST="$host" build/android/oneios-camera
"$NDK/toolchains/llvm/prebuilt/$host/bin/llvm-strip" -o "$work/liboneioscamera_oneplus12.so" engine/runtime/bridges/camera/build/android/oneios-camera
cp "$work/liboneioscamera_oneplus12.so" "$out/"
make -C engine/runtime/bridges NDK="$NDK" NDK_HOST="$host" build/android/liboneiosaudio.so
cp engine/runtime/bridges/build/android/liboneiosaudio.so "$out/liboneiosaudio_oneplus12.so"
