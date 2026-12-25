# FT8 dekóder: összehasonlítás a WSJT-X-szel

Mérve 2026-12-25-én, a WSJT-X 2.7.0-rc3 `jt9 -8 -d 3` dekóderével, 8 magos gépen.
Csak FT8; egyik dekóder sem kapott saját vagy partner hívójelet (AP-hoz).

Megismétlés (kell hozzá a `wsjtx` csomag és a lefordított `ft8next-cli`):

```sh
tools/benchmark.py
```

## Összegzés

- Valódi felvételeken a `jt9` találatainak **88,1 %-át** megtaláljuk.
- Magányos, gyenge jelnél kb. **0,6 dB-lel** vagyunk érzéketlenebbek (50 %-os pont: −20,6 vs. −21,2 dB, 100 próba/lépés).
- Kb. ötször gyorsabbak vagyunk (0,45 s vs. 2,31 s fájlonként, a programindítással együtt).

## Hol érdemes javítani

1. **Gyenge jelek.** −18 dB alatt a jelek 47 %-a kimarad.
2. **Zsúfolt sáv.** 50 Hz-en belüli szomszéd mellett 15 % marad ki, egyébként 9 %.

A −6 dB feletti 48 kimaradás okát még nem ismerjük. Egy kipróbált további lépés (frekvenciánként
második időbeli jelölt) kb. +1 %-ot hozott volna, de kb. 50 %-kal több futásidővel.

## Javítva: gyenge jelek

Ha a visszafejtés a vett bitekből nem sikerül, az OSD megkapja a hibajavítás (BP) első
iterációinak részeredményeit is.

| | előtte | utána |
|---|---|---|
| A `jt9` találataiból megvan | 87,4 % | 88,1 % |
| Próbajel −21 dB-en, 300-ból (ugyanazok a jelek) | 94 | 116 |
| Magányos jel, 50 %-os pont (300 próba/lépés) | −20,6 dB | −20,8 dB |
| Téves dekód zajszeletekben (AP-vel 3000, anélkül 1000) | 0 | 0 |

## Javítva: halkuló és zavart jelek

Ha a sima próbák nem sikerülnek, a dekóder egy szimbólumonként arányosított bitmetrikát is kipróbál,
és az OSD mindhárom metrikakészleten fut.

| | előtte | utána |
|---|---|---|
| A `jt9` találataiból megvan | 84,7 % | 87,4 % |
| Kimaradt −6 dB felett (978 db) | 71 | 52 |
| Téves dekód zajszeletekben (AP-vel 3000, anélkül 1000) | – | 0 |
| Magányos jel, 50 %-os pont | −20,6 dB | −20,6 dB |
| Futásidő fájlonként | 0,39 s | 0,44 s |

## Javítva: korán induló jelek

A kezdeti keresés csak dt ≈ −1,0 s-tól indult, a `jt9` −2,5 körülig megy. A korai tartomány most
külön jelöltlista (kevesebb szinkronszimbólumból zajosabb a pontszám, a gyenge jeleket nem
szoríthatja ki). Ugyanazon a felvételkészleten:

| | előtte | utána |
|---|---|---|
| A `jt9` találataiból megvan | 83,4 % | 84,7 % |
| Kimaradt a −0,5 s-nál koraiabbak közül (46 db) | 27 | 9 |
| Téves dekód 1000 zajszeletben (AP-vel) | 0 | 0 |
| Magányos jel, 50 %-os pont | −20,6 dB | −20,6 dB |
| Futásidő fájlonként | 0,27 s | 0,39 s |

## Korlátok

- A „csak FT-8 Next” 124 dekód nincs ellenőrizve: lehetnek köztük téves dekódok.
- A referencia maga a `jt9`, nem a ténylegesen elküldött üzenetek.
- A hash-elt hívójeleket (`<...>`) egyformának vesszük.
- Az érzékenység-mérés 100 fájl/lépés, egy jel, fehér zaj, a jeleket a saját kódolónk állítja elő.

Felvételek: [ft8_lib](https://github.com/kgoba/ft8_lib) tesztkészlete (rögzített commit, a szkript
tölti le; a repóban nincs benne).

---

# Részletes eredmények
## Real recordings (69 files)

| | decodes |
|---|---|
| jt9 | 1468 |
| FT-8 Next | 1417 |
| both | 1293 |
| only jt9 | 175 |
| only FT-8 Next (unverified) | 124 |

FT-8 Next finds 88.1 % of what jt9 finds.
Mean run time per file: jt9 2.31 s, FT-8 Next 0.45 s.

| SNR reported by jt9 (dB) | jt9 decodes | missed by FT-8 Next |
|---|---|---|
| below -18 | 101 | 47 (47 %) |
| -18 to -13 | 170 | 45 (26 %) |
| -12 to -7 | 219 | 35 (16 %) |
| -6 and above | 978 | 48 (5 %) |

| Other signals | jt9 decodes | missed by FT-8 Next |
|---|---|---|
| clear of others | 698 | 60 (9 %) |
| neighbour within 50 Hz | 770 | 115 (15 %) |

| DT reported by jt9 (s) | jt9 decodes | missed by FT-8 Next |
|---|---|---|
| earlier than -0.5 | 46 | 6 (13 %) |
| -0.5 to 2.0 | 1386 | 165 (12 %) |
| later than 2.0 | 36 | 4 (11 %) |

## Single signal in white noise (100 files per step)

| SNR in 2500 Hz (dB) | jt9 | FT-8 Next |
|---|---|---|
| -17 | 100 % | 100 % |
| -18 | 100 % | 100 % |
| -19 | 100 % | 99 % |
| -20 | 96 % | 85 % |
| -21 | 57 % | 31 % |
| -22 | 16 % | 1 % |
| -23 | 0 % | 0 % |
| -24 | 0 % | 0 % |

50 % point: jt9 -21.2 dB, FT-8 Next -20.6 dB.
