#include "network.h"

#include <ETH.h>
#include <atomic>
#include <NetworkUdp.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <esp_wifi.h>
#include <lwip/def.h>
#include <time.h>

#if !CONFIG_LWIP_DHCP_GET_NTP_SRV
#error "The ESP32-C6 SDK must request DHCP option 42 (CONFIG_LWIP_DHCP_GET_NTP_SRV)."
#endif

namespace AdapterNet {
namespace {
constexpr char kHostname[] = "zolee-ebus";
constexpr char kPublicTime[] = "pool.ntp.org";
const IPAddress kPortalIP(192, 168, 4, 1);
const IPAddress kPortalMask(255, 255, 255, 0);
constexpr uint32_t kLinkGraceMs = 6000;
constexpr uint32_t kRetryMs = 15000;
constexpr uint32_t kTrialMs = 35000;
constexpr uint32_t kControllerRetryMs = 120000;

struct AddressConfig {
  uint32_t ip = 0, gateway = 0, mask = 0, dns = 0, ntp = 0;
  uint8_t dhcp = 1, publicNtp = 1, reserved[2] = {};
};
struct Credentials {
  char ssid[33] = {};
  char password[65] = {};
};

AddressConfig config;
Credentials saved, candidate;
Preferences prefs;
NetworkUDP portalDns;
String accessPoint, lastScan = "[]";
enum class Trial { Idle, Connecting, Failed, Saved };
Trial trial = Trial::Idle;
bool useEthernet, hasStorage, ethStarted, ethConfigured, sawEthernet, wifiActive, portal, dnsActive;
bool triedRadio, hadUplink, restarting, scanRequested;
enum class Probe { Waiting, InProgress, Ready };
std::atomic<Probe> ethProbe{Probe::Waiting};
uint32_t lastProbe;
uint32_t bootAt, lastRadioAttempt, trialAt, restartAt, lastScanAt, lastEthConfig;

bool elapsed(uint32_t since, uint32_t interval) {
  return uint32_t(millis() - since) >= interval;
}

bool unicast(const IPAddress &ip) {
  return ip[0] != 0 && ip[0] != 127 && ip[0] < 224;
}

bool parseIp(const String &s, uint32_t &value, bool optional = false) {
  if (!s.length() && optional) {
    value = 0;
    return true;
  }
  IPAddress parsed;
  if (s.length() > 15 || s.indexOf(':') >= 0 || !parsed.fromString(s) ||
      parsed.toString() != s) return false;
  value = uint32_t(parsed);
  return true;
}

bool validAddress(const AddressConfig &c) {
  if (c.dhcp > 1 || c.publicNtp > 1 || (c.ntp && !unicast(IPAddress(c.ntp)))) return false;
  if (c.dhcp) return true;
  const uint32_t mask = lwip_ntohl(c.mask);
  const uint32_t hosts = ~mask;
  if (!mask || hosts < 3 || (hosts & (hosts + 1U))) return false;
  const uint32_t host = lwip_ntohl(c.ip) & hosts;
  if (!unicast(IPAddress(c.ip)) || !host || host == hosts) return false;
  if (c.gateway) {
    const uint32_t gwHost = lwip_ntohl(c.gateway) & hosts;
    if (!unicast(IPAddress(c.gateway)) || ((c.ip ^ c.gateway) & c.mask) ||
        c.ip == c.gateway || !gwHost || gwHost == hosts) return false;
  }
  return !c.dns || unicast(IPAddress(c.dns));
}

bool configureInterface(NetworkInterface &iface) {
  if (config.dhcp) return true;
  return iface.config(IPAddress(config.ip), IPAddress(config.gateway),
                      IPAddress(config.mask), IPAddress(config.dns));
}

// A missing optional W5500 can take time to time out in the vendor driver.
// Probe it off the Arduino loop so Wi-Fi, boiler input and portal DNS stay live.
void probeEthernet(void *) {
  // Adapter Stick C6 pinout: CS 6, INT 7, RESET 2, SCLK 5, MISO 3, MOSI 4.
  const bool ok = ETH.begin(ETH_PHY_W5500, 1, 6, 7, 2, SPI2_HOST, 5, 3, 4);
  if (!ok) ETH.end();
  ethProbe.store(ok ? Probe::Ready : Probe::Waiting);
  vTaskDelete(nullptr);
}

void startEthernetProbe() {
  lastProbe = millis();
  ethProbe.store(Probe::InProgress);
  if (xTaskCreate(probeEthernet, "w5500-init", 4096, nullptr, 1, nullptr) != pdPASS)
    ethProbe.store(Probe::Waiting);
}

// The DHCP client replaces the entire SNTP table when the lease includes option
// 42. Install the fallback before starting DHCP and start SNTP only on a live
// uplink. No public server remains in the list after a DHCP-supplied address.
void seedTimeServer() {
  esp_sntp_stop();
  for (int i = 0; i < CONFIG_LWIP_SNTP_MAX_SERVERS; ++i) esp_sntp_setserver(i, nullptr);
  if (config.ntp) {
    ip_addr_t address;
    IP_ADDR4(&address, IPAddress(config.ntp)[0], IPAddress(config.ntp)[1],
             IPAddress(config.ntp)[2], IPAddress(config.ntp)[3]);
    esp_sntp_setserver(0, &address);
  } else if (config.publicNtp) {
    esp_sntp_setservername(0, kPublicTime);
  }
}

void stopPortal() {
  if (dnsActive) portalDns.stop();
  dnsActive = false;
  portal = false;
  WiFi.scanDelete();
  scanRequested = false;
  lastScan = "[]";
}

void stopRadio() {
  stopPortal();
  WiFi.mode(WIFI_OFF);
  wifiActive = false;
  trial = Trial::Idle;
  candidate = {};
}

void startPortal() {
  triedRadio = true;
  lastRadioAttempt = millis();
  wifiActive = WiFi.mode(WIFI_AP_STA);
  if (!wifiActive || !WiFi.softAPConfig(kPortalIP, kPortalIP, kPortalMask,
                                        IPAddress(192,168,4,2), kPortalIP) ||
      !WiFi.softAP(accessPoint.c_str(), nullptr, 1, false, 1)) {
    stopRadio();
    return;
  }
  dnsActive = portalDns.begin(kPortalIP, 53) == 1;
  if (!dnsActive) {
    stopRadio();
    return;
  }
  portal = true;
}

// The provisioning DNS socket binds only to the AP address. Answer one
// standard IN question per loop. AAAA gets NODATA, A gets a short-lived record.
void servicePortalDns() {
  const int count = portalDns.parsePacket();
  if (!count) return;
  uint8_t packet[512];
  if (count < 17 || count > int(sizeof(packet) - 16) || portalDns.read(packet, count) != count) {
    portalDns.clear();
    return;
  }
  if ((packet[2] & 0xF8) || packet[4] || packet[5] != 1) return;
  size_t end = 12;
  while (end < size_t(count) && packet[end]) {
    const uint8_t length = packet[end++];
    if (length > 63 || end + length >= size_t(count) || end + length > 266) return;
    end += length;
  }
  if (end + 5 > size_t(count)) return;
  const uint16_t type = (uint16_t(packet[end + 1]) << 8) | packet[end + 2];
  if (packet[end + 3] || packet[end + 4] != 1) return;
  end += 5;
  packet[2] = 0x84 | (packet[2] & 1);
  packet[3] = 0;
  memset(packet + 6, 0, 6);
  if (type == 1 || type == 255) {
    constexpr uint8_t record[] = {0xc0,12, 0,1, 0,1, 0,0,0,15, 0,4};
    packet[7] = 1;
    memcpy(packet + end, record, sizeof(record));
    end += sizeof(record);
    for (size_t i = 0; i < 4; ++i) packet[end++] = kPortalIP[i];
  }
  if (portalDns.beginPacket(portalDns.remoteIP(), portalDns.remotePort())) {
    portalDns.write(packet, end);
    portalDns.endPacket();
  }
}

bool startStation(const Credentials &credentials) {
  triedRadio = true;
  lastRadioAttempt = millis();
  if (!portal) wifiActive = WiFi.mode(WIFI_STA);
  if (!wifiActive || !WiFi.STA.begin() || !configureInterface(WiFi.STA)) return false;
  return WiFi.STA.connect(credentials.ssid, credentials.password);
}

// A reset interrupted between the two NVS commits is completed on the next boot.
bool finishNetworkReset() {
  for (const char *key : {"addr-v1", "wifi-v1"}) {
    if (prefs.isKey(key) && !prefs.remove(key)) return false;
  }
  return prefs.remove("reset-pending");
}

void scheduleRestart() {
  restarting = true;
  restartAt = millis();
}

void serviceTrial() {
  if (trial != Trial::Connecting) return;
  if (WiFi.STA.connected() && WiFi.STA.hasIP() && WiFi.SSID() == candidate.ssid) {
    if (hasStorage && prefs.putBytes("wifi-v1", &candidate, sizeof(candidate)) == sizeof(candidate)) {
      trial = Trial::Saved;
      candidate = {};
      scheduleRestart();
      return;
    }
  } else if (!elapsed(trialAt, kTrialMs)) {
    return;
  }
  WiFi.STA.disconnect(false);
  trial = Trial::Failed;
  candidate = {};
}

void serviceUplinkTime() {
  const bool online = connected();
  if (online == hadUplink) return;
  hadUplink = online;
  if (online) {
    // At GOT_IP the DHCP ACK has already populated the SNTP table.
    if (esp_sntp_getservername(0) || !ip_addr_isany(esp_sntp_getserver(0))) esp_sntp_init();
  } else {
    seedTimeServer();
  }
}

String ipText(uint32_t address) {
  return address ? IPAddress(address).toString() : String("");
}

String escapeSsid(const String &ssid) {
  static const char hex[] = "0123456789abcdef";
  String out;
  for (size_t i = 0; i < ssid.length(); ++i) {
    uint8_t c = ssid[i];
    if (c < 32) {
      out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15];
    } else {
      if (c == '"' || c == '\\') out += '\\';
      out += char(c);
    }
  }
  return out;
}
}  // namespace

