# FT-8 Next

Natív, grafikus FT8 program Linuxra – C++20, Qt6, PipeWire, Hamlib, GPLv3.

*Native FT8 weak-signal program for Linux (C++20, Qt6, PipeWire, Hamlib, GPLv3).*

## Mit tud (P0, fejlesztés alatt)

* Saját FT8 dekóder: többszálú, többmenetes jelkivonással, OSD tartalékkal
* Vízesés, kereshető sávforgalom-lista és külön QSO-nézet, állítható betűméret
* Automatikus QSO-léptetés (CQ / válasz / riport / RR73 / 73), dupla kattintásra
* Natív PipeWire hang: stabil eszköznevek, USB-kodek újracsatlakozás
* Hamlib CAT és PTT (CAT, RTS, DTR, VOX), `/dev/serial/by-id` portok, rigctld
* ADIF napló, WSJT-X kompatibilis UDP (GridTracker2, naplóprogramok)
* Óraszinkron-ellenőrzés (timedatectl / chrony) és DT-figyelés
* HiDPI töredék skálázás, Wayland, sötét téma

Részletek: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

![FT-8 Next](docs/screenshot.png)

## Telepítés

Kész csomagok (.deb Ubuntu/Debian, .rpm Fedora, AppImage minden másra): lásd
[docs/INSTALL.md](docs/INSTALL.md).

## Fordítás forrásból

Ubuntu 24.04 / Debian 13:

```sh
sudo apt install build-essential cmake pkg-config qt6-base-dev \
    libpipewire-0.3-dev libfftw3-dev libhamlib-dev
cmake -S . -B build
cmake --build build -j
ctest --test-dir build        # egységtesztek
./build/src/app/ft8next       # a program
```

Fedora: `sudo dnf install cmake gcc-c++ qt6-qtbase-devel pipewire-devel fftw-devel hamlib-devel`

Arch: `sudo pacman -S cmake qt6-base pipewire fftw hamlib`

## Parancssori eszköz

```sh
./build/ft8next-cli encode test.wav 1500 -15 "CQ HA5XYZ JN97"   # jel + zaj WAV-ba
./build/ft8next-cli decode test.wav                            # dekódolás
./build/ft8next-cli bench -18 -22 40                           # érzékenységmérés
./build/ft8next-cli noise 100                                  # hamis dekódok zajban
```

## Licenc

GNU General Public License v3.0 vagy újabb – lásd [LICENSE](LICENSE).
