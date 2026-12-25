# LoTW-felhasználó jelzése: terv

**Spec:** ../specs/2026-12-25-lotw-felhasznalo-jelzese-design.md

1. `core/lotwusers`: `int load(csv, cutoffDate)`, `std::string lastUpload(call)`; egységteszt előbb.
2. `app/LotwUserList`: heti letöltés, mentés csak értelmes listánál; `changed()` jel.
3. `DecodeRow::lotwDate`, ✓ és tooltip; beállítás; a meglévő sorok frissítése.
4. Fordítások, README; `ctest`, `i18n_strings.py`, ideiglenes GUI teszt.
