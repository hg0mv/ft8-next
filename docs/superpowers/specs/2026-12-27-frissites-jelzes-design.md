# Jelzés új verzióról

## Szándék

A felhasználó ne ragadjon régi verziónál: a program szóljon, ha megjelent újabb
kiadás, és adjon letöltési linket. **Semmit nem tölt le és nem telepít.**

## Megközelítések

1. **A GitHub `releases/latest` lekérdezése** (választott): a kiadás közzétételén
   kívül nincs vele teendő, az előzeteseket és vázlatokat magától kihagyja.
2. Verziófájl a repóban: minden kiadásnál kézzel kellene frissíteni, és
   elfelejthető. Elvetve.

## Viselkedés

- Indulás után, legfeljebb 24 óránként egyszer ellenőriz; hosszan futó (ablak
  nélküli) példány naponta.
- Újabb verziónál az állapotsorban gomb: „Új verzió: 1.0.2 – letöltés”. Megnyomva
  a böngészőben a kiadás oldala nyílik meg. Nincs felugró ablak. A gomb a napi
  ellenőrzések közötti újraindítás után is látszik.
- Billentyűzettel elérhető; képernyőolvasónak egyszer bemondja.
- Súgó → „Frissítés keresése”: azonnal ellenőriz, és mindig válaszol (új verzió,
  nincs újabb, nem sikerült).
- Beállítás: „Új verzió keresése naponta”, alapból **be**.
- Internet nélkül az automatikus ellenőrzés csendben marad.
- Ablak nélküli módban csak a naplóba ír.
- A GitHub az IP-címet és a `FT-8 Next/<verzió>` azonosítót látja, mást nem.
- Csak a `https://github.com/hg0mv/ft8-next/releases/` alá mutató linket nyit meg.

## Nem cél

Letöltés, telepítés, a böngészős (web) felület jelzése.

## Korlát

Az 1.0.0 nem értesül róla; a funkciót tartalmazó verziótól működik.
