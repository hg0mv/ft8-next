# Akadálymentesítés Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Látássérült amatőr képernyőolvasóval, egér nélkül végig tud vinni egy FT8/FT4 QSO-t.

**Architecture:** A meglévő Qt-felület kap neveket, billentyűzet-elérést és bemondásokat. A felolvasott szövegek egy külön, tesztelhető egységben készülnek (`src/app/Speech.*`); a `MainWindow` csak meghívja. A dekódlista „képernyőolvasó módban” egyoszlopos.

**Tech Stack:** C++20, Qt6 Widgets (`QAccessible`, `QAccessibleAnnouncementEvent` Qt 6.8-tól), CMake/ctest, Orca.

**Spec:** `docs/superpowers/specs/2026-12-26-akadalymentesseg-design.md`

## Global Constraints

- Legkisebb Qt: 6.2. Minden `QAccessibleAnnouncementEvent` használat `#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)` mögött.
- Nincs saját beszédhang, nincs vízesés-hangosítás, a webes felület nem változik.
- Látó felhasználónak alapbeállításban semmi nem változhat a kinézeten (kivéve a fókuszkeretet).
- Egy szelet = legfeljebb egy rövid, összevont bejelentés (15 s, FT4: 7,5 s).
- Adás nem indulhat jelzés nélkül; az Esc változatlanul leállít.
- Minden új szöveg magyar `tr()` / `translate("speech", …)` kulcs, és bekerül a `data/i18n/{en,de,fr,es}.json` fájlokba; `python3 tools/i18n_strings.py` 0 hibát ad.
- Billentyűk nem használhatnak Insert/CapsLock módosítót (Orca).

## Próbaeredmények (2026-12-26, Orca 50.3, Qt 6.10)

Felolvasva: bemondás-esemény, saját widget `accessibleName`-je fókuszban, fókuszban lévő widget névváltozása. Néma: `QAccessible::Alert`. A táblázatot az Orca cellánként olvassa (idő, dB, üzenet, ország).

## Ismert korlát

Automatikus bemondás csak Qt ≥ 6.8-cal: Ubuntu 26.04, Debian 13, Fedora 43, Windows. Az Ubuntu 24.04 és Debian 12 csomag (6.4) és az AppImage (22.04-en készül, 6.2) a többit tudja (nevek, billentyűzet, lista, F8 állapot), bemondást nem.

## Review Focus

1. A hangkimenet (vagy a rendszer alapértelmezett kimenete) a rádió: a képernyőolvasó beszéde adásba kerülhet. Elvárt: figyelmeztetés (6. feladat), útmutató.
2. Tab a dekódlistában: a fókusznak ki kell lépnie a táblázatból, nem cellánként lépkedni (3. feladat).
3. Zsúfolt szelet (20+ dekód, több riasztás): a bejelentés rövid marad, a „téged hív” az első (1. feladat teszt).
4. Hash-elt hívójel (`<...>`): nem olvasunk fel relációjeleket (1. feladat teszt).
5. Ugyanaz a figyelmeztetés sorozatban (pl. hangeszköz-hiba): nem mondjuk be újra meg újra (2. feladat).

---

### Task 1: Felolvasott szövegek és tesztkeret

**Files:** Create: `src/app/Speech.h`, `src/app/Speech.cpp`, `tests/app_tests.cpp`. Modify: `src/app/CMakeLists.txt`, `data/i18n/*.json`.

**Interfaces — Produces** (`namespace speech`):
- `QString rowText(const DecodeRow& r);`
- `struct Announcement { QString text; bool urgent = false; };`
- `Announcement slotAnnouncement(const QVector<DecodeRow>& rows, bool cqToo);` (üres `text` = nincs mit mondani)

- [ ] **Step 1:** `ft8app-tests` cél az `src/app/CMakeLists.txt`-ben `FT8NEXT_BUILD_TESTS` mellett (`tests/app_tests.cpp`, `Speech.cpp`, `DecodeTableModel.cpp`; `ft8core`, `Qt6::Widgets`), `add_test(NAME ft8app-tests …)`. Fordító nincs telepítve, a tesztek a magyar forrásszöveget látják.
- [ ] **Step 2:** Tesztek (`CHECK` makró, mint `tests/core_tests.cpp`-ben):

