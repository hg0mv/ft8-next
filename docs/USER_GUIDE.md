# FT-8 Next – user guide

[Magyar változat](HASZNALATI_UTMUTATO.md) · Installing: [INSTALL.md](INSTALL.md)

For version 1.0. Labels are those of the English interface.

## 1. First setup

On the first start the program opens the settings (later: **F2**).

**Station tab**
- **Call** and **Grid** (4 or 6 characters).
- **Retries without reply:** how often the same message is repeated when no answer comes (default 6).
- **AP decoding:** gets weaker replies out. Such lines are marked "AP" and can occasionally be wrong.

**Audio tab**
- **Input (from radio)** and **Output (to radio):** the radio's USB sound card. **Pair with the radio** picks
  the one on the same USB hub as the CAT port.

**Radio tab**
- **Rig type:** start typing the name of the radio. Without CAT: "None (audio only)".
- **CAT port** and **Speed:** the speed must match the radio's menu, or leave it on automatic.
- **PTT method:** CAT command, RTS, DTR or VOX.
- **Test CAT** and **Test PTT:** try the settings before saving. Test PTT keys the radio without audio for at
  most 5 seconds.

For several radios: **Radio** menu, *New profile from the current settings…*; switch between them there.

**If it does not work:** on Linux your user must be in the `dialout` group (see INSTALL.md). On Windows the
COM port number is shown in Device Manager.

## 2. Clock and audio levels

**Clock.** FT8 needs an accurate clock. The **clock lamp** in the top bar shows its state; click it for details.
If the DT of the decodes stays above 0.5 s, fix the computer's clock.

**Receive level.** The *Input* meter should read about −40 to −25 dBFS on noise. Adjust the radio's audio level
or the system input level.

**Transmit level.** **Wizard…** sets it from the radio's ALC and power meters (needs CAT). By hand: **Tune**
sends a carrier for up to 10 seconds; raise the *TX level* slider only until the ALC is about to move. Start into a dummy load or
with low power.

The four lamps are: **clock, audio, transmit, CAT.**

## 3. The main window

- Top: **mode** (FT8/FT4), **band**, frequency, UTC clock and period.
- **Waterfall:** left click sets the receive (RX) frequency, right or Shift+click the transmit (TX) frequency.
  The slider beside it is the brightness.
- **Band activity:** every decoded message; filter by call or grid above it.
- **RX frequency and QSO:** the lines of your own contact.
- **QSO panel:** DX call, step and next message.
- **Frequency and TX:** RX/TX frequency, even/odd period, TX level.

Row backgrounds: **green** CQ, **red** addressed to you, **blue-grey** on your RX frequency, **brown** your own
transmission.

## 4. Making a contact

**Someone calls CQ:** double-click the line (or select it and press **Enter**). The program enables transmit,
answers in the other period and carries the QSO through: call with grid → report → R+report → RR73 → 73.

**You call CQ:** **Call CQ (F6)**. The CQ repeats until somebody answers or you stop it.

**Stopping:**
- **Stop (Esc):** ends transmission and the QSO at once.
- Switching **Enable TX (Ctrl+T)** off: the current transmission finishes, no new one starts.
- **F4:** clears the DX station.

**TX frequency:** **Free spot** moves it to a clear place. *Hold TX frequency* keeps it from moving to the other
station's frequency when you answer. You are warned when someone transmits on your frequency.

**Your own message:** type it into the text field of the QSO panel and press Enter: at most 13 characters of
free text, or a standard message.

A completed QSO goes into the log by itself.

## 5. Alerts

From your logs, colour and the **Country** column show what is new: **yellow** new DXCC, **orange** new DXCC on
this band, **teal** new grid, **blue** new call. **✓** marks a LoTW user.

Choose what to show on the **Alerts** tab, where you can also add more ADIF logs (the WSJT-X and JTDX logs are
picked up automatically).

## 6. Contests

Pick the **Contest** under **Settings → Station**:

| Contest | What to enter | Exchange |
|---|---|---|
| NA VHF, WW Digi, ARRL Digi | – | grid |
| ARRL Field Day | class and section | class + section |
| FT Roundup | state or province (empty elsewhere) | report + state or serial number |
| EU VHF | 6-character locator | report + serial number + locator |

CQ and sequence follow. Stations already worked in this contest on this band are marked.

**Log to submit:** Log (F5) → **Cabrillo export…**. Check the contest name in the file against the rules.

## 7. Fox/Hound (calling a DXpedition)

