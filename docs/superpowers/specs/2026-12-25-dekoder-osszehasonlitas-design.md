# Dekóder-összehasonlítás a WSJT-X-szel (jóváhagyva: 2026-12-25)

**Cél:** becsületes, megismételhető szám a dekóderről, és a gyenge pontok megtalálása.

- `tools/benchmark.py`: ugyanazok a fájlok a `jt9 -8 -d 3`-nak és a `ft8next-cli`-nek.
- Valódi felvételek (ft8_lib tesztkészlet): közös, csak jt9, csak mi, futásidő. A „csak mi” külön,
  mert nem mind biztosan valódi. A kimaradtak jelerősség és szomszédos jelek szerint.
- Mesterséges, ismert SNR-ű jelek mindkét dekódernek: különbség dB-ben.
- Eredmény: `docs/BENCHMARK.md`, akkor is, ha a WSJT-X-nek kedvez. Felvétel nem kerül a repóba.
- Nem része: a dekóder javítása.
