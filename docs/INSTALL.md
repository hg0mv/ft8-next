# FT-8 Next telepítése

*English summary below.*

A kész csomagok a GitHub **Releases** oldalán vannak (vagy egy commit
**Actions › Packages** futásának „Artifacts” részén). Válaszd a
disztribúciódnak megfelelőt.

| Rendszer | Fájl | Telepítés |
|---|---|---|
| Ubuntu 24.04 és újabb, Linux Mint 22 | `ft8next_<verzió>_ubuntu24.04_amd64.deb` | `sudo apt install ./ft8next_*_ubuntu24.04_amd64.deb` |
| Debian 13 (trixie) | `ft8next_<verzió>_debian13_amd64.deb` | `sudo apt install ./ft8next_*_debian13_amd64.deb` |
| Debian 12 (bookworm) | `ft8next_<verzió>_debian12_amd64.deb` | `sudo apt install ./ft8next_*_debian12_amd64.deb` |
| Fedora 43 | `ft8next-<verzió>_fedora43.x86_64.rpm` | `sudo dnf install ./ft8next-*_fedora43.x86_64.rpm` |
| Bármi más (Arch, openSUSE, …) | `FT-8_Next-<verzió>-x86_64.AppImage` | lásd lent |

Az `apt` / `dnf` a függőségeket (Qt6, Hamlib, FFTW, PipeWire) magától
felrakja. Utána a program a menüben „FT-8 Next” néven jelenik meg, vagy
terminálból: `ft8next`.

Csak x86_64 (amd64) gépekre készülnek csomagok; ARM-ra (pl. Raspberry Pi)
egyelőre forrásból kell fordítani (lásd a README-t).

### AppImage

```sh
chmod +x FT-8_Next-*-x86_64.AppImage
./FT-8_Next-*-x86_64.AppImage
```

Az AppImage minden könyvtárat magában hoz, kivéve a PipeWire klienst, amelynek
a rendszer PipeWire szerveréhez kell illenie (minden mai asztali Linuxon fent
van). Ha a futtatás FUSE-hiba miatt nem indul: `sudo apt install libfuse2`
vagy `--appimage-extract-and-run` kapcsolóval indítsd.

### Első indítás után

* **Soros port jog:** a CAT-hoz a felhasználónak a `dialout` (Fedorán és
  Archon `uucp`) csoportban kell lennie:
  `sudo usermod -aG dialout $USER`, majd ki- és bejelentkezés.
* **ModemManager:** ha fut, belepiszkálhat a rádió soros portjába. Ha a rig nem
  válaszol: `sudo systemctl disable --now ModemManager` (ha nem használsz
  mobilnetes modemet).
* **Óra:** az FT8-hoz pontos idő kell; a legtöbb rendszeren a
  `systemd-timesyncd` vagy a `chrony` ezt megoldja. A program jelzi, ha nincs
  szinkronban.
* **LoTW feltöltéshez:** `sudo apt install trustedqsl` (Fedorán
  `sudo dnf install trustedqsl`).

### Eltávolítás

`sudo apt remove ft8next` / `sudo dnf remove ft8next`, AppImage-nél a fájl
törlése. A beállítások a `~/.config/ft8next/`, a napló és a várólisták a
`~/.local/share/ft8next/` mappában maradnak.

### Kiadás készítése (fejlesztőknek)

Egy `v*` címke (pl. `git tag v0.2.0 && git push origin v0.2.0`) elindítja a
**Packages** munkafolyamatot, amely az összes csomagot megépíti, tiszta
rendszeren feltelepítve elindítja, és egy *piszkozat* kiadáshoz csatolja. A
piszkozatot a GitHubon kell közzétenni. A verziószám a `CMakeLists.txt`
`project(… VERSION …)` sorában van; címkézés előtt azt is emeld meg.

Helyben, Dockerrel:

```sh
docker run --rm -v "$PWD":/src -w /src debian:13 packaging/build-package.sh deb debian13 dist
```

---

## English

Packages are attached to each GitHub release: `.deb` for Ubuntu 24.04+,
Debian 13 and Debian 12, `.rpm` for Fedora 43, and an x86_64 AppImage for
everything else. Install with `sudo apt install ./file.deb` or
`sudo dnf install ./file.rpm`; the AppImage needs `chmod +x` and runs as is
(it uses the system's PipeWire client library). Add yourself to the `dialout`
group for CAT access, and install `trustedqsl` for LoTW uploads.
