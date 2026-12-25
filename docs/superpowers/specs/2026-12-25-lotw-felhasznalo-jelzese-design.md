# LoTW-felhasználó jelzése (jóváhagyva: 2026-12-25)

**Cél:** a sávforgalomban látszódjon, kitől várható LoTW-visszaigazolás.

**Viselkedés**
- ✓ az ország mellett; rámutatásra „LoTW-felhasználó, utolsó feltöltés: ÉÉÉÉ-HH-NN”. Szín nincs.
- Felhasználó: aki az elmúlt 12 hónapban (365 nap) töltött fel. A hívójel pontosan egyezzen.
- Forrás: https://lotw.arrl.org/lotw-user-activity.csv, háttérben, hetente. Hiba esetén a régi lista marad.
- Egy kapcsoló a beállításokban, alapból be. Kikapcsolva nincs letöltés és jelölés.
- Nincs szűrés, rendezés, külön riasztás.

**Megközelítés:** letöltött, helyben tárolt lista. A beépített lista elavulna, egyenkénti lekérdezés nincs.
