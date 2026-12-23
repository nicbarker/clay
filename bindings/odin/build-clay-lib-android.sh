#!/usr/bin/env bash
# Builds clay.a for Android (arm64 + x86_64). Requires an Android NDK:
# ODIN_ANDROID_NDK or ANDROID_NDK_ROOT pointing at the NDK folder.
set -euo pipefail

ndk="${ODIN_ANDROID_NDK:-${ANDROID_NDK_ROOT:-}}"
if [ -z "$ndk" ]; then
	echo "Set ODIN_ANDROID_NDK to the Android NDK folder" >&2
	exit 1
fi
api="${ANDROID_API:-29}"

case "$(uname -s)" in
Darwin) host=darwin-x86_64 ;;
Linux) host=linux-x86_64 ;;
*MINGW*|*MSYS*|*CYGWIN*) host=windows-x86_64 ;;
*)
	echo "Unsupported OS: $(uname -s)" >&2
	exit 1
	;;
esac

bin="$ndk/toolchains/llvm/prebuilt/$host/bin"
ar="$bin/llvm-ar"
dir="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$dir/../.." && pwd)"
flags="-DCLAY_IMPLEMENTATION -fno-ident -frandom-seed=clay -O3 -fPIC"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
if [ -f "$root/clay.h" ]; then
	cp "$root/clay.h" "$tmp/clay.c"
else
	git -C "$root" show HEAD:clay.h > "$tmp/clay.c"
fi

mkdir -p "$dir/clay-odin/android-arm64" "$dir/clay-odin/android-x86_64"
"$bin/aarch64-linux-android${api}-clang" -c $flags -o "$tmp/android-arm64.o" "$tmp/clay.c"
"$ar" rcs "$dir/clay-odin/android-arm64/clay.a" "$tmp/android-arm64.o"
echo "clay-odin/android-arm64/clay.a"
"$bin/x86_64-linux-android${api}-clang" -c $flags -o "$tmp/android-x86_64.o" "$tmp/clay.c"
"$ar" rcs "$dir/clay-odin/android-x86_64/clay.a" "$tmp/android-x86_64.o"
echo "clay-odin/android-x86_64/clay.a"
