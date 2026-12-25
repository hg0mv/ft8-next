# Fox/Hound: a Hound oldal (jóváhagyva 2026-12-25)

Cél: hagyományos (nem SuperFox) DXpedíció dolgozása. Forrás: K1JT, „FT8 DXpedition Mode User Guide”.

- „Hound” kapcsoló, csak FT8, induláskor mindig kikapcsolva.
- Dupla kattintás a Fox üzenetére (1000 Hz alatt). Hívás: `FOXALAP SAJÁT LOK`, 1000–2900 Hz között.
- Riport után `R+riport` a Fox hívásának frekvenciáján; ismétléskor felváltva 300 Hz-cel arrébb.
- Kettős üzenet (`A RR73; B <FOX> -NN`): a nyugta és a riport is felismerve.
- RR73: naplózás, 73 nem megy.
- 4 válasz nélküli adás (2 perc) után leáll. Szokásos FT8 frekvencián nem ad.
- Kimarad: Fox oldal, SuperFox, nem szabványos saját hívójel (`DE …`), 2900 Hz feletti hívás (split).

Elvetve: külön Hound-állapotgép. A meglévő `QsoSequencer` lépései elegendők, egy kapcsolóval.
