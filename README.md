# FT-8 Next

Native FT8 and FT4 program for Linux and Windows, written in C++20 with Qt6, PipeWire and Hamlib. Licensed under GPLv3.

> **Status:** early pre-release (0.1). Tested on air with a Yaesu FT-891 so far.
> Reports from other radios are welcome.

![FT-8 Next](docs/screenshot.png)

## Features

* **Own FT8 decoder:** multi-threaded and multi-pass, with signal subtraction and OSD fallback.
* **FT4 mode** with its own decoder, and an FT8/FT4 switch.
* **A priori (AP) decoding** of weak replies (CQ, your call, your QSO partner's call).
* **Display:** waterfall, searchable band activity list and a separate RX frequency / QSO view.
* **Automatic QSO sequencing** (CQ / reply / report / RR73 / 73), started by double-click.
* **TX frequency tools:** a "Free spot" button that finds a clear TX frequency, and a warning when someone transmits on yours.
* **TX level wizard:** sets the audio drive from the radio's ALC and power meters.
* **Native PipeWire audio:** stable device names, and it reconnects when a USB codec comes back. It also pairs the radio with its sound card by USB hub.
* **Hamlib CAT and PTT:** CAT, RTS, DTR or VOX, with `/dev/serial/by-id` ports, rigctld and automatic baud detection.
* **Map:** azimuthal (from your QTH) and world projections, fully offline.
* **Band monitor (F7):** asks PSK Reporter at most every 5 minutes who hears you and what the receivers in your grid square hear, and shows per band how open it is, with a lamp in the band selector.
* **Alerts:** new DXCC entities, grids and calls, overall or per band, based on your logs.
* **Logging and spotting:** ADIF log with a built-in log window (search, filter by band, mode and date, edit or delete QSOs, every ADIF field kept), WSJT-X compatible UDP (GridTracker2, logging programs), PSK Reporter, and LoTW (via TQSL) and QRZ.com upload.
* **Clock sync check**: its own NTP measurement plus timedatectl / chrony, and the mean and median DT of
  received signals, with a details window and a per-slot DT plot (click the Clock lamp).
* **Interface:** English, Hungarian, German, French and Spanish UI. It follows the system language by default.
* **Desktop:** dark faceplate theme, HiDPI fractional scaling and Wayland support.

Design notes (in Hungarian): [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Installing

Ready-made packages are attached to each [release](https://github.com/hg0mv/ft8-next/releases): `.deb` for Ubuntu and Debian, `.rpm` for Fedora, and an AppImage for everything else. See [docs/INSTALL.md](docs/INSTALL.md).

## Building from source

Ubuntu 24.04 / Debian 13:

```sh
sudo apt install build-essential cmake pkg-config qt6-base-dev \
    libpipewire-0.3-dev libfftw3-dev libhamlib-dev
cmake -S . -B build
cmake --build build -j
ctest --test-dir build        # unit tests
./build/src/app/ft8next       # the program
```

Fedora: `sudo dnf install cmake gcc-c++ qt6-qtbase-devel pipewire-devel fftw-devel hamlib-devel`

Arch: `sudo pacman -S cmake qt6-base pipewire fftw hamlib`

The minimum versions are Qt 6.2, PipeWire 0.3.48 and Hamlib 4.4 (Ubuntu 22.04).

## Command-line tool

```sh
./build/ft8next-cli encode test.wav 1500 -15 "CQ HA5XYZ JN97"   # signal + noise into a WAV
./build/ft8next-cli decode test.wav                            # decode
./build/ft8next-cli bench -18 -22 40                           # sensitivity test
./build/ft8next-cli noise 100                                  # false decodes on pure noise
```

## Translations

The UI's source language is Hungarian. Translations are plain JSON files in `data/i18n/` that map the source text to the translation. `tools/i18n_strings.py` lists missing or stale strings. Corrections from native speakers are welcome.

## License

GNU General Public License v3.0 or later. See [LICENSE](LICENSE).
