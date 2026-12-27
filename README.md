# FT-8 Next

Native FT8 and FT4 program for Linux and Windows, written in C++20 with Qt6 and Hamlib (PipeWire audio on Linux, WASAPI on Windows). Licensed under GPLv3.

> **Status:** 1.0. Used on air with a Yaesu FT-891. Headless mode, the contest modes,
> Fox/Hound and other radios still need testers: reports are welcome.

![FT-8 Next](docs/screenshot.png)

**How FT8-Next is made:** HG0MV designs the program and tests it on the air. Much of the
code is written by an AI coding assistant (Anthropic's Claude) under his direction; the
commits show it as co-author. Changes are checked with simulated and recorded signals,
and on the air by the people who use it. The full source is here under the GPLv3, so anyone can review
it.

## Features

* **Own FT8 decoder:** multi-threaded and multi-pass, with signal subtraction and OSD fallback.
* **FT4 mode** with its own decoder, and an FT8/FT4 switch.
* **A priori (AP) decoding** of weak replies (CQ, your call, your QSO partner's call).
* **Display:** waterfall, searchable band activity list and a separate RX frequency / QSO view.
* **Automatic QSO sequencing** (CQ / reply / report / RR73 / 73), started by double-click.
* **TX frequency tools:** a "Free spot" button that finds a clear TX frequency, and a warning when someone transmits on yours.
* **TX level wizard:** sets the audio drive from the radio's ALC and power meters.
* **Native audio:** PipeWire on Linux, WASAPI (through Qt Multimedia) on Windows. Stable device names, and it reconnects when a USB codec comes back. It also pairs the radio with its sound card by USB hub.
* **Radio profiles:** save the CAT, PTT, audio and TX level of each radio and switch in the Radio menu.
* **Hamlib CAT and PTT:** CAT, RTS, DTR or VOX, with `/dev/serial/by-id` or COM ports, rigctld and automatic baud detection.
* **Map:** azimuthal (from your QTH) and world projections, fully offline.
* **Band monitor (F7):** asks PSK Reporter at most every 5 minutes who hears you and what the receivers in your grid square hear, and shows per band how open it is, with a lamp in the band selector.
* **Alerts:** new DXCC entities, grids and calls, overall or per band, based on your logs.
* **Screen reader use (in development):** keyboard only, spoken announcements (Qt 6.8+), one-column decode list; see the user guide.
* **Fox/Hound (Hound side):** work a classic (not SuperFox) DXpedition; calls above 1000 Hz, moves to the Fox's frequency for the report, logs on RR73.
* **Contests with a grid exchange:** NA VHF, WW Digi and ARRL Digi: contest CQ, automatic sequence, `CONTEST_ID` in the log.
* **Headless with browser control:** `ft8next --headless` runs without a screen (e.g. a Raspberry Pi by the radio); operate it from a phone on the local network or Tailscale. See [docs/INSTALL.md](docs/INSTALL.md).
* **Cabrillo export and dupes:** make the contest log to submit from the log window; stations already worked in the running contest are marked on that band.
* **EU VHF:** report, serial number and six-character grid, callsigns sent as hashes (needs a 6-character locator in the settings).
* **ARRL Field Day and FT Roundup:** your class and section, or state or serial number (counted automatically); the exchange goes into the ADIF log.
* **LoTW users:** a ✓ marks stations that uploaded to LoTW in the last year (ARRL's list, fetched weekly; can be turned off).
* **Logging and spotting:** ADIF log with a built-in log window (search, filter by band, mode and date, edit or delete QSOs, every ADIF field kept), WSJT-X compatible UDP (GridTracker2, logging programs), PSK Reporter, and LoTW (via TQSL), QRZ.com and Wavelog upload.
* **Clock sync check**: its own NTP measurement plus timedatectl / chrony on Linux, and the mean and median DT of
  received signals, with a details window and a per-slot DT plot (click the Clock lamp).
* **Interface:** English, Hungarian, German, French and Spanish UI. It follows the system language by default.
* **Desktop:** dark faceplate theme, HiDPI fractional scaling and Wayland support; desktop notifications on Linux and Windows.

How it is built (in Hungarian): [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

**How to use it:** [user guide](docs/USER_GUIDE.md) · [magyar használati útmutató](docs/HASZNALATI_UTMUTATO.md)

## Installing

Ready-made packages are attached to each [release](https://github.com/hg0mv/ft8-next/releases): `.deb` for Ubuntu and Debian, `.rpm` for Fedora, an AppImage for everything else, and an installer and a portable zip for Windows 10 and 11 (64-bit). See [docs/INSTALL.md](docs/INSTALL.md).

## Building from source

Ubuntu 24.04 / Debian 13:

```sh
sudo apt install build-essential cmake pkg-config qt6-base-dev \
    libpipewire-0.3-dev libfftw3-dev libhamlib-dev
cmake -S . -B build
cmake --build build -j
ctest --test-dir build        # unit tests
python3 tests/web_smoke.py    # headless mode and web control, about 2 minutes
python3 tests/wavelog_smoke.py  # upload against a stand-in Wavelog
./build/src/app/ft8next       # the program
```

Fedora: `sudo dnf install cmake gcc-c++ qt6-qtbase-devel pipewire-devel fftw-devel hamlib-devel`

Arch: `sudo pacman -S cmake qt6-base pipewire fftw hamlib`

The minimum versions are Qt 6.2, PipeWire 0.3.48 and Hamlib 4.4 (Ubuntu 22.04).

Windows: build in an [MSYS2](https://www.msys2.org/) UCRT64 shell against the official Hamlib
Windows build (`hamlib-w64-*.zip` from the [Hamlib releases](https://github.com/Hamlib/Hamlib/releases)):

```sh
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,fftw,qt6-base,qt6-multimedia,qt6-multimedia-wmf,qt6-tools} zip
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DHAMLIB_ROOT=C:/path/to/hamlib-w64-4.6.5
cmake --build build
packaging/windows/package.sh build C:/path/to/hamlib-w64-4.6.5 dist   # self-contained folder + zip
```

The `.github/workflows/windows.yml` workflow does the same and also builds the Inno Setup installer.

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
