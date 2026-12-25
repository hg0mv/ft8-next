# Versenymódok (jóváhagyva 2026-12-25)

A program nem egy embernek készül, ezért minden FT8/FT4 verseny kell. Öt lépés, külön PR-ekben:

1. Vétel és küldés: minden versenyüzenet (Field Day 0.3/0.4, FT Roundup i3=3, EU VHF i3=5).
2. Lokátoros versenyek (NA VHF, WW Digi, ARRL Digi): „Verseny” választó, QSO-menet, naplózás.
3. ARRL Field Day és FT Roundup: saját adatok (osztály, szekció, állam, sorszám).
4. EU VHF: sorszám és 6 jegyű lokátor.
5. Cabrillo-export és duplikát-jelzés.

Megközelítés: a meglévő `QsoSequencer` bővítése verseny-leírással.
Elvetve: versenyenként külön sorrendkezelő (sok ismétlés).

Ellenőrzés: a kódolás bitre egyezik a WSJT-X `ft8code` kimenetével (minden szekció és állam).
Éles versenyben nincs kipróbálva.
