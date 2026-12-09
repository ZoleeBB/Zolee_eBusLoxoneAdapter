#include "web.h"

#include <Arduino.h>
#include <algorithm>
#include <Preferences.h>
#include <WebServer.h>
#include <esp_random.h>
#include <lwip/sockets.h>
#include <cerrno>
#include <esp_timer.h>
#include <mbedtls/pkcs5.h>
#include <mbedtls/platform_util.h>
#include <memory>
#include <new>
#include "adapter_points.h"
#include "display.h"
#include "loxone.h"
#include "network.h"
#include "ota.h"

namespace {
bool mutationAllowed();
bool portal();
bool authorized(bool write);
bool uploading, uploadOK;
void reply(int code, const char* message);

// The stock WebServer parser buffers unrestricted POSTs before route handlers.
// Keep its response/auth-header/route helpers, but accept only our two body
// formats and advance at most one network chunk per loop on this single-core MCU.
class PanelServer : public WebServer {
 public:
  PanelServer() : WebServer(80) {}
  void handleClient() override {
    if (phase == Phase::Idle) {
      _currentClient = _server.accept();
      if (!_currentClient) return;
      phase = Phase::Headers;
      accepted = activity = millis();
      responseStarted=false;
      received = headerBytes = separators = 0;
      _clientContentLength = -1;
      _currentMethod = HTTP_ANY;
      _currentVersion = 1;
      _chunked = false;
      _contentLength = CONTENT_LENGTH_NOT_SET;
      _responseCode = 0;
      _hostHeader = "";
      _clearResponseHeaders();
      for (auto* h = _currentHeaders; h; h = h->next) h->value = "";
    }
    const int available = _currentClient.available();
    if ((!available && !_currentClient.connected()) || millis()-activity > 5000 ||
        millis()-accepted > (phase==Phase::Image ? 360000UL : 20000UL)) return finish();
    if (!available) return;
    uint8_t bytes[1024];
    const int n = _currentClient.read(bytes, std::min<int>(sizeof(bytes), available));
    if (n<=0) return;
    activity=millis();
    int pos=0;
    while (phase==Phase::Headers && pos<n) {
      const uint8_t c=bytes[pos++];
      if (++headerBytes>4096 || c==0 || line.length()>1536) return reject(431);
      if (c!='\n') {
        if (!line.concat(static_cast<char>(c))) return reject(503);
        continue;
      }
      if (!line.endsWith("\r")) return reject(400);
      line.remove(line.length()-1);
      const int error=headerLine();
      line="";
      if (error) return reject(error);
    }
    if (phase==Phase::Headers) return;
    const size_t count=n-pos;
    if (received+count>static_cast<size_t>(_clientContentLength)) return reject(400);
    if (count && phase==Phase::Form) {
      for (size_t i=0;i<count;++i) {
        const uint8_t c=bytes[pos+i];
        if (!c || (c=='&' && ++separators>2*Loxone::MaxPoints+8)) return reject(400);
      }
      if (!body.concat(reinterpret_cast<const char*>(bytes+pos),count)) return reject(503);
    }
    if (count && phase==Phase::Image && !AdapterOta::writeUpload(bytes+pos,count)) return reject(422);
    received+=count;
    if (received!=static_cast<size_t>(_clientContentLength)) return;
    if (phase==Phase::Form) _parseArguments(body);
    _handleRequest();
    finish();
  }

 private:
  enum class Phase {Idle,Headers,Form,Image};
  Phase phase=Phase::Idle;
  String line, body;
  size_t received=0,headerBytes=0,separators=0;
  uint32_t accepted=0,activity=0;

  bool responseStarted=false;
  uint32_t responseAt=0;
  // Bound the entire reply, including a peer that makes arbitrarily slow progress.
  size_t _currentClientWrite(const char* data, size_t length) override {
    if (!responseStarted) { responseAt=millis(); responseStarted=true; }
    size_t sent=0;
    while (sent<length && _currentClient.fd()>=0 && millis()-responseAt<5000) {
      const int n=::send(_currentClient.fd(),data+sent,length-sent,MSG_DONTWAIT);
      if (n>0) sent+=n;
      else if (n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR)) delay(1);
      else break;
    }
    if (sent<length) _currentClient.stop();
    return sent;
  }
  size_t _currentClientWrite_P(PGM_P data, size_t length) override {
    return _currentClientWrite(data,length);
  }

