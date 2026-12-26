# Wavelog upload

## Goal
Every logged QSO also goes to the user's own Wavelog, like LoTW and QRZ.com.

## Approaches
- Extend `QslUploader` with a third queue (chosen): same behaviour as the other two,
  works headless, nothing else to run.
- Leave it to a bridge program that reads our WSJT-X UDP messages (rejected: a second
  program to run, no queue of our own). It still works for those who prefer it.

## Behaviour
- Settings, Upload tab: on/off, Wavelog address (with or without `index.php`), API key
  (read/write), station, fetched with a button and picked from a list.
- `POST <url>/index.php/api/qso` `{"key","station_profile_id","type":"adif","string"}`,
  stations from `GET <url>/index.php/api/station_info/<key>`.
- Sent: done. Already there (400, duplicate message): done.
- No network, 429, server error: stays queued, retried.
- Wrong key, read-only key, wrong station, wrong address, redirect: stays queued, shown
  as an error; goes out once the settings are right.
- Refused by Wavelog (e.g. station callsign or locator differs): the server's words are
  shown, the QSO goes to `upload_failed.adi`.
- Only new QSOs. `http://` is allowed (home network), with a warning that the key then
  travels unencrypted. Redirects are not followed: they would carry the key elsewhere.

## Tests
Unit tests for address and answer handling; `tests/wavelog_smoke.py` runs the program
headless against a stand-in server.
