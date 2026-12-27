# Jelzés új verzióról: megvalósítási terv

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A program jelzi, ha a GitHubon újabb kiadás van, és linket ad hozzá.

**Architecture:** Új `UpdateCheck` egység (tiszta függvények + egy hálózati osztály), amit a `MainWindow` egy állapotsori gombbal és egy Súgó menüponttal köt be. A legutóbb talált kiadás `QSettings`-ben marad meg.

**Tech Stack:** C++20, Qt6 (Widgets, Network), Qt ≥ 6.2.

**Spec:** `docs/superpowers/specs/2026-12-27-frissites-jelzes-design.md`

## Global Constraints

- Ág: `frissites-jelzes` (az `akadalymentesseg` ágból indul, PR #59 még nyitott).
- Semmit nem tölt le és nem telepít.
- API: `https://api.github.com/repos/hg0mv/ft8-next/releases/latest`
- Elfogadott link eleje: `https://github.com/hg0mv/ft8-next/releases/`
- `User-Agent: FT-8 Next/<FT8NEXT_VERSION>`, időkorlát 30 s.
- Legfeljebb 24 óránként egy automatikus kérés.
- Forrásszövegek magyarul; fordítás `en, de, fr, es`, a JSON végére fűzve; `python3 tools/i18n_strings.py` 0 hibát ad.
- Build: `cmake --build build -j3`. Tesztek: `ctest --test-dir build --output-on-failure`.
- A `felhivas-*.md` és `valasz-*.txt` fájlok nem kerülnek commitba (`git add` csak a megnevezett fájlokra).

## Review Focus

- Hibás vagy váratlan válasz (403 rate limit, 404, HTML): nincs gomb, a korábban talált marad; kézi kérésnél hibaüzenet.
- A program frissítése után a tárolt „újabb” verzió már a futó: a gomb nem jelenik meg.
- Az óra visszaállt (utolsó ellenőrzés a jövőben): ettől még ellenőriz.
- Automatikus kérés közben indított kézi kérés: mégis válaszol.
- Kikapcsolt beállítás: nincs hálózati kérés és nincs gomb.

---

### Task 1: `UpdateCheck` egység

**Files:**
- Create: `src/app/UpdateCheck.h`, `src/app/UpdateCheck.cpp`
- Modify: `src/app/CMakeLists.txt` (mindkét célhoz; `ft8app-tests` linkje kapja a `Qt6::Network`-öt)
- Test: `tests/app_tests.cpp` (`testUpdateVersions`, `testUpdateCheck`)

**Interfaces (Produces):**

```cpp
namespace update {
struct Release { QString version; QUrl url; };   // üres version: nincs használható kiadás
bool isNewer(const QString& tag, const QString& current);
Release parseLatest(const QByteArray& json);
bool due(qint64 lastMs, qint64 nowMs);
}
class UpdateCheck : public QObject {
    Q_OBJECT
public:
    UpdateCheck(const QString& current, const QUrl& api, QObject* parent = nullptr);
    void setAutomatic(bool on);   // be: tárolt találat jelzése, óránkénti due() ellenőrzés
    void checkNow();              // kézi: mindig pontosan egy jelzéssel válaszol
signals:
    void found(const QString& version, const QUrl& url, bool asked);
    void upToDate();                       // csak kézi kérésre
    void failed(const QString& reason);    // csak kézi kérésre
    void cleared();                        // kikapcsolták: a gomb eltűnhet
};
```

`QSettings` kulcsok: `update/lastCheck` (ms), `update/version`, `update/url`.

- [ ] **Step 1: Hibázó tesztek**

```cpp
CHECK(update::isNewer("v1.0.2", "1.0.1"));
CHECK(update::isNewer("v1.10.0", "1.9.9"));
CHECK(!update::isNewer("v1.0.1", "1.0.1"));
CHECK(!update::isNewer("v1.0.0", "1.0.1"));
CHECK(!update::isNewer("nightly", "1.0.1"));
const auto r = update::parseLatest(R"({"tag_name":"v1.0.2","html_url":"https://github.com/hg0mv/ft8-next/releases/tag/v1.0.2"})");
CHECK(r.version == "1.0.2");
CHECK(update::parseLatest(R"({"tag_name":"v9","html_url":"https://example.com/x"})").version.isEmpty());
CHECK(update::parseLatest("<html>").version.isEmpty());
CHECK(update::parseLatest(R"({"message":"Not Found"})").version.isEmpty());
CHECK(update::due(0, 1));
CHECK(!update::due(1000, 1000 + 86399999));
CHECK(update::due(1000, 1000 + 86400000));
CHECK(update::due(5000, 1000));   // az óra visszaállt
```

`testUpdateCheck`: helyi `QTcpServer`, amely rögzített HTTP választ ad és számolja a kéréseket; a `QSettings` egy `QTemporaryDir`-be ír (`QSettings::setPath`, `setDefaultFormat(QSettings::IniFormat)`). Esetek és elvárások:

1. újabb kiadás, `checkNow()` → egy `found`, `asked == true`;
2. ugyanaz a verzió → egy `upToDate`, nincs `found`;
3. 403 válasz → egy `failed`; a korábban tárolt kulcsok változatlanok;
4. tárolt 1.0.2, friss `lastCheck`, `setAutomatic(true)` → egy `found` (`asked == false`), 0 kérés;
5. ugyanez `current == "1.0.2"` → nincs `found`;
6. `setAutomatic(false)` → `cleared`, 0 kérés;
7. automatikus kérés folyamatban, közben `checkNow()` → 1 kérés, a válasz `asked == true`;
8. automatikus kérés hibája → sem `failed`, sem `found`.

- [ ] **Step 2: Futtatás, bukik** — `cmake --build build -j3` → fordítási hiba: nincs `UpdateCheck.h`.
- [ ] **Step 3: Megvalósítás.** `QVersionNumber` a `v` nélküli címkére; a kérés mintája `LotwUserList::refresh`. A `lastCheck` a kérés indításakor íródik (hiba esetén sincs óránkénti próbálkozás).
- [ ] **Step 4: Futtatás, átmegy** — `ctest --test-dir build --output-on-failure` → 100% passed.
- [ ] **Step 5: Commit** — `git add src/app/UpdateCheck.* src/app/CMakeLists.txt tests/app_tests.cpp docs/superpowers/specs/2026-12-27-frissites-jelzes-design.md docs/superpowers/plans/2026-12-27-frissites-jelzes.md`; üzenet: `Check GitHub for a newer release`.

### Task 2: Gomb, menüpont, beállítás, fordítás, leírás

**Files:**
- Modify: `src/app/AppSettings.{h,cpp}`, `src/app/SettingsDialog.{h,cpp}`, `src/app/MainWindow.{h,cpp}`, `data/i18n/{en,de,fr,es}.json`, `docs/HASZNALATI_UTMUTATO.md`, `docs/USER_GUIDE.md`

**Interfaces:** Consumes: `UpdateCheck` (Task 1). Produces: `bool AppSettings::checkUpdates = true`, kulcs `update/check`.

- [ ] **Step 1: Beállítás.** Jelölő a Megjelenés fülön: „Új verzió keresése naponta (GitHub, csak jelzés)”; `openSettings()` után `updates_->setAutomatic(settings_.checkUpdates)`.
- [ ] **Step 2: Állapotsori gomb.** Lapos `QPushButton`, `setAutoDefault(true)`, rejtett, amíg nincs `found`; szöveg: „Új verzió: %1 – letöltés”, eszköztipp a link; kattintás: `QDesktopServices::openUrl`. `setAutomatic` 5 s-mal indulás után.
- [ ] **Step 3: Jelzés.** `found` és `!asked`: `status(tr("Új verzió érhető el: %1"), 12000)`, verziónként egyszer futásonként; ablak nélkül `qInfo` a verzióval és a linkkel.
- [ ] **Step 4: Súgó → „Frissítés keresése”** (ablakos mód). `found` és `asked`: kérdés-ablak „Letöltési oldal megnyitása” / „Bezárás”; `upToDate`: „A legfrissebb verziót használod.”; `failed`: „Nem sikerült az ellenőrzés: %1”.
- [ ] **Step 5: Fordítás és leírás.** Mind a négy nyelv; a két útmutatóban rövid „Új verzió” bekezdés a spec „Viselkedés” pontja szerint, az adatvédelmi mondattal.
- [ ] **Step 6: Ellenőrzés.** `cmake --build build -j3` figyelmeztetés nélkül; `ctest` 100%; `python3 tools/i18n_strings.py` → 0 hiba.
- [ ] **Step 7: Valódi próba** külön `XDG_CONFIG_HOME`-mal: ideiglenesen `project(... VERSION 0.9.0 ...)` → a gomb „Új verzió: 1.0.0” és a link megnyílik; a verzió visszaállítása után nincs gomb, és `git diff CMakeLists.txt` üres.
- [ ] **Step 8: Commit** — a fenti fájlok; üzenet: `Show a download link when a newer version is out`.

## Befejezés

Ág-szintű áttekintés friss szemmel; push és pull request csak jóváhagyással. A PR a #59 beolvasztása után nyílik a `main` felé.
