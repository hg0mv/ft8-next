# Headless üzem és böngészős vezérlés: megvalósítási terv

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `ft8next --headless` monitor nélkül fut, és telefonról, böngészőből kezelhető.

**Architecture:** A meglévő `MainWindow` fut meg nem jelenített ablakként (Qt `offscreen`). A HTTP-értelmezés és a címszűrés Qt-mentes kód a `core`-ban (egységtesztelhető); a jelszót a Qt saját PBKDF2 függvénye (`QPasswordDigestor`) kezeli; a `WebServer` (`QTcpServer`) csak a hálózatot kezeli, és a `MainWindow` két nyilvános metódusán át kérdez és vezérel.

**Tech Stack:** C++20, Qt 6.2+ (Widgets, Network), egy beágyazott HTML/JS oldal (`web.qrc`), új függőség nélkül.

**Spec:** ../specs/2026-12-26-headless-web-design.md

## Global Constraints

- Nincs új külső függőség; Linuxon és Windowson is fordul.
- Forrásnyelv magyar; minden látható szöveg `tr()`, a `python3 tools/i18n_strings.py` 0 hibát ad.
- Alapértelmezett port: **8073**.
- Csak ezekről a címekről fogad: 127/8, 10/8, 172.16/12, 192.168/16, 169.254/16, 100.64/10, ::1, fc00::/7, fe80::/10.
- Jelszó nélkül a kiszolgáló nem indul; a jelszó sózott hashként tárolódik, sosem nyíltan.
- 15 másodperc kapcsolódó böngésző nélkül → adás ki.
- Hangolás (folyamatos vivő) a böngészőből nem érhető el.
- Commit csak a felhasználó kérésére.

## Review Focus

1. Ablak nélkül bármilyen felugró ablak (üdvözlő, naplózási hiba, kilépés megerősítése) megakasztaná a programot → a szöveg a naplóba/terminálra kerül (1. feladat).
2. Idegen weboldal a böngészőn át parancsot küld (CSRF, DNS rebinding) → elutasítva (2. feladat).
3. Félbemaradt, túl nagy vagy szemét HTTP-kérés → a kapcsolat lezárul, a program fut tovább (2. feladat).
4. A telefon képernyője lezár, a Wi-Fi elmegy adás közben → az adás 15 s-on belül leáll (3. feladat).
5. A lista közben görgött: a kattintott sor helyett más állomást hívnánk → a parancs sorazonosítót és szöveget is küld, eltérésnél nem hív (3. feladat).

---

### Task 1: Headless indítás

**Files:**
- Modify: `src/app/main.cpp`, `src/app/MainWindow.{h,cpp}`
- Modify: `packaging/windows/package.sh`, `packaging/appimage.sh` (az `offscreen` platformbővítmény kerüljön a csomagba)

**Interfaces:**
- Produces: `explicit MainWindow(bool headless = false, QWidget* parent = nullptr)`; `void MainWindow::notice(const QString& title, const QString& text)` (ablakos módban `QMessageBox`, headlessben `qWarning`).

- [ ] `--headless` kapcsoló; mivel a platformot a `QApplication` előtt kell megadni, az `argv` előzetes átnézése állítja be a `QT_QPA_PLATFORM=offscreen` értéket.
- [ ] Headlessben nincs `show()`, az üdvözlő és a többi `QMessageBox` a `notice()`-on megy át; hiányzó hívójelnél hibaüzenet és 1-es kilépési kód.
- [ ] SIGINT/SIGTERM (Windowson Ctrl+C): adás le, PTT el, beállítás mentése, kilépés kérdés nélkül.
- [ ] Ellenőrzés elkülönített `HOME`-mal: `ft8next --headless` kijelző nélkül elindul, `timeout -s INT 5` után 0-val lép ki; üres beállítással 1-gyel.

### Task 2: HTTP-alap (`core`)

**Files:**
- Create: `src/core/http.{hpp,cpp}`
- Modify: `CMakeLists.txt`, `tests/core_tests.cpp`

**Interfaces:**
- Produces:
  - `struct HttpRequest { std::string method, path, body; std::map<std::string, std::string> headers; };` (fejlécnév kisbetűvel)
  - `enum class HttpParse { Incomplete, Ok, Bad };`
  - `HttpParse parseHttpRequest(std::string_view in, HttpRequest& out);` (fejléc ≤ 8 KiB, törzs ≤ 4 KiB)
  - `bool isLocalAddress(std::string_view ip);` (IPv4-mapped IPv6 is)
  - `bool isLocalHostHeader(std::string_view host);` (IP, `localhost`, pont nélküli név, `.local`, `.lan`, `.ts.net`)

- [ ] Tesztek előbb (`testHttp`): teljes és darabokban érkező kérés; túl nagy fejléc és törzs → `Bad`; hiányzó/negatív `Content-Length`; `isLocalAddress("8.8.8.8") == false`, `("::ffff:192.168.1.5") == true`, `("100.64.0.1") == true`, `("172.32.0.1") == false`; `isLocalHostHeader("evil.example.com:8073") == false`.
- [ ] Megvalósítás, `ctest` zöld.

