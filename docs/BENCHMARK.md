# FT8 dekóder: összehasonlítás a WSJT-X-szel

Mérve 2026-12-25-én, a WSJT-X 2.7.0-rc3 `jt9 -8 -d 3` dekóderével, 8 magos gépen.
Csak FT8; egyik dekóder sem kapott saját vagy partner hívójelet (AP-hoz).

Megismétlés (kell hozzá a `wsjtx` csomag és a lefordított `ft8next-cli`):

```sh
tools/benchmark.py
```

## Összegzés

- Valódi felvételeken a `jt9` találatainak **84,7 %-át** megtaláljuk.
- Magányos, gyenge jelnél kb. **0,6 dB-lel** vagyunk érzéketlenebbek (50 %-os pont: −20,6 vs. −21,2 dB).
- Kb. hatszor gyorsabbak vagyunk (0,39 s vs. 2,29 s fájlonként, a programindítással együtt).

## Hol érdemes javítani

1. **Gyenge jelek.** −18 dB alatt a jelek több mint fele kimarad.
2. **Zsúfolt sáv.** 50 Hz-en belüli szomszéd mellett 19 % marad ki, egyébként 11 %.

A −6 dB feletti 71 kimaradás okát még nem ismerjük.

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

- A „csak FT-8 Next” 106 dekód nincs ellenőrizve: lehetnek köztük téves dekódok.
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
| FT-8 Next | 1349 |
| both | 1243 |
| only jt9 | 225 |
| only FT-8 Next (unverified) | 106 |

FT-8 Next finds 84.7 % of what jt9 finds.
Mean run time per file: jt9 2.29 s, FT-8 Next 0.39 s.

| SNR reported by jt9 (dB) | jt9 decodes | missed by FT-8 Next |
|---|---|---|
| below -18 | 101 | 56 (55 %) |
| -18 to -13 | 170 | 55 (32 %) |
| -12 to -7 | 219 | 43 (20 %) |
| -6 and above | 978 | 71 (7 %) |

| Other signals | jt9 decodes | missed by FT-8 Next |
|---|---|---|
| clear of others | 700 | 76 (11 %) |
| neighbour within 50 Hz | 768 | 149 (19 %) |

| DT reported by jt9 (s) | jt9 decodes | missed by FT-8 Next |
|---|---|---|
| earlier than -0.5 | 46 | 9 (20 %) |
| -0.5 to 2.0 | 1386 | 210 (15 %) |
| later than 2.0 | 36 | 6 (17 %) |

## Single signal in white noise (100 files per step)

| SNR in 2500 Hz (dB) | jt9 | FT-8 Next |
|---|---|---|
| -17 | 100 % | 100 % |
| -18 | 100 % | 100 % |
| -19 | 100 % | 98 % |
| -20 | 96 % | 81 % |
| -21 | 57 % | 29 % |
| -22 | 16 % | 1 % |
| -23 | 0 % | 0 % |
| -24 | 0 % | 0 % |

50 % point: jt9 -21.2 dB, FT-8 Next -20.6 dB.
