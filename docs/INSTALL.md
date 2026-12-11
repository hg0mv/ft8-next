# Installing FT-8 Next

Ready-made packages are attached to each GitHub
[release](https://github.com/hg0mv/ft8-next/releases). They are also available
under "Artifacts" on any run of the **Packages** workflow in the Actions tab.
Pick the one for your distribution:

| System | File | Install |
|---|---|---|
| Ubuntu 24.04 or newer, Linux Mint 22 | `ft8next_<version>_ubuntu24.04_amd64.deb` | `sudo apt install ./ft8next_*_ubuntu24.04_amd64.deb` |
| Debian 13 (trixie) | `ft8next_<version>_debian13_amd64.deb` | `sudo apt install ./ft8next_*_debian13_amd64.deb` |
| Debian 12 (bookworm) | `ft8next_<version>_debian12_amd64.deb` | `sudo apt install ./ft8next_*_debian12_amd64.deb` |
| Fedora 43 | `ft8next-<version>_fedora43.x86_64.rpm` | `sudo dnf install ./ft8next-*_fedora43.x86_64.rpm` |
| Anything else (Arch, openSUSE, …) | `FT-8_Next-<version>-x86_64.AppImage` | see below |

`apt` and `dnf` install the dependencies (Qt6, Hamlib, FFTW, PipeWire) for you.
After that, the program shows up in the menu as "FT-8 Next". You can also start
it from a terminal with `ft8next`.

Packages are built for x86_64 (amd64) only. On ARM (e.g. a Raspberry Pi),
build from source as described in the [README](../README.md).

## AppImage

```sh
chmod +x FT-8_Next-*-x86_64.AppImage
./FT-8_Next-*-x86_64.AppImage
```

The AppImage bundles every library except the PipeWire client, which has to
match the system's PipeWire server. Every current desktop Linux has PipeWire
installed. If the AppImage does not start because of a FUSE error, install
FUSE 2 (`sudo apt install libfuse2`) or start it with
`--appimage-extract-and-run`.

## After the first start

* **Serial port access:** for CAT, your user must be in the `dialout` group
  (`uucp` on Fedora and Arch). Run `sudo usermod -aG dialout $USER`, then
  log out and back in.
* **ModemManager:** if it is running, it can interfere with the radio's serial
  port. If the rig does not answer and you do not use a mobile modem, run
  `sudo systemctl disable --now ModemManager`.
* **Clock:** FT8 needs accurate time. On most systems `systemd-timesyncd` or
  `chrony` takes care of this. The program warns you if the clock is not
  synchronised, and measures the offset itself against an NTP server
  (`pool.ntp.org` by default, UDP port 123; change or turn it off under
  Settings → Network). Click the Clock lamp for details.
* **LoTW upload:** install TQSL with `sudo apt install trustedqsl` (or
  `sudo dnf install trustedqsl` on Fedora).

## Removing

Use `sudo apt remove ft8next` or `sudo dnf remove ft8next`. For the AppImage,
delete the file. Settings stay in `~/.config/ft8next/`. The log and the upload
queues stay in `~/.local/share/ft8next/`.

## Making a release (for developers)

1. Raise the version in the `project(… VERSION …)` line of `CMakeLists.txt`.
2. Push a `v*` tag, e.g. `git tag v0.2.0 && git push origin v0.2.0`.

The tag starts the **Packages** workflow. It builds every package, installs
each one on a clean system, starts it, and attaches the packages to a *draft*
release. Publish the draft on GitHub.

To build locally with Docker:

```sh
docker run --rm -v "$PWD":/src -w /src debian:13 packaging/build-package.sh deb debian13 dist
```
