# FT-8 Next – használati útmutató

[English version](USER_GUIDE.md) · Telepítés: [INSTALL.md](INSTALL.md) (angolul)

Ez az útmutató az 1.0 verzióhoz készült. A feliratok a magyar felület szerintiek.

## 1. Első beállítás

Az első indításkor a program megnyitja a beállításokat (később: **F2**).

**Állomás fül**
- **Hívójel** és **Lokátor** (4 vagy 6 karakter).
- **Ismétlések válasz nélkül:** ennyiszer küldi újra ugyanazt, ha nem jön válasz (alapból 6).
- **AP dekódolás:** gyengébb válaszokat is kibont. Az így kapott sorok „AP” jelzést kapnak, és ritkán tévesek lehetnek.

**Hang fül**
- **Bemenet (rádióból)** és **Kimenet (rádióba):** a rádió USB hangkártyája. A **Párosítás a rádióval** gomb
  azt választja, amelyik ugyanazon az USB hubon van, mint a CAT port.

**Rádió fül**
- **Rig típus:** kezdd el gépelni a rádió nevét. CAT nélkül: „Nincs (csak hang)”.
- **CAT port** és **Sebesség:** a sebesség egyezzen a rádió menüjében beállítottal, vagy hagyd automatikuson.
- **PTT módja:** CAT parancs, RTS, DTR vagy VOX.
- **CAT teszt** és **PTT teszt:** mentés előtt kipróbálhatod. A PTT teszt hang nélkül, legfeljebb 5 másodpercre
  kapcsol adásba.

Több rádióhoz: a **Rádió** menüben *Új profil a mostani beállításokból…*, és ugyanott váltasz közöttük.

**Ha nem megy:** Linuxon a felhasználód legyen a `dialout` csoportban (lásd INSTALL.md). Windowson a
COM port számát az Eszközkezelőben találod.

## 2. Az óra és a hangszintek

**Az óra.** Az FT8-hoz pontos óra kell. A felső sáv **óra lámpája** mutatja az állapotot; rákattintva
részletes ablak nyílik. Ha a dekódok DT-értéke tartósan 0,5 s-nál nagyobb, állítsd be a gép óráját.

**Vételi szint.** A *Bemenet* mérő zajban kb. −40 és −25 dBFS között legyen. A rádió hangerejével vagy a
rendszer bemeneti szintjével állítsd.

**Adási szint.** A **Varázsló…** gomb a rádió ALC és teljesítmény mérője alapján beállítja (CAT kell hozzá).
Kézzel: a **Hangolás** gomb legfeljebb 10 másodperces vivőt ad, az *Adási szint* csúszkát vidd addig, hogy az ALC épp ne mozduljon.
Műterhelésre vagy kis teljesítménnyel kezdd.

A négy lámpa sorban: **óra, hang, adás, CAT.**

## 3. A főablak

- Felül: **mód** (FT8/FT4), **sáv**, a frekvencia, az UTC óra és a periódus.
- **Vízesés:** bal kattintás a vételi (RX), jobb vagy Shift+kattintás az adási (TX) frekvenciát állítja.
  A mellette lévő csúszka a fényerő.
- **Sávforgalom:** minden dekódolt üzenet; fent szűrhetsz hívójelre vagy lokátorra.
- **Vételi frekvencia és QSO:** a saját összeköttetésed sorai.
- **QSO panel:** a DX hívójel, a lépés és a következő üzenet.
- **Frekvencia és adás:** RX/TX frekvencia, páros/páratlan periódus, adási szint.

A sorok háttere: **zöld** CQ, **piros** neked szól, **kékesszürke** a vételi frekvencián, **barnás** a saját adásod.

## 4. Egy összeköttetés

**Valaki CQ-t hív:** kattints duplán a sorára (vagy jelöld ki, és **Enter**). A program bekapcsolja az adást,
a másik periódusban válaszol, és magától végigviszi: hívás lokátorral → riport → R+riport → RR73 → 73.

**Te hívsz CQ-t:** **CQ hívás (F6)**. A CQ addig ismétlődik, amíg valaki nem válaszol, vagy le nem állítod.

**Leállítás:**
- **Leállítás (Esc):** azonnal abbahagyja az adást és a QSO-t.
- **Adás engedélyezve (Ctrl+T)** kikapcsolása: a futó adás még lemegy, több nem indul.
- **F4:** törli a DX állomást.

