# Zolee eBUS – Loxone adapter

![Zolee eBUS × Loxone – eBUS Adapter Stick C6 és Waveshare 35079 körkijelző a WOLF FGB-28 fűtési nézetével](assets/branding/readme-banner.jpg)

A firmware egy **WOLF FGB-28** kazánt köt össze a helyi **Loxone Gen2 Miniserverrel** az **eBUS Adapter Stick C6** segítségével. A Loxone beállíthatja a kazán előremenő hőmérsékletét, a használati melegvíz (HMV) tárolójának célhőmérsékletét és a kazán programját. A mért értékek és az állapotok visszajelzésként megjelenhetnek a Loxone-ban. A Stick önállóan működik, külön ebusd kiszolgáló nélkül.

[Zolee.hu frissítési jegyzék](https://zolee.hu/firmware/ebus-loxone-adapter/stable.json) · [GitHub-kiadások](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest) · [Kazánkompatibilitás](#kazánkompatibilitás) · [Első telepítés](#első-telepítés) · [Opcionális körkijelző](#opcionális-körkijelző) · [Üzemmódok](#üzemmódok) · [Loxone-párosítás](#loxone-párosítás) · [Hibakeresés](#hibakeresés)

| Az illesztés része | Támogatott összeállítás |
| --- | --- |
| Kazán | WOLF FGB-28 saját kezelőpanellel, BM-2 nélkül, külső hőmérséklet-érzékelővel, E1 termosztátkontaktussal és külön HMV-tárolóval |
| Adapter | ESP32-C6 alapú eBUS Adapter Stick C6, 4 MB flash, USB-C tápellátás |
| Hálózat | 2,4 GHz-es Wi-Fi. Kijelző nélkül az opcionális USR-ES1 / W5500 Ethernet-modul elsőbbséget élvez. |
| Kijelző | Opcionális Waveshare 35079, 1,85″, 360 × 360, közvetlen QSPI |
| Miniserver | Loxone Gen2, v17-es helyi API, tanúsítvány-ellenőrzéssel védett WebSocket (WSS) |

A C6-fordítás, a virtuális eBUS-on végzett próbák és a gazdagépes regressziós tesztek automatizáltak. A tényleges FGB-28, a Stick és a Miniserver együttes helyszíni ellenőrzése még hátravan. Első próbához az előremenő **mért** hőmérsékletét párosítsd, és hasonlítsd össze a kazán előlapján látható értékkel. [Tesztek és fordítások](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/actions/workflows/firmware.yml)

## Opcionális körkijelző

A **Waveshare 35079 – 1,85″, 360 × 360 pixeles, kerek IPS** közvetlenül a Stickre köthető. A képet az ESP32-C6 küldi a modul ST77916 vezérlőjére, négy adatvezetékes QSPI-n. A CST816S érintésvezérlő ebben a projektben nincs bekötve. A kijelző nélküli és a kijelzős adapterhez ugyanaz a firmware telepíthető. Mentett beállítás nélkül a kijelző ki van kapcsolva. Frissítéskor a korábban mentett engedélyezés és fényerő megmarad. Ha a korábbi verzió csak az engedélyezést tárolta, a fényerő 100%-ról indul. [Waveshare adatlap](https://docs.waveshare.com/1.85inch_Touch_LCD_Module) · [Kamami termékoldal](https://kamami.pl/en/tftips-displays/1210155-1-85inch-touch-lcd-display-module-360-360-resolution-262k-color-qspi-and-i2c-communication-bui.html)

### Tápellátás és bekötés

A **Stick USB-C aljzatára 5 V**, a **kijelző P1 csatlakozójára külön, stabilizált 3,3 V** kerüljön. A Stick USB-oldali GND-je, a 3,3 V-os kimenet GND-je és a kijelző GND-je legyen közös. A kijelző árama így a külső stabilizátorból folyik. A P1/VCC a TXS0108E szintillesztő Stick felőli tápját is meghatározza, ezért ehhez a közvetlen ESP32-C6 bekötéshez a 3,3 V-os kimenetet használd. A Stick gyártója a Stickhez önmagában 5 V-on legalább 400 mA-re képes tápegységet ajánl. A Stick 3,3 V-os lábán rendelkezésre álló tartalékáram és a kijelző teljes fényerős áramfelvétele nincs megadva. Az eBUS két vezetéke csak a Stick **eBUS** kapcsaira csatlakozik. [Stick tápellátás és csatlakozók](https://adapter.ebusd.eu/v5-c6/stick.en.html) · [Waveshare ESP32 bekötési példa](https://docs.waveshare.com/1.85inch_Touch_LCD_Module/User-Guide-ESP32)

**KAmod ProtoSupply használatakor** a modul USB-C bemenetére 5 V-os, legalább 2 A-es tápegység kerüljön. A **J1 = 3,3 V** állásban a **V1/J4 (+, GND)** táplálja a kijelzőt. A **J5 = 5 V** állásban a **V2/J7 (+, GND)** adhat tápot a Sticknek, például vezetékezhető USB-A aljzaton és USB-A–USB-C kábelen keresztül. Az USB-C a ProtoSupply bemenete, a két kimenete tüskesor. A V1 ág folyamatos határa 300 mA. Az első bekapcsoláskor ellenőrizd a polaritást és a két feszültséget, majd teljes fényerőn mérd meg a 3,3 V-os ág áramát és feszültségét a kijelzőnél. [KAmod ProtoSupply kiosztás és terhelhetőség](https://wiki.kamamilabs.com/index.php?title=KAmod_ProtoSupply)

Az alábbi számozás a kijelző **P1, 15 pólusú, 1,25 mm osztású GH** csatlakozójára vonatkozik. A Kamami csomagjában benne van a 15 pólusú GH-kábel. A kábel ereit a panel lábszámozása alapján azonosítsd. A Stick oszlopában a **2/4** jelölés a **2-es tüskesor 4-es lábát** jelenti. A két panel közötti vezetékek legyenek rövidek a közös dobozban. [A Kamami csomag tartalma](https://kamami.pl/en/tftips-displays/1210155-1-85inch-touch-lcd-display-module-360-360-resolution-262k-color-qspi-and-i2c-communication-bui.html)

| Kijelző P1 láb | Jel | Hová kösd |
| ---: | --- | --- |
| 1 | VCC | Külső stabilizált **3,3 V** |
| 2 | GND | A tápegység és a Stick közös, USB-oldali GND-je |
| 3 | LCD_IO0 | Stick **GPIO4**, **2/4** |
| 4 | LCD_IO1 | Stick **GPIO3**, **1/1** |
| 5 | LCD_IO2 | Stick **GPIO2**, **1/2** |
| 6 | LCD_IO3 | Stick **GPIO7**, **2/1** |
| 7 | LCD_SCLK | Stick **GPIO5**, **2/3** |
| 8 | LCD_CS | Stick **GPIO6**, **2/2** |
| 9 | LCD_TE | Szabadon marad |
| 10 | Reset | Szabadon marad |
| 11 | LCD_BL | Stick **GPIO1**, aktív magas PWM. A nyákverziótól függően az **1/3** vagy az **1/4** tüskén található. |
| 12, 13 | TP_SDA, TP_SCL | Szabadon marad |
| 14 | Reset | Szabadon marad |
| 15 | TP_INT | Szabadon marad |

**Az IO1 azonosítása a Sticken.** Ha még a gyári firmware fut, az adapter saját webfelületén, a **Pins** fülön ellenőrizd és jegyezd fel az **IO1** helyét a firmware cseréje előtt. Az egyik nyákváltozaton az 1/3 az IO1 és az 1/4 a 3,3 V, a másikon az 1/3 a GND és az 1/4 az IO1. [Stick gyártói lábkiosztás](https://adapter.ebusd.eu/v5-c6/stick.en.html#io) · [Gyári webfelület, Pins fül](https://adapter.ebusd.eu/v5-c6/easi.en.html#web)

**Háttérvilágítás bekötése.** Átkötéskor áramtalanítsd a két panelt, bontsd a P1/11 korábbi fix 3,3 V-os összekötését, majd a P1/11-et kizárólag az IO1-re kösd. A külső stabilizált 3,3 V továbbra is a P1/1-re kerül, közös GND-vel. A GPIO 5 kHz-es, 8 bites PWM-jellel vezérli a modul Q2 tranzisztorát. A háttérvilágítás áramát a panel tápja adja. [Waveshare kapcsolási rajz, P1 és Q2](https://github.com/waveshareteam/1.85inch-Touch-LCD-Module/blob/e4d634559c16aa44c878889d9eedc9f5469542f9/schematic/1.85inch%20Touch%20LCD%20Module.pdf)

A gyártói táblázat P1/10-re LCD_RST, P1/14-re TP_RST jelet ír. A P1 kapcsolási rajzán ez a két jel fordítva szerepel. A gyári GH-példa mindkét resetvezetéket szabadon hagyja. A firmware az LCD-t QSPI-paranccsal állítja alaphelyzetbe. A hat QSPI-jel, a VCC, a GND és a BL kiosztása a két forrásban egyezik. A kijelző külső 3,3 V-os tápját ne kösd össze a Stick saját 3,3 V-os táppontjával. A két panelt együtt helyezd feszültség alá. [Waveshare P1 lábtáblázat](https://docs.waveshare.com/1.85inch_Touch_LCD_Module#interface-description) · [Gyári GH-példa](https://docs.waveshare.com/1.85inch_Touch_LCD_Module/User-Guide-ESP32)

### Engedélyezés és működés

1. Állítsd be a Stick Wi-Fi-kapcsolatát, és az otthoni hálózatról jelentkezz be a webes kezelőfelületére. A W5500 és a kijelző ugyanazt a hat GPIO-t használja. Egyszerre egy modul csatlakozhat.
2. A **Helyi kijelző** részen kapcsold be a **Waveshare 35079 körkijelző engedélyezése** kapcsolót, majd mentsd. A módosítás újraindítja a Sticket. Kijelzős módban az Ethernet-keresés is szünetel.
3. Áramtalanítva végezd el a bekötést. A következő indítás után a weboldal jelzi a kijelző üzemállapotát vagy az indítási hiba okát. Hibás bekötés javítása után indítsd újra a Sticket.
4. A **Helyi kijelző → Fényerő** csúszkán válassz 0–100% közötti értéket, majd mentsd. A fényerő az aktív kijelzőn azonnal változik, és újraindítás után is megmarad. Az alapérték 100%. A csúszka 0%-os állása csak a világítást veszi le. Ha a rajzolást és a kijelző saját lekérdezéseit is szüneteltetni szeretnéd, használd a **Kijelző aktív** párosítást.

| A webes engedélyezés és a „Kijelző aktív” párosítás állapota | A kijelző működése |
| --- | --- |
| A webes engedélyezés ki van kapcsolva | A firmware kihagyja az LCD és a PWM inicializálását, a képpuffer foglalását és a kijelző saját eBUS-lekérdezéseit. |
| Engedélyezve, a „Kijelző aktív” mező üres | A kijelző folyamatosan aktív a beállított fényerőn, Miniserver nélkül is. |
| Engedélyezve, a párosított jel **0** | A háttérfény 0%-ra vált, a panel kikapcsolja a képet. A rajzolás és a kizárólag kijelzéshez szükséges kazánlekérdezések szünetelnek. A többi párosítás és a kézi kazánolvasás tovább működik. |
| Engedélyezve, a párosított jel **1** | Folytatódik a helyi adatgyűjtés. Az adapter azonnal új képet rajzol az elérhető adatokból, majd visszaáll a mentett fényerőre. |

A **Kijelző aktív** (`display_active`) mezőbe a Loxone kapcsoló vagy jelenlétjel **digitális állapotának UUID-jét** add meg. Induláskor az első érvényes 0 vagy 1 vételéig a kijelző aktív. Kapcsolatvesztéskor az utolsó állapot marad érvényben, újracsatlakozáskor pedig már az első érvényes érték érvényesül.

A kijelző **öt másodpercenként** veszi át a legutóbbi érvényes méréseket. A változó számok, ikonok és ívszegmensek helyét rajzolja újra, teljes képet az első megjelenítéskor, felébresztéskor és háttérváltáskor küld. A képet legfeljebb négy soros részletekben továbbítja. A grafika flashben van, a pixelpuffer 2880 bájt. A kijelző és a Loxone osztozik a kazán mérésein. A kazánparancsok elsőbbséget kapnak, firmware-frissítés közben a kijelző saját lekérdezései és a rajzolás szünetelnek.

Felül az **eBUS** pont akkor zöld, ha az adapter azonosította az FGB-28-at és van friss kazánválasz. Húsz másodperc válaszhiány után a következő képernyőfrissítéskor pirosra vált, a régi mérések helyén vonás jelenik meg. Alul a **Zolee Loxone - eBus** név alatt a **Loxone** pont a hitelesített Miniserver-kapcsolatot mutatja. Mindkét jelző független. Az **E1** zárt érintkezője fűtési igényt jelez. A forró radiátor akkor jelenik meg, amikor a kazán fűtési üzemállapotot jelent. A körív a mért égőmoduláció 0–100%-os skálája.

**Kijelző Loxone nélkül.** A Miniserver vagy a Wi-Fi kiesésekor az aktív kijelző tovább követi a kazánt. Ha a kazánvíz eközben felmelegszik, az új hőmérséklet ugyanúgy megjelenik. Ehhez egyetlen Loxone UUID-t sem kell kitölteni. A kijelző saját, csak olvasási listáján 16 adatpont szerepel.

| Mit használ a kijelző? | Kazánadatpontok |
| --- | --- |
| Program, aktuális feladat, E1 | `program`, `operating`, `thermostat` |
| Fűtési és tárolóhőmérséklet, célértékek | `flow`, `flow_target`, `return`, `dhw`, `dhw_set` |
| Külső hőmérséklet, füstgáz, nyomás | `outdoor`, `flue`, `pressure` |
| Láng, égőteljesítmény, égőhiba | `flame`, `modulation`, `burner_fault` |
| Szivattyú működése és fordulatszáma | `pump`, `pump_speed` |

Az öt másodperc a **képernyő** ellenőrzési időköze. A firmware az érvényes passzív buszválaszokat is felhasználja, saját kérésből ugyanazt a regisztert leghamarabb 15 másodperc után olvassa újra. Így a kijelző bekapcsolása egy már párosított értékhez sem indít második lekérdezéssorozatot.

### Látványtervek a kijelző saját felbontásában

![A hat képernyő a fűtés, HMV-készítés, várakozás, készenlét, E1 fűtésigény és eBUS-kapcsolatvesztés mintaértékeivel](assets/display/attekintes.png)

| Fűtés és HMV | Várakozás és készenlét | Kapcsolat és fűtési igény |
| --- | --- | --- |
| [Aktív fűtés](assets/display/01-futes.png) | [Szunyókáló kazán](assets/display/03-szunyokalo-kazan.png) | [Zárt E1, indulásra vár](assets/display/05-hoigeny-erkezett.png) |
| [HMV-készítés](assets/display/02-hmv-keszites.png) | [Kikapcsolva](assets/display/04-kikapcsolva.png) | [Megszakadt eBUS, élő Loxone](assets/display/06-ebus-megszakadt.png) |

A hat 360 × 360 képet a firmware renderelőjével pixelenként egyező RGB565 referenciához ellenőrizzük. A bekötést a gyártói dokumentáció alapján ellenőriztük. A közös tápos indítás, a háttérvilágítás árama és az élő kazánnal működő teljes összeállítás helyszíni próbája még hátravan.

## Kazánkompatibilitás

A Stick több gyártó eBUS-os készülékével képes adatot cserélni. A hőmérsékletek, üzemmódok és írási parancsok értelmezése viszont kazánprofilt igényel. Ez a firmware egyetlen beépített profilt tartalmaz. A készüléket a `0x08` buszcímen keresi, ellenőrzi a WOLF gyártóazonosítót (`0x41`), az FGB családazonosítót (`0x26`) és a 28 kW-os változatot (H12 = 1 vagy 2). [A Stick leírása](https://adapter.ebusd.eu/v5-c6/stick.en.html) · [A firmware kazánprofilja](firmware/boiler.cpp)

| Kazán vagy rendszer | Mire használható a jelenlegi kiadás? |
| --- | --- |
| **WOLF FGB-28, külön HMV-tárolóval, saját kezelőpanellel** | Erre készült a 30 adatpont és a három vezérlés. A közvetlen előremenő célértékhez H54 = 0, a tárolócélhoz H51 = 3 szükséges. A helyszíni próba még hátravan. |
| **WOLF FGB-24 és FGB-35, külön tárolóval** | Ezekre lehet a legkönnyebben kiterjeszteni a profilt. A mostani kiadás az eltérő H12-kód miatt mind a rendszeres olvasást, mind a vezérlést leállítja. A bővítéshez típusonként ellenőrizni kell a regisztereket és a beállítási határokat. |
| **WOLF FGB-K-24/-28/-35, kombi kivitel** | Az FGB-K-28 átjuthat a 28 kW-os azonosításon. A kombi melegvíz-készítés (H51 = 1 vagy 2) eltér a tárolótöltéstől, ezért a firmware ilyenkor elutasítja a `dhw_set` írását. A kombi fűtési és üzemmódparancsokat sem ellenőriztük készüléken. A 24 és 35 kW-os kombiknál a teljesítményváltozat is kívül esik a profilon. |
| **Más WOLF család (pl. CGB-2), más eBUS-os kazán (pl. eBUS-os Vaillant)** | A Stick és a Loxone-kapcsolat újrahasználható. A kazánhoz külön azonosítás, adatponttérkép és ellenőrzött írási parancsok kellenek. A webfelületen ehhez jelenleg nincs választható profil. |

A BM-2 szabályozós és a többkazános kaszkádrendszerek együttműködését külön kell vizsgálni. A kizárólag OpenTherm-, EMS- vagy relébemenetes kazánokhoz más hardverillesztés szükséges. [WOLF FGB és FGB-K típusok](https://www.wolf.eu/en-de/professional/heating-products/gas-boilers/gas-condensing-boiler-fgb-k) · [WOLF szerelési útmutató, H51 és H12](https://wolf-hu.eu/wp-content/uploads/szerelesi_utasitasok/fali-kazanok/FGB-%28K%29%20szerel%C3%A9si%20utas%C3%ADt%C3%A1s_3066488_202003.pdf#page=34) · [Készüléktípusonkénti üzenetleírások az ebusd-ben](https://github.com/john30/ebusd-configuration#scan-mechanism)

## Üzemmódok

A **`program`** adatpont a kazán előlapján választható három programot kezeli. A Loxone oldalán numerikus választót használj az alábbi egész értékekkel. Visszajelzésként az adapter ugyanazt a kódot adja a kazánról kiolvasott programhoz.

| Loxone-érték | Előlapi program | Helyiségfűtés | HMV-tároló fűtése |
| ---: | --- | --- | --- |
| **1** | Készenlét | Kikapcsolva, a kazán fagyvédelme aktív | Kikapcsolva |
| **3** | Téli üzem | Fűtési igény esetén engedélyezett | Engedélyezett |
| **5** | Nyári üzem | Kikapcsolva | Engedélyezett |

A `program` a kezelő által választott programot mutatja. Az égő és a szivattyú pillanatnyi működését külön adatpontokon tudod megfigyelni. [WOLF FGB-(K) szerelési útmutató, 28. és 30. oldal](https://wolf-hu.eu/wp-content/uploads/szerelesi_utasitasok/fali-kazanok/FGB-%28K%29%20szerel%C3%A9si%20utas%C3%ADt%C3%A1s_3066488_202003.pdf#page=28) · [Az FGB programválasztó kódjai a modellleírásban](https://github.com/zivillian/ism7mqtt/blob/79918120c53bd6d4e092af227263dbb3367d64d4/src/ism7mqtt/Resources/parameter.xml#L20373-L20382)

**Áttérés a korábbi 0/1 kapcsolóról.** A meglévő `enabled` parancsnál a **0 készenlétet**, az **1 téli üzemet** kér. Visszajelzésként készenlétben 0-t, nyári és téli üzemben 1-et ad. A két mezőben az **1 mást jelent**. Háromállású vezérléshez töröld az `enabled` parancs-UUID-ját, a numerikus választó állapot-UUID-ját írd a `program` sorába, majd mentsd a beállításokat. Mindkét visszajelzés használható, az üzemmódváltáshoz egy parancsforrás rendelhető.

## Hőmérsékleti célértékek

| Parancs | Loxone-érték | A kazánoldali írás feltétele |
| --- | --- | --- |
| `flow_set` | Előremenő fűtővíz, egész °C | H54 = 0. A megadott érték 20–90 °C közé, **és** a kazánról olvasott alsó és felső határ közé esik. |
| `dhw_set` | HMV-tároló, egész °C | A kazán tárolós HMV-készítésre van állítva. A cél legalább 30 °C, legfeljebb 80 °C, és belefér a kazán saját felső határába. |

Aktív időjárásfüggő görbe mellett a kazán a külső érzékelő alapján számítja a célértéket. Ha ezt a Loxone veszi át, a **H54 fűtési görbét a kazánon kell 0-ra állítani**. Az adapter írás előtt ellenőrzi a H54-et, és aktív görbénél jelzi az elutasítást. Az E1 kontaktus közben tovább használható a fűtésigény jelzésére. A célértéket a `flow_set`, az aktuális mért vízhőmérsékletet a `flow` ponton követheted. [WOLF FGB-(K) szerelési útmutató, 41. oldal](https://wolf-hu.eu/wp-content/uploads/szerelesi_utasitasok/fali-kazanok/FGB-%28K%29%20szerel%C3%A9si%20utas%C3%ADt%C3%A1s_3066488_202003.pdf#page=41)

## Első telepítés

**1. Gyári mentés és USB-s telepítés.** A kiadásból töltsd le a `zolee-ebus-c6-factory.bin` fájlt. Tartsd lenyomva a Stick gombját az USB-csatlakoztatás közben a letöltési módhoz. Az alábbi Windows-példa az esptool 5 szintaxisát használja. A `COM5` helyére a Stick portját írd. Az első parancs menti az adott példány teljes gyári flashét. A második felülírja a flasht az új partíciókiosztással és a firmware-rel. A mentést őrizd meg. Az írás után indítsd újra a Sticket. [Telepítőkép](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest/download/zolee-ebus-c6-factory.bin) · [Hardver, ábra és lábkiosztás](https://adapter.ebusd.eu/v5-c6/stick.en.html)

```powershell
esptool --chip esp32c6 --port COM5 read-flash 0x0 0x400000 original-stick-c6.bin
esptool --chip esp32c6 --port COM5 write-flash 0x0 zolee-ebus-c6-factory.bin
```

**2. Hálózati csatlakozás.** Kijelzős módban a Stick Wi-Fi-t használ.

| Indításkor | Teendő |
| --- | --- |
| Van élő Ethernet-kapcsolat | A Stick DHCP-címet kér és kikapcsolja a Wi-Fi-rádiót. A router klienslistájában keresd a `zolee-ebus` nevet vagy az új Ethernet-eszköz IP-címét. Nyisd meg a `http://<adapter-ip>/` címet. |
| Nincs Ethernet és nincs mentett Wi-Fi | Csatlakozz a Stick nyílt `Zolee-eBUS-XXXXXX` hálózatához. A felugró oldalon válaszd ki az otthoni SSID-t és add meg a jelszavát. Ha a telefon nem nyit ablakot, írd be a `http://192.168.4.1/` címet. |

A beállítóhálózaton a Wi-Fi-párosítás érhető el. Az első párosítás nyílt rádiókapcsolaton, HTTP-vel történik. Sikeres csatlakozás és IP-cím megszerzése után a Stick ment, újraindul, és már az otthoni hálózatról érhető el.

**3. Adminisztrátori belépés.** Nyisd meg a Stick USB-soros konzolját 115200 baud sebességgel. Az induláskor megjelenő kódot az első adminjelszó megadásáig a `pair` parancs és az Enter újra kiírja. Az otthoni hálózaton nyisd meg a helyi webfelületet, add meg a párosítási kódot, és hozz létre saját adminjelszót. A kezelőfelület HTTP-n érhető el, ezért megbízható hálózatról használd.

## Loxone-párosítás

1. A webfelületen add meg a helyi Miniserver gépnevét és WSS-portját (alapértelmezésben 443). Olyan nevet használj, amely helyi IPv4-címre oldódik, és szerepel a Miniserver tanúsítványában.
2. Add meg a megfelelő PEM bizalmi tanúsítványt és egy Loxone-felhasználót, amely hozzáfér az érintett vezérlőkhöz. A tanúsítvány érvényességi idejének ellenőrzéséhez az adapter megvárja az időszinkront. [Loxone Miniserver API v17](https://www.loxone.com/enen/wp-content/uploads/sites/3/2026/04/1700_Communicating-with-the-Miniserver.pdf)
3. Add meg a használni kívánt UUID-ket. A Miniserver projektjéhez tartozó `LoxAPP3.json` fájlt a böngészőben is megnyithatod és név szerint választhatsz. A fájl helyben marad, az adapterre csak a kiválasztott UUID-k kerülnek. Mentés után az adapter újraindul.

| Adatirány | Loxone-oldali végpont | Példa |
| --- | --- | --- |
| Kazán → Loxone | Virtuális bemenet műveleti UUID-ja (`uuidAction`) | A `flow` értéke a mért előremenő hőmérséklet bemenetére kerül. |
| Loxone → kazán | A forráselem numerikus állapotának UUID-ja (`states`) | A háromállású választó `3 → 5` változása nyári üzemre állítja a kazánt. |
| Loxone → kijelző | A „Kijelző aktív” sorhoz megadott digitális állapot UUID-ja (`states`) | Egy jelenlétjel 1-re ébreszti, 0-ra kikapcsolja a kijelzőt. |

Az üres mező kikapcsolja az adott irányt. A parancshoz és a visszajelzéshez külön Loxone-pontot használj. A kazánparancsoknál újracsatlakozáskor az első érték lesz a változásfigyelés alapja. A következő változás indít kazánparancsot. A leszakadás idején bekövetkezett változások kimaradnak, a kazán utoljára elfogadott beállítása pedig érvényben marad.

### Adapter-életjel a Loxone-ban

Az **Adapter üzemideje** (`uptime`) sorhoz rendelj numerikus virtuális bemenetet, perc mértékegységgel. Az érték az indítás óta eltelt egész percek száma. Kapcsolódás után megérkezik az aktuális érték, majd percenként változik. Újraindításkor nulláról kezdődik. A párosítás önmagában nem indít eBUS-forgalmat. Ha például három percig nincs értékváltozás, a Loxone jelezhet adapter- vagy kapcsolathibát. Az életjel az adapter és a Miniserver kapcsolatát mutatja, a kazán elérhetőségét külön kazán-visszajelzéssel követheted.

### Mikor kérdez az adapter a kazántól?

Az alábbi táblázat a kikapcsolt kijelzőre vonatkozik. Aktív és azonosított kijelzőnél az adapter a helyben megjelenített értékeket párosítás és Miniserver-kapcsolat nélkül is olvassa. Ugyanazon regiszter egyetlen válasza a kijelzőt és a Loxone-visszajelzést is frissíti.

| Loxone-párosítás | Az adapter által indított eBUS-forgalom |
| --- | --- |
| Nincs párosítás, vagy megszakadt a Miniserver-kapcsolat | Az automatikus kazánlekérdezések szünetelnek. A webfelületen ilyenkor is indítható egyszeri kézi olvasás. |
| Csak visszajelzés, például a mért előremenő (`flow`) | A készülék azonosítása után a párosított méréseket frissíti. Ha csak a `flow` van bekötve, a nyomást, a tárolóhőmérsékletet és a többi értéket nem kérdezi. Aktív visszajelzésnél percenként ellenőrzi a készülékazonosítót és a teljesítményváltozatot. |
| Csak parancs, például a tároló célértéke (`dhw_set`) | Két parancs között nincs rendszeres lekérdezés. Loxone-értékváltozáskor az adapter azonosítja a kazánt, ellenőrzi az adott parancs feltételeit és a jelenlegi értéket. Csak eltéréskor ír, majd visszaolvassa az eredményt. |
| Visszajelzés és parancs együtt | A visszajelzésre párosított pontokat rendszeresen olvassa. A csak parancsokhoz szükséges ellenőrzéseket a parancs végrehajtásakor végzi el. |

Az automatikus frissítés ugyanazt a mérést leghamarabb 15 másodperc után kéri újra. Ha más buszrésztvevő időközben lekérte az értéket, a válaszából frissíti a párosított pontot. A webes állapotoldal megnyitása a tárolt mintákat jeleníti meg. A buszon egyszerre egy saját kérés lehet folyamatban. Írásnál hiányzó nyugta esetén is a visszaolvasás alapján dönt az adapter, és az állapotoldalon jelzi az eredményt.

### Kézi kiolvasás párosítás előtt

Nyisd meg a helyi adminoldalon a **Kazán és Loxone közötti értékpárok** részt, és nyomd meg a **Kazán olvasása** gombot. Ehhez elegendő, hogy az adapter elérje a kazánt, a Miniserver beállításai és az UUID-k üresen maradhatnak. Az adapter azonosítja a készüléket, majd sorban kiolvassa a 30 adatpontot. Az azonos regiszterből származó értékekhez egyetlen buszkérés elég. Ilyen például a háromállású `program` és a korábbi `enabled` visszajelzés.

Az eredmények a megfelelő párosítási sorok mellett jelennek meg. A felület megkülönbözteti az **élő** visszajelzést és a **kézi olvasáskor** rögzített értéket. A hiányzó vagy hibás válasz külön jelzést kap, így például egy elérhetetlen nyomásérték nem keverhető össze a 0 barral. A kézi olvasás csak lekérdezéseket indít. Egy következő olvasás lecseréli az előző kézi eredményt, újraindításkor pedig a kézi eredmények törlődnek.

A folyamatjelző mutatja, hány adatpontot dolgozott fel az adapter. Válaszoló kazánnal, egyéb forgalom nélkül a 27 különböző adatregiszter kiolvasása körülbelül fél perc. Egy újabb kattintás a folyamatban lévő olvasáshoz csatlakozik. Közben a Loxone-vezérlés elsőbbséget kap. Három perc elteltével vagy firmware-frissítés indulásakor a kiolvasás leáll, az addig megkapott eredmények megmaradnak a RAM-ban az újraindításig vagy a következő olvasásig.

### A 30 párosítható kazánadatpont

| Csoport | Adatpontok |
| --- | --- |
| Programválasztás | `program` (1/3/5), `enabled` (korábbi 0/1 kapcsoló) |
| Fűtővíz | `flow_set` (beállított érték), `flow_target` (kazán aktuális célértéke), `flow` (mért előremenő), `return` (visszatérő) |
| Fűtési görbe és határok | `outdoor` (külső hőmérséklet), `curve` (jelleggörbe), `curve_adjust` (korrekció), `flow_min`, `flow_max` |
| HMV | `dhw_set` (tároló beállítása), `dhw_target` (kazán aktuális HMV-célértéke), `dhw` (mért hőmérséklet), `dhw_max`, `dhw_config` |
| Kazán és égő | `operating` (kazán pillanatnyi üzemállapota), `burner_status`, `burner_fault` (égőhibajelzés), `flame`, `modulation`, `flue` (füstgázhőmérséklet), `burner_hours` |
| Vízoldal és kapcsolójelek | `pressure` (rendszernyomás), `pump`, `pump_speed`, `valve_dhw`, `thermostat`, `limiter_ok` |
| Készülékadat | `firmware` (a kazán szoftververziója) |

A Loxone-ba a visszajelzéshez párosított pontok érvényes, friss értékei kerülnek. A regiszterszámok, egységek és átváltások a [kazánprofilban](firmware/boiler.cpp) találhatók.

### Mit érdemes bekötni a Loxone-ba?

A külön tárolós, E1 kontaktussal vezérelt FGB-28-nál három önálló beállítást ír a firmware: `flow_set`, `dhw_set` és `program`. A korábbi `enabled` kapcsoló ugyanazt a kazánprogramot állítja. A többi párosítás mérést, állapotot vagy beállítási határt ad vissza.

| Mire vagy kíváncsi? | Mit használj a Loxone-ban? |
| --- | --- |
| Fűtést kér a ház, és tényleg fűt a kazán? | A `thermostat` mutatja az E1 termosztát állapotát. Az `operating = 10` fűtési üzemet jelez. A `flame` és a `modulation` az égő tényleges működését mutatja. |
| Éppen a HMV-tárolót fűti a kazán? | Az `operating = 7` HMV-készítést jelez. A `dhw` a mért tárolóhőmérséklet, a `dhw_set` a beállított cél. A `valve_dhw` a váltószelep helyzetéről ad külön visszajelzést. |
| Mekkora a fűtővíz hőmérséklet-különbsége? | A Loxone-ban számold ki a `flow − return` különbséget. Mellette a `pump` és a `pump_speed` mutatja, hogy jár-e a kazánköri szivattyú, és milyen fordulatszázalékon. |
| Milyen jelből készülhet riasztás? | A `pressure` a mért rendszernyomást adja barban. A `burner_fault` bináris égőhibajel. Az előlapon megjelenő konkrét Wolf-hibaszámhoz nincs párosítható adatpont. |

A szivattyút és a váltószelepet a kazán saját szabályozója működteti. A H15 tárolóhiszterézis (mekkora lehűlés után indul újra a tárolófűtés) és a H07 szivattyú-utánfutás szerelői beállítások. Ezekhez a firmware nem ad olvasási vagy írási pontot. [WOLF szerelési útmutató, H07 és H15](https://wolf-hu.eu/wp-content/uploads/szerelesi_utasitasok/fali-kazanok/FGB-%28K%29%20szerel%C3%A9si%20utas%C3%ADt%C3%A1s_3066488_202003.pdf#page=35) · [FGB üzemállapotkódok](https://github.com/vgropp/wolf-registers/blob/68af44fe2461fbe35739d321dfd650cb227c189d/HISTORY.md)

## Hálózat és idő

- **Címzés.** A webfelületen DHCP vagy fix IPv4-cím, maszk, átjáró és DNS adható meg. A címbeállítás a LAN-ra és a Wi-Fi kliensre egyaránt vonatkozik. Mentés után az új címen nyitható meg az oldal.
- **Újracsatlakozás.** Ethernet-modulos kivitelnél kábelkihúzáskor az adapter mentett Wi-Fi esetén arra vált, a LAN visszatérésekor ismét a kábelt használja. A mentett Wi-Fi kapcsolatot 15 másodpercenként próbálja újra. Egy korábban élő LAN-kapcsolat megszakadása önmagában nem nyit nyilvános beállítóhálózatot.
- **Pontos idő.** A DHCP 42-es opciójában érkezett NTP-kiszolgáló az első. Ennek hiányában az adapter a kézzel megadott NTP-címet választja. Ha egyik sincs és a nyilvános tartalék engedélyezett, a `pool.ntp.org` szolgáltatót keresi. Fix IP-nél például a helyi NAS NTP-címe adható meg.
- **Teljesen helyi üzem.** Állíts be helyi NTP-kiszolgálót, kapcsold ki a nyilvános NTP-tartalékot és az éjféli firmware-frissítést. A webfelület összes állománya az adapter flashmemóriájában van. A firmware működéséhez nem kell MQTT, felhőből letöltött buszleírás vagy interneten keresztül elért Miniserver.

### Folyamatos üzem és memória

Az adapter adatpontonként az utolsó élő mintának és a legutóbbi kézi kiolvasás eredményének tart fenn helyet a RAM-ban. A méréseket nem naplózza a flashbe. A passzívan megfigyelt eBUS-üzenetek nyolc férőhelyes körpufferbe kerülnek. A Loxone értékváltozásait a firmware 24 bájtos rekordokban dolgozza fel, az OTA-képet pedig darabokban írja a flashbe. A hálózati kapcsolatoknak és a webes kéréseknek futás közben további, átmeneti memória kell.

Az adapter önállóan újracsatlakozik hálózati vagy Miniserver-kiesés után. Napi ütemezett újraindítás nincs. Az ESP32-C6 megszakításfigyelő watchdogja kezelhet tartósan blokkolt megszakítást. A feladatfigyelő watchdog az indulás után a teljes főciklust figyeli. Ha két percig egyetlen kör sem ér véget, újraindítja az adaptert. A hálózatra vagy eBUS-válaszra váró, működő főciklus továbbra is visszajelez. A hosszú távú stabilitás ellenőrzéséhez a tényleges összeállításon tartós próba szükséges, ismételt hálózatvesztéssel, újracsatlakozással és kézi kiolvasással. [ESP-IDF watchdogok](https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32c6/api-reference/system/wdts.html)

## Kiadás és frissítés

A `main` ágra kerülő módosításból a GitHub Actions sikeres tesztek és fordítás után továbbra is GitHub-kiadást készít. A Zolee.hu tükre ugyanazokat a kiadási fájlokat teszi elérhetővé. A [stabil frissítési jegyzékben](https://zolee.hu/firmware/ebus-loxone-adapter/stable.json) a fájlnévhez tartozó `browser_download_url` a verzióhoz rögzített cím. A frissítéshez válaszd a telepítés módjának megfelelő fájlt; az alábbi GitHub-linkek a repóhoz hozzáférők számára megmaradnak.

| Felhasználás | Kiadási fájl |
| --- | --- |
| Első telepítés USB-n, teljes flashkép | [zolee-ebus-c6-factory.bin](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest/download/zolee-ebus-c6-factory.bin) |
| Már telepített adapter kézi frissítése a webes **Firmware-frissítés** panelen | [zolee-ebus-c6.ota](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest/download/zolee-ebus-c6.ota) |
| A letöltött fájlok SHA-256 ellenőrzőösszegei | [SHA256SUMS](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest/download/SHA256SUMS) |

Az engedélyezett automatikus frissítő budapesti idő szerint éjfélkor a zolee.hu stabil jegyzékét ellenőrzi. Átmeneti hibánál az éjfél utáni órában újrapróbálkozik. Ha a jegyzék még nincs fenn vagy átmenetileg elérhetetlen, a nyilvánosan hozzáférhető régi GitHub-kiadás az átmeneti tartalék. Hibás jegyzék, eltérő csomag vagy ellenőrzőösszeg esetén nincs ilyen visszaesés. Az újabb firmware a másik alkalmazáspartícióra kerül. Az aktiválás előtt az adapter a közzétett csomag méretét és SHA-256 összegét, a célhardvert, a verziót, a firmware-ellenőrzőösszeget és az ESP-képet is ellenőrzi. Az új program 30 másodperc futás és a beállítástár elérhetőségének ellenőrzése után igazolja vissza az indítást. Az automatikus letöltést a készülék TLS-tanúsítvány-ellenőrzéssel hitelesíti. A csomaghoz külön kiadói aláírás nem tartozik. A kézi `.ota` feltöltés változatlanul működik.

**Átállás már telepített eszközön.** A régi firmware csak a GitHubot ismeri. A repó elérhetőségének megváltoztatása előtt telepítsd az új címet ismerő átmeneti kiadást, és ellenőrizd a frissítést a zolee.hu-ról tényleges ESP32-C6 Sticken. Ha a GitHub már nem érhető el a régi készülékről, töltsd fel ugyanazt a kiadást kézzel. Csak az új firmware vált át magától a zolee.hu-ra. Az eszközbe nem kerül GitHub-token.

**Kiadási és forráscsomagok.** A `zolee-ebus-c6-source.tar.gz` a kiadáshoz tartozó pontos projektforrást és buildszkripteket tartalmazza; az `ebus-c6-source.tar.gz` a fordításkor használt, módosított eBUS-könyvtár, a `THIRD_PARTY_NOTICES.txt` a függőségek tájékoztatója. A firmware GPL-3.0-or-later licencű. A GitHub-repó láthatósága nem helyettesíti a megfelelő forrás és a licenctájékoztatók biztosítását a binárisok terjesztésekor; ezeket az azonos verzióhoz tartozó fájlokkal együtt kell elérhetővé tenni. A licenc nem változott.

Az azonnali tükrözési kéréshez opcionális `ZOLEE_OTA_DISPATCH_TOKEN` GitHub Actions titok használható egy ZoleeHU repóra korlátozott, `Actions: write` jogosultságú hitelesítővel. Az eBUS-munkafolyamat csak a tükrözési munkafolyamatot hívja. Ha nincs beállítva, a ZoleeHU időzített szinkronja veszi át a sikeres kiadást. A webtárhely belépési adatai nem kerülnek ebbe a repóba vagy a készülékbe.

## Hibakeresés

| Amit tapasztalsz | Mit ellenőrizz? |
| --- | --- |
| A telefon a Stick hálózatán van, a beállítóoldal mégsem nyílt meg magától. | Nyisd meg kézzel a `http://192.168.4.1/` címet. Sikeres Wi-Fi-beállítás után az otthoni hálózatra csatlakozz vissza. |
| Az elmentett fix IP vagy a megváltozott Wi-Fi-jelszó miatt az adapter elérhetetlen. | A fizikai USB-konzolon a `network-reset` parancs törli az IP-, Wi-Fi- és NTP-beállításokat, majd újraindítja a Sticket. A Loxone-párosítások és az adminjelszó megmaradnak. |
| A Miniserver-kapcsolat az időszinkronra vagy a tanúsítványra vár. | Ellenőrizd az NTP elérhetőségét, majd a helyi DNS-nevet, a WSS-portot és a beállított PEM tanúsítványt. |
| A célhőmérséklet változott a Loxone-ban, a kazánon mégsem. | Nézd meg az eBUS állapotát a webfelületen. Ellenőrizd a parancs állapot-UUID-ját, a megengedett hőmérsékletet és előremenő célértéknél a H54-et. Újracsatlakozás után a második, ténylegesen megváltozó érték ad parancsot. |
| A nyári üzem visszajelzése 1. | Az `enabled` bináris jel nyári és téli üzemben is 1. A háromállású kijelzéshez a `program` visszajelzését kapcsold egy numerikus virtuális bemenetre. |

## Fordítás és források

Arduino CLI 1.3.1, Arduino-ESP32 3.3.8, ArduinoJson 7.4.2, Git, Python 3 és Bash szükséges. A build rögzített commitból készíti elő az eBUS-könyvtárat. Ez a letöltés a fordítógépen történik.

```bash
index=https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index --additional-urls "$index"
arduino-cli core install esp32:esp32@3.3.8 --additional-urls "$index"
arduino-cli lib install ArduinoJson@7.4.2
bash scripts/build.sh build 1
```

A `build 1` példában az `1` a csomagba épített kiadásazonosító. Az OTA a telepítettnél nagyobb azonosítót fogad el. A tesztparancsokat a [CI munkafolyamat](.github/workflows/firmware.yml) tartalmazza.

- A gyári C6 firmware-repó a hardver dokumentációját és a változásnaplót közli. A saját firmware nyílt eBUS-könyvtárral és külön hálózati kóddal készült. [Gyári firmware](https://github.com/john30/ebusd-esp32) · [ebusd és protokollreferencia](https://github.com/john30/ebusd)
- Az eBUS-buszhozzáférés időzítése és a protokoll Roland Jax és a közreműködők munkájára épül. A C6-porthoz készült módosításokat és a szimulátoros tesztet a `scripts` könyvtár tartalmazza. [yuhu-/ebus](https://github.com/yuhu-/ebus/tree/1c9f4f929d6bfb6bd1b23877b4bfbcd5c76f9b75) · [C6-módosítások](scripts/ebus-c6.patch)
- A WOLF FGB adatpontok a DTID 250000 modellleírás és a nyilvános eBUS-mérések alapján készültek. Más kazánhoz külön ellenőrzött profil szükséges. [Modellleírások](https://github.com/zivillian/ism7mqtt/tree/79918120c53bd6d4e092af227263dbb3367d64d4/src/ism7mqtt/Resources) · [Wolf eBUS-mérések](https://github.com/john30/ebusd/discussions/779)
- A Miniserver közvetlen integrációjának mintája a [ZoleeEnergyFlowDisplay](https://github.com/ZoleeBB/ZoleeEnergyFlowDisplay/tree/6786e8428c42d28fe43ba0765eb3748c125ed645). A projekt saját forrásának licence [GPL-3.0-or-later](LICENSE).

## A fejlesztés támogatása

Ha használod az adaptert és támogatnád a fejlesztését, itt teheted meg. [Támogatás Ko-fi-n](https://ko-fi.com/E1H8299KGN) · [Támogatás Revoluton](https://revolut.me/zoleebb)
