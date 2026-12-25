# Rádiónkénti profilok: terv

**Spec:** ../specs/2026-12-25-radio-profilok-design.md

1. `AppSettings`: `profiles`, `activeProfile`; a lapos kulcsok maradnak az élő értékek,
   `save()` ezekből frissíti az aktív profilt. `selectProfile/addProfile/renameProfile/removeProfile`.
2. `MainWindow`: „Rádió” menü.
3. Fordítások, README; ideiglenes GUI teszt (előbb elbukik), `ctest`, `i18n_strings.py`.
