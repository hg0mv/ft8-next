# FT-8 Next: hol tartunk (2026-12-26)

## Röviden

- Natív FT8/FT4 program Linuxra és Windowsra (C++20, Qt6, Hamlib), GPLv3, `hg0mv/ft8-next`.
- Verzió: 0.1.0, korai előkiadás. Éterben eddig Yaesu FT-891-gyel tesztelve.
- Minden tervezett funkció kész (a Wavelog-feltöltés a `wavelog` ágon); a v0.1.0 (2026-12-09) óta nincs kiadás.

## Ami kész

- Saját FT8 és FT4 dekóder, AP dekódolás
- Vízesés (fényerő csúszkával), sávforgalom, QSO-léptetés, TX szint varázsló
- PipeWire (Linux) és WASAPI (Windows) hang, rádió és hangkártya párosítása
- Hamlib CAT/PTT, kézi CAT beállítások, soros vonali PTT, FT-817/857/897 USB móddal
- Térkép ("Clear map" gombbal), sávfigyelő (F7), riasztások
- ADIF napló és naplóablak, WSJT-X UDP, PSK Reporter, LoTW és QRZ feltöltés
- Óraellenőrzés, 5 nyelv, előlap kinézet Nixie kijelzővel és piktogramos lámpákkal
- Windows port: CI build, telepítő, hordozható zip
- Fox/Hound (Hound oldal), versenymódok Cabrillo-exporttal, rádiónkénti profilok, aarch64 csomagok
- Ablak nélküli mód böngészős vezérléssel (`ft8next --headless`, PR #51)
- A dekóder a `jt9` találatainak 88,1 %-át hozza (`docs/BENCHMARK.md`)

## Élőben még kipróbálandó

- Wavelog-feltöltés valódi Wavelog-példánnyal (eddig csak ál-szerver ellen)
- Headless mód telefonról, rádióval (Windowson még egyszer sem futott)
- Versenymódok éles versenyben; a Cabrillo `CONTEST` neveket a szabályzattal egyeztetni
- Hound mód éles Fox állomással
- Rádiónkénti profilok két rádióval
- aarch64 valódi Raspberry Pi-n (futásidő is)
- Gyenge jelek: figyelni a hamis dekódokat
- További rádiók (IC-7300, FT-710, …)

## Kiadási cél

Döntés (2026-12-25): előbb minden tervet megcsinálunk, és a következő kiadás az **1.0**.

## Ami még hátravan

- **1.0 kiadás.** A kiadás menete: `docs/INSTALL.md` vége (verzió emelése a `CMakeLists.txt`-ben, majd `v*` tag);
  a `packaging/…metainfo.xml` kiadáslistája és leírása is frissítendő.
- Kihagyva: Flatpak, AUR, több vevő/sáv (nincs hozzá hardver).
- A headless mód elhalasztott apróságai: a rádió- és hanghiba nem látszik a weboldalon; a meg nem induló
  hívást nem jelzi; nincs címenkénti kapcsolatkorlát; újraindítás után újra be kell lépni, nincs kijelentkezés.

## Apróságok

- A Ko-fi beállítás (`.github/FUNDING.yml`, `6d90ef7`) fent van a GitHubon, és ott marad.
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
- `docs/ARCHITECTURE.md`: felépítés, mérések
- `docs/INSTALL.md`: telepítés, kiadás készítése
