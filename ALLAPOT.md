# FT-8 Next: hol tartunk (2026-12-22)

Forrás: a repó, a git előzmények, a GitHub PR-ek, CI-futások és a kiadás.
A korábbi (nem terminálos) beszélgetések tartalma nincs benne.

## Röviden

- Natív FT8/FT4 program Linuxra és Windowsra (C++20, Qt6, Hamlib), GPLv3, `hg0mv/ft8-next`.
- Verzió: 0.1.0, korai előkiadás. A README szerint éterben eddig Yaesu FT-891-gyel tesztelve.
- A P0 és P0b kész. A P1 nagy része kész.
- `main` állapota: a #34 (kilépés megerősítése) és a #35 (LoTW jelzés) beolvasztva.
- Helyben: az egységtesztek átmennek (a meglévő `build/` mappában), a fordítások hibátlanok (493 szöveg).
- Nyitott PR nincs.

## Ami kész

- Saját FT8 és FT4 dekóder, AP dekódolás
- Vízesés (fényerő csúszkával), sávforgalom, QSO-léptetés, TX szint varázsló
- PipeWire (Linux) és WASAPI (Windows) hang, rádió és hangkártya párosítása
- Hamlib CAT/PTT, kézi CAT beállítások, soros vonali PTT, FT-817/857/897 USB móddal
- Térkép ("Clear map" gombbal), sávfigyelő (F7), riasztások
- ADIF napló és naplóablak, WSJT-X UDP, PSK Reporter, LoTW és QRZ feltöltés
- Óraellenőrzés, 5 nyelv, előlap kinézet Nixie kijelzővel és piktogramos lámpákkal
- Windows port: CI build, telepítő, hordozható zip

## Legutóbb

- Kilépés megerősítése: beolvasztva a `main`-be (PR #34, 2026-12-22). Kiadásban még nincs benne.
- Dekóder-összehasonlítás: beolvasztva (PR #36, `docs/BENCHMARK.md`). 
- Korán induló jelek javítása: beolvasztva (PR #37; `jt9`-arány 83,4 % → 84,7 %). Kiadásban még nincs benne.
- LoTW-felhasználó jelzése: beolvasztva a `main`-be (PR #35, 2026-12-25). Kiadásban még nincs benne.

- Riporthiba különleges hívójelnél (pl. `HA/G4RCR`): javítva, beolvasztva (PR #38).
- Dekóder, halkuló jelek: beolvasztva (PR #39), `jt9`-arány 87,4 %. Élő vételen még ellenőrizendő.

- Rádiónkénti profilok: beolvasztva (PR #40). Két rádióval még kipróbálandó.

- aarch64 csomagok: beolvasztva (PR #41), a CI-ban a tesztek átmentek. Valódi Raspberry Pi-n még kipróbálandó (futásidő is).

- Élő próba (2026-12-25): folyamatosan fut, a felhasználó szerint eddig minden jó.

- Dekóder, gyenge jelek: beolvasztva (PR #42), `jt9`-arány 88,1 %. Élő vételen figyelendő a hamis dekód.
- Flatpak és AUR: kihagyva.
- Névjegy (Linux és Windows): beolvasztva (PR #43).
- Fox/Hound, Hound oldal: beolvasztva (PR #44). Éles Fox állomással még kipróbálandó; SuperFox nincs.
- Versenymódok: 5 lépés (docs/superpowers/specs/2026-12-25-versenymodok-design.md). 1. (üzenetek, PR #45) beolvasztva; 2. (lokátoros versenyek, PR #46) beolvasztva, Windows 10 virtuális gépen is kipróbálva; 3. (Field Day, FT Roundup, PR #47) beolvasztva; 4. (EU VHF, PR #48) beolvasztva; 5. (Cabrillo-export, duplikát-jelzés, PR #49) beolvasztva. Mind kész; éles versenyben még kipróbálandó.

## Kiadási cél

Döntés (2026-12-25): előbb minden tervet megcsinálunk, és a következő kiadás az **1.0**.

## Ami még hátravan

- **1.0 kiadás** a tervek után. A v0.1.0 (2026-12-09) óta történt változások addig nincsenek kiadva.
  A kiadás menete: `docs/INSTALL.md` vége (verzió emelése a `CMakeLists.txt`-ben, majd `v*` tag).
- **Tesztelés további rádiókkal** (IC-7300, FT-710, …).
- **P1 maradék:** Wavelog feltöltés,
  Flatpak és AUR kihagyva (döntés 2026-12-25).
- **P2:** versenymódok (kész); headless + böngészős kezelés kész a `headless-web` ágon (`ft8next --headless`, `tests/web_smoke.py`), telefonról élőben még kipróbálandó.
  Több vevő/sáv kihagyva: nincs hozzá hardver (döntés 2026-12-25).

## Apróságok

- A Ko-fi beállítás (`.github/FUNDING.yml`, `6d90ef7`) fent van a GitHubon, és ott marad.
- A `docs/ARCHITECTURE.md` P0 táblázatában néhány sor még "valós rádióval tesztelendő",
  és a célnál "csak Linuxra" áll, pedig már van Windows port.
- Az `origin/claude/project-thread-5elu9w` ágon van egy be nem olvasztott commit (#23, lezárva;
  utána a #24 került be).

## Parancsok

```sh
cmake -S . -B build && cmake --build build -j
ctest --test-dir build
./build/src/app/ft8next
python3 tools/i18n_strings.py
```

## Hol keresd a részleteket

- `README.md`: funkciók, fordítás
- `docs/ARCHITECTURE.md`: felépítés, mérések, következő lépések
- `docs/INSTALL.md`: telepítés, kiadás készítése
