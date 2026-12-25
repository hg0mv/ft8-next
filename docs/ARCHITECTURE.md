# FT-8 Next – architektúra és P0 terv

## Cél

Natív, grafikus, csak Linuxra készülő FT8 program, amely a meglévő Linuxos
FT8 programok (WSJT-X és forkjai, JTDX, MSHV, Nexus) visszatérő gyengeségeit
célozza: hangeszköz-kezelés, HiDPI/Wayland, „vándorló” soros portok, zsúfolt
felület, külön programokat igénylő munkafolyamat.

Döntések (2026-12-07): **C++20 + Qt6 Widgets**, **GPLv3 vagy újabb**,
**saját dekóder** a nyilvános FT8 protokollleírás alapján (nem WSJT-X port,
nem mfsk-core), név: **FT-8 Next**.

## Rétegek

```
┌──────────────────────────── src/app (Qt6 Widgets) ────────────────────────────┐
│ MainWindow: időzítés (15 s-os UTC szeletek), dekód-ütemezés, adásvezérlés      │
│ WaterfallWidget · DecodeTableModel (sáv + QSO nézet) · SettingsDialog          │
│ AdifLogger (ADIF 3) · WsjtxUdp (WSJT-X UDP protokoll) · TimeSync               │
├──────────────────────────────┬────────────────────────────────────────────────┤
│ src/audio/PipeWireAudio       │ src/rig/RigControl                             │
│ natív PipeWire (libpipewire)  │ libhamlib, külön szálon; /dev/serial/by-id      │
│ 12 kHz RX gyűrűpuffer + UTC   │ CAT / RTS / DTR / VOX PTT, rigctld (NET rigctl) │
│ időbélyeg, 48 kHz TX           │                                                │
├──────────────────────────────┴────────────────────────────────────────────────┤
│ src/core (Qt-független, egységtesztelt)                                        │
│ message: 77 bites üzenetek (i3=0.0, 0.1, 0.5, 1, 2, 4), hívójel-hash tábla     │
│ protocol: CRC-14, LDPC(174,91) kódolás, Costas + Gray tónusleképezés           │
│ synth: folytonos fázisú GFSK (BT=2) · ldpc: BP + OSD dekódoló                  │
│ decoder: saját többmenetes dekóder · qso: automatikus QSO-léptetés · wav        │
└────────────────────────────────────────────────────────────────────────────────┘
```

A `src/core` könyvtár nem függ a Qt-tól: a `ft8next-cli` parancssori eszköz és
az egységtesztek is erre épülnek, később egy headless/távoli mód (P2) is.

## A dekóder (saját fejlesztés)

1. **Durva keresés.** Negyed szimbólumos lépésű, 3,125 Hz-es felbontású
   spektrogram; minden (idő, frekvencia) cellára a három Costas-tömb
   teljesítményaránya; robusztus (40. percentilis) normalizálás, helyi
   maximumok, legfeljebb 300 jelölt.
2. **Alapsávra keverés.** A teljes 15 s-os szelet egyetlen 192 000 pontos
   FFT-je; jelöltenként a környező sáv kivágása és 3200 pontos inverz FFT
   → 200 Hz-es komplex alapsáv, szimbólumonként 32 minta.
3. **Finom szinkron.** Frekvencia 0,5 Hz, majd 0,1 Hz lépésben, idő 5 ms
   lépésben, a Costas-szimbólumok koherens energiájára.
4. **Lágy bitek.** 1, 2 és 3 szimbólumos koherens metrikák (az FT8
   tónusai szimbólumonként egész periódust tesznek meg, így a szomszédos
   szimbólumok fázisa összeadható), normalizálás, LLR skálázás.
5. **LDPC.** Log-tartományú belief propagation (30 iteráció); ha nem
   konvergál és a szinkron elég erős, rendezett statisztikájú dekódolás (OSD,
   1. rend + részleges 2. rend) távolságkorláttal.
6. **Ellenőrzés.** CRC-14, újrakódolt tónusok és a vett szimbólumok
   egyezése, SNR becslés 2500 Hz-es referenciasávra.
7. **Kivonás.** A sikeres dekódok jelét újraszintetizáljuk, lassan változó
   komplex amplitúdót becslünk, kivonjuk, és a keresés újraindul (3 menet).
8. **Többszálúság.** A jelöltek feldolgozása szálkészleten fut.

Mérés (`ft8next-cli bench`, AWGN, 2500 Hz-es SNR, 60 próba / pont):

| SNR (dB) | −19 | −20 | −21 | −22 |
|---|---|---|---|---|
| Sikeres dekód | 95 % | 70 % | 25 % | 3 % |

300 zajszeletben 0 hamis dekód; 31 egymásra lógó jel egy szeletben: 31/31.

