# Zolee eBUS – Loxone adapter

![Zolee eBUS × Loxone – eBUS Adapter Stick C6 és Waveshare 35079 körkijelző a WOLF FGB-28 fűtési nézetével](assets/branding/readme-banner.jpg)

Az **eBUS Adapter Stick C6** Modbus TCP-szerverként teszi elérhetővé a **WOLF FGB-28** kazán adatait a helyi **Loxone Miniserver** számára. A Loxone beállíthatja a kazán előremenő hőmérsékletét, a használati melegvíz (HMV) tárolójának célhőmérsékletét és a kazán programját. A mért értékek és az állapotok visszajelzésként megjelenhetnek a Loxone-ban. A Stick önállóan működik, külön ebusd kiszolgáló nélkül.

[Legújabb kiadás](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest) · [Kazánkompatibilitás](#kazánkompatibilitás) · [Első telepítés](#első-telepítés) · [Opcionális körkijelző](#opcionális-körkijelző) · [Üzemmódok](#üzemmódok) · [Modbus TCP és sablon](#modbus-tcp-és-loxone-config) · [Hibakeresés](#hibakeresés)

| Az illesztés része | Támogatott összeállítás |
| --- | --- |
| Kazán | WOLF FGB-28 saját kezelőpanellel, BM-2 nélkül, külső hőmérséklet-érzékelővel, E1 termosztátkontaktussal és külön HMV-tárolóval |
| Adapter | ESP32-C6 alapú eBUS Adapter Stick C6, 4 MB flash, USB-C tápellátás |
| Hálózat | 2,4 GHz-es Wi-Fi. Kijelző nélkül az opcionális USR-ES1 / W5500 Ethernet-modul elsőbbséget élvez. |
| Kijelző | Opcionális Waveshare 35079, 1,85″, 360 × 360, közvetlen QSPI |
| Miniserver | Modbus TCP-kliens, helyi IPv4-hálózat, TCP 502 |

Fejlesztési ágról teszteléshez az adott commit sikeres **C6 firmware** futásának **c6-images** csomagját és ugyanarról az ágról az XML-sablont használd. A *Legújabb kiadás* hivatkozás a kiadott firmware-re mutat.

A C6-fordítás, a virtuális eBUS-on végzett próbák és a gazdagépes regressziós tesztek automatizáltak. A tényleges FGB-28, a Stick és a Miniserver együttes helyszíni ellenőrzése még hátravan. Első próbához a sablon **Előremenő hőmérséklet** érzékelőjét olvasd (FC04, 5-ös cím), és hasonlítsd össze a kazán előlapján látható értékkel. [Tesztek és fordítások](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/actions/workflows/firmware.yml)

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
4. A **Helyi kijelző → Fényerő** csúszkán válassz 0–100% közötti értéket, majd mentsd. A fényerő az aktív kijelzőn azonnal változik, és újraindítás után is megmarad. Az alapérték 100%. A csúszka 0%-os állása csak a világítást veszi le. Ha a rajzolást és a kijelző saját lekérdezéseit is szüneteltetni szeretnéd, használd a **Kijelző aktív** Modbus-vezérlést.

| A webes engedélyezés és a távoli vezérlés állapota | A kijelző működése |
| --- | --- |
| A webes engedélyezés ki van kapcsolva | A firmware kihagyja az LCD és a PWM inicializálását, a képpuffer foglalását és a kijelző saját eBUS-lekérdezéseit. |
| Engedélyezve, a távoli vezérlés ki van kapcsolva | A kijelző folyamatosan aktív a beállított fényerőn, Miniserver nélkül is. |
| Engedélyezve, a távoli jel **0** | A háttérfény 0%-ra vált, a panel kikapcsolja a képet. A rajzolás és a kizárólag kijelzéshez szükséges kazánlekérdezések szünetelnek. A Modbus-kiszolgálás és a kézi kazánolvasás tovább működik. |
| Engedélyezve, a távoli jel **1** | Folytatódik a helyi adatgyűjtés. Az adapter azonnal új képet rajzol az elérhető adatokból, majd visszaáll a mentett fényerőre. |

A Modbus-panelen engedélyezd a kijelző távoli vezérlését, ha a jelenlétjelet az **1004-es holding regiszterbe** szeretnéd írni. Alapesetben és induláskor a kijelző aktív. Kapcsolatvesztéskor az utolsó állapot marad érvényben.

A kijelző **öt másodpercenként** veszi át a legutóbbi érvényes méréseket. A változó számok, ikonok és ívszegmensek helyét rajzolja újra, teljes képet az első megjelenítéskor, felébresztéskor és háttérváltáskor küld. A képet legfeljebb négy soros részletekben továbbítja. A grafika flashben van, a pixelpuffer 2880 bájt. A kijelző és a Loxone osztozik a kazán mérésein. A kazánparancsok elsőbbséget kapnak, firmware-frissítés közben a kijelző saját lekérdezései és a rajzolás szünetelnek.

Felül az **eBUS** pont akkor zöld, ha az adapter azonosította az FGB-28-at és van friss kazánválasz. Húsz másodperc válaszhiány után a következő képernyőfrissítéskor pirosra vált, a régi mérések helyén vonás jelenik meg. Alul a **Zolee Loxone - eBus** név alatt a **Loxone** pont a Miniserver legutóbbi sikeres Modbus-forgalmát mutatja. Mindkét jelző független. Az **E1** zárt érintkezője fűtési igényt jelez. A forró radiátor akkor jelenik meg, amikor a kazán fűtési üzemállapotot jelent. A körív a mért égőmoduláció 0–100%-os skálája.

**Kijelző Loxone nélkül.** A Miniserver vagy a Wi-Fi kiesésekor az aktív kijelző tovább követi a kazánt. Ha a kazánvíz eközben felmelegszik, az új hőmérséklet ugyanúgy megjelenik. A kijelző saját, csak olvasási listáján 16 adatpont szerepel.

| Mit használ a kijelző? | Kazánadatpontok |
| --- | --- |
| Program, aktuális feladat, E1 | `program`, `operating`, `thermostat` |
| Fűtési és tárolóhőmérséklet, célértékek | `flow`, `flow_target`, `return`, `dhw`, `dhw_set` |
| Külső hőmérséklet, füstgáz, nyomás | `outdoor`, `flue`, `pressure` |
| Láng, égőteljesítmény, égőhiba | `flame`, `modulation`, `burner_fault` |
| Szivattyú működése és fordulatszáma | `pump`, `pump_speed` |

Az öt másodperc a **képernyő** ellenőrzési időköze. A firmware az érvényes passzív buszválaszokat is felhasználja, saját kérésből ugyanazt a regisztert leghamarabb 15 másodperc után olvassa újra. Így a kijelző bekapcsolása egy Modbuson olvasott értékhez sem indít második lekérdezéssorozatot.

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

**Áttérés a korábbi 0/1 kapcsolóról.** A meglévő `enabled` parancsnál a **0 készenlétet**, az **1 téli üzemet** kér. Visszajelzésként készenlétben 0-t, nyári és téli üzemben 1-et ad. A két mezőben az **1 mást jelent**. Háromállású vezérléshez az 1002-es, kétállásúhoz az 1003-as kimenetet használd.

## Hőmérsékleti célértékek

| Parancs | Loxone-érték | A kazánoldali írás feltétele |
| --- | --- | --- |
| `flow_set` | Előremenő fűtővíz, egész °C | H54 = 0. A megadott érték 20–90 °C közé, **és** a kazánról olvasott alsó és felső határ közé esik. |
| `dhw_set` | HMV-tároló, egész °C | A kazán tárolós HMV-készítésre van állítva. A cél legalább 30 °C, legfeljebb 80 °C, és belefér a kazán saját felső határába. |

Aktív időjárásfüggő görbe mellett a kazán a külső érzékelő alapján számítja a célértéket. Ha ezt a Loxone veszi át, a **H54 fűtési görbét a kazánon kell 0-ra állítani**. Az adapter írás előtt ellenőrzi a H54-et, és aktív görbénél jelzi az elutasítást. Az E1 kontaktus közben tovább használható a fűtésigény jelzésére. A célértéket a `flow_set`, az aktuális mért vízhőmérsékletet a `flow` ponton követheted. [WOLF FGB-(K) szerelési útmutató, 41. oldal](https://wolf-hu.eu/wp-content/uploads/szerelesi_utasitasok/fali-kazanok/FGB-%28K%29%20szerel%C3%A9si%20utas%C3%ADt%C3%A1s_3066488_202003.pdf#page=41)

## Első telepítés

**1. Gyári mentés és USB-s telepítés.** A kiadásból töltsd le a `zolee-ebus-c6-factory.bin` fájlt. Tartsd lenyomva a Stick gombját az USB-csatlakoztatás közben a letöltési módhoz. Fejlesztési ágon a megfelelő tesztcsomagban ugyanez a fájlnév. Az alábbi Windows-példa az esptool 5 szintaxisát használja. A `COM5` helyére a Stick portját írd. Az első parancs menti az adott példány teljes gyári flashét. A második felülírja a flasht az új partíciókiosztással és a firmware-rel. A mentést őrizd meg. Az írás után indítsd újra a Sticket. [Telepítőkép](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest/download/zolee-ebus-c6-factory.bin) · [Hardver, ábra és lábkiosztás](https://adapter.ebusd.eu/v5-c6/stick.en.html)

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

## Modbus TCP és Loxone Config

1. Foglalj állandó IPv4-címet a Sticknek és a Miniservernek. A Stick webfelületén a **Modbus TCP** részen add meg a **Miniserver** címét és mentsd. A Stick újraindul. Üres címnél a szerver le van tiltva. A régi WSS- és UUID-beállításokat az új firmware nem használja.
2. Töltsd le a [magyar eszközsablont](templates/MB_Zolee_WOLF_FGB28.xml) a nyers XML-fájlként. A Loxone Config eszközsablon-kezelőjében válaszd a sablon importálását. A hálózati perifériák alá adj hozzá **Modbus Server** kapcsolatot a **Stick** IPv4-címével és **502** porttal, majd alá a **Zolee eBUS – WOLF FGB-28** eszközt a sablonból, **1** eszközcímmel. A kapcsolat a helyi IP-hálózaton működik, RS485 Extension nélkül.
3. Elsőként az **Előremenő hőmérséklet** érzékelőt figyeld meg (FC04, 5-ös cím). Ellenőrizd az eBUS-kapcsolatot és az értéket a kazán előlapján. Ezután kösd be a kívánt vezérléseket, a programhoz válassz egyetlen parancsforrást. Az írás változásra történjen.
4. Frissítéskor a régi virtuális bemenetek és kimenetek helyére kösd a sablon érzékelőit és aktorait a Loxone programban. Az adapter oldalán nincs szükség Miniserver-fiókra. A korábbi programodról ments másolatot az átállás előtt.

**[Teljes regisztertábla](docs/modbus.md)** · Azonos táblázat nyitható le az adapter **Modbus TCP** paneljén. A címek közvetlen, nullától induló protokollcímek. A csak olvasható bemeneti regiszterek **0–35** között vannak (FC04). Az olvasható és írható holding regiszterek **1000–1004** között vannak (FC03 és FC06).

- A 0–29-es cím a kazán utolsó friss mérését adja. A hiányzó vagy 75 másodpercnél régebbi minta nyers értéke 0x8000. Vezérlési logikában az érvényességi bitet is ellenőrizd: a 33-as szó 0–15. bitje a 0–15. címhez, a 34-es szó 0–13. bitje a 16–29. címhez tartozik. A 32-es szó friss eBUS-kommunikációt jelez. Az **Adapter üzemideje** egyetlen Loxone-érzékelő. Kézi beállításnál az I/O-cím **30**, a funkció **FC04**, a típus **UInt32**, az egység **perc**. A 31-es címet a Config ugyanennek az értéknek az alsó szavaként olvassa.
- Az 1000 és 1001 egész °C-ot vár. Az 1002 programkódjai 1 (készenlét), 3 (tél), 5 (nyár). Az 1003 ugyanazt a kazánprogramot állítja, 0 készenlétet, 1 téli üzemet kér. Az 1000–1003 visszaolvasása az utolsó érvényes kazánmérést adja, hiányakor 04-es kivétellel válaszol. Az 1004 a kijelző kért állapotát adja vissza, 0 vagy 1.
- Az FC06 válasz a kérés átvételét igazolja. A **35-ös regiszter** mutatja a kazánparancs eredményét: 0 = még nincs parancs, 1 = folyamatban, 2 = kazánról megerősítve, 3 = sikertelen vagy megszakadt. Az elutasítás oka a weboldal eBUS állapotánál olvasható. Egyszerre egy kazánparancs futhat. Ha egy további írás 06-os „foglalt” választ kap, a korábbi parancs befejezése után küldd újra. Az értékhatáron kívüli írás 03-as, az ismeretlen cím 02-es kivételt kap.
- A Modbus-lekérdezés gyorsítótárból olvas. Beállított Miniserver-cím és aktív hálózat mellett az adapter mind a 30 kazánadatpontot frissíti, a kijelzővel közös ütemezőn keresztül. A webes **Kazán olvasása** külön, egyszeri kiolvasást is indíthat. A szerver egyszerre egy, a megadott IP-ről érkező klienst szolgál ki. A hagyományos Modbus TCP nem titkosít és nem hitelesít: a portot megbízható helyi hálózaton használd.
- A programfrissítés alatt a szerver szünetel. A helyi kijelző az engedélyezett Miniserver lekérdezéseitől függetlenül frissül. Az alsó kapcsolatjelző az utolsó 60 másodperc sikeres Modbus-forgalmát mutatja.

| Mire vagy kíváncsi? | Mit használj a Loxone-ban? |
| --- | --- |
| Fűtést kér a ház, és tényleg fűt a kazán? | A `thermostat` mutatja az E1 termosztát állapotát. Az `operating = 10` fűtési üzemet jelez. A `flame` és a `modulation` az égő tényleges működését mutatja. |
| Éppen a HMV-tárolót fűti a kazán? | Az `operating = 7` HMV-készítést jelez. A `dhw` a mért tárolóhőmérséklet, a `dhw_set` a beállított cél. A `valve_dhw` a váltószelep helyzetéről ad külön visszajelzést. |
| Mekkora a fűtővíz hőmérséklet-különbsége? | A Loxone-ban számold ki a `flow − return` különbséget. Mellette a `pump` és a `pump_speed` mutatja, hogy jár-e a kazánköri szivattyú, és milyen fordulatszázalékon. |
| Milyen jelből készülhet riasztás? | A `pressure` a mért rendszernyomást adja barban. A `burner_fault` bináris égőhibajel. Az égőhibajel az általános hibaállapotot mutatja. A konkrét Wolf-hibakódot a kazán előlapján olvasd le. |

A szivattyút és a váltószelepet a kazán saját szabályozója működteti. A H15 tárolóhiszterézis (mekkora lehűlés után indul újra a tárolófűtés) és a H07 szivattyú-utánfutás szerelői beállítások. Ezekhez a firmware nem ad olvasási vagy írási pontot. [WOLF szerelési útmutató, H07 és H15](https://wolf-hu.eu/wp-content/uploads/szerelesi_utasitasok/fali-kazanok/FGB-%28K%29%20szerel%C3%A9si%20utas%C3%ADt%C3%A1s_3066488_202003.pdf#page=35) · [FGB üzemállapotkódok](https://github.com/vgropp/wolf-registers/blob/68af44fe2461fbe35739d321dfd650cb227c189d/HISTORY.md)

## Hálózat és idő

- **Címzés.** A webfelületen DHCP vagy fix IPv4-cím, maszk, átjáró és DNS adható meg. A címbeállítás a LAN-ra és a Wi-Fi kliensre egyaránt vonatkozik. Mentés után az új címen nyitható meg az oldal.
- **Újracsatlakozás.** Ethernet-modulos kivitelnél kábelkihúzáskor az adapter mentett Wi-Fi esetén arra vált, a LAN visszatérésekor ismét a kábelt használja. A mentett Wi-Fi kapcsolatot 15 másodpercenként próbálja újra. Egy korábban élő LAN-kapcsolat megszakadása önmagában nem nyit nyilvános beállítóhálózatot.
- **Pontos idő.** A DHCP 42-es opciójában érkezett NTP-kiszolgáló az első. Ennek hiányában az adapter a kézzel megadott NTP-címet választja. Ha egyik sincs és a nyilvános tartalék engedélyezett, a `pool.ntp.org` szolgáltatót keresi. Fix IP-nél például a helyi NAS NTP-címe adható meg.
- **Teljesen helyi üzem.** Állíts be helyi NTP-kiszolgálót, kapcsold ki a nyilvános NTP-tartalékot és az éjféli GitHub-frissítést. A webfelület összes állománya az adapter flashmemóriájában van. A firmware működéséhez nem kell MQTT, felhőből letöltött buszleírás vagy interneten keresztül elért Miniserver.

### Folyamatos üzem és memória

Az adapter adatpontonként az utolsó élő mintának és a legutóbbi kézi kiolvasás eredményének tart fenn helyet a RAM-ban. A méréseket nem naplózza a flashbe. A passzívan megfigyelt eBUS-üzenetek nyolc férőhelyes körpufferbe kerülnek. A Modbus szerver egyetlen 260 bájtos keretpuffert használ, az OTA-képet pedig darabokban írja a flashbe. A hálózati kapcsolatoknak és a webes kéréseknek futás közben további, átmeneti memória kell.

Hálózatkiesés után a Stick helyreállítja a hálózati kapcsolatát, majd ismét fogadja a Miniserver kéréseit. Napi ütemezett újraindítás nincs. Az ESP32-C6 megszakításfigyelő watchdogja kezelhet tartósan blokkolt megszakítást. A feladatfigyelő watchdog az indulás után a teljes főciklust figyeli. Ha két percig egyetlen kör sem ér véget, újraindítja az adaptert. A hálózatra vagy eBUS-válaszra váró, működő főciklus továbbra is visszajelez. A hosszú távú stabilitás ellenőrzéséhez a tényleges összeállításon tartós próba szükséges, ismételt hálózatvesztéssel, újracsatlakozással és kézi kiolvasással. [ESP-IDF watchdogok](https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32c6/api-reference/system/wdts.html)

## Kiadás és frissítés

A `main` ágra kerülő módosításból a sikeres tesztek és fordítás után a GitHub Actions kiadást készít. A frissítéshez válaszd a telepítés módjának megfelelő fájlt.

| Felhasználás | Kiadási fájl |
| --- | --- |
| Első telepítés USB-n, teljes flashkép | [zolee-ebus-c6-factory.bin](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest/download/zolee-ebus-c6-factory.bin) |
| Már telepített adapter kézi frissítése a webes **Firmware-frissítés** panelen | [zolee-ebus-c6.ota](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest/download/zolee-ebus-c6.ota) |
| A letöltött fájlok SHA-256 ellenőrzőösszegei | [SHA256SUMS](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest/download/SHA256SUMS) |

Az automatikus frissítő budapesti idő szerint éjfélkor ellenőrzi a legfrissebb kiadást. Átmeneti hibánál az éjfél utáni órában újrapróbálkozik. Az újabb firmware-t a másik alkalmazáspartícióra írja, ellenőrzi a célhardvert, a verziót, a SHA-256 összeget és az ESP-képet, majd újraindul. Az új program 30 másodperc futás és a beállítástár elérhetőségének ellenőrzése után igazolja vissza az indítást. Az automatikus letöltést TLS és a GitHub kiadási helye hitelesíti. A csomaghoz külön kiadói aláírás nem tartozik.

## Hibakeresés

| Amit tapasztalsz | Mit ellenőrizz? |
| --- | --- |
| A telefon a Stick hálózatán van, a beállítóoldal mégsem nyílt meg magától. | Nyisd meg kézzel a `http://192.168.4.1/` címet. Sikeres Wi-Fi-beállítás után az otthoni hálózatra csatlakozz vissza. |
| Az elmentett fix IP vagy a megváltozott Wi-Fi-jelszó miatt az adapter elérhetetlen. | A fizikai USB-konzolon a `network-reset` parancs törli az IP-, Wi-Fi- és NTP-beállításokat, majd újraindítja a Sticket. A Modbus-beállítások és az adminjelszó megmaradnak. |
| A Miniserver nem kap választ. | Ellenőrizd a Miniserver engedélyezett IPv4-címét a Sticken, a Stick címét a Configban, az 502-es portot és az 1-es eszközcímet. |
| A kazán célértéke nem változik. | Ellenőrizd a 35-ös regisztert és a webes eBUS állapotát, az értékhatárokat, előremenőnél a H54-et is. |
| A nyári üzem visszajelzése 1. | Az `enabled` bináris jel nyári és téli üzemben is 1. A háromállású kijelzéshez a sablon **Kazán üzemmódja** érzékelőjét használd (FC04, 2-es cím). |

## Fordítás és források

Arduino CLI 1.3.1, Arduino-ESP32 3.3.8, Git, Python 3 és Bash szükséges. A build rögzített commitból készíti elő az eBUS-könyvtárat. Ez a letöltés a fordítógépen történik.

```bash
index=https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index --additional-urls "$index"
arduino-cli core install esp32:esp32@3.3.8 --additional-urls "$index"
bash scripts/build.sh build 1
```

A `build 1` példában az `1` a csomagba épített kiadásazonosító. Az OTA a telepítettnél nagyobb azonosítót fogad el. A regiszterkiosztás dokumentációját, webes táblázatát és XML-sablonját a `python3 scripts/modbus_catalog.py` állítja elő. A `python3 scripts/modbus_catalog.py --check` ellenőrzi, hogy a repóban mindhárom naprakész. A tesztparancsokat a [CI munkafolyamat](.github/workflows/firmware.yml) tartalmazza.

- A gyári C6 firmware-repó a hardver dokumentációját és a változásnaplót közli. A saját firmware nyílt eBUS-könyvtárral és külön hálózati kóddal készült. [Gyári firmware](https://github.com/john30/ebusd-esp32) · [ebusd és protokollreferencia](https://github.com/john30/ebusd)
- Az eBUS-buszhozzáférés időzítése és a protokoll Roland Jax és a közreműködők munkájára épül. A C6-porthoz készült módosításokat és a szimulátoros tesztet a `scripts` könyvtár tartalmazza. [yuhu-/ebus](https://github.com/yuhu-/ebus/tree/1c9f4f929d6bfb6bd1b23877b4bfbcd5c76f9b75) · [C6-módosítások](scripts/ebus-c6.patch)
- A WOLF FGB adatpontok a DTID 250000 modellleírás és a nyilvános eBUS-mérések alapján készültek. Más kazánhoz külön ellenőrzött profil szükséges. [Modellleírások](https://github.com/zivillian/ism7mqtt/tree/79918120c53bd6d4e092af227263dbb3367d64d4/src/ism7mqtt/Resources) · [Wolf eBUS-mérések](https://github.com/john30/ebusd/discussions/779)

## A fejlesztés támogatása

Ha használod az adaptert és támogatnád a fejlesztését, itt teheted meg. [Támogatás Ko-fi-n](https://ko-fi.com/E1H8299KGN) · [Támogatás Revoluton](https://revolut.me/zoleebb)
