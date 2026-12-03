# Zolee eBUS – Loxone adapter

Önálló firmware az **eBUS Adapter Stick C6** és a **WOLF FGB-28** összekötésére egy helyi Loxone Gen2 Miniserverrel. Az első profil a saját előlapos, BM-2 nélküli kazánhoz készült, külső érzékelővel, E1 termosztátkontaktussal és külön HMV-tárolóval. A C6 közvetlenül kommunikál az eBUS-on és a Miniserverrel. A beüzemeléshez nincs szükség külön ebusd kiszolgálóra.

**Ellenőrzési szint:** C6 célfordítás, szimulált eBUS és gazdagépes regressziós tesztek. A tényleges FGB-28-cal és Miniserverrel végzett helyszíni próba még hátravan. Az első bekötéskor célszerű csak az előremenő hőmérséklet visszajelzését párosítani, és az eredményt összevetni a kazán előlapjával.

## A három vezérlés

| Adatpont | Loxone parancs | Mit ellenőriz az adapter? |
| --- | --- | --- |
| `flow_set` | Előremenő célhőmérséklet, egész °C | A H54 értéke 0, a kért érték a kazánból olvasott alsó és felső határ között van. |
| `dhw_set` | Tároló célhőmérséklete, egész °C | A kazán tárolós HMV-készítésre van állítva. A cél legalább 30 °C, és belefér a kazán saját felső határába. |
| `enabled` | 0 = készenlét, 1 = téli üzem | A kazán a saját üzemmódját állítja át. Bekapcsoláskor a fűtés és a HMV engedélyezett. Az aktuális nyári/téli/készenléti mód külön is olvasható a `program` ponton. |