Valódi, zsúfolt 20 m-es felvételeken (az ft8_lib tesztkészlete, WSJT-X
referenciadekódokkal) a WSJT-X által dekódolt 1289 üzenetből 1078-at (84 %)
találunk meg. Egy ilyen felvétel a `tests/data` mappában regressziós teszt.
Az 50 %-os küszöb kb. −20,4 dB (a WSJT-X-szel való összevetés: [BENCHMARK.md](BENCHMARK.md)). A következő lépés a WSJT-X-szel azonos
felvételeken végzett nyilvános összehasonlítás (lásd P1).

## Időzítés

* Szeletek: UTC 0/15/30/45 s. A vétel 14,4 s-nál dekódol, így a válasz a
  következő szelet 0,5 s-ánál időben indulhat.
* A PipeWire RX puffer minden blokkhoz rögzíti a rendszeróra idejét, ebből
  számoljuk, melyik minta melyik UTC pillanathoz tartozik.
* Adás: a PTT a szelet elején kapcsol, a hang 0,5 s-nál indul; ha az adást a
  szelet első 2 másodpercében engedélyezik, késve még elindul.
* Óraellenőrzés (`core/timesync` + `app/TimeSync`): három forrás.
  1. `timedatectl` (NTPSynchronized) és `chronyc -c tracking` (a chrony
     korrekció előjele: pozitív = az óra késik, mint az NTP offsetnél).
  2. Saját SNTP mérés (RFC 4330) a beállított szerverrel (alapból
     `pool.ntp.org`, Beállítások → Hálózat, kikapcsolható): indításkor és
     40 szeletenként 4 kérés 250 ms-onként, a legrövidebb oda-vissza
     idejű válasz számít. A válasznak vissza kell adnia a kérés transmit
     időbélyegét; a 2036-os NTP-éra váltást is kezeli.
  3. Az élő dekódok DT-je: az utolsó 200 dekód (legfeljebb 30 perc)
     mediánja, átlaga és MAD-szórása, plusz szeletenkénti medián az ábrához.
     Pozitív DT ≈ siető óra (vagy késő hangút). WAV-fájl dekódja nem számít.
  Ítélet (`assessClock`): mért eltérés ≤100 ms rendben, ≤500 ms figyelmeztetés,
  fölötte hiba; nem szinkronizált rendszer figyelmeztetés (mérés nélkül hiba);
  DT-medián (legalább 10 dekódból) 0,5 s fölött figyelmeztetés, 1 s fölött
  hiba. A legrosszabb forrás dönt. Az „Óra” lámpa ennek színét mutatja, és
  rákattintva (vagy Nézet → Időszinkron…) nyílik a részletes ablak.

## QSO-léptetés

`CQ → hívás lokátorral → riport → R+riport → RR73 → 73`. Dupla kattintás
(vagy Enter) bármely dekódon elindítja vagy folytatja a QSO-t és bekapcsolja
az adást, a válasz a hallott szelettel ellentétes periódusban megy. A QSO
automatikusan naplózódik (ADIF) RR73 küldésekor vagy RRR/RR73 vételekor, és
WSJT-X `QSOLogged` + `LoggedADIF` UDP üzenet is megy a naplóprogramoknak.
Csak hivatalos 77 bites üzenettípusokat küldünk.

## P0 mérföldkő állapota

| Funkció | Állapot |
|---|---|
| FT8 vétel: vízesés, dekódlisták, többszálú dekódolás | kész |
| FT8 adás, automatikus QSO-léptetés | kész (valós rádióval tesztelendő) |
| PipeWire hang, szintmérő, stabil eszköznév, újracsatlakozás | kész (valós eszközzel tesztelendő) |
| Hangolás gomb + adási szint csúszka (ALC beállításhoz) | kész; TX szint varázsló (ALC/teljesítmény mérés CAT-on, `core/txlevel`): kész |
| Hamlib CAT + PTT (CAT, RTS/DTR, VOX), `/dev/serial/by-id` | kész (valós rádióval tesztelendő) |
| Wayland/HiDPI (töredék skálázás), sötét téma, betűméret | kész |
| ADIF napló, WSJT-X UDP (Heartbeat, Status, Decode, Reply, Halt, QSOLogged) | kész |
| AP (a priori) dekódolás: CQ, saját hívójel, saját + partner hívójel, RRR/73/RR73 | kész (lásd lent) |
| PSK Reporter feltöltés (IPFIX, `core/pskreporter`, 5 percenként, óránként egyszer hívójelenként és sávonként) | kész |
| Időszinkron-ellenőrzés (NTP-mérés, DT-statisztika), első indítási beállítás | kész |
| Rig és USB hangkártya automatikus párosítása (ugyanaz az USB hub, `core/usbtopo`) | kész |

## Térkép (P1)