  int headerLine() {
    if (_currentMethod==HTTP_ANY) {
      const int first=line.indexOf(' '), last=line.lastIndexOf(' ');
      if (first<1 || last<=first+1 || line.length()>512) return 400;
      if (line.startsWith("GET ")) _currentMethod=HTTP_GET;
      else if (line.startsWith("POST ")) _currentMethod=HTTP_POST;
      else return 405;
      const String protocol=line.substring(last+1);
      if (protocol!="HTTP/1.1" && protocol!="HTTP/1.0") return 400;
      _currentVersion=protocol=="HTTP/1.1";
      _currentUri=line.substring(first+1,last);
      if (!_currentUri.startsWith("/")) return 400;
      int query=_currentUri.indexOf('?');
      if (query>=0) {
        if (_currentMethod==HTTP_POST) return 400;
        _currentUri.remove(query);
      }
      return 0;
    }
    if (line.isEmpty()) return startBody();
    const int split=line.indexOf(':');
    if (split<=0 || line[0]==' ' || line[0]=='\t') return 400;
    const String name=line.substring(0,split);
    String value=line.substring(split+1);
    value.trim();
    if (name.equalsIgnoreCase("Transfer-Encoding")) return 400;
    if (name.equalsIgnoreCase("Content-Length")) {
      if (_clientContentLength!=-1 || value.isEmpty() || value.length()>7 ||
          strspn(value.c_str(),"0123456789")!=value.length()) return 400;
      _clientContentLength=value.toInt();
    } else if (name.equalsIgnoreCase("Host")) {
      if (!_hostHeader.isEmpty() || value.isEmpty()) return 400;
      _hostHeader=value;
    } else {
      if (hasHeader(name)) return 400;
      _collectHeader(name.c_str(),value.c_str());
    }
    return 0;
  }
  int startBody() {
    _currentHandler=_firstHandler;
    while (_currentHandler && !_currentHandler->canHandle(*this,_currentMethod,_currentUri))
      _currentHandler=_currentHandler->next();
    phase=Phase::Form;
    if (_currentMethod==HTTP_GET) {
      if (_clientContentLength>0) return 400;
      _clientContentLength=0;
      return 0;
    }
    if (!_currentHandler) return 404;
    if (_clientContentLength<0) return 411;
    const bool claim=_currentUri=="/api/login";
    const bool provisioning=_currentUri=="/portal/connect";
    if (claim || provisioning) {
      if (portal()!=provisioning || !mutationAllowed()) return 403;
    } else if (!authorized(true)) return 403;
    const String type=header("Content-Type");
    if (_currentUri=="/api/upload") {
      if (type!="application/octet-stream") return 415;
      if (_clientContentLength<1 || _clientContentLength>2*1024*1024) return 413;
      if (!AdapterOta::startUpload()) return 409;
      uploading=uploadOK=true;
      phase=Phase::Image;
      return 0;
    }
    if (!type.startsWith("application/x-www-form-urlencoded")) return 415;
    if (_clientContentLength>(_currentUri=="/api/loxone" ? 16384 : 1024)) return 413;
    if (_clientContentLength && !body.reserve(_clientContentLength)) return 503;
    return 0;
  }
  void reject(int code) {
    reply(code,code==403 ? "Hozzáférés megtagadva." : "A kérés formátuma vagy mérete hibás, vagy a művelet nem hajtható végre.");
    finish();
  }
  void finish() {
    if (uploading) AdapterOta::abortUpload();
    uploading=uploadOK=false;
    _currentClient.stop();
    _currentClient=NetworkClient();
    phase=Phase::Idle;
    // Null assignment invalidates the Arduino String and releases its capacity.
    line=static_cast<const char*>(nullptr);
    if (body.length()) mbedtls_platform_zeroize(&body[0], body.length());
    body=static_cast<const char*>(nullptr);
    for (int i=0; i<_currentArgCount; ++i) {
      auto& v=_currentArgs[i].value;
      if (v.length()) mbedtls_platform_zeroize(&v[0], v.length());
    }
    delete[] _currentArgs;
    _currentArgs=nullptr;
    _currentArgCount=0;
  }
};
PanelServer http;

Preferences prefs;
struct AdminRecord {
  uint8_t salt[16];
  uint8_t digest[32];
};
AdminRecord record{};
bool storageReady = false, enrolled = false, nightly = true;
char bootstrap[33]{}, session[33]{}, csrf[33]{};
uint32_t issued, lastSeen, lastFailure, rebootAt;
uint8_t failures;
bool rebootPending;
int64_t scanStartedUs;

void token(char (&out)[33]) {
  static const char digits[] = "0123456789abcdef";
  uint8_t bytes[16];
  esp_fill_random(bytes, sizeof(bytes));
  for (size_t i = 0; i < sizeof(bytes); ++i) {
    out[2*i] = digits[bytes[i] >> 4];
    out[2*i + 1] = digits[bytes[i] & 15];
  }
  out[32] = 0;
}

bool equalBytes(const uint8_t* a, const uint8_t* b, size_t count) {
  volatile uint8_t difference = 0;
  for (size_t i = 0; i < count; ++i) difference = difference | (a[i] ^ b[i]);
  return difference == 0;
}
bool matches(const String& input, const char* expected) {
  return *expected && input.length() == strlen(expected) &&
    equalBytes(reinterpret_cast<const uint8_t*>(input.c_str()), reinterpret_cast<const uint8_t*>(expected), input.length());
}