void begin(bool displayOwnsSpi) {
  useEthernet = !displayOwnsSpi;
  bootAt = millis();
  hasStorage = prefs.begin("adapter-net", false);
  if (hasStorage && prefs.getBool("reset-pending", false)) hasStorage = finishNetworkReset();
  if (hasStorage) {
    AddressConfig stored;
    if (prefs.getBytesLength("addr-v1") == sizeof(stored) &&
        prefs.getBytes("addr-v1", &stored, sizeof(stored)) == sizeof(stored) &&
        validAddress(stored)) config = stored;
    if (prefs.getBytesLength("wifi-v1") == sizeof(saved)) prefs.getBytes("wifi-v1", &saved, sizeof(saved));
    saved.ssid[sizeof(saved.ssid) - 1] = 0;
    saved.password[sizeof(saved.password) - 1] = 0;
  }
  char name[32];
  uint64_t chip = ESP.getEfuseMac();
  snprintf(name, sizeof(name), "Zolee-eBUS-%02X%02X%02X", unsigned((chip >> 24) & 255),
           unsigned((chip >> 32) & 255), unsigned((chip >> 40) & 255));
  accessPoint = name;
  Network.setHostname(kHostname);
  Network.begin();
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  setenv("TZ", "CET-1CEST,M3.5.0/2,M10.5.0/3", 1);
  tzset();
  esp_sntp_servermode_dhcp(config.dhcp);
  esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
  seedTimeServer();
  if (useEthernet) startEthernetProbe();
}

