# FT8 dekóder: összehasonlítás a WSJT-X-szel

Mérve 2026-12-25-én, a WSJT-X 2.7.0-rc3 `jt9 -8 -d 3` dekóderével, 8 magos gépen.
Csak FT8; egyik dekóder sem kapott saját vagy partner hívójelet (AP-hoz).

Megismétlés (kell hozzá a `wsjtx` csomag és a lefordított `ft8next-cli`):

```sh
tools/benchmark.py
```

## Összegzés

- Valódi felvételeken a `jt9` találatainak **83,4 %-át** megtaláljuk.
- Magányos, gyenge jelnél kb. **0,6 dB-lel** vagyunk érzéketlenebbek (50 %-os pont: −20,6 vs. −21,2 dB).
- Kb. nyolcszor gyorsabbak vagyunk (0,29 s vs. 2,32 s fájlonként, a programindítással együtt).

## Hol érdemes javítani

1. **Korán induló jelek.** Ellenőrzés egyetlen erős, mesterségesen eltolt jellel: a `jt9` −1,5 és
   +2,3 s között mindenhol megtalálta, mi −1,0 s-tól igen, −1,2 és −1,5 s-nál nem. A valódi
   felvételeken a −0,5 s-nál koraiabb jelek 59 %-a marad ki (27 db, az összes kimaradás kb. 11 %-a).
2. **Gyenge jelek.** −18 dB alatt a jelek több mint fele kimarad.
3. **Zsúfolt sáv.** 50 Hz-en belüli szomszéd mellett 21 % marad ki, egyébként 12 %.

A −6 dB feletti 88 kimaradás okát csak részben ismerjük (a korai indulás és az átfedés).

## Korlátok

- A „csak FT-8 Next” 105 dekód nincs ellenőrizve: lehetnek köztük téves dekódok.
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
| FT-8 Next | 1329 |
| both | 1224 |
| only jt9 | 244 |
| only FT-8 Next (unverified) | 105 |

FT-8 Next finds 83.4 % of what jt9 finds.
Mean run time per file: jt9 2.30 s, FT-8 Next 0.28 s.

| SNR reported by jt9 (dB) | jt9 decodes | missed by FT-8 Next |
|---|---|---|
| below -18 | 101 | 56 (55 %) |
| -18 to -13 | 170 | 57 (34 %) |
| -12 to -7 | 219 | 43 (20 %) |
| -6 and above | 978 | 88 (9 %) |

| Other signals | jt9 decodes | missed by FT-8 Next |
|---|---|---|
| clear of others | 700 | 86 (12 %) |
| neighbour within 50 Hz | 768 | 158 (21 %) |

| DT reported by jt9 (s) | jt9 decodes | missed by FT-8 Next |
|---|---|---|
| earlier than -0.5 | 46 | 27 (59 %) |
| -0.5 to 2.0 | 1386 | 211 (15 %) |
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