**TX frekvencia:** a **Szabad hely** gomb üres helyre teszi. A *TX frekvencia rögzítése* megakadályozza, hogy
válaszadáskor átálljon a másik állomás frekvenciájára. A program figyelmeztet, ha valaki a te frekvenciádon ad.

**Saját üzenet:** a QSO panel szövegmezőjébe írd, majd Enter. Legfeljebb 13 karakter szabad szöveg vagy
szabványos üzenet küldhető.

A kész QSO magától bekerül a naplóba.

## 5. Figyelmeztetések

A program a naplóid alapján színnel és az **Ország** oszlopban jelzi, ami új: **sárga** új DXCC, **narancs**
új DXCC a sávon, **türkiz** új lokátor, **kék** új hívójel. A **✓** a LoTW-t használó állomást jelöli.

A **Riasztások** fülön választhatod ki, mit jelezzen, és itt adhatsz hozzá további ADIF naplókat
(a WSJT-X és JTDX naplóját magától felveszi).

## 6. Versenyek

A **Beállítások → Állomás** fülön válaszd ki a **Versenyt**:

| Verseny | Amit be kell írni | Csere |
|---|---|---|
| NA VHF, WW Digi, ARRL Digi | – | lokátor |
| ARRL Field Day | osztály és szekció | osztály + szekció |
| FT Roundup | állam vagy tartomány (máshonnan üresen) | riport + állam vagy sorszám |
| EU VHF | 6 karakteres lokátor | riport + sorszám + lokátor |

A CQ és a sorrend ehhez igazodik. Az adott versenyben az adott sávon már dolgozott állomásokat jelöli.

**Beadható napló:** Napló (F5) → **Cabrillo-export…**. A verseny nevét a fájlban ellenőrizd a kiírásban.

## 7. Fox/Hound (DXpedíció hívása)

Csak FT8-ban, verseny nélkül. Kapcsold be a **Hound mód** jelölőt, majd kattints duplán a Fox üzenetére
(a Fox 1000 Hz alatt ad). A program 1000 Hz fölött hív, a riportnál a Fox frekvenciájára áll, és az RR73
vételekor naplóz. SuperFox adást nem vesz.

## 8. Napló és feltöltés

**Napló (F5):** keresés, szűrés sávra, módra és időszakra. Dupla kattintás egy cellán szerkeszti, a
**Minden mező…** az összes ADIF mezőt mutatja. A változások a **Mentés** gombbal kerülnek a fájlba.

A napló helye: Linuxon `~/.local/share/ft8next/FT-8 Next/ft8next_log.adi`, Windowson
`%APPDATA%\ft8next\FT-8 Next\`. A **Fájl → Napló mappájának megnyitása** is odavisz.

**Feltöltés** (Beállítások → Feltöltés), minden naplózott QSO után:
- **LoTW:** telepített TQSL és egy abban létrehozott állomáshely kell.
- **QRZ.com:** a naplód API kulcsa (előfizetést kérhet).
- **Wavelog:** a címe és egy írási jogú API kulcs; a **Lekérdezés** gombbal válaszd ki az állomást. Az állomás
  hívójele és lokátora egyezzen azzal, amivel forgalmazol.

Ha nincs net, a QSO várakozik, és később megy. Amit a szolgáltatás visszautasít, az a napló melletti
`upload_failed.adi` fájlba kerül. A régi QSO-k nem mennek fel maguktól.

## 9. PSK Reporter, sávfigyelő, térkép

- **PSK Reporter** (Beállítások → Hálózat): feltölti, kiket hallasz. **Fájl → PSK Reporter térkép** megmutatja,
  ki hall téged.
- **Sávfigyelő (F7):** kapcsold be a *Figyelés bekapcsolva* jelölőt. Sávonként mutatja, ki hall téged, és mit
  hallanak a környékeden. Dupla kattintás: átállás a sávra.
- **Térkép (F3):** a hallott állomások. Görgő: nagyítás, húzás: mozgatás, dupla kattintás egy állomásra: hívás.

## 10. Más programokkal

A **Hálózat** fülön a WSJT-X kompatibilis UDP üzenetekkel a GridTracker2 és a naplóprogramok ugyanúgy
kapcsolódnak, mint a WSJT-X-hez (alapból 127.0.0.1:2237).

A **Fájl** menüben WAV fájlt is dekódolhatsz, és elmentheted az utolsó vételi szeletet (hibajelentéshez hasznos).

## 11. Vezérlés böngészőből, képernyő nélkül

A gép a rádió mellett marad, te telefonról kezeled.

1. A programot előbb a szokásos módon állítsd be (hívójel, hang, rádió).
2. **Beállítások → Hálózat → Webes jelszó** (legalább 8 karakter).
3. Indítsd: `ft8next --headless`
4. A telefonon: `http://<a gép címe>:8073`