Nézet → Térkép (F3), külön ablak. Offline: a Natural Earth (közkincs) partvonal-
és határadatai be vannak fordítva a programba (`data/map/world.bin`).

* Vetület: azimutális a saját lokátorról (valódi irány és távolság, ahogy az
  antennát forgatni kell) vagy világtérkép.
* Rajta: a hallott állomások (lokátor a CQ/hívó üzenetekből), színük szerint CQ /
  neked szól / QSO partner / egyéb, a jel erőssége szerinti mérettel, a régebbiek
  halványulnak. A QSO partnerhez nagygömbi vonal, rámutatásra távolság és irány.
* Nappal/éjszaka árnyék (szürkevonal), Maidenhead mezőháló, távolsággyűrűk.
* Dupla kattintás egy állomásra: hívás (mint a listában), üres helyre:
  illesztés a hallott állomásokra.

## AP dekódolás

Ha egy jelölt a normál BP/OSD lépésben nem dekódolható (és legalább 5 Costas
szimbólum stimmel), a dekóder sorra kipróbálja a várható üzenetrészeket: a
feltételezett bitek LLR-jét erősre rögzíti, és csak a többit dekódolja.

| Típus | Feltételezett rész | Elfogadás |
|---|---|---|
| 1 | `CQ ??? ???` (29+3 bit) | CRC + lágy távolság ≤ 100 |
| 2 | `SAJÁT ??? ???` | CRC + lágy távolság ≤ 100 |
| 3 | `SAJÁT PARTNER ???` (58+3 bit) | CRC + lágy távolság ≤ 100 |
| 4–6 | `SAJÁT PARTNER RRR / 73 / RR73` (mind a 77 bit) | lágy távolság ≤ 140 |

A lágy távolság a dekódolt kódszó és a vett lágy bitek eltérése (a nem
egyező bitek |LLR| összege). Zajon 278 ± 30, valódi jelen jellemzően 40–140.
A 4–6. típusnál már a CRC sem véd, ezért szigorúbb a határ.

Mérés (`ft8next-cli bench`, 40 próba/pont, `FT8NEXT_BENCH_AP`):

| SNR | AP nélkül | CQ | saját hívójel | saját + partner | RR73 |
|---|---|---|---|---|---|
| −20 | 34 | 35 | 38 | 40 | 40 |
| −21 | 7 | 19 | 18 | 31 | 36 |
| −22 | 0 | 1 | 0 | 13 | 23 |
| −23 | 0 | 0 | 1 | 5 | 18 |

Zajon minden hipotézissel: 0 téves dekód 1000 szeletben. A valós felvételen
egy WSJT-X listában nem szereplő, de hihető `CQ R7NO KN98` jött ki AP-vel.

## FT4 (P1)

`src/core/ft4.*`: kódoló és 4-GFSK (BT = 1) szintetizátor. Ugyanaz a 77 bites
üzenet, CRC-14 és LDPC(174,91), mint FT8-ban, de az üzenetet CRC és FEC előtt
egy rögzített álvéletlen sorozattal XOR-oljuk; 105 szimbólum
(`R S4 D29 S4 D29 S4 D29 S4 R`), 48 ms-os szimbólumok, 20,83 Hz
tónustávolság, 7,5 s-os periódus, adáskezdés 0,5 s-nál.

`src/core/ft4decoder.*`: az FT8 dekóder felépítését követi (durva Costas-keresés
fél-tónusnyi spektrogramon, 666,7 Hz-es alapsáv, finom szinkron), de mivel a
16 szinkronszimbólum csak 0,77 s-ot fed le, a frekvenciát/időt végül mind a
105 szimbólumon finomítjuk. Lágy bitek 1–4 szimbólumos koherens metrikából,
közös LDPC/OSD és AP (a feltételezett biteket a csatornán XOR-olt alakban
rögzítjük). A közös AP-segédek a `src/core/ap.*` fájlokban vannak.

Mérés (`FT8NEXT_MODE=ft4 ft8next-cli bench`): 50 %-os pont kb. −16,5 dB
(FT8-cal −20,5 dB; az FT4 elméletileg ~3,5–4 dB-lel érzéketlenebb). AP-vel:
CQ −17,3, saját + DX −17,6, RR73 −18,5 dB. 1000 zajperiódusban 0 téves dekód
(AP-vel 500-ban 0).

A programban a Mód választó (FT8/FT4) váltja a periódust, a dekódolási
pontot (FT4: 6,7 s), a sávlistát (FT4: 3,575 / 7,0475 / 10,140 / 14,080 /
18,104 / 21,140 / 24,919 / 28,180 / 50,318 MHz), a jelszélességet (84 Hz) a
szabadhely-keresésben és a vízesés-jelölőn, valamint a módot a PSK Reporter
spotokban, a WSJT-X UDP üzenetekben és az ADIF naplóban (`MODE=MFSK`,
`SUBMODE=FT4`).

