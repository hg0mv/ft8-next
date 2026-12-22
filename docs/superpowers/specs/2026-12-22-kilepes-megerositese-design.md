# Kilépés megerősítése (jóváhagyva: 2026-12-22)

**Cél:** a program ne záródjon be véletlen kattintástól vagy Ctrl+Q-tól.

**Viselkedés**
- Ablak X, Kilépés menü és Ctrl+Q: mindig kérdez, „Kilépés” és „Mégse” gombbal.
- Alapértelmezett és Esc: Mégse.
- Adás vagy folyamatban lévő QSO esetén a szöveg figyelmeztet. Az adás csak a kilépés
  választásakor áll le.
- Mentetlen naplómódosításnál előbb az a kérdés jön, utána ez.
- Mind az 5 nyelven. Nincs beállítás a kikapcsolására.
- A fejlesztői `--screenshot` mód (`QApplication::quit`) nem kérdez.

**Megközelítés:** a kérdés a `MainWindow::closeEvent`-ben van, mert mindhárom kilépési mód
ott fut össze. Külön kezelés a menüre és a gyorsbillentyűre kihagyná az ablak X gombját.
