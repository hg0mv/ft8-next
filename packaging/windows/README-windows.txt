FT-8 Next for Windows
=====================

FT-8 Next is a program for the FT8 and FT4 digital modes of amateur radio,
with its own decoder, Hamlib rig control and PSK Reporter / LoTW / QRZ upload.
Licence: GNU GPL v3 or later (LICENSE.txt). Source code and help:
https://github.com/hg0mv/ft8-next

Start ft8next.exe. Nothing else needs to be installed: the Qt libraries and
Hamlib come in this folder.

First steps
-----------
* Settings -> Audio: choose the radio's sound card for input and output
  (for example "USB Audio CODEC"). "Pair with the radio" picks the sound card
  on the same USB hub as the CAT port.
* Settings -> Radio: choose the rig type and the COM port. Device Manager ->
  Ports (COM & LPT) shows which COM number the radio got. Radios with a
  Silicon Labs CP210x interface (Yaesu FT-891, FT-991A, Icom IC-7300 ...) need
  the CP210x driver from Silicon Labs, if Windows did not install it.
* PTT through RTS or DTR of a serial port also works without CAT.
* Clock: FT8 needs the clock right to within about half a second. Windows
  synchronises rarely; click the Clock lamp to see the measured offset. A
  dedicated NTP client (e.g. Meinberg NTP) keeps it accurate.
* LoTW upload needs TQSL: https://www.arrl.org/tqsl-download

Settings are kept in the registry (HKEY_CURRENT_USER\Software\ft8next), the
log and upload queues in %APPDATA%\ft8next\FT-8 Next.
