#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Lays out a self-contained Windows folder of FT-8 Next and zips it.
# Run in an MSYS2 UCRT64 shell after building:
#
#   packaging/windows/package.sh <build-dir> <hamlib-root> [out-dir]
#
# The folder (out-dir/FT8Next) is the input of the Inno Setup installer
# (packaging/windows/ft8next.iss); the zip is the portable version.
set -euo pipefail

build=$1
hamlib=$2
out=${3:-dist}
src=$(pwd)
version=$(sed -n 's/^project(ft8next VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
stage=$out/FT8Next

rm -rf "$stage"
mkdir -p "$stage"
cp "$build/src/app/ft8next.exe" "$stage/"
strip "$stage/ft8next.exe"

# Hamlib from its official Windows build (its own libusb comes along).
cp "$hamlib"/bin/libhamlib-4.dll "$hamlib"/bin/libusb-1.0.dll "$stage/"

# Qt libraries and plugins.
deploy=""
for c in windeployqt6 windeployqt windeployqt-qt6 "$MINGW_PREFIX/share/qt6/bin/windeployqt"; do
    if command -v "$c" >/dev/null 2>&1; then deploy=$c; break; fi
done
[ -n "$deploy" ] || { echo "windeployqt not found" >&2; exit 1; }
"$deploy" --release --no-translations --no-system-d3d-compiler --no-opengl-sw --no-quick-import \
    --no-compiler-runtime "$stage/ft8next.exe"

# windeployqt ships only the windows platform; "--headless" needs offscreen too.
cp "$MINGW_PREFIX/share/qt6/plugins/platforms/qoffscreen.dll" "$stage/platforms/"

# Only audio is used from Qt Multimedia: keep the small Windows (WMF) backend,
# not the FFmpeg one, which would pull in a hundred megabytes of codecs.
if [ -d "$stage/multimedia" ]; then
    ls "$stage/multimedia"
    if ls "$stage"/multimedia/*windowsmediaplugin* >/dev/null 2>&1; then
        rm -f "$stage"/multimedia/*ffmpegmediaplugin*
    fi
fi

# PNG is built into Qt; the image format plugins (AVIF, HEIF, JPEG XL, SVG ...)
# would only drag in their codec libraries.
rm -rf "$stage/imageformats" "$stage/generic"

# Everything else the binaries load from the MSYS2 prefix (libstdc++, ICU,
# zstd, freetype, OpenSSL ...): repeat until nothing new turns up.
prefix=$(cygpath -u "$MINGW_PREFIX")
for pass in 1 2 3 4 5 6; do
    added=0
    while IFS= read -r f; do
        for dep in $(ldd "$f" 2>/dev/null | awk '{print $3}' | grep -i "^$prefix/bin/" || true); do
            name=$(basename "$dep")
            if [ ! -e "$stage/$name" ]; then
                cp "$dep" "$stage/"
                added=1
            fi
        done
    done < <(find "$stage" -iname '*.exe' -o -iname '*.dll')
    [ $added = 0 ] && break
done

cp LICENSE "$stage/LICENSE.txt"
cp README.md "$stage/README.md"
cp data/fonts/OFL-ShareTechMono.txt "$stage/"
cp "$hamlib/COPYING.LIB.txt" "$stage/COPYING-Hamlib.txt"
cp packaging/windows/README-windows.txt "$stage/"

echo "Files: $(find "$stage" -type f | wc -l), size: $(du -sh "$stage" | cut -f1). Largest:"
find "$stage" -type f -printf '%s %P\n' | sort -rn | head -15 | awk '{printf "  %6.1f MB  %s\n", $1/1048576, $2}'

# Every DLL must load from the folder alone (a missing one would only show up
# as a loader error box on the user's machine).
missing=$(cd "$stage" && PATH=/c/Windows/System32:/c/Windows /usr/bin/ldd ft8next.exe 2>&1 | grep -iE 'not found|\?\?\?' || true)
if [ -n "$missing" ]; then
    echo "Missing DLLs:" >&2
    echo "$missing" >&2
    exit 1
fi
# ldd can list libraries a process merely happened to load. Keep only the DLLs
# that the program and its plugins actually import, directly or indirectly.
declare -A keep=()
queue=("$stage/ft8next.exe")
while IFS= read -r f; do queue+=("$f"); done < <(find "$stage" -mindepth 2 -iname '*.dll')
while [ ${#queue[@]} -gt 0 ]; do
    f=${queue[0]}
    queue=("${queue[@]:1}")
    for name in $(objdump -p "$f" 2>/dev/null | sed -n 's/^\s*DLL Name: //p' | tr -d '\r'); do
        lower=${name,,}
        [ -n "${keep[$lower]:-}" ] && continue
        local_file=$(find "$stage" -maxdepth 1 -iname "$name" | head -1)
        [ -n "$local_file" ] || continue   # a Windows system DLL
        keep[$lower]=1
        queue+=("$local_file")
    done
done
removed=0
while IFS= read -r f; do
    base=$(basename "$f")
    if [ -z "${keep[${base,,}]:-}" ]; then
        rm -f "$f"
        removed=$((removed + 1))
    fi
done < <(find "$stage" -maxdepth 1 -iname '*.dll')
find "$stage" -type f -printf '%s %P\n' | sort -rn | head -8 | awk '{printf "  %6.1f MB  %s\n", $1/1048576, $2}'
echo "Removed $removed DLLs nothing imports. Now $(find "$stage" -type f | wc -l) files, $(du -sh "$stage" | cut -f1)."
mkdir -p "$out"
(cd "$out" && rm -f "FT8Next-$version-windows-x64.zip" && zip -qr9 "FT8Next-$version-windows-x64.zip" FT8Next)
echo "$version" > "$out/version.txt"
echo "Portable zip: $out/FT8Next-$version-windows-x64.zip"