void tick() {
  if (restarting && elapsed(restartAt, 1100)) ESP.restart();
  if (useEthernet && !ethStarted) {
    const Probe probe = ethProbe.load();
    if (probe == Probe::Ready) {
      ethStarted = true;
      ethConfigured = configureInterface(ETH);
      lastEthConfig = millis();
    } else if (probe == Probe::Waiting && elapsed(lastProbe, kControllerRetryMs)) {
      startEthernetProbe();
    }
  }
  if (ethStarted && !ethConfigured && elapsed(lastEthConfig, kRetryMs)) {
    lastEthConfig = millis();
    ethConfigured = configureInterface(ETH);
  }
  if (wired()) {
    sawEthernet = true;
    if (wifiActive) {
      stopRadio();
      if (!ETH.hasIP()) seedTimeServer();
      hadUplink = false;
    }
  } else if (!useEthernet || elapsed(bootAt, kLinkGraceMs)) {
    bool retry = !triedRadio || elapsed(lastRadioAttempt, kRetryMs);
    if (saved.ssid[0]) {
      if (retry && !WiFi.STA.connected()) startStation(saved);
    } else if (portal) {
      servicePortalDns();
      serviceTrial();
    } else if (!sawEthernet && retry) {
      startPortal();
    }
  }
  serviceUplinkTime();
}

