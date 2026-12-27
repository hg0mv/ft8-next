# FT-8 Next: hol tartunk (2026-12-27)

## Röviden

- Natív FT8/FT4 program Linuxra és Windowsra (C++20, Qt6, Hamlib), GPLv3, `hg0mv/ft8-next`.
- Verzió: **1.0.1**, 2026-12-27 (`docs/releases/1.0.1.md`): képernyőolvasó- és billentyűzetes használat, jelzés új verzióról.
  Éterben Yaesu FT-891-gyel tesztelve; felhasználói visszajelzés: Icom IC-746Pro (Windows 10) működik.
- Minden tervezett funkció kész (a Wavelog-feltöltés: PR #53).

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
- Wavelog-feltöltés (2026-12-26-án valódi Wavelog-példánnyal kipróbálva)
- Használati útmutató magyarul és angolul (PR #56)
- A dekóder a `jt9` találatainak 88,1 %-át hozza (`docs/BENCHMARK.md`)

## Élőben még kipróbálandó (a felhasználókra marad, döntés 2026-12-26)

- Headless mód telefonról, rádióval (Windowson még egyszer sem futott)
- Akadálymentesség látássérült tesztelővel (teljes QSO hallás után, NVDA Windowson)
- Versenymódok éles versenyben; a Cabrillo `CONTEST` neveket a szabályzattal egyeztetni
- Hound mód éles Fox állomással
- Rádiónkénti profilok két rádióval
- aarch64 valódi Raspberry Pi-n (futásidő is)
- Gyenge jelek: figyelni a hamis dekódokat
- További rádiók (IC-7300, FT-710, …)

## Ami még hátravan

- Hibajelentések figyelése (GitHub issues).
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
- `docs/HASZNALATI_UTMUTATO.md`, `docs/USER_GUIDE.md`: használat
- `docs/ARCHITECTURE.md`: felépítés, mérések
- `docs/INSTALL.md`: telepítés, kiadás készítése
