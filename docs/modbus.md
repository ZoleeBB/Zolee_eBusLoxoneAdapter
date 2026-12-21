# Modbus TCP-regisztertábla

[Beállítás és hibakeresés](../README.md#modbus-tcp-és-loxone-config) · [Magyar Loxone-sablon](../templates/MB_Zolee_WOLF_FGB28.xml)

TCP-port 502, eszközcím (Unit ID) 1. FC04 olvassa a 0–35-ös bemeneti regisztereket. Az 1000–1004-es holding regisztereket FC03 olvassa, FC06 egyenként írja.

A Loxone Config I/O-cím mezőjébe a táblázat kezdőcímét írd. Az Adapter üzemideje egyetlen érzékelő: kezdőcím 30, FC04, előjel nélküli 32 bites egész (U32), perc. A 30-as cím a magas, a 31-es az alacsony szó. A sablon mindkettőt egy értékként olvassa. Az üzemidő a Stick újraindításakor nulláról indul.

U16 = előjel nélküli, S16 = előjeles 16 bites egész. A fizikai értéket a nyers érték és az osztó hányadosa adja. Az 5-ös címen például 425 jelentése 42,5 °C. A magyar sablon elvégzi az átváltást.

A 0–29-es címeken a hiányzó vagy lejárt minta nyers értéke 0x8000. Az érvényességet a 33-as szó 0–15. bitje (0–15. cím), illetve a 34-es szó 0–13. bitje (16–29. cím) jelzi. Az 1-es bitérték érvényes mintát jelent.

A 35-ös regiszter a kazánparancs eredménye. 0 = még nincs parancs, 1 = folyamatban, 2 = kazánról megerősítve, 3 = sikertelen vagy megszakadt. Az FC06 nyugtája a kérés átvételét jelzi.

Az 1000 és 1001 egész °C-ot vár. Az 1002 programkódjai: 1 = készenlét, 3 = tél, 5 = nyár. Az 1003 ugyanazt a programot kapcsolja: 0 = készenlét, 1 = tél. Az 1004 írásához engedélyezd a kijelző távoli vezérlését a webfelületen (0 = alszik, 1 = aktív). Visszaolvasáskor a kért állapotot látod.

| I/O-kezdőcím (0-alapú) | Magyar név | Funkció | Típus | Nyers osztó | Egység |
|---|---|---|---|---|---|
| 0 | Előremenő beállítás (H54 = 0) | 04 | S16 | 10 | °C |
| 1 | HMV-tároló beállítás | 04 | S16 | 10 | °C |
| 2 | Kazán üzemmódja (1 = készenlét, 3 = tél, 5 = nyár) | 04 | U16 | 1 | — |
| 3 | Korábbi be/ki kapcsoló (0 = készenlét, 1 = bekapcsolás téli üzemre) | 04 | U16 | 1 | — |
| 4 | Tényleges előremenő célhőmérséklet | 04 | S16 | 10 | °C |
| 5 | Előremenő hőmérséklet | 04 | S16 | 10 | °C |
| 6 | Visszatérő hőmérséklet | 04 | S16 | 10 | °C |
| 7 | Külső hőmérséklet | 04 | S16 | 10 | °C |
| 8 | HMV-hőmérséklet | 04 | S16 | 10 | °C |
| 9 | Tényleges HMV-célhőmérséklet | 04 | S16 | 10 | °C |
| 10 | Rendszernyomás | 04 | S16 | 100 | bar |
| 11 | Kazán üzemállapot | 04 | U16 | 1 | — |
| 12 | Égőállapot | 04 | U16 | 1 | — |
| 13 | Égőhiba | 04 | U16 | 1 | — |
| 14 | Égő aktív | 04 | U16 | 1 | — |
| 15 | Moduláció | 04 | U16 | 1 | % |
| 16 | Füstgázhőmérséklet | 04 | S16 | 10 | °C |
| 17 | Kazánköri szivattyú aktív | 04 | U16 | 1 | — |
| 18 | Kazánköri szivattyú fordulatszáma | 04 | U16 | 1 | % |
| 19 | Váltószelep HMV állásban | 04 | U16 | 1 | — |
| 20 | Szobatermosztát állapota | 04 | U16 | 1 | — |
| 21 | Biztonsági hőkorlátozó rendben | 04 | U16 | 1 | — |
| 22 | Égő üzemórái | 04 | U16 | 1 | h |
| 23 | Fűtési jelleggörbe | 04 | S16 | 100 | — |
| 24 | Fűtési jelleggörbe korrekciója | 04 | S16 | 10 | — |
| 25 | Fűtési alsó határ | 04 | U16 | 10 | °C |
| 26 | Fűtési felső határ | 04 | U16 | 10 | °C |
| 27 | HMV felső határ | 04 | S16 | 10 | °C |
| 28 | HMV-konfiguráció (3 = tároló) | 04 | U16 | 1 | — |
| 29 | Kazán firmware-verziója | 04 | S16 | 100 | — |
| 30 | Adapter üzemideje | 04 | U32 | 1 | perc |
| 32 | eBUS-kapcsolat aktív | 04 | U16 | 1 | — |
| 33 | Érvényes kazánadatok (0–15) | 04 | U16 | 1 | — |
| 34 | Érvényes kazánadatok (16–29) | 04 | U16 | 1 | — |
| 35 | Legutóbbi kazánparancs eredménye | 04 | U16 | 1 | — |
| 1000 | Előremenő célérték | 03 / 06 | U16 | 1 | °C |
| 1001 | HMV-tároló célérték | 03 / 06 | U16 | 1 | °C |
| 1002 | Kazánprogram | 03 / 06 | U16 | 1 | — |
| 1003 | Kazán bekapcsolása téli üzemre | 03 / 06 | U16 | 1 | — |
| 1004 | Kijelző aktív | 03 / 06 | U16 | 1 | — |