Az oldalon: üzenetlista (koppintás: hívás), vízesés, CQ, adás be/ki, leállítás, sáv és mód. Ha nincs nyitva
oldal (lezárt telefon, megszakadt Wi-Fi), az adás kb. 15 másodpercen belül leáll.

**Figyelem:** ez a mód valódi adót kapcsol, és rádióval még nincs eléggé kipróbálva. Először műterhelésre
használd, és kapcsold be a rádió adási időkorlátját. A routeren ne nyiss hozzá portot; otthonról kívül
Tailscale-lel éred el. Részletek és automatikus indítás: [INSTALL.md](INSTALL.md).

## Új verzió

A program indulás után, legfeljebb naponta egyszer megnézi a GitHubon, van-e
újabb kiadás. Ha van, az állapotsorban megjelenik az „Új verzió: … – letöltés”
gomb, amely a böngészőben a kiadás oldalát nyitja meg. Semmit nem tölt le és nem
telepít. Kézzel a **Súgó → Frissítés keresése** menüpontból ellenőrizhetsz. A
Megjelenés fülön kikapcsolható. Ablak nélküli módban a jelzés a naplóba kerül.

Az ellenőrzéskor a GitHub az IP-címedet és a program verzióját látja.

## Képernyőolvasóval

A program látássérülteknek is használható legyen: egér nélkül, képernyőolvasóval (Linuxon Orca).

**Fontos, mielőtt adsz:** a képernyőolvasó a rendszer alapértelmezett hangkimenetén beszél. Ha ez a rádió hangkártyája, a beszéd **adásba kerül**. A rendszer alapértelmezett kimenete legyen a hangszóró vagy a fejhallgató, a programban pedig a rádió hangkártyáját válaszd ki (Beállítások, Hang, Kimenet). A program figyelmeztet, ha a kettő egybeesik, de megakadályozni nem tudja.

- **F9:** képernyőolvasó mód ki-be. Ilyenkor a dekódlista egyoszlopos: elöl a hívójel és az, hogy mit mond.
- **F8:** az állomás állapota (sáv, frekvencia, vétel vagy adás, a QSO lépése, a következő üzenet, adás közben ALC és teljesítmény, ha a rádió jelenti).
- **F6** CQ hívás, **Enter** a dekódlistán hívás, **Ctrl+T** adás engedélyezése, **Esc** leállítás.
- **Tab** halad végig a vezérlőkön. A TX frekvenciát vízesés nélkül a **Szabad hely** gomb és a TX mező állítja.
- Bemondás szól, ha valaki hív, ha válaszol a partner, ha új DXCC hív CQ-t, és amikor az adás indul vagy leáll. Ki lehet kapcsolni, illetve az összes CQ bemondása bekapcsolható (Beállítások, Megjelenés).

Az automatikus bemondáshoz Qt 6.8 vagy újabb kell (Ubuntu 26.04, Debian 13, Fedora 43, Windows). Az Ubuntu 24.04-es és Debian 12-es csomagban, valamint az AppImage-ben nincs bemondás; ott az F8 egy mezőbe írja az állapotot, és oda viszi a fókuszt. Windowson NVDA-val még senki nem próbálta.

## Billentyűk

| | |
|---|---|
| F2 | Beállítások |
| F3 | Térkép |
| F4 | DX törlése |
| F5 | Napló |
| F6 | CQ hívás |
| F7 | Sávfigyelő |
| F8 | Állapot felolvasása |
| F9 | Képernyőolvasó mód |
| Ctrl+T | Adás engedélyezése |
| Esc | Adás leállítása |
| Enter a dekódlistán | hívás |

## Hibajelentés

https://github.com/hg0mv/ft8-next/issues — írd meg a rendszert, a rádiót, a program verzióját (Súgó →
Névjegy), és hogy mit csináltál.