bool derive(const String& password, const uint8_t* salt, uint8_t* digest) {
  return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,
    reinterpret_cast<const uint8_t*>(password.c_str()), password.length(), salt, 16, 20000, 32, digest) == 0;
}
String quote(const char* value) {
  String result = "\"";
  while (*value) {
    const uint8_t ch = static_cast<uint8_t>(*value++);
    switch (ch) {
      case '"': result += "\\\""; break;
      case '\\': result += "\\\\"; break;
      case '\n': result += "\\n"; break;
      case '\r': result += "\\r"; break;
      case '\t': result += "\\t"; break;
      default: if (ch >= 32) result += static_cast<char>(ch); break;
    }
  }
  result += '"';
  return result;
}
bool portal() {
  return AdapterNet::isPortalClient(http.client().localIP());
}
bool knownHost() {
  String host = http.hostHeader();
  host.toLowerCase();
  if (host.endsWith(":80")) host.remove(host.length()-3);
  return host == http.client().localIP().toString() || host == "zolee-ebus" || host == "zolee-ebus.local";
}
bool sameOrigin() {
  const String origin = http.header("Origin");
  return knownHost() && (origin.isEmpty() || origin.equalsIgnoreCase(String("http://") + http.hostHeader()));
}
void responseHeaders() {
  http.sendHeader("Cache-Control", "no-store");
  http.sendHeader("X-Content-Type-Options", "nosniff");
  http.sendHeader("X-Frame-Options", "DENY");
  http.sendHeader("Referrer-Policy", "no-referrer");
  http.sendHeader("Content-Security-Policy", "default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self'; form-action 'self'; frame-ancestors 'none'; base-uri 'none'");
}
void reply(int code, const char* message) {
  responseHeaders();
  http.send(code, "application/json", String("{\"message\":") + quote(message) + "}");
}
void expireSession() {
  if (!session[0]) return;
  if (millis() - issued <= 8UL*3600*1000 && millis() - lastSeen <= 30UL*60*1000) return;
  memset(session, 0, sizeof(session));
  memset(csrf, 0, sizeof(csrf));
}
bool sessionValid() {
  expireSession();
  if (!session[0]) return false;
  const String cookies = http.header("Cookie");
  int start = 0;
  while (start < static_cast<int>(cookies.length())) {
    int end = cookies.indexOf(';', start);
    if (end < 0) end = cookies.length();
    String item = cookies.substring(start, end);
    item.trim();
    if (item.startsWith("zsession=") && matches(item.substring(9), session)) {
      lastSeen = millis();
      return true;
    }
    start = end + 1;
  }
  return false;
}
bool mutationAllowed() {
  return sameOrigin() && http.header("X-Adapter-Request") == "1";
}
bool authorized(bool write) {
  return !portal() && knownHost() && sessionValid() &&
    (!write || (mutationAllowed() && matches(http.header("X-CSRF-Token"), csrf)));
}
bool requireAdmin(bool write = false) {
  if (authorized(write)) return true;
  reply(403, "Hozzáférés megtagadva. Jelentkezz be újra.");
  return false;
}
void login() {
  if (portal() || !mutationAllowed() || !storageReady) return reply(403, "A kezelőfelület ezen a kapcsolaton nem érhető el.");
  const uint32_t backoff = 1000UL << std::min<unsigned>(failures, 5);
  if (failures && millis() - lastFailure < backoff) return reply(429, "Várj egy kicsit az újabb próbálkozás előtt.");
  const String password = http.arg("password");
  const bool validLength = password.length() >= 12 && password.length() <= 128;
  bool success = false;
  if (!enrolled) {
    if (matches(http.arg("code"), bootstrap) && validLength) {
      AdminRecord newRecord{};
      esp_fill_random(newRecord.salt, sizeof(newRecord.salt));
      if (!derive(password, newRecord.salt, newRecord.digest) ||
          prefs.putBytes("admin", &newRecord, sizeof(newRecord)) != sizeof(newRecord))
        return reply(503, "Az adminisztrátori fiók mentése sikertelen.");
      record = newRecord;
      enrolled = true;
      memset(bootstrap, 0, sizeof(bootstrap));
      success = true;
    }
  } else if (validLength) {
    uint8_t digest[32];
    success = derive(password, record.salt, digest) && equalBytes(digest, record.digest, sizeof(digest));
  }
  if (!success) {
    failures = std::min<unsigned>(failures+1, 5);
    lastFailure = millis();
    return reply(403, "Érvénytelen jelszó vagy párosítási kód. A jelszó hossza 12–128 bájt lehet.");
  }
  failures = 0;
  token(session);
  token(csrf);
  issued = lastSeen = millis();
  http.sendHeader("Set-Cookie", String("zsession=") + session + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=28800");
  reply(200, "Bejelentkezve.");
}
const char style[] PROGMEM = R"CSS(
:root{color-scheme:light;--green:#006552;--edge:#c9d5d0;--ink:#172e28}
*{box-sizing:border-box}body{margin:0;color:var(--ink);background:#eff4f1;font:16px/1.5 system-ui,sans-serif}
header{background:#123b32;color:white;padding:1.2rem max(1rem,calc((100vw - 56rem)/2))}
header b{font-size:1.22rem}main{max-width:58rem;padding:1rem;margin:auto}section{margin:0 0 1rem;background:white;border:1px solid var(--edge);border-radius:.7rem;padding:1.15rem}
h1,h2,h3{line-height:1.22;margin:.1rem 0 .8rem}h1{font-size:1.5rem}h2{font-size:1.2rem}h3{font-size:1rem;margin-top:1rem}
p{margin:.5rem 0 1rem}form{margin:0}label{display:block;font-weight:600;margin:.55rem 0}
input:not([type=checkbox]):not([type=range]),select,textarea{display:block;width:100%;margin-top:.25rem;padding:.53rem;border:1px solid #9aaca4;border-radius:.32rem;font:inherit;background:white}
input[type=range]{display:block;width:min(100%,24rem);margin:.5rem 0;accent-color:var(--green)}
textarea{font:13px monospace}input[type=checkbox]{width:1rem;height:1rem;vertical-align:middle}
button{background:var(--green);color:white;border:0;border-radius:.35rem;padding:.58rem 1rem;font:600 1rem system-ui;cursor:pointer;margin:.3rem .4rem .1rem 0}button:disabled{opacity:.5}
button.secondary{color:var(--green);background:#e6f0eb}.row{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,14rem),1fr));gap:0 .9rem}
small{display:block;color:#38554b}.point{border-top:1px solid var(--edge);padding:.5rem 0}.point h3{display:flex;flex-wrap:wrap;align-items:baseline;gap:.25rem .75rem}.point output{font-size:.92em;font-variant-numeric:tabular-nums}output{color:var(--green);font-weight:650}[role=status]{display:block;position:sticky;bottom:.6rem;background:#173c34;color:white;border-radius:.45rem;padding:.7rem 1rem}[role=status]:empty,[hidden]{display:none!important}
)CSS";
const char portalPage[] PROGMEM = R"HTML(<!doctype html><html lang="hu"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Wi-Fi beállítása</title><link rel="stylesheet" href="/style.css"><script defer src="/portal.js"></script></head><body><header><b>Zolee eBUS · Loxone</b></header><main><section><h1>Wi-Fi beállítása</h1><p>Válaszd ki az otthoni 2,4 GHz-es hálózatot. A sikeres próbakapcsolat után az adapter menti a beállítást és újraindul.</p><form id="wifi"><label>Elérhető hálózatok<select id="networks"><option value="">Hálózat keresése…</option></select></label><button type="button" class="secondary" id="rescan">Hálózatlista frissítése</button><label>Hálózat neve (SSID)<input id="ssid" name="ssid" required maxlength="32" autocomplete="off"></label><label>Wi-Fi-jelszó<input name="password" maxlength="64" type="password" autocomplete="new-password"></label><button>Kapcsolódás és mentés</button></form></section><div role="status" id="notice"></div></main></body></html>)HTML";
const char portalJs[] PROGMEM = R"JS(
const $=id=>document.getElementById(id);
async function scan(){
  try{
    const list=await (await fetch('/portal/networks')).json();
    if(!Array.isArray(list)) return;
    $('networks').replaceChildren(new Option('Válassz hálózatot…',''),...list.map(n=>new Option(n,n)));
  }catch{}
}
$('networks').onchange=()=>{$('ssid').value=$('networks').value;};
$('rescan').onclick=scan;
scan();
const scanTimer=setInterval(scan,8000);
$('wifi').onsubmit=async e=>{
  e.preventDefault();
  try{
    const r=await fetch('/portal/connect',{method:'POST',headers:{'X-Adapter-Request':'1'},body:new URLSearchParams(new FormData(e.target))});
    const result=await r.json(); $('notice').textContent=result.message;
    if(!r.ok) return;
    clearInterval(scanTimer); let attempts=0;
    const poll=setInterval(async()=>{
      if(++attempts>50){clearInterval(poll);$('notice').textContent='Csatlakozz vissza az otthoni hálózatra. Az adapter IP-címét a router DHCP-listájában találod.';return;}
      try{
        const s=await (await fetch('/portal/status')).json();
        if(s.status==='failed'){clearInterval(poll);$('notice').textContent='Sikertelen próba. Ellenőrizd a nevet és a jelszót, majd próbáld újra.';}
        if(s.status==='saved'){clearInterval(poll);$('notice').textContent='Sikeres mentés. Az újraindítás után az otthoni hálózatról éred el az adaptert.';}
      }catch{}
    },1000);
  }catch{$('notice').textContent='A beállító hálózat kapcsolata megszakadt.';}
};
)JS";
const char adminPage[] PROGMEM = R"HTML(<!doctype html><html lang="hu"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Zolee eBUS adapter</title><link rel="stylesheet" href="/style.css"><script defer src="/admin.js"></script></head><body><header><b>Zolee eBUS · Loxone</b></header><main>
<section id="loginPanel" hidden><h1 id="loginTitle">Bejelentkezés</h1><form id="login"><label id="codeField" hidden>Párosítási kód<small>Nyisd meg az USB soros konzolt (115200 baud), majd küldd el a pair parancsot sorvéggel. Az aktuális kód újraindításkor is megjelenik.</small><input name="code" maxlength="32" autocomplete="off"></label><label>Adminisztrátori jelszó<input id="adminPassword" name="password" type="password" required minlength="12" maxlength="128" autocomplete="current-password"></label><button id="loginButton">Bejelentkezés</button></form></section>
<div id="admin" hidden><section><h1>Adapter állapota</h1><div class="row"><div><small>Hálózat</small><output id="connection"></output></div><div><small>Miniserver</small><output id="miniserver"></output></div><div><small>eBUS</small><output id="bus"></output></div></div><button id="logout" class="secondary">Kijelentkezés</button></section>
<section><h2>Hálózat és pontos idő</h2><form id="network"><label><input type="checkbox" name="dhcp"> Automatikus IP-cím (DHCP)</label><div class="row" id="staticFields"><label>IP-cím<input name="ip"></label><label>Alhálózati maszk<input name="mask"></label><label>Átjáró<input name="gateway"></label><label>DNS-kiszolgáló<input name="dns"></label></div><label>Helyi NTP-kiszolgáló (opcionális IPv4-cím)<input name="ntp"></label><label><input type="checkbox" name="publicNtp"> Külső NTP engedélyezése tartalékként</label><button>Hálózat mentése és újraindítás</button></form></section>
<section><h2>Loxone Miniserver</h2><form id="loxone"><div class="row"><label>Név vagy IP-cím<input name="host" maxlength="127"></label><label>WSS-port<input name="port" type="number" min="1" max="65535" required></label></div><div class="row"><label>Felhasználónév<input name="user" maxlength="64" autocomplete="off"></label><label>Új Miniserver-jelszó<input name="password" type="password" maxlength="128" autocomplete="new-password"><small>Üresen a tárolt jelszó marad érvényben.</small></label></div><label>Megbízható CA-tanúsítvány (PEM)<textarea name="ca" rows="4" maxlength="4096" spellcheck="false"></textarea></label>
<h3>Kazán és Loxone közötti értékpárok</h3><p>Az üres UUID kikapcsolja az adott irányt. A kazán visszajelzése egy Loxone virtuális bemenetre küldhető. Vezérléshez egy ettől különálló Loxone állapot UUID-je szükséges.</p><label>Választás a Loxone projektből (opcionális)<input id="structure" type="file" accept=".json,application/json"><small>A LoxAPP3.json fájlt a böngésződ olvassa be. Az ESP32-re csak a kiválasztott UUID-k kerülnek.</small></label><small id="pickerStatus"></small><datalist id="inputUUIDs"></datalist><datalist id="stateUUIDs"></datalist><button type="button" class="secondary" id="readBoiler" aria-describedby="scanNote">Kazán olvasása</button><small id="scanNote" aria-live="polite">Egyszer végigolvassa az összes adatpontot, a párosítatlanokat is.</small><div id="points"></div><button>Loxone-beállítások mentése és újraindítás</button></form></section>
<section><h2>Helyi kijelző</h2><form id="display"><label><input type="checkbox" name="enabled"> Waveshare 35079 körkijelző engedélyezése</label><small>A kijelző és a W5500 azonos lábakat használ. Kijelzővel a hálózati kapcsolat Wi-Fi-n működik.</small>
<label for="brightness">Fényerő · <output id="brightnessValue" for="brightness"></output></label><input id="brightness" name="brightness" type="range" min="0" max="100" step="1" value="100" aria-describedby="brightnessNote"><small id="brightnessNote">A fényerő mentéskor érvényesül. Csak az engedélyezés módosítása indítja újra az adaptert.</small>
<p>Állapot: <output id="displayState"></output></p><button>Kijelzőbeállítás mentése</button></form></section>
<section><h2>Firmware-frissítés</h2><p>Telepített verzió: <output id="version"></output><br>Frissítés állapota: <output id="otaStatus"></output></p><form id="updates"><label><input type="checkbox" name="nightly"> Firmware-kiadások ellenőrzése és telepítése a zolee.hu-ról éjfélkor (budapesti idő)</label><button class="secondary">Ütemezés mentése</button></form><form id="upload"><label>Kézi frissítőcsomag (.ota)<input required type="file" name="firmware" accept=".ota"></label><button>Csomag telepítése és újraindítás</button></form></section></div><div role="status" id="notice"></div></main></body></html>)HTML";

const char adminJs[] PROGMEM = R"JS(
const $=id=>document.getElementById(id);
let csrf='',busy=false,signedIn=false;
let statusTimer,statusPending=false,scanPosting=false,scanActive=false,scanRevision=0;
const msg=s=>{$('notice').textContent=s};
async function request(path,data,upload=false,signal){
  const init=data?{method:'POST',headers:{'X-Adapter-Request':'1','X-CSRF-Token':csrf},body:upload?data:new URLSearchParams(data)}:{};
  if(upload)init.headers['Content-Type']='application/octet-stream';
  init.signal=signal;
  const r=await fetch(path,init);const j=await r.json();
  if(!r.ok){if(r.status===403&&signedIn){signedIn=false;showPanels(false,false);}
    throw Error(j.message || 'A kérés sikertelen.');}return j;
}
async function readRequest(path,data=null){
 const controller=new AbortController(),timeout=setTimeout(()=>controller.abort(),10000);
 try{return await request(path,data,false,controller.signal);}
 finally{clearTimeout(timeout);}
}
function showPanels(auth,first){$('admin').hidden=!auth;$('loginPanel').hidden=auth;$('codeField').hidden=!first;
  $('login').elements.code.required=first;$('loginTitle').textContent=first?'Adminisztrátori jelszó létrehozása':'Bejelentkezés';
  $('adminPassword').autocomplete=first?'new-password':'current-password';$('loginButton').textContent=first?'Fiók létrehozása':'Bejelentkezés';}
function field(name,title,value){
  const label=document.createElement('label'),input=document.createElement('input');
  label.textContent=title;input.name=name;input.value=value;input.maxLength=36;input.setAttribute('list',name.startsWith('a_')?'inputUUIDs':'stateUUIDs');input.spellcheck=false;label.append(input);return label;
}
const uuid=/^[a-f0-9]{8}-[a-f0-9]{4}-[a-f0-9]{4}-(?:[a-f0-9]{4}-)?[a-f0-9]{12,16}$/i;
function loadStructure(project){
  if(!project || !project.controls || typeof project.controls!=='object')throw Error('Hiányzik a controls lista.');
  const inputs=new Map(),states=new Map();
  function add(map,id,label){
    if(typeof id==='string' && (id.length===35||id.length===36) && uuid.test(id) && !map.has(id)){if(map.size>=15000)throw Error('Túl sok választható adatpont.');map.set(id,label);}
  }
  const queue=Object.entries(project.controls);
  for(let i=0;i<queue.length;i++){
    if(queue.length>15000)throw Error('Túl sok vezérlő található a fájlban.');
    const [key,c]=queue[i];if(!c||typeof c!=='object')continue;
    const label=typeof c.name==='string'?c.name:key;
    if(/^(?:virtualinput|slider|switch|pushbutton|updownanalog)$/i.test(c.type||''))add(inputs,c.uuidAction||key,label+' · '+c.type);
    for(const [name,id] of Object.entries(c.states||{}))add(states,id,label+' · '+name);
    for(const child of Object.entries(c.subControls||{}))queue.push(child);
  }
  function options(map){const f=document.createDocumentFragment();for(const [id,label] of map)f.append(new Option(label,id));return f;}
  $('inputUUIDs').replaceChildren(options(inputs));$('stateUUIDs').replaceChildren(options(states));
  $('pickerStatus').textContent=inputs.size+' bemenetjelölt és '+states.size+' állapot. A mezőbe írva név vagy UUID alapján választhatsz. Visszajelzéshez a projekthez létrehozott virtuális bemenetet, vezérléshez numerikus állapotot válassz.';
}
$('structure').onchange=async e=>{
  const file=e.target.files[0];if(!file)return;
  try{if(file.size>8*1024*1024)throw Error('A fájl meghaladja a 8 MiB mérethatárt.');
    loadStructure(JSON.parse(await file.text()));}
  catch(err){$('pickerStatus').textContent='A struktúrafájlt nem sikerült beolvasni. '+err.message;}
  finally{e.target.value='';}
};
function drawPoint(p){const box=document.createElement('div'), head=document.createElement('h3'), val=document.createElement('output'), row=document.createElement('div');
  box.className='point';head.textContent=p.label+' ';val.id='v_'+p.key;val.setAttribute('aria-live','off');val.textContent='—';row.className='row';
  head.append(val);
  if(p.feedback)row.append(field('a_'+p.key,(p.key==='uptime'?'Adapter':'Kazán')+' → Loxone · virtuális bemenet UUID',p.action));
  if(p.writable)row.append(field('s_'+p.key,(p.feedback?'Loxone → kazán':'Loxone → kijelző')+' · állapot UUID',p.state));
  box.append(head,row);
  if(p.key==='display_active'){const note=document.createElement('small');note.textContent='0 = kikapcsolva, 1 = aktív. Üres párosítással az engedélyezett kijelző folyamatosan aktív.';box.append(note);}
  return box;}
function showBrightness(){$('brightnessValue').value=$('brightness').value+'%';}
$('brightness').oninput=showBrightness;
function staticFields(){$('staticFields').hidden=$('network').elements.dhcp.checked;}
$('network').elements.dhcp.onchange=staticFields;
async function config(){const c=await request('/api/config'), n=$('network').elements, l=$('loxone').elements;
 for(const k of ['ip','gateway','mask','dns','ntp'])n[k].value=c.network[k]||'';
 for(const k of ['dhcp','publicNtp'])n[k].checked=c.network[k];staticFields();
 for(const k of ['host','user','port','ca'])l[k].value=c.loxone[k];l.password.value='';
 $('display').elements.enabled.checked=c.display;
 $('brightness').value=c.displayBrightness;showBrightness();
 $('points').replaceChildren(...c.points.map(drawPoint));$('updates').elements.nightly.checked=c.nightly;}
function scheduleStatus(delay){
 clearTimeout(statusTimer);
 if(signedIn && !document.hidden)statusTimer=setTimeout(refreshLiveStatus,delay);
}
function showReading(v){
 const out=$('v_'+v.key);if(!out)return;
 const format=n=>String(n)+(v.unit?' '+v.unit:'');
 out.dataset.live=String(v.value!==null);
 if(v.key==='display_active'){out.textContent=v.value?'Aktív':'Kikapcsolva';return;}
 if(v.value!==null)out.textContent='Élő · '+format(v.value);
 else if(typeof v.manual==='number')out.textContent='Kézi · '+format(v.manual);
 else if(v.manual==='pending')out.textContent='Kiolvasásra vár…';
 else if(v.manual==='unavailable')out.textContent='Nincs kiolvasott érték';
 else out.textContent='—';
}
function showScan(scan,values){
 scanActive=scan.state==='running';
 $('readBoiler').disabled=scanActive||scanPosting;
 let note='Egyszer végigolvassa az összes adatpontot, a párosítatlanokat is.';
 if(scan.state!=='idle'){
   const when=new Date(Date.now()-1000*scan.age).toLocaleString('hu-HU',{dateStyle:'short',timeStyle:'medium'});
   if(scanActive)note='Kiolvasás folyamatban · '+scan.finished+'/'+scan.total;
   else if(scan.state==='complete')note='Kiolvasás befejezve · '+scan.finished+'/'+scan.total;
   else note='A kiolvasás megszakadt · '+scan.finished+'/'+scan.total;
   note+=' · Indítás: '+when;
   if(scan.state==='failed' && scan.message)note+=' · '+scan.message;
   if(scan.state==='complete'){
     const missing=values.filter(v=>v.manual==='unavailable').length;
     if(missing)note+=' · '+missing+' adatpontnál nincs érték';
   }
 }
 $('scanNote').textContent=note;
}
async function refreshLiveStatus(){
 if(!signedIn||document.hidden||statusPending)return;
 if(busy||scanPosting){scheduleStatus(1000);return;}
 statusPending=true;
 const revision=scanRevision;
 try{const s=await readRequest('/api/status');
 if(revision!==scanRevision)return;
 $('connection').textContent=s.connection+' · '+s.address;
 $('miniserver').textContent=s.loxone;$('bus').textContent=s.boiler;
 $('displayState').textContent=s.displayState;
 $('otaStatus').textContent=s.ota;$('version').textContent=s.version;
 showScan(s.scan,s.values);for(const v of s.values)showReading(v);
 }catch(e){
   if(signedIn){
     $('scanNote').textContent='Az adapter állapota nem érhető el. Újrapróbálkozás…';
     for(const out of $('points').querySelectorAll('output[data-live="true"]')){
       out.textContent='Nincs friss adat';out.dataset.live='false';
     }
   }else msg(e.message);
 }finally{statusPending=false;scheduleStatus(revision!==scanRevision?0:(scanActive?2000:10000));}
}
$('readBoiler').onclick=async()=>{
 if(!signedIn||busy||scanActive||scanPosting)return;
 ++scanRevision;scanPosting=true;$('readBoiler').disabled=true;
 try{await readRequest('/api/boiler/read',{});msg('');scanActive=true;
   $('scanNote').textContent='A kézi kiolvasás elindult.';}
 catch(e){msg(e.message);}
 finally{scanPosting=false;$('readBoiler').disabled=scanActive;scheduleStatus(0);}
};
document.addEventListener('visibilitychange',()=>scheduleStatus(0));
async function init(){const s=await request('/api/session');csrf=s.csrf||'';signedIn=s.auth;
 showPanels(s.auth,s.setup);if(s.auth){await config();await refreshLiveStatus();}}
function form(id,fn){$(id).onsubmit=async e=>{e.preventDefault();if(busy)return;busy=true;
 const b=e.submitter||e.target.querySelector('button:not([type="button"])');b.disabled=true;msg('Feldolgozás…');
 try{await fn(new FormData(e.target));}catch(err){msg(err.message);}finally{busy=false;b.disabled=false;}};}
form('login',async data=>{await request('/api/login',data);$('login').reset();msg('');await init();setTimeout(refreshLiveStatus,100);});
$('logout').onclick=async()=>{try{await request('/api/logout',{});location.reload();}catch(e){msg(e.message);}};
form('network',async data=>msg((await request('/api/network',data)).message));
form('loxone',async data=>msg((await request('/api/loxone',data)).message));
form('display',async data=>msg((await request('/api/display',data)).message));
form('updates',async data=>msg((await request('/api/updates',data)).message));
form('upload',async data=>{msg('Frissítőcsomag feltöltése…');msg((await request('/api/upload',data.get('firmware'),true)).message);});
init().catch(e=>msg(e.message));
)JS";

void page(const char* body, const char* type) {
  responseHeaders();
  http.send_P(200, type, body);
}
void redirectPortal() {
  responseHeaders();
  http.sendHeader("Location", "http://192.168.4.1/");
  http.send(302, "text/plain", "");
}
void home() {
  if (!knownHost()) {
    if (portal()) return redirectPortal();
    return reply(400, "Nyisd meg az adapter saját hálózati címét.");
  }
  page(portal() ? portalPage : adminPage, "text/html; charset=utf-8");
}
void settings() {
  if (!requireAdmin()) return;
  std::unique_ptr<Loxone::Config> config(new(std::nothrow) Loxone::Config{});
  if (!config || !Loxone::load(*config)) return reply(503, "A Miniserver beállításai nem olvashatók.");
  const Loxone::Settings& server = config->server;
  responseHeaders();
  http.setContentLength(CONTENT_LENGTH_UNKNOWN);
  http.send(200, "application/json", "");
  http.sendContent(String("{\"network\":") + AdapterNet::addressSettingsJson() +
    ",\"display\":" + (AdapterDisplay::configured() ? "true":"false") +
    ",\"displayBrightness\":" + String(AdapterDisplay::brightness()) +
    ",\"nightly\":" + (nightly ? "true":"false") + ",\"loxone\":{\"host\":" + quote(server.host) +
    ",\"port\":" + String(server.port ? server.port : 443) + ",\"user\":" + quote(server.user) + ",\"ca\":");
  http.sendContent(quote(server.ca));
  http.sendContent("},\"points\":[");
  for (size_t i = 0; i < AdapterPoints::count() && i < Loxone::MaxPoints; ++i) {
    const auto& p = AdapterPoints::point(i);
    const auto& map = config->points[i];
    http.sendContent(String(i ? ",{" : "{") + "\"key\":" + quote(p.key) + ",\"label\":" + quote(p.label) +
      ",\"writable\":" + (p.writable ? "true":"false") + ",\"feedback\":" + (AdapterPoints::hasFeedback(i) ? "true":"false") + ",\"action\":" + quote(map.action) +
      ",\"state\":" + quote(map.state) + "}");
  }
  http.sendContent("]}");
  http.sendContent("");
}
const char* scanStateName(Boiler::ScanState state) {
  switch (state) {
    case Boiler::ScanState::Idle: return "idle";
    case Boiler::ScanState::Running: return "running";
    case Boiler::ScanState::Complete: return "complete";
    case Boiler::ScanState::Failed: return "failed";
  }
  return "failed";
}
void startBoilerRead() {
  if (!requireAdmin(true)) return;
  if (AdapterOta::updating() || rebootPending)
    return reply(409, "Frissítés vagy újraindítás közben a kazán olvasása szünetel.");
  if (Boiler::scanInfo().state != Boiler::ScanState::Running)
    scanStartedUs = esp_timer_get_time();
  if (!Boiler::startScan()) {
    const char* reason = Boiler::scanInfo().message;
    return reply(409, reason ? reason : "Az eBUS-kiolvasás nem indítható el.");
  }
  reply(202, "A kézi kiolvasás folyamatban van.");
}
void status() {
  if (!requireAdmin()) return;
  responseHeaders();
  http.setContentLength(CONTENT_LENGTH_UNKNOWN);
  http.send(200,"application/json","");
  const auto scan = Boiler::scanInfo();
  const uint32_t age = scanStartedUs ? (esp_timer_get_time() - scanStartedUs) / 1000000 : 0;
  http.sendContent(String("{\"address\":") + quote(AdapterNet::address().c_str()) +
    ",\"connection\":" + quote(AdapterNet::wired() ? "Ethernet" : "Wi-Fi") +
    ",\"loxone\":" + quote(Loxone::status()) + ",\"displayState\":" + quote(AdapterDisplay::status()) + ",\"boiler\":" + quote(Boiler::status()) +
    ",\"version\":" + String(AdapterOta::version()) + ",\"ota\":" + quote(AdapterOta::status()) +
    ",\"scan\":{\"state\":" + quote(scanStateName(scan.state)) + ",\"finished\":" + String(scan.finished) +
    ",\"total\":" + String(Boiler::count()) + ",\"message\":" + quote(scan.message ? scan.message : "") +
    ",\"age\":" + String(age) + "},\"values\":[");
  // Send several rows per HTTP chunk; never allocate a full page of measurements.
  String rows;
  rows.reserve(512);
  for (size_t i = 0; i < AdapterPoints::count(); ++i) {
    const auto& p = AdapterPoints::point(i);
    float value = 0, manual = 0;
    const bool uptime = i==AdapterPoints::uptimeIndex();
    const bool boilerPoint = i<Boiler::count();
    const bool fresh = boilerPoint && Boiler::read(i,value) && isfinite(value);
    rows += i ? ",{\"key\":" : "{\"key\":";
    rows += quote(p.key);
    rows += ",\"unit\":";
    rows += quote(p.unit);
    rows += ",\"value\":";
    if (uptime) rows += String(AdapterPoints::uptimeMinutes());
    else if (i==AdapterPoints::displayActiveIndex()) rows += AdapterDisplay::active() ? "1" : "0";
    else rows += fresh ? String(value,2) : String("null");
    rows += ",\"manual\":";
    if (!boilerPoint || scan.state == Boiler::ScanState::Idle) rows += "null";
    else {
      const auto result = Boiler::scanValue(i,manual);
      if (result == Boiler::ScanValue::Available && isfinite(manual)) rows += String(manual,2);
      else if (result == Boiler::ScanValue::Pending) rows += "\"pending\"";
      else rows += "\"unavailable\"";
    }
    rows += '}';
    if (rows.length() >= 384) {
      http.sendContent(rows);
      rows.remove(0);
    }
  }
  rows += "]}";
  http.sendContent(rows);
  http.sendContent("");
}
template<size_t N> bool copyArg(const String& name, char (&dest)[N]) {
  if (!http.hasArg(name)) return false;
  const String value = http.arg(name);
  if (value.length() >= N || memchr(value.c_str(), 0, value.length())) return false;
  memcpy(dest, value.c_str(), value.length() + 1);
  return true;
}
void saveLoxone() {
  if (!requireAdmin(true)) return;
  std::unique_ptr<Loxone::Config> config(new(std::nothrow) Loxone::Config{});
  if (!config || !Loxone::load(*config)) return reply(503, "A beállítások nem olvashatók.");
  auto& s = config->server;
  const String port = http.arg("port");
  if (port.isEmpty() || port.length() > 5 || strspn(port.c_str(),"0123456789") != port.length() ||
      port.toInt() < 1 || port.toInt() > 65535) return reply(400, "Érvénytelen Miniserver-port.");
  s.port = static_cast<uint16_t>(port.toInt());
  if (!copyArg("host",s.host) || !copyArg("user",s.user) || !copyArg("ca",s.ca) ||
      (!http.arg("password").isEmpty() && !copyArg("password",s.password)))
    return reply(400, "Hiányzó vagy túl hosszú Loxone-beállítás.");
  for (size_t i = 0; i < AdapterPoints::count() && i < Loxone::MaxPoints; ++i) {
    const auto& p = AdapterPoints::point(i);
    auto& m = config->points[i];
    if (AdapterPoints::hasFeedback(i) && !copyArg(String("a_") + p.key, m.action)) return reply(400, "Érvénytelen virtuális bemenet UUID.");
    if (p.writable) {
      const String name=String("s_")+p.key;
      // Older open admin pages do not submit the new local display mapping.
      if (i==AdapterPoints::displayActiveIndex() && !http.hasArg(name)) continue;
      if (!copyArg(name, m.state)) return reply(400, "Érvénytelen állapot UUID.");
    } else {
      m.state[0] = 0;
    }
  }
  const char* reason = nullptr;
  if (!Loxone::valid(*config,&reason))
    return reply(400, reason ? reason : "Ellenőrizd a Miniserver címét, tanúsítványát, hozzáférését és az UUID-ket.");
  if (!Loxone::save(*config)) return reply(503, "A mentés sikertelen.");
  reply(200, "A Loxone-beállítások mentve. Az adapter újraindul.");
  rebootAt = millis() + 1200;
  rebootPending = true;
}
void finishUpload() {
  const bool access = authorized(true);
  if (!access || !uploading || !uploadOK) {
    if (uploading) AdapterOta::abortUpload();
    uploading = uploadOK = false;
    return reply(access ? 422 : 403, access ? "A frissítőcsomag érvénytelen vagy hiányzik." : "Hozzáférés megtagadva.");
  }
  const bool success = AdapterOta::finishUpload();
  if (!success) AdapterOta::abortUpload();
  uploading = uploadOK = false;
  reply(success ? 200 : 422, success ? "Frissítés telepítve. Az adapter újraindul." : AdapterOta::status());
}
void printPairingCode() {
  Serial.printf("Web admin parositasi kod (ezen az inditason): %s\n", bootstrap);
}
void servicePairingConsole() {
  static char command[14];
  static size_t length;
  for (int n=0; n<16 && Serial.available(); ++n) {
    const int c=Serial.read();
    if (c=='\r' || c=='\n') {
      if (length==4 && !memcmp(command,"pair",4) && storageReady && !enrolled) printPairingCode();
      if (length==13 && !memcmp(command,"network-reset",13))
        Serial.println(AdapterNet::resetSettings() ? "Network settings cleared. Restarting." : "Network reset failed.");
      length=0;
    } else if (length<sizeof(command)) {
      command[length++]=static_cast<char>(c);
    }
  }
}
} // namespace

namespace AdapterWeb {
bool nightlyEnabled() { return nightly; }
void begin() {
  storageReady = prefs.begin("web",false);
  if (storageReady && prefs.isKey("admin")) {
    enrolled = prefs.getBytesLength("admin") == sizeof(record) &&
               prefs.getBytes("admin",&record,sizeof(record)) == sizeof(record);
    storageReady = enrolled; // An invalid verifier must never enable first-use pairing.
  }
  nightly = storageReady && prefs.getBool("nightly",true);
  if (storageReady && !enrolled) {
    token(bootstrap);
    printPairingCode();
  }
  const char* headers[] = {"Cookie", "Origin", "Content-Type", "X-Adapter-Request", "X-CSRF-Token"};
  http.collectHeaders(headers, sizeof(headers)/sizeof(headers[0]));
  http.on("/",HTTP_GET,home);
  http.on("/style.css",HTTP_GET,[]{ if (knownHost()) page(style,"text/css"); else reply(400,"Ismeretlen cím."); });
  http.on("/portal.js",HTTP_GET,[]{ if (portal() && knownHost()) page(portalJs,"text/javascript; charset=utf-8"); else reply(404,"Nincs ilyen oldal."); });
  http.on("/admin.js",HTTP_GET,[]{ if (!portal() && knownHost()) page(adminJs,"text/javascript; charset=utf-8"); else reply(404,"Nincs ilyen oldal."); });
  http.on("/portal/networks",HTTP_GET,[]{
    if (!portal() || !knownHost()) return reply(403,"A párosítási hálózat szükséges.");
    responseHeaders(); http.send(200,"application/json",AdapterNet::scanNetworksJson());
  });
  http.on("/portal/status",HTTP_GET,[]{
    if (!portal() || !knownHost()) return reply(403,"A párosítási hálózat szükséges.");
    responseHeaders(); http.send(200,"application/json",String("{\"status\":") + quote(AdapterNet::provisionStatus().c_str()) + "}");
  });
  http.on("/portal/connect",HTTP_POST,[]{
    if (!portal() || !mutationAllowed()) return reply(403,"A párosítási hálózat szükséges.");
    if (!AdapterNet::tryCredentials(http.arg("ssid"),http.arg("password")))
      return reply(400,"A hálózatnév vagy jelszó hibás, vagy már folyamatban van egy kapcsolódás.");
    reply(202,"Kapcsolódás folyamatban…");
  });
  http.on("/api/session",HTTP_GET,[]{
    if (portal() || !knownHost() || !storageReady) return reply(403,"A kezelőfelület nem érhető el.");
    const bool auth = sessionValid();
    responseHeaders(); http.send(200,"application/json",String("{\"auth\":") + (auth ? "true" : "false") +
      ",\"setup\":" + (enrolled ? "false":"true") + ",\"csrf\":" + quote(auth ? csrf : "") + "}");
  });
  http.on("/api/login",HTTP_POST,login);
  http.on("/api/logout",HTTP_POST,[]{
    if (!requireAdmin(true)) return;
    memset(session,0,sizeof(session)); memset(csrf,0,sizeof(csrf));
    http.sendHeader("Set-Cookie","zsession=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
    reply(200,"Kijelentkezve.");
  });
  http.on("/api/config",HTTP_GET,settings);
  http.on("/api/status",HTTP_GET,status);
  http.on("/api/boiler/read",HTTP_POST,startBoilerRead);
  http.on("/api/network",HTTP_POST,[]{
    if (!requireAdmin(true)) return;
    if (!AdapterNet::saveAddress(http.hasArg("dhcp"),http.arg("ip"),http.arg("gateway"),http.arg("mask"),
          http.arg("dns"),http.arg("ntp"),http.hasArg("publicNtp"))) return reply(400,"Az IP-beállítások hibásak vagy nem menthetők.");
    reply(200,"A hálózati beállítások mentve. Újraindítás után az új címen csatlakozhatsz.");
  });
  http.on("/api/loxone",HTTP_POST,saveLoxone);
  http.on("/api/display",HTTP_POST,[]{
    if (!requireAdmin(true)) return;
    if (AdapterOta::updating() || rebootPending) return reply(409,"Másik művelet van folyamatban.");
    const bool enabled=http.hasArg("enabled");
    const bool needsReboot=enabled!=AdapterDisplay::configured();
    uint8_t brightness=AdapterDisplay::brightness();
    if (http.hasArg("brightness")) {
      const String value=http.arg("brightness");
      if (value.isEmpty() || value.length()>3 || strspn(value.c_str(),"0123456789")!=value.length() || value.toInt()>100)
        return reply(400,"A fényerő 0 és 100 közötti egész szám lehet.");
      brightness=value.toInt();
    }
    if (!AdapterDisplay::save(enabled,brightness)) return reply(503,"A kijelzőbeállítás mentése sikertelen.");
    if (!needsReboot) return reply(200,"A kijelző fényereje mentve.");
    reply(200,"A kijelzőbeállítás mentve. Az adapter újraindul.");
    rebootAt=millis()+1200;
    rebootPending=true;
  });
  http.on("/api/updates",HTTP_POST,[]{
    if (!requireAdmin(true)) return;
    const bool enabled = http.hasArg("nightly");
    if (enabled != nightly && prefs.putBool("nightly",enabled) != 1) return reply(503,"Az ütemezés nem menthető.");
    nightly = enabled; reply(200, "A frissítési ütemezés mentve.");
  });
  http.on("/api/upload",HTTP_POST,finishUpload);
  http.onNotFound([]{ if (portal() && http.method()==HTTP_GET) return redirectPortal(); reply(404,"Nincs ilyen oldal."); });
  http.begin();
}
void tick() {
  expireSession();
  servicePairingConsole();
  http.handleClient();
  if (rebootPending && static_cast<int32_t>(millis() - rebootAt) >= 0) ESP.restart();
}
}  // namespace AdapterWeb
