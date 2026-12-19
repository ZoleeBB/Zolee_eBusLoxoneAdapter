# Modbus TCP-regisztertábla

TCP 502 · Unit ID 1 · 0-alapú címek. A fizikai érték a nyers érték és az osztó hányadosa. U32 esetén a magas szó az első.

| Cím (0-alapú) | Magyar név | Funkció | Típus | Nyers osztó | Egység |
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
| 30–31 | Adapter üzemideje | 04 | U32 | 1 | perc |
| 32 | eBUS-kapcsolat aktív | 04 | U16 | 1 | — |
| 33 | Érvényes kazánadatok (0–15) | 04 | U16 | 1 | — |
| 34 | Érvényes kazánadatok (16–29) | 04 | U16 | 1 | — |
| 35 | Legutóbbi kazánparancs eredménye | 04 | U16 | 1 | — |
| 1000 | Előremenő célérték | 03 / 06 | U16 | 1 | °C |
| 1001 | HMV-tároló célérték | 03 / 06 | U16 | 1 | °C |
| 1002 | Kazánprogram | 03 / 06 | U16 | 1 | — |
| 1003 | Kazán bekapcsolása téli üzemre | 03 / 06 | U16 | 1 | — |
| 1004 | Kijelző aktív | 03 / 06 | U16 | 1 | — |
