#!/bin/bash
# Builds multidumper.app: the Avalonia GUI, self-contained, with the
# multidumper-native library, for one architecture.
#
#   gui/macos/make-app.sh [--arch arm64|x86_64] [--sign IDENTITY]
#                         [--notarize KEYCHAIN_PROFILE] [--out DIR]
#
# Without --sign the bundle is signed ad hoc, which runs on this Mac only.
# --sign takes a "Developer ID Application: …" identity and turns on the
# hardened runtime; --notarize (which needs --sign) submits the bundle with
# notarytool and staples the ticket. The result is
# <out>/multidumper.app and <out>/multidumper-<version>-macos-<arch>.zip.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"

arch="$(uname -m)"
identity="-"
profile=""
out="$root/build/macos"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --arch) arch="$2"; shift 2 ;;
        --sign) identity="$2"; shift 2 ;;
        --notarize) profile="$2"; shift 2 ;;
        --out) out="$2"; shift 2 ;;
        -h|--help) sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "make-app.sh: unknown option $1" >&2; exit 2 ;;
    esac
done

case "$arch" in
    arm64) rid=osx-arm64 ;;
    x86_64|x64) arch=x86_64; rid=osx-x64 ;;
    *) echo "make-app.sh: unknown architecture $arch (arm64 or x86_64)" >&2; exit 2 ;;
esac
if [[ -n "$profile" && "$identity" == "-" ]]; then
    echo "make-app.sh: --notarize needs --sign with a Developer ID identity" >&2
    exit 2
fi

version="$(dotnet msbuild "$root/gui/Multidumper.Gui" -getProperty:Version)"
build="$(git -C "$root" rev-list --count HEAD 2>/dev/null || echo 1)"
native="$root/build/macos-$arch"
staging="$out/publish-$arch"
app="$out/multidumper.app"
zip="$out/multidumper-$version-macos-$arch.zip"

echo "==> multidumper-native ($arch)"
cmake -S "$root" -B "$native" -G Ninja -D CMAKE_BUILD_TYPE=Release \
    -D CMAKE_OSX_ARCHITECTURES="$arch" -D CMAKE_OSX_DEPLOYMENT_TARGET=15.0 >/dev/null
cmake --build "$native" --target multidumper-native

echo "==> GUI ($rid)"
rm -rf "$staging"
dotnet publish "$root/gui/Multidumper.Gui" -c Release -r "$rid" --self-contained \
    -p:BuildMultidumperNative=false -p:MultidumperNativeDir="$native" \
    -p:DebugType=none -o "$staging"

echo "==> Bundle"
rm -rf "$app" "$zip"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp -R "$staging/" "$app/Contents/MacOS/"
sed -e "s/@VERSION@/$version/" -e "s/@BUILD@/$build/" "$here/Info.plist" > "$app/Contents/Info.plist"
printf 'APPL????' > "$app/Contents/PkgInfo"

echo "==> Sign (${identity})"
sign=(codesign --force --sign "$identity")
if [[ "$identity" != "-" ]]; then
    sign+=(--options runtime --timestamp)
fi
# Inside out: every file in Contents/MacOS first (codesign counts the .NET
# assemblies there as code too, and keeps their signatures in extended
# attributes), then the bundle, whose signature covers them, signs the main
# executable and carries the entitlements. The main executable is left to
# that last step: signed on its own, it stands for the whole bundle.
# Apple's timestamp server fails now and then, so each file gets a retry.
sign_file() {
    local output
    output="$("${sign[@]}" "$@" 2>&1)" && return 0
    sleep 3
    output="$("${sign[@]}" "$@" 2>&1)" && return 0
    echo "$output" >&2
    return 1
}
while IFS= read -r -d '' file; do
    sign_file "$file"
done < <(find "$app/Contents/MacOS" -type f ! -path "$app/Contents/MacOS/Multidumper" -print0)
sign_file --entitlements "$here/Multidumper.entitlements" "$app"
codesign --verify --strict --deep "$app"

if [[ -n "$profile" ]]; then
    echo "==> Notarize"
    ditto -c -k --keepParent "$app" "$zip"
    xcrun notarytool submit "$zip" --keychain-profile "$profile" --wait
    xcrun stapler staple "$app"
    rm "$zip"
fi

ditto -c -k --keepParent "$app" "$zip"
echo "==> $app"
echo "==> $zip"