bool connected() {
  if (wired()) return ethConfigured && ETH.hasIP();
  return !portal && wifiActive && WiFi.STA.connected() && WiFi.STA.hasIP();
}
bool wired() { return ethStarted && ETH.connected(); }
bool provisioning() { return portal; }
bool isPortalClient(IPAddress localAddress) { return portal && localAddress == kPortalIP; }
String apName() { return accessPoint; }
String address() {
  if (wired()) return ETH.localIP().toString();
  if (portal) return kPortalIP.toString();
  return wifiActive ? WiFi.localIP().toString() : String("0.0.0.0");
}

String scanNetworksJson() {
  if (!portal || trial == Trial::Connecting) return lastScan;
  if (scanRequested) {
    int count = WiFi.scanComplete();
    if (count == WIFI_SCAN_RUNNING) return lastScan;
    if (count >= 0) {
      String list = "[";
      for (int i = 0; i < count && i < 24; ++i) {
        String ssid = WiFi.SSID(i);
        if (!ssid.length()) continue;
        if (list.length() > 1) list += ',';
        list += '"'; list += escapeSsid(ssid); list += '"';
      }
      list += ']';
      lastScan = list;
    }
    WiFi.scanDelete();
    scanRequested = false;
  }
  if (!lastScanAt || elapsed(lastScanAt, kRetryMs)) {
    lastScanAt = millis();
    scanRequested = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
  }
  return lastScan;
}

bool tryCredentials(const String &ssid, const String &password) {
  if (!portal || wired() || !hasStorage || restarting || trial == Trial::Connecting ||
      !ssid.length() || ssid.length() > 32 || password.length() > 64 ||
      (password.length() && password.length() < 8) ||
      ssid.length() != strlen(ssid.c_str()) || password.length() != strlen(password.c_str())) return false;
  candidate = {};
  ssid.toCharArray(candidate.ssid, sizeof(candidate.ssid));
  password.toCharArray(candidate.password, sizeof(candidate.password));
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) esp_wifi_scan_stop();
  WiFi.scanDelete();
  scanRequested = false;
  trialAt = millis();
  trial = startStation(candidate) ? Trial::Connecting : Trial::Failed;
  if (trial == Trial::Failed) candidate = {};
  return trial == Trial::Connecting;
}

String provisionStatus() {
  switch (trial) {
    case Trial::Connecting: return "connecting";
    case Trial::Failed: return "failed";
    case Trial::Saved: return "saved";
    default: return "idle";
  }
}

String addressSettingsJson() {
  String json;
  json.reserve(165);
  json = "{\"dhcp\":"; json += config.dhcp ? "true" : "false";
  json += ",\"ip\":\""; json += ipText(config.ip);
  json += "\",\"gateway\":\""; json += ipText(config.gateway);
  json += "\",\"mask\":\""; json += ipText(config.mask);
  json += "\",\"dns\":\""; json += ipText(config.dns);
  json += "\",\"ntp\":\""; json += ipText(config.ntp);
  json += "\",\"publicNtp\":"; json += config.publicNtp ? "true" : "false";
  json += '}';
  return json;
}

bool resetSettings() {
  if (restarting) return false;
  if (!prefs.getBool("reset-pending", false) && !prefs.putBool("reset-pending", true)) return false;
  if (!finishNetworkReset()) return false;
  trial = Trial::Idle;
  candidate = {};
  scheduleRestart();
  return true;
}

bool saveAddress(bool dhcp, const String &ip, const String &gateway, const String &mask,
                 const String &dns, const String &ntp, bool publicNtp) {
  if (!hasStorage || restarting) return false;
  AddressConfig next;
  next.dhcp = dhcp;
  next.publicNtp = publicNtp;
  if (!parseIp(ntp, next.ntp, true)) return false;
  if (!dhcp && (!parseIp(ip, next.ip) || !parseIp(gateway, next.gateway, true) ||
                !parseIp(mask, next.mask) || !parseIp(dns, next.dns, true))) return false;
  if (!validAddress(next)) return false;
  if (prefs.putBytes("addr-v1", &next, sizeof(next)) != sizeof(next)) return false;
  scheduleRestart();
  return true;
}
}  // namespace AdapterNet