## Riasztások (P1)

`src/core/cty.*`: az AD1C-féle `cty.dat` országfájl beolvasása (a WSJT-X-szel
terjesztett 2025-01-15-ös változat a programba építve, `data/cty/`; a
`~/.local/share/ft8next/FT-8 Next/cty.dat` felülírja). Hívójel → DXCC ország,
CQ/ITU zóna, kontinens; kezeli a hordozható alakokat (DL/HG0MV, HG0MV/P,
W1AW/4) és a pontos hívójeles kivételeket. A csak WAE/CQ „országok” (`*`)
kimaradnak.

`src/core/worked.*`: ADIF olvasó és „már dolgozott” index (hívójel, ország,
4 karakteres lokátor; összesen és sávonként). Forrásai: a saját napló és a
beállításokban megadott további ADIF naplók (első indításkor a WSJT-X/JTDX
napló magától bekerül). `classify()` adja a legfontosabb bekapcsolt
riasztást: új DXCC > új DXCC a sávon > új lokátor > új lokátor a sávon > új
hívójel > új a sávon.

A programban: „Ország” oszlop a sávforgalomban, a riasztás színe és felirata
(új DXCC: bíbor, új sáv: narancs, lokátor: cián, hívójel: kék), új DXCC CQ-ra
asztali értesítés (freedesktop D-Bus, állomásonként 15 percenként egyszer).
QSO naplózásakor az index és a már látható sorok azonnal frissülnek.

## LoTW és QRZ feltöltés (P1)

`src/app/QslUploader.*`, segédek: `src/core/qsl.*`. Minden naplózott QSO
ADIF rekordja várólistára kerül (`lotw_pending.adi`, `qrz_pending.adi` az
adatmappában), és onnan megy ki:

* **LoTW:** a TQSL program aláírja és feltölti
  (`tqsl -d -u -a compliant -x -l <állomáshely> fájl.adi`), a felhasználó saját
  tanúsítványával. Az állomáshelyek listáját a `~/.tqsl/station_data`-ból
  olvassuk. Kilépési kódok: 0/9 kész, 8 duplikátum, 3/11 később újra, a többi
  hiba → `upload_failed.adi`.
* **QRZ.com:** `POST https://logbook.qrz.com/api` (`KEY`, `ACTION=INSERT`,
  `ADIF`), azonosítható User-Agenttel. `RESULT=OK/REPLACE` kész, duplikátum
  kihagyva, `AUTH`/`FAIL` hiba, hálózati hiba → később újra.

Átmeneti hibánál 10 perc múlva és a következő indításkor újra próbál.

## Nyelvek (P1)

A forrásnyelv a magyar; angol, német, francia és spanyol fordítás van
(`data/i18n/<nyelv>.json`, forrásszöveg → fordítás). A betöltést egy saját
`QTranslator` alosztály végzi (`src/app/Translator.*`), így nem kell Qt
Linguist. Alapértelmezés: a rendszer nyelve, ha ezek közül való, különben
angol; a Beállítások › Megjelenés fülön választható (újraindítás után vált).
A core szövegei (pl. feltöltési állapot) `FT8_TR()`-rel jelölt magyar kulcsok,
az app fordítja őket megjelenítéskor.

`tools/i18n_strings.py` kigyűjti a lefordítandó szövegeket, és jelzi a hiányzó
vagy elavult fordításokat (a CI is futtatja). Új felirat: `tr("…")`, majd a
négy JSON-ba bekerül a fordítása.

## Következő lépések

* **P0b:** kész. Hátra van a tesztelés további valós rádiókkal (IC-7300,
  FT-710, …).
* **P1:** (FT4, térkép, riasztások, LoTW/QRZ feltöltés, nyelvek kész, LoTW-felhasználó
  jelzése is) Wavelog feltöltés, rádiónkénti profilok, Flatpak/AUR (a .deb/.rpm/AppImage kész, lásd INSTALL.md),
  aarch64; dekóder-benchmark WSJT-X felvételeken.
* **P2:** több vevő/sáv egyszerre (TCI, Flex, SoapySDR), Fox/Hound,
  versenymódok, headless + böngészős távkezelés.

## Protokolladatok forrása

Minden programkód saját. Az LDPC(174,91) kód generátor- és paritásmátrixa
protokolladat (a kódot definiálja); ezeket a MIT licencű ft8_lib projekt
tábláiból vettük át (`src/core/ldpc_tables.cpp`), a licencfeltételek
megtartásával. A Costas-tömb, a Gray-leképezés, a CRC-polinom és az üzenet
bitkiosztása a nyilvános FT8 protokollleírást követi; az FT4 Costas-csoportjai,
Gray-leképezése és XOR-sorozata az ft8_lib `constants.c` értékeivel egyezik.