```cpp
static DecodeRow row(const char* text, int snr, int freq = 1500)
{
    DecodeRow r;
    r.text = text; r.snr = snr; r.freq = freq;
    const auto pm = ft8::parseMessage(text);
    r.isCq = pm.cq; r.toMe = pm.to == "HG0MV";
    return r;
}
// rowText: a hívójel és a jelentés elöl
auto a = row("HG0MV DL2XYZ JO31", -3, 1204); a.country = "Németország";
CHECK(speech::rowText(a) == "DL2XYZ, téged hív, -3 decibel, Németország, 1204 Hz");
CHECK(speech::rowText(row("HG0MV DL2XYZ -12", 5)).startsWith("DL2XYZ, neked: -12, +5 decibel"));
auto c = row("CQ DX HA1ABC JN97", -10); c.alert = int(ft8::Alert::NewDxcc);
CHECK(speech::rowText(c).startsWith("HA1ABC, CQ DX, új DXCC, -10 decibel"));
CHECK(speech::rowText(row("F5ABC ON4XYZ 73", -8)).startsWith("ON4XYZ, F5ABC állomásnak: 73"));
auto t = row("CQ HG0MV JN97", 0); t.transmitted = true;
CHECK(speech::rowText(t) == "Adtam: CQ HG0MV JN97");
CHECK(speech::rowText(row("HELLO", -10)).startsWith("HELLO, -10 decibel"));
const QString h = speech::rowText(row("HG0MV <...> -05", -5));
CHECK(!h.contains('<')); CHECK(h.startsWith("ismeretlen hívójel"));

// slotAnnouncement
CHECK(speech::slotAnnouncement({row("CQ HA1ABC JN97", -10)}, false).text.isEmpty());
CHECK(!speech::slotAnnouncement({row("CQ HA1ABC JN97", -10)}, true).text.isEmpty());
QVector<DecodeRow> many;
for (int i = 0; i < 20; ++i) many << row("CQ HA1ABC JN97", -10);
many << a;
const auto s = speech::slotAnnouncement(many, true);
CHECK(s.urgent);
CHECK(s.text.startsWith("DL2XYZ, téged hív"));
CHECK(s.text.endsWith("és még 18"));
```

- [ ] **Step 3:** `ctest --test-dir build -R ft8app` → a fordítás elbukik (nincs `Speech.h`).
- [ ] **Step 4:** Megvalósítás. Sorrend: téged hív (`toMe`), partner (`fromDx`), új DXCC CQ, új sáv (DXCC) CQ, egyéb CQ (csak `cqToo`). Legfeljebb 3 tétel `". "`-tal, a maradék `" és még %1"`. A rövid tétel: hívó, jelentés, riasztás (`DecodeTableModel::alertName`), dB; CQ-nál ország is. `urgent`, ha van `toMe`. `rowText` sorrendje: hívó, jelentés, riasztás, dB, ország, `AP` (ha `apType`), Hz.
- [ ] **Step 5:** `cmake -S . -B build && cmake --build build -j && ctest --test-dir build && python3 tools/i18n_strings.py` → minden átmegy.
- [ ] **Step 6:** Commit: `Speech: what a screen reader is told about decodes`

### Task 2: Bemondás

**Files:** Modify: `Speech.{h,cpp}`, `MainWindow.{h,cpp}`, `AppSettings.{h,cpp}`, `SettingsDialog.{h,cpp}`, `tests/app_tests.cpp`, `data/i18n/*.json`.

**Interfaces — Produces:**
- `AppSettings`: `bool speak = true;` (`a11y/speak`), `bool speakCq = false;` (`a11y/speakCq`), `bool spokenList = false;` (`a11y/spokenList`)
- `speech::canAnnounce()` → `bool`; `speech::announce(QObject* context, const QString& text, bool urgent)`
- `void MainWindow::say(const QString& text, bool urgent = false);` (semmit nem tesz, ha `!speak` vagy headless)

- [ ] **Step 1:** Teszt: `CHECK(speech::canAnnounce() == (QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)));`; fusson és bukjon.
- [ ] **Step 2:** `announce`: `QAccessibleAnnouncementEvent`, `Assertive` ha sürgős, különben `Polite`; régi Qt-n üres.
- [ ] **Step 3:** `say` hívásai:
  - `handleDecodes`: `slotAnnouncement(rows, settings_.speakCq)`, élő és WAV-dekódnál is (a WAV-ot a felhasználó kéri, és így próbálható adás nélkül);
  - `startTransmission`: „Adás: %1” sürgős; `stopTransmission`: „Adás vége” sürgős; `toggleTune`: „Hangolás: adásban” sürgős;
  - `setTxEnabled`, ha az érték változik: „Adás engedélyezve” / „Adás letiltva”;
  - `statusBar()->messageChanged`: nem üres szöveg, `Polite`; az előzővel azonos szöveget 60 s-on belül nem ismétli; az „Adás: …” állapotsor-üzenet ne hangozzon el kétszer.