### Task 3: Webkiszolgáló, állapot és parancsok

**Files:**
- Create: `src/app/WebServer.{h,cpp}`, `src/app/WebAuth.{h,cpp}`, `tests/web_smoke.py`
- Modify: `src/app/MainWindow.{h,cpp}`, `src/app/AppSettings.{h,cpp}`, `src/app/main.cpp`, `src/app/DecodeTableModel.{h,cpp}` (soronként növekvő `quint64 id`), `src/app/CMakeLists.txt`

**Interfaces:**
- Consumes: a 2. feladat függvényei.
- Produces:
  - `QJsonObject MainWindow::webState() const` — `call, mode, band, bands[], dialHz, txEnabled, transmitting, step, dxCall, nextMessage, info, rows[] {id,time,snr,freq,text,country,tag,cq,toMe,tx}` (utolsó 100), `log[]` (utolsó 10: idő, hívójel, sáv, riportok), `status`.
  - `QString MainWindow::webCommand(const QString& name, const QJsonObject& args)` — üres = siker; nevek: `pick {id,text}`, `cq`, `tx {on}`, `halt`, `band {name}`, `mode {name}`.
  - `QString hashPassword(const QString&);` (`"salt$hex"`), `bool checkPassword(const QString&, const QString& stored);` (PBKDF2-SHA256, 100 000 kör, időfüggetlen összehasonlítás)
  - `class WebServer { bool start(quint16 port); int clients() const; };`
  - Útvonalak: `GET /`, `POST /api/login {password}`, `GET /api/state`, `GET /api/events` (SSE: `state` változáskor, legfeljebb 4/s; `ping` 5 s-onként), `POST /api/command {name,args}`.
  - Beállítások: `web/port` (8073), `web/passwordHash`; `--web-port N`, `--set-web-password` (szabványos bemenetről olvas).

- [ ] `tests/web_smoke.py` előbb (elindítja a headless programot elkülönített `HOME`-mal, hang és hálózati szolgáltatások nélkül): jelszó nélkül 401; rossz jelszó 401, 5 hiba után 429; idegen `Host` → 403; `POST` a `X-FT8Next: 1` fejléc nélkül → 403; `cq` után `txEnabled == true`; `pick` hibás `text`-tel hibát ad; szemét kérés után is válaszol.
- [ ] Munkamenet: véletlen 128 bites süti, `HttpOnly; SameSite=Strict`, 30 napig, legfeljebb 8 egyidejű.
- [ ] Első headless indítás jelszó nélkül: véletlen jelszót generál, egyszer kiírja a terminálra a címekkel együtt.
- [ ] Őr: ha `txEnabled` és 15 s-ig `clients() == 0` → `halt`. Teszt: a smoke test bontja az eseménykapcsolatot, majd `txEnabled == false`.

### Task 4: A weboldal

**Files:**
- Create: `src/app/web/index.html`, `src/app/web.qrc`
- Modify: `src/app/WebServer.cpp` (`GET /api/strings`: a lefordított feliratok), `data/i18n/{en,de,fr,es}.json`

**Interfaces:**
- Consumes: a 3. feladat útvonalai.

- [ ] Egyetlen fájl, külső forrás nélkül, 360 px szélességtől használható: bejelentkezés; fejléc (frekvencia, sáv, mód, adás jelzése); üzenetlista (koppintás = hívás); QSO-sáv a következő üzenettel; nagy gombok: CQ, Adás be/ki, Leállítás; utolsó QSO-k.
- [ ] A rádióból jövő szöveg csak `textContent`-tel kerülhet az oldalra.
- [ ] Megszakadt kapcsolatnál látható figyelmeztetés és automatikus újracsatlakozás.
- [ ] Ellenőrzés: képernyőkép telefonméretben és asztali méretben a futó headless programról.

### Task 5: Vízesés, beállítás, leírás

**Files:**
- Modify: `src/app/MainWindow.cpp` (`updateWaterfall`: a sor továbbadása), `src/app/WebServer.cpp`, `src/app/web/index.html`, `src/app/SettingsDialog.{h,cpp}` („Hálózat” fül: webes jelszó és port), `README.md`, `docs/INSTALL.md` (systemd felhasználói szolgáltatás példa), `ALLAPOT.md`

**Interfaces:**
- Produces: `signal void MainWindow::spectrumLine(const QByteArray& bins)` — 600 bájt, 100–3100 Hz, 0–255; SSE `wf` esemény (base64), legfeljebb 3/s.

- [ ] Vízesés `canvas`-on; a lassú kliens sorai eldobódnak (ha a küldő puffer > 256 KiB, a kliens kimarad, nem gyűlik a memória).
- [ ] Beállítás-ablak, leírás, fordítások; `ctest`, `tests/web_smoke.py`, `i18n_strings.py` zöld; CI és Windows zöld a PR-en.
- [ ] Élő próba telefonról (a felhasználó végzi).