FT8 only, not in a contest. Tick **Hound mode**, then double-click the Fox's message (the Fox transmits below
1000 Hz). The program calls above 1000 Hz, moves to the Fox's frequency for the report and logs on RR73.
SuperFox transmissions are not received.

## 8. Log and uploads

**Log (F5):** search, filter by band, mode and period. Double-click a cell to edit it; **All fields…** shows
every ADIF field. Changes reach the file when you press **Save**.

The log is in `~/.local/share/ft8next/FT-8 Next/ft8next_log.adi` on Linux and `%APPDATA%\ft8next\FT-8 Next\` on
Windows. **File → Open log folder** takes you there.

**Uploads** (Settings → Upload), after every logged QSO:
- **LoTW:** needs TQSL installed and a station location created in it.
- **QRZ.com:** your logbook's API key (may need a subscription).
- **Wavelog:** its address and a read/write API key; press **Fetch** and pick the station. The station's call and
  grid must match what you operate with.

Without a network the QSO waits and goes out later. What a service refuses is put into `upload_failed.adi` next
to the log. Older QSOs are not uploaded by themselves.

## 9. PSK Reporter, band monitor, map

- **PSK Reporter** (Settings → Network): uploads whom you hear. **File → PSK Reporter map** shows who hears you.
- **Band monitor (F7):** tick *Monitoring on*. It shows per band who hears you and what is heard around you.
  Double-click to change to a band.
- **Map (F3):** the stations heard. Wheel zooms, drag moves, double-click a station to call it.

## 10. With other programs

On the **Network** tab, WSJT-X compatible UDP messages connect GridTracker2 and logging programs as they would
to WSJT-X (default 127.0.0.1:2237).

From the **File** menu you can decode WAV files and save the last receive period (useful for bug reports).

## 11. Control from a browser, without a screen

The computer stays by the radio, you operate it from your phone.

1. Set the program up the normal way first (call, audio, radio).
2. **Settings → Network → Web password** (at least 8 characters).
3. Start `ft8next --headless`
4. On the phone open `http://<address of the computer>:8073`

The page has the message list (tap to call), waterfall, CQ, TX on/off, stop, band and mode. When no page is
open (phone locked, Wi-Fi gone), transmitting stops within about 15 seconds.

**Caution:** this mode keys a real transmitter and has not been tried enough with radios. Use a dummy load
first and switch on the radio's time-out timer. Do not forward the port on your router; from outside use
Tailscale. Details and starting with the computer: [INSTALL.md](INSTALL.md).

## New versions

After start-up, and at most once a day, the program asks GitHub whether there is
a newer release. If there is, the status bar shows a “New version: … – download”
button that opens the release page in your browser. Nothing is downloaded or
installed. **Help → Check for updates** checks at once. It can be switched off on
the Appearance tab. In headless mode the notice goes to the log.

The check shows GitHub your IP address and the program's version.

## With a screen reader

The program can be used without a mouse, with a screen reader (Orca on Linux).

**Before you transmit:** the screen reader speaks through the system's default sound output. If that is the radio's sound card, the speech **goes on the air**. Keep the speaker or headphones as the system default and choose the radio's sound card in the program (Settings, Audio, Output). The program warns when the two are the same, but it cannot prevent it.

- **F9:** screen reader mode on or off. The decode list then has one column: first the callsign and what it says.
- **F8:** the state of the station (band, frequency, receiving or transmitting, QSO step, next message, and ALC and power while transmitting if the radio reports them).
- **F6** calls CQ, **Enter** on the decode list calls a station, **Ctrl+T** enables transmitting, **Esc** stops.
- **Tab** walks through the controls. Without the waterfall, the TX frequency is set with the **Free spot** button and the TX field.
- Announcements are made when somebody calls you, when your partner answers, when a new DXCC calls CQ, and when a transmission starts or stops. They can be switched off, or all CQ calls added (Settings, Appearance).

Automatic announcements need Qt 6.8 or newer (Ubuntu 26.04, Debian 13, Fedora 43, Windows). The Ubuntu 24.04 and Debian 12 packages and the AppImage have none; there F8 writes the state into a field and moves the focus to it. Nobody has tried NVDA on Windows yet.

## Keys

| | |
|---|---|
| F2 | Settings |
| F3 | Map |
| F4 | Clear DX |
| F5 | Log |
| F6 | Call CQ |
| F7 | Band monitor |
| F8 | Read the status |
| F9 | Screen reader mode |
| Ctrl+T | Enable TX |
| Esc | Stop transmitting |
| Enter on a decode | call |

## Reporting problems

https://github.com/hg0mv/ft8-next/issues — tell us the system, the radio, the program version (Help → About)
and what you did.