- [ ] **Step 4:** Beállítások „Megjelenés” fül: „Fontos események bemondása képernyőolvasóval”, „A CQ hívásokat is mondja be”, „Képernyőolvasó mód (egyoszlopos dekódlista)”. Régi Qt-n az első kettő letiltva, alatta: „A bemondáshoz Qt 6.8 vagy újabb kell.”
- [ ] **Step 5:** Fordítás, `ctest`, `i18n_strings.py` → rendben. Commit: `Announce decodes, transmission and warnings to screen readers`

### Task 3: Dekódlista képernyőolvasóval

**Files:** Modify: `DecodeTableModel.{h,cpp}`, `MainWindow.{h,cpp}`, `tests/app_tests.cpp`.

**Interfaces — Consumes:** `speech::rowText`, `settings_.spokenList`. **Produces:** `void QsoFilterModel::setSpoken(bool on);`

- [ ] **Step 1:** Teszt: `DecodeTableModel` egy sorral, `QsoFilterModel` proxy; `setSpoken(true)` után `columnCount() == 1` és `data(index(0,0)) == speech::rowText(row)`; `setSpoken(false)` után `columnCount() == DecodeTableModel::ColumnCount`. Fusson, bukjon.
- [ ] **Step 2:** Megvalósítás: `filterAcceptsColumn` csak a `Message` oszlopot engedi; `data` `DisplayRole`-ra `rowText`. A háttér-, szín- és tooltip-szerepek maradnak.
- [ ] **Step 3:** `MainWindow`: az oszlopbeállítást (`makeView`, `applyTheme`, `setColumnHidden`) egy `setupColumns(QTableView*)` függvénybe vinni, amely a módhoz igazodik (egy oszlop: `Stretch`, fejléc elrejtve). `applySettings` váltja a módot.
- [ ] **Step 4:** Mindkét táblán `setTabKeyNavigation(false)`, `setAccessibleName` („Sávforgalom”, „Vételi frekvencia és QSO”). Új dekód nem viheti el a kijelölést és a fókuszt a felhasználó soráról (`scrollToBottom` csak akkor, ha a táblán nincs fókusz).
- [ ] **Step 5:** `ctest` rendben; kézzel: mindkét módban Enter hív a kijelölt soron. Commit: `One-column decode list for screen readers`

### Task 4: Billentyűzet és nevek

**Files:** Modify: `Faceplate.{h,cpp}`, `MainWindow.cpp`, `tests/app_tests.cpp`, `src/app/CMakeLists.txt` (`Faceplate.cpp` a tesztbe), `data/i18n/*.json`.

- [ ] **Step 1:** Teszt (`QApplication`, `QT_QPA_PLATFORM=offscreen` a ctest környezetben): `StatusIcon` `setOnClick` után `focusPolicy() & Qt::TabFocus`; `QTest` nélkül küldött `Qt::Key_Space` és `Key_Return` billentyűesemény meghívja a függvényt. Fusson, bukjon.
- [ ] **Step 2:** `StatusIcon` és `Lamp`: kattintható esetben fókuszolható, Space/Enter aktivál, fókuszkeretet rajzol.
- [ ] **Step 3:** `StatusIcon` `accessibleName`-je mindig a tooltip szövege (egy `setStatusText(const QString&)` tagfüggvény állítja mindkettőt; a meglévő `setToolTip` hívásokat erre cserélni).
- [ ] **Step 4:** `setAccessibleName` / `setBuddy`: sáv-választó, FT8/FT4 gombok, frekvencia (Nixie: „Frekvencia: %1”), RX, TX, adási szint, DX hívójel, saját üzenet, szűrő, fényerő, vízesés („Vízesés: csak egérrel. TX helyet a Szabad hely gomb keres.”; `Qt::NoFocus`), „Következő” szöveg.
- [ ] **Step 5:** `setTabOrder`: sávforgalom → QSO lista → DX hívójel → saját üzenet → CQ → Hangolás → Leállítás → Adás engedélyezése → RX → TX → rögzítés → Szabad hely → páros/páratlan → adási szint → Varázsló → Hound → sáv, mód → állapotikonok → szűrő, Törlés → fényerő.
- [ ] **Step 6:** `ctest`, `i18n_strings.py` rendben; kézzel végig Tab-bal: minden vezérlő elérhető. Commit: `Every control reachable from the keyboard and named`

### Task 5: Állapot billentyűre (F8) és módváltás (F9)

