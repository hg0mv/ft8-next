#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Turns a configured and built tree into FT-8_Next-<version>-<x86_64|aarch64>.AppImage.
#
#   packaging/appimage.sh <build-dir> <out-dir>
#
# Uses linuxdeploy and its Qt plugin. libpipewire is left out on purpose: it
# must match the PipeWire server of the system it runs on.
set -eu

build=$(realpath "$1")
out=$(realpath "$2")
tools=${APPIMAGE_TOOLS:-/tmp/appimage-tools}
appdir=$build/AppDir
export APPIMAGE_EXTRACT_AND_RUN=1   # no FUSE in containers
arch=$(uname -m)   # x86_64 or aarch64, as linuxdeploy names its builds

mkdir -p "$tools"
for t in "linuxdeploy-$arch.AppImage" "linuxdeploy-plugin-qt-$arch.AppImage"; do
    if [ ! -x "$tools/$t" ]; then
        repo=${t%-"$arch".AppImage}
        wget -q -O "$tools/$t" "https://github.com/linuxdeploy/$repo/releases/download/continuous/$t"
        chmod +x "$tools/$t"
    fi
done

rm -rf "$appdir"
DESTDIR="$appdir" cmake --install "$build"

version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")
export QMAKE=${QMAKE:-$(command -v qmake6 || echo /usr/lib/qt6/bin/qmake)}
export EXTRA_PLATFORM_PLUGINS="libqwayland-generic.so;libqoffscreen.so"   # offscreen: CI smoke test
export EXTRA_QT_PLUGINS="wayland-shell-integration;wayland-decoration-client;wayland-graphics-integration-client"
export LDAI_OUTPUT="$out/FT-8_Next-$version-$arch.AppImage"
export PATH="$tools:$PATH"

cd "$build"
"linuxdeploy-$arch.AppImage" --appdir "$appdir" \
    --desktop-file "$appdir/usr/share/applications/io.github.hg0mv.FT8Next.desktop" \
    --icon-file "$appdir/usr/share/icons/hicolor/scalable/apps/io.github.hg0mv.FT8Next.svg" \
    --exclude-library 'libpipewire-0.3.so*' \
    --plugin qt --output appimage