Az abszolút előremenő célérték használatához a kazánon a **H54 fűtési jelleggörbét 0-ra kell állítani**. Aktív görbénél az adapter a kezelőfelületen jelzi az elutasítást. Az E1 kontaktus meglévő fűtésigény-jelzése továbbra is használható. A fűtés engedélyezése, az előírt hőfok és az égő tényleges üzeme külön jelzés. Készenlétben a kazán saját védelmi funkciói a Wolf szabályai szerint működnek. [WOLF FGB-(K) szerelési útmutató, 28. és 41. oldal](https://wolf-hu.eu/wp-content/uploads/szerelesi_utasitasok/fali-kazanok/FGB-%28K%29%20szerel%C3%A9si%20utas%C3%ADt%C3%A1s_3066488_202003.pdf)

A 30 párosítható adatpont között szerepel az előremenő, visszatérő, külső és HMV-hőmérséklet, a rendszer nyomása, a moduláció, az égő állapota és hibajelzése, a szivattyú, a váltószelep és az üzemóra. Minden mezőt felsorol az adminfelület. Az érzékelő hiányát és az elévült értéket az adapter üres értékként kezeli. [Adatpontok és WOLF regiszterszámok](firmware/boiler.cpp)

## Első telepítés

1. A cél a 4 MB flash-memóriás **Stick C6**. Vezetékes használathoz a hozzá tartozó **USR-ES1 / W5500** modul szükséges. A gyártó USB-C tápellátást ad meg az Ethernet-összeállításhoz is. [Hardver, ábra és lábkiosztás](https://adapter.ebusd.eu/v5-c6/stick.en.html)
2. A legújabb kiadásból töltsd le a `zolee-ebus-c6-factory.bin` fájlt. Az első telepítés USB-n történik, mert a saját firmware más partíciókiosztást használ. Az USB-t a Stick gombját lenyomva csatlakoztasd a letöltési módhoz. Az alábbi példa az esptool 5 szintaxisát használja Windows alatt. A tényleges portot helyettesítsd be. [Kiadások](https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases)
3. Az első parancs elmenti az adott példány teljes gyári flashét. A második lecseréli azt a kiadás képére. A gyári mentést tartsd meg a saját eszközödhöz. Az írás után indítsd újra a Sticket.

```powershell
esptool --chip esp32c6 --port COM5 read-flash 0x0 0x400000 original-stick-c6.bin
esptool --chip esp32c6 --port COM5 write-flash 0x0 zolee-ebus-c6-factory.bin
```

**Ethernettel** az adapter DHCP-címet kér, és a fizikai LAN-kapcsolat idejére kikapcsolja a Wi‑Fi-rádiót. A router klienslistájában a `zolee-ebus` nevet vagy az új Ethernet-eszköz IP-címét keresd. A helyi kezelőfelület címe `http://<adapter-ip>/`.

**Ethernet és mentett Wi-Fi nélkül** indulás után a `Zolee-eBUS-XXXXXX` nyílt, 2,4 GHz-es hálózat jelenik meg. Csatlakozz hozzá, válaszd ki az otthoni SSID-t és add meg a jelszót. A telefon hálózati bejelentkezési ablaka megnyitja a beállítást. Ha a telefon ezt elnyomja, nyisd meg a `http://192.168.4.1/` címet. A firmware sikeres társítás és IP-cím megszerzése után ment és újraindul. A beállító hálózaton csak a Wi-Fi párosítás érhető el. Az első párosítás nyílt rádiókapcsolaton, HTTP-vel történik.

**Az első adminbelépéshez** az eszköz USB-soros konzolján olvasható az aktuális párosítási kód (115200 baud). A `pair` parancs és Enter az első adminjelszó megadásáig újra kiírja. A helyi adminoldalon állíts be saját jelszót. A felület HTTP-t használ, ezért olyan hálózatról kezeld, amelyen a hitelesítő adatokat is átadhatod. A Wi-Fi vagy a statikus IP elrontása esetén USB-n a `network-reset` parancs törli a hálózati beállításokat és újraindítja az adaptert. A Loxone-párosításokat és az adminjelszót megőrzi.

## Hálózat és idő

- A webfelületen DHCP vagy fix IPv4-cím, maszk, átjáró és DNS adható meg. A címbeállítás a LAN-ra és a Wi-Fi kliensre egyaránt vonatkozik. Mentés után az új címen nyitható meg az oldal.
- Kábelkihúzáskor az adapter mentett Wi-Fi esetén arra vált, a LAN visszatérésekor pedig ismét a kábelt használja. A mentett Wi-Fi kapcsolatot 15 másodpercenként újrapróbálja. Egy működő LAN-kapcsolat megszakadása önmagában nem nyit nyilvános beállító hálózatot.
- Az elsődleges időkiszolgálót **DHCP option 42** adja. Ennek hiányában az adapter a megadott NTP-címet használja. Ha egyik sincs és a nyilvános NTP engedélyezett, a `pool.ntp.org` szolgáltatót keresi. Fix IP-nél közvetlenül megadható például a helyi NAS NTP-címe.
- A két alapértelmezett internetes kivétel a nyilvános tartalék NTP és a GitHub Releases éjféli ellenőrzése. Mindkettő külön kikapcsolható. Teljesen helyi üzemhez állíts be LAN-on elérhető NTP-t a WSS és az óra számára. A HTML, CSS és JavaScript a C6 flashében van. A firmware-ben nincs telemetria, MQTT, felhőalapú buszleírás-letöltés vagy általános hálózati eBUS-író végpont.

## Loxone párosítás

A helyi Gen2 Miniserver WSS-végpontját add meg (alapértelmezett port 443). Olyan gépnevet használj, amely a helyi DNS-ben privát IPv4-címre oldódik és szerepel a kiszolgáló tanúsítványában. Add meg a megfelelő PEM bizalmi tanúsítványt és egy Loxone-felhasználót, amely hozzáfér az érintett vezérlőkhöz. A tanúsítvány érvényességi idejének ellenőrzéséhez az adapter megvárja az időszinkront. [Loxone Miniserver API v17](https://www.loxone.com/enen/wp-content/uploads/sites/3/2026/04/1700_Communicating-with-the-Miniserver.pdf)

| Irány | Mit párosíts | Példa |
| --- | --- | --- |
| Kazán → Loxone | A Miniserver virtuális bemenetének műveleti UUID-ja (`uuidAction`) | A mért előremenő hőmérséklet vagy a lángjelzés bekerül a Loxone programba. |
| Loxone → kazán | A Loxone forráselem numerikus állapotának UUID-ja (`states`) | A fűtési célérték változása 45-ről 46 °C-ra beállítja a kazánon a 46 °C-ot. |

Az adminoldalon a Miniserver projektjéhez tartozó `LoxAPP3.json` fájlból név alapján is kiválaszthatók a jelöltek. A fájlt a böngésző dolgozza fel, a teljes Loxone projektet nem küldi az adapterre. Az üresen hagyott irány inaktív. Külön Loxone-pontot használj a parancshoz és a visszajelzéshez. Újracsatlakozáskor az első állapot a változásfigyelés alapértéke. Az adapter az ezután érkező változást küldi a kazánnak. A kapcsolat nélkül bekövetkezett változásokat nem játssza vissza. A legutoljára elfogadott kazánbeállítás érvényben marad, amíg a kazánon vagy a következő Loxone-paranccsal meg nem változik.

Írás előtt az adapter azonosítja a WOLF családot, a 28 kW-os változatot és ellenőrzi a parancs feltételeit. Az eredményt visszaolvassa. Nyugtavesztéskor először a tényleges értéket kéri le. A webes állapot mutatja az elutasítás vagy az eltérés okát. A buszon egyszerre egy kérés lehet folyamatban. Üres párosításoknál nincs aktív kazánlekérdezés. Más készülékhez új, ellenőrzött adatpontprofil szükséges. [FGB-profil és közösségi mérési előzmények](https://github.com/vgropp/wolf-registers/blob/68af44fe2461fbe35739d321dfd650cb227c189d/HISTORY.md)

## Kiadás és frissítés

A `main` ágra kerülő módosításból a sikeres GitHub Actions tesztek és fordítás után kiadás készül. Az USB-s teljes képet az első telepítéshez használd. A webes frissítő a **`zolee-ebus-c6.ota`** csomagot fogadja.

Az automatikus frissítő budapesti idő szerint éjfélkor ellenőrzi a legfrissebb kiadást. Átmeneti hibánál az éjfél utáni órában újrapróbálkozik. Újabb verziót a másik alkalmazáspartícióra ír, ellenőrzi a célhardvert, verziót, SHA‑256-ot és az ESP-képet, majd újraindul. Az új program 30 másodperc futás és a beállítástár elérhetőségének ellenőrzése után igazolja vissza az indítást. Az automatikus letöltést TLS és a GitHub kiadási helye hitelesíti. A csomaghoz külön kiadói aláírás nem tartozik.

## Fordítás és források

Arduino CLI 1.3.1, Arduino-ESP32 3.3.8, ArduinoJson 7.4.2, Git, Python 3 és Bash szükséges. A build rögzített commitból készíti elő az eBUS-könyvtárat. Ennek a letöltése csak a fordítógépen történik.

```bash
index=https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index --additional-urls "$index"
arduino-cli core install esp32:esp32@3.3.8 --additional-urls "$index"
arduino-cli lib install ArduinoJson@7.4.2
bash scripts/build.sh build 1
```

A szám a csomagba épített kiadásazonosító. Az eszköz csak a telepítettnél nagyobb azonosítót fogad el. A tesztparancsokat a [CI munkafolyamat](.github/workflows/firmware.yml) tartalmazza.

- Az eredeti Stick firmware-repóban a gyártó dokumentációt és változásnaplót közöl. Az eszközspecifikus gyári forráskód nyilvánosan nem érhető el. A saját C6 firmware nyílt eBUS-könyvtárral, helyben feldolgozott táviratokkal és külön hálózati kóddal készült. [Gyári firmware](https://github.com/john30/ebusd-esp32) · [ebusd és protokollreferencia](https://github.com/john30/ebusd)
- Az eBUS-arbitráció és a protokoll alapja Roland Jax és a közreműködők munkája. A rögzített forrásból alkalmazott C6-módosítások és a szimulátoros teszt a `scripts` könyvtárban találhatók. [yuhu-/ebus](https://github.com/yuhu-/ebus/tree/1c9f4f929d6bfb6bd1b23877b4bfbcd5c76f9b75) · [C6-módosítások](scripts/ebus-c6.patch)
- A Wolf FGB adatpontok a DTID 250000 modellleírás és a nyilvánosan összevethető eBUS-mérések alapján készültek. A konkrét projekt ezekből a kiválasztott adatpontok azonosítóját és átváltását tartalmazza. [Modellleírások](https://github.com/zivillian/ism7mqtt/tree/79918120c53bd6d4e092af227263dbb3367d64d4/src/ism7mqtt/Resources) · [Wolf eBUS-mérések](https://github.com/john30/ebusd/discussions/779)
- A Miniserver közvetlen integrációjának mintája a [ZoleeEnergyFlowDisplay](https://github.com/ZoleeBB/ZoleeEnergyFlowDisplay/tree/6786e8428c42d28fe43ba0765eb3748c125ed645). A projekt saját forrásának licence [GPL-3.0-or-later](LICENSE).
