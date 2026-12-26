# Installing FT-8 Next

Ready-made packages are attached to each GitHub
[release](https://github.com/hg0mv/ft8-next/releases). They are also available
under "Artifacts" on any run of the **Packages** workflow in the Actions tab.
Pick the one for your distribution:

| System | File | Install |
|---|---|---|
| Ubuntu 24.04, Linux Mint 22 | `ft8next_<version>_ubuntu24.04_amd64.deb` | `sudo apt install ./ft8next_*_ubuntu24.04_amd64.deb` |
| Ubuntu 26.04 (releases after 1.0.0; for 1.0.0 use the AppImage) | `ft8next_<version>_ubuntu26.04_amd64.deb` | `sudo apt install ./ft8next_*_ubuntu26.04_amd64.deb` |
| Debian 13 (trixie) | `ft8next_<version>_debian13_amd64.deb` | `sudo apt install ./ft8next_*_debian13_amd64.deb` |
| Debian 12 (bookworm) | `ft8next_<version>_debian12_amd64.deb` | `sudo apt install ./ft8next_*_debian12_amd64.deb` |
| Fedora 43 | `ft8next-<version>_fedora43.x86_64.rpm` | `sudo dnf install ./ft8next-*_fedora43.x86_64.rpm` |
| Anything else (Arch, openSUSE, …) | `FT-8_Next-<version>-x86_64.AppImage` | see below |
| Windows 10 / 11 (64-bit) | `FT8Next-<version>-windows-x64-setup.exe` or `FT8Next-<version>-windows-x64.zip` | see [Windows](#windows) |

`apt` and `dnf` install the dependencies (Qt6, Hamlib, FFTW, PipeWire) for you.
After that, the program shows up in the menu as "FT-8 Next". You can also start
it from a terminal with `ft8next`.

The file names above are for x86_64 PCs. Every Linux package is also built for
64-bit ARM, ending in `_arm64.deb`, `.aarch64.rpm` or `-aarch64.AppImage`. On a
Raspberry Pi with 64-bit Raspberry Pi OS take the `debian12` or `debian13` `.deb`
that matches your release (`cat /etc/os-release`). 32-bit ARM systems have to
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

## Windows

Run `FT8Next-<version>-windows-x64-setup.exe`. It installs for the current user or
for everyone (it asks), and adds FT-8 Next to the Start menu. Windows SmartScreen
may warn because the installer is not signed: click "More info", then "Run anyway".

The zip is the portable version: unpack it anywhere and start `ft8next.exe`.
Both contain everything needed (Qt, Hamlib); nothing else has to be installed.

* **COM port:** Device Manager → Ports (COM & LPT) shows which COM number the
  radio got. Radios with a Silicon Labs CP210x interface (Yaesu FT-891, FT-991A,
  Icom IC-7300 …) need the CP210x driver if Windows did not install it.
* **Sound card:** choose the radio's codec (e.g. "USB Audio CODEC") under
  Settings → Audio, or press "Pair with the radio".
* **Clock:** Windows synchronises its clock rarely. Click the Clock lamp to see
  the measured offset; a dedicated NTP client (e.g. Meinberg NTP) keeps it within
  FT8's tolerance.
* **LoTW upload:** install [TQSL](https://www.arrl.org/tqsl-download). FT-8 Next
  finds it in its usual folder.

Settings are kept in the registry under `HKEY_CURRENT_USER\Software\ft8next`,
the log and the upload queues in `%APPDATA%\ft8next\FT-8 Next`. Uninstall from
Settings → Apps.

## After the first start (Linux)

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

## Without a screen: control from a browser

`ft8next --headless` runs without a window and serves a page for the phone or another
computer. Set callsign, locator, sound devices and rig first in the normal program
(the two share their settings).

* Set a password before the first start with `ft8next --set-web-password` (type it
  and press Enter; at least 8 characters), or in Settings, Network. Without one the
  first start makes up a password and prints it, under systemd into the journal.
* Open `http://<address of the machine>:8073`. Another port: `--web-port N`.
* Only local and Tailscale addresses are served. The connection is plain HTTP: on a
  network you do not trust, use Tailscale, which encrypts it. Do not forward the port
  from your router.
* Transmitting stops within about 15 seconds when no browser page is watching
  (phone locked, Wi-Fi gone).
* Also switch on the transmit time-out timer of the radio: it is the only thing
  that releases the transmitter if the computer crashes or loses power.
* The mode has been tried on Linux only.

To start it with the machine, save as `~/.config/systemd/user/ft8next.service`
(the path is that of the `.deb` and `.rpm` packages; a build you installed yourself
is in `/usr/local/bin`, for an AppImage give the path of the file):

```ini
[Unit]
Description=FT-8 Next (headless)
After=pipewire.service

[Service]
ExecStart=/usr/bin/ft8next --headless
Restart=on-failure

[Install]
WantedBy=default.target
```

then `systemctl --user enable --now ft8next` and, so that it runs without logging in,
`loginctl enable-linger`.

## Removing (Linux)

Use `sudo apt remove ft8next` or `sudo dnf remove ft8next`. For the AppImage,
delete the file. Settings stay in `~/.config/ft8next/`. The log and the upload
queues stay in `~/.local/share/ft8next/`.

## Making a release (for developers)

1. Raise the version in the `project(… VERSION …)` line of `CMakeLists.txt`.
2. Push a `v*` tag, e.g. `git tag v1.1.0 && git push origin v1.1.0`.

The tag starts the **Packages** workflow. It builds every package (the Windows
installer and zip too), installs each one on a clean system, starts it, and
attaches the packages to a *draft* release. Put the notes from `docs/releases/`
into it and publish the draft on GitHub.

To build locally with Docker:

```sh
docker run --rm -v "$PWD":/src -w /src debian:13 packaging/build-package.sh deb debian13 dist
```
