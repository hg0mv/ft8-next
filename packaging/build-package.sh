#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds an FT-8 Next package inside a clean distribution container.
#
#   packaging/build-package.sh <deb|rpm|appimage> [distro-tag] [out-dir]
#
# Run it from the source tree as root in the target distribution, e.g.
#   docker run --rm -v "$PWD":/src -w /src debian:13 packaging/build-package.sh deb debian13
# Packages land in out-dir (default: dist/). FT8NEXT_TESTS=ON also builds and
# runs the unit tests.
set -eu

kind=$1
tag=${2:-}
out=${3:-dist}
src=$(pwd)
build=${BUILD_DIR:-/tmp/ft8next-build}

install_deps_apt() {
    export DEBIAN_FRONTEND=noninteractive
    # Mirrors are sometimes mid-sync (404 on a just-replaced package): retry.
    for try in 1 2 3; do
        apt-get update -qq &&
            apt-get install -y -qq --no-install-recommends build-essential cmake pkg-config file \
                qt6-base-dev libgl-dev libpipewire-0.3-dev libfftw3-dev libhamlib-dev dpkg-dev "$@" &&
            return 0
        echo "apt failed (try $try), retrying in 30 s" >&2
        sleep 30
    done
    return 1
}

case $kind in
deb)
    [ "$(id -u)" = 0 ] && install_deps_apt
    ;;
rpm)
    [ "$(id -u)" = 0 ] && dnf install -y -q cmake gcc-c++ pkgconf-pkg-config rpm-build \
        qt6-qtbase-devel pipewire-devel fftw-devel hamlib-devel
    ;;
appimage)
    [ "$(id -u)" = 0 ] && install_deps_apt wget ca-certificates libqt6svg6 qt6-wayland \
        libfuse2 squashfs-tools patchelf desktop-file-utils
    ;;
*)
    echo "unknown package kind: $kind" >&2
    exit 2
    ;;
esac

cmake -S "$src" -B "$build" -DCMAKE_BUILD_TYPE=Release -DFT8NEXT_BUILD_TESTS="${FT8NEXT_TESTS:-OFF}" \
    -DFT8NEXT_DISTRO="$tag" -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "$build" -j"$(nproc)"
if [ "${FT8NEXT_TESTS:-OFF}" = ON ]; then
    ctest --test-dir "$build" --output-on-failure
fi
mkdir -p "$out"

case $kind in
deb)
    (cd "$build" && cpack -G DEB)
    cp "$build"/ft8next_*.deb "$out"/
    ;;
rpm)
    (cd "$build" && cpack -G RPM)
    cp "$build"/ft8next-*.rpm "$out"/
    ;;
appimage)
    sh "$src"/packaging/appimage.sh "$build" "$out"
    ;;
esac
ls -l "$out"
