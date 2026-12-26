# Headless üzem és böngészős vezérlés (jóváhagyva 2026-12-26)

## Cél

A rádió melletti gép (pl. Raspberry Pi) monitor nélkül is kezelhető legyen telefonról vagy
másik gépről.

## Az első változat tartalma

- `ft8next --headless`: ablak nélkül fut, és kiad egy telefonon is használható weboldalt.
- Látszik: vett üzenetek, vízesés, a QSO állása, az utolsó naplózott QSO-k.
- Vezérelhető: válasz egy állomásnak, CQ, adás be/ki, leállítás, sáv és mód.
- A beállítások (rádió, hang, hívójel) a normál programban maradnak.

Nem része: beállítás a böngészőből, hangolás (folyamatos vivő), hang átvitele a böngészőbe,
több egyidejű operátor külön jogokkal.

## Biztonság

- Jelszó kell. Fejlesztett védelem: csak helyi címről érhető el (otthoni hálózat, Tailscale,
  a gép maga); a routeren nem kell portot nyitni.
- A kapcsolat az otthoni hálózaton titkosítatlan HTTP; kívülről a Tailscale titkosít.
- Ha 15 másodpercig nincs kapcsolódó böngésző, az adás leáll.

## Megközelítések

1. **A meglévő program fut láthatatlan ablakkal, a webes rész ezt vezérli** (választott):
   kevés átalakítás, a két felület ugyanúgy viselkedik. Ára: a Qt Widgets a headless
   gépen is kell.
2. A vezérlés kiemelése a `MainWindow`-ból külön osztályba: tisztább, de a 2000 soros
   fájl nagy átírása, sok visszalépési kockázattal.
3. Távoli asztal (Qt VNC): szinte ingyen van, de telefonon használhatatlan.

Saját kis HTTP-kiszolgáló `QTcpServer`-rel, élő adatok Server-Sent Events-en, parancsok
`POST`-tal: így nincs új függőség a csomagokban.
