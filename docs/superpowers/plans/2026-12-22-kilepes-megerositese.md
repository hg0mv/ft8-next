# Kilépés megerősítése: megvalósítási terv

**Spec:** ../specs/2026-12-22-kilepes-megerositese-design.md
**Végrehajtás:** helyben, egy feladat. Commit csak külön kérésre.

- [ ] Ideiglenes (a repón kívüli) GUI teszt: `close()` kérdez; alapértelmezés és Esc = Mégse; Kilépés bezár;
      adás/QSO alatt figyelmeztető szöveg; Mégse esetén az adás nem áll le. Először elbukik.
- [ ] `MainWindow::closeEvent`: a naplóablak kérdése után `QMessageBox` („Kilépés” / „Mégse”).
      Szöveg: „Biztosan kilépsz?”, illetve ha `transmitting_ || seq_.wantsToTransmit()`:
      „Adás vagy QSO van folyamatban. Biztosan kilépsz?”
- [ ] `main.cpp`: a `--screenshot` mód `QApplication::exit(0)`-t hív, hogy ne kérdezzen.
- [ ] `data/i18n/{en,de,fr,es}.json`: a két új szöveg.
- [ ] Fordítás, `ctest`, `tools/i18n_strings.py`, GUI teszt.
