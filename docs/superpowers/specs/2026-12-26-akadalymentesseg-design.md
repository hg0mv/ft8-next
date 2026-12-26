# FT-8 Next látássérülteknek: rövid terv

## Cél és miért
Látássérült rádióamatőr képernyőolvasóval, egér nélkül végig tudjon vinni egy FT8/FT4 QSO-t.
Cél, hogy Linuxon az elsők között legyen, amivel ez megy (a 2026-12-26-i webes keresés nem talált ilyet;
Windowsra létezik a Jimmy Next).

## Nem cél
- Külön akadálymentes program.
- Saját beszédhang (self-voicing).
- A vízesés hanggá alakítása.
- A böngészős (headless) felület átalakítása ebben a körben.

Kudarc lenne: a bemondás nem fér bele a 15 s-os (FT4: 7,5 s) ütembe, a látó felhasználóknak rosszabb
lesz a program, vagy adás indulhat úgy, hogy a kezelő nem tud róla.

## Megközelítések
1. **A meglévő program akadálymentesítése** (Qt akadálymentességi felület: Orca, NVDA). Egy kódbázis.
   **Ezt választottuk.**
2. Külön, billentyűzetre tervezett program: szabadabb felület, de kétfelé kell karbantartani.
3. Saját beszédhang: nem függ a képernyőolvasótól, de ütközik vele, és a felhasználó beállításait
   (hang, tempó, Braille-kijelző) megkerüli.

## Viselkedés
- **Bemondás új dekódoláskor** csak a fontosról: téged hív, a QSO-partner válaszolt, új DXCC.
  A CQ-k bemondása kapcsolható (alapból ki). Egy időablakban egy rövid, összevont bejelentés,
  a fontosabb elöl.
- **Dekódlista:** a sor felolvasva tartalmazza, ami ma csak szín („téged hív”, „CQ”, a riasztás oka),
  elöl a hívójellel és a jelentéssel.
- **Állapot billentyűre:** frekvencia, adás/vétel, QSO-lépés, következő üzenet, adás közben ALC és teljesítmény.
- **Adás:** indulás és leállás mindig jelzést ad (bemondás), az Esc változatlanul leállít.
- **Billentyűzet:** minden funkció elérhető, ésszerű Tab-sorrenddel, megnevezett vezérlőkkel;
  adási hely a „szabad hely” gombbal és a számmezőkkel, vízesés nélkül.
- **Lámpák és műszerek:** kimondható név és érték.
- A bemondás beállításban kikapcsolható. Az új szövegek mind az 5 nyelven.

## Kényszerek
Qt 6.2 (Ubuntu 22.04) a legkisebb verzió; a `QAccessibleAnnouncementEvent` csak Qt 6.8-tól van.
Ubuntu 24.04 rendszer-Qt-ja ennél régebbi, ezért a bemondás módját **elsőként egy kis próbával** kell
eldönteni (mit olvas fel ténylegesen az Orca), és csak utána épülhet rá a többi.
A Qt-táblázatok felolvasását is ebben a próbában kell ellenőrizni.

## Ellenőrzés
- Automata tesztek: a bejelentés és a sorszöveg tartalma, sorrendje.
- Orca: teljes QSO szimulált jellel, kikapcsolt képernyővel.
- Windows/NVDA: még nincs kipróbálva, tesztelő kell.
- Látássérült tesztelő: egyelőre nincs; keresni kell (pl. blind ham levelezőlisták) a kiadás előtt.

## A megvalósítóra marad
Pontos billentyűkiosztás (nem ütközhet az Orcával), a bejelentések szövege, a kód tagolása.