**Files:** Modify: `Speech.{h,cpp}`, `MainWindow.{h,cpp}`, `tests/app_tests.cpp`, `data/i18n/*.json`.

**Interfaces — Produces:** `struct speech::Status { QString band; double dialHz; bool transmitting, txEnabled; QString step, next; double alc, watts; };` `QString speech::statusText(const Status&);`

- [ ] **Step 1:** Teszt: `{"20m", 14074000, false, true, "CQ hívás", "CQ HG0MV JN97", NAN, NAN}` → `"20m, 14.074 megahertz, vétel, adás engedélyezve, CQ hívás, következő: CQ HG0MV JN97"`; adás közben `alc = 0.2, watts = 35` → a szöveg `"adásban"`-t, `"ALC 20 százalék"`-ot és `"35 watt"`-ot tartalmaz; `NAN` érték kimarad.
- [ ] **Step 2:** Megvalósítás; `stepName` a `Status::step`-be.
- [ ] **Step 3:** `MainWindow`: képernyőolvasó módban vagy bekapcsolt bemondással adás alatt `rig_->setMetering(true)`, a végén `false` (a varázsló működését nem zavarhatja); az utolsó `metersRead` értéket megőrzi.
- [ ] **Step 4:** F8: Qt ≥ 6.8-on sürgős bemondás; mindig beírja egy csak olvasható, „Állapot” nevű mezőbe az állapotsoron. Régi Qt-n a fókuszt is odaviszi (az Orca a fókuszba került mező tartalmát olvassa), Esc az előző elemre viszi vissza, és közben is leállítja az adást.
- [ ] **Step 5:** F9: `spokenList` váltása, mentés, bekapcsoláskor üdvözlés: „Szia! Bekapcsoltam a képernyőolvasó módot, segítek a program használatában. F8: állapot, F6: CQ hívás, Escape: adás leállítása, F9: kikapcsolás.” (régi Qt-n az F8 „Állapot” mezőjébe, fókusszal); kikapcsoláskor „Képernyőolvasó mód kikapcsolva”. A „Billentyűparancsok” ablakba F8, F9.
- [ ] **Step 6:** `ctest`, `i18n_strings.py` rendben. Commit: `F8 reads the station state, F9 toggles screen reader mode`

### Task 6: Hangkimenet-figyelmeztetés és dokumentáció

**Files:** Modify: `SettingsDialog.cpp`, `docs/HASZNALATI_UTMUTATO.md`, `docs/USER_GUIDE.md`, `README.md`, `data/i18n/*.json`.

- [ ] **Step 1:** Beállítások mentésekor, ha `speak || spokenList`, és a kimenet üres (rendszer alapértelmezett): figyelmeztetés: „A kimenet a rendszer alapértelmezett eszköze. Ha a képernyőolvasó is ide beszél és ez a rádió, a beszéd adásba kerül. Válaszd ki a rádió hangkártyáját, az alapértelmezett maradjon a hangszóró.” Ugyanez a mező `accessibleDescription`-je.
- [ ] **Step 2:** Útmutató (hu, en) „Képernyőolvasóval” fejezet: bekapcsolás (F9), billentyűk, a fenti hangkimenet-szabály kiemelve, a Qt-verzió szerinti korlát, Windows/NVDA még kipróbálatlan.
- [ ] **Step 3:** `i18n_strings.py` rendben. Commit: `Screen reader guide and audio output warning`

### Task 7: Ellenőrzés Orcával (a felhasználóval együtt)

- [ ] **Step 1:** Elkülönített beállításokkal (`XDG_CONFIG_HOME`, `XDG_DATA_HOME` ideiglenes mappában; PSK Reporter, UDP, feltöltés kikapcsolva; CAT nélkül; hang egy `pw-cli` null-eszközön) indítani.
- [ ] **Step 2:** QSO szimulált jellel: `ft8next-cli encode` készíti a partner üzeneteit, a null-eszközre 15 s-os határon lejátszva. Végig billentyűzetről: CQ, válasz, riport, RR73, naplózás.
- [ ] **Step 3:** A felhasználó kikapcsolt képernyővel végigcsinálja; feljegyezni, mi hiányzott vagy zavart. Az Orcát `pgrep -x orca` alapján leállítani és ellenőrizni.
- [ ] **Step 4:** Ugyanez Ubuntu 24.04 (Qt 6.4) alatt, ha van rá gép; ha nincs, a kiadási jegyzetben „nem próbált”.
- [ ] **Step 5:** Nyitva a kiadásig: látássérült tesztelő (blind ham levelezőlista), Windows/NVDA tesztelő.
