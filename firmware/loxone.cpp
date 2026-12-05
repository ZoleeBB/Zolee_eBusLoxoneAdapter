// Adapted from ZoleeBB/ZoleeEnergyFlowDisplay (main/app_loxone.c and
// main/app_loxone_model.c). Gen2 v17 uses verified WSS for token commands.
#include "loxone.h"
#include "loxone_stream.h"
#include "adapter_points.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <new>
#include <lwip/netdb.h>
#include <lwip/inet.h>
#include <esp_mac.h>
#include <esp_transport_ssl.h>
#include <esp_transport_ws.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>

namespace Loxone {
namespace {
constexpr uint32_t ioTimeout = 8000;
Config active{};
TaskHandle_t workerTask;
std::atomic<bool> net{false}, live{false};
std::atomic<uint32_t> networkGeneration{0};
std::atomic<const char*> detail{"Nincs beállítva"};
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

struct Slot {
    uint8_t uuid[16];
    bool hasState, displayGate;
    LoxoneWire::ValueState command;
    bool staged;
    double stagedValue;
    bool sampled, dirty;
    double output;
    uint32_t sampleTime;
};
Slot slots[MaxPoints]{};

int digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

bool parseUuid(const char* text, uint8_t* wire) {
    size_t n = strnlen(text, 37);
    if (n != 35 && n != 36) return false;
    uint8_t bytes[16]{};
    unsigned k = 0;
    for (size_t i = 0; i < n; ++i) {
        if (i == 8 || i == 13 || i == 18 || (n == 36 && i == 23)) {
            if (text[i] != '-') return false;
        } else {
            int v = digit(text[i]);
            if (v < 0 || k >= 32) return false;
            bytes[k / 2] |= static_cast<uint8_t>(v << ((k % 2) ? 0 : 4));
            ++k;
        }
    }
    static constexpr uint8_t order[] = {3,2,1,0,5,4,7,6,8,9,10,11,12,13,14,15};
    for (size_t i = 0; i < sizeof(order); ++i) wire[i] = bytes[order[i]];
    return k == 32;
}

bool terminated(const char* s, size_t n) { return memchr(s, 0, n) != nullptr; }

bool privateV4(const in_addr& address) {
    uint32_t ip = ntohl(address.s_addr);
    return ip >> 24 == 10 || ip >> 20 == 0xac1 || ip >> 16 == 0xc0a8 ||
           ip >> 16 == 0xa9fe;
}

bool resolveLocal(char (&address)[INET_ADDRSTRLEN]) {
    addrinfo hints{}, *list = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(active.server.host, nullptr, &hints, &list) != 0) return false;
    bool ok = false;
    for (auto* at = list; at && !ok; at = at->ai_next) {
        auto ip = reinterpret_cast<const sockaddr_in*>(at->ai_addr)->sin_addr;
        ok = privateV4(ip) && inet_ntop(AF_INET, &ip, address, sizeof(address));
    }
    freeaddrinfo(list);
    return ok;
}

String urlPart(const char* text) {
    static const char digits[] = "0123456789ABCDEF";
    String out;
    out.reserve(strlen(text) * 3);
    for (const uint8_t* s = reinterpret_cast<const uint8_t*>(text); *s; ++s) {
        if (isalnum(*s) || strchr("-_.~", *s)) out += static_cast<char>(*s);
        else { out += '%'; out += digits[*s >> 4]; out += digits[*s & 15]; }
    }
    return out;
}

void hex(const uint8_t* bytes, size_t n, char* out, bool upper = false) {
    const char* chars = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    for (size_t i = 0; i < n; ++i) {
        *out++ = chars[bytes[i] >> 4];
        *out++ = chars[bytes[i] & 15];
    }
    *out = 0;
}

const mbedtls_md_info_t* digestFor(const char* alg) {
    if (!strcmp(alg,"SHA256")) return mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!strcmp(alg,"SHA1")) return mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
    return nullptr;
}

bool keyed(const char* algorithm, const char* keyHex, const char* input, char (&hash)[65]) {
    auto md = digestFor(algorithm);
    size_t n = strlen(keyHex);
    if (!md || !n || n % 2 || n > 128) return false;
    uint8_t key[64]{}, digest[32]{};
    for (size_t i = 0; i < n; i += 2) {
        int a = digit(keyHex[i]), b = digit(keyHex[i + 1]);
        if (a < 0 || b < 0) return false;
        key[i / 2] = static_cast<uint8_t>(a * 16 + b);
    }
    bool ok = !mbedtls_md_hmac(md,key,n/2,reinterpret_cast<const uint8_t*>(input),strlen(input),digest);
    if (ok) hex(digest,mbedtls_md_get_size(md),hash);
    mbedtls_platform_zeroize(key,sizeof(key));
    mbedtls_platform_zeroize(digest,sizeof(digest));
    return ok;
}

void stageValue(const uint8_t* record) {
    double value;
    memcpy(&value, record + 16, sizeof(value)); // ESP32-C6 is little endian.
    if (!std::isfinite(value)) return;
    for (Slot& s : slots) {
        if (!s.hasState || memcmp(s.uuid, record, 16)) continue;
        if (s.displayGate && !LoxoneWire::binaryLevel(value)) continue;
        // Publish only after the entire value message passed its length checks.
        s.stagedValue = value;
        s.staged = true;
    }
}

void acceptTable() {
    portENTER_CRITICAL(&lock);
    for (auto& s : slots) {
        if (s.staged) s.command.observe(s.stagedValue, s.displayGate);
        s.staged = false;
    }
    portEXIT_CRITICAL(&lock);
}

// One worker owns all TLS calls. Large initial tables are decoded in 24-byte
// records. No buffer is allocated in proportion to the Miniserver project size.
class Session {
public:
    ~Session() {
        if (ws) { esp_transport_close(ws); esp_transport_destroy(ws); }
        if (tls) esp_transport_destroy(tls);
    }

    bool open() {
        char ip[INET_ADDRSTRLEN];
        if (!resolveLocal(ip)) { detail = "Nincs helyi Miniserver IPv4-cím"; return false; }
        tls = esp_transport_ssl_init();
        if (!tls) return false;
        esp_transport_ssl_set_cert_data(tls, active.server.ca, strlen(active.server.ca));
        // Pin the resolved LAN address for connect(), keep DNS name verification/SNI.
        esp_transport_ssl_set_common_name(tls, active.server.host);
        ws = esp_transport_ws_init(tls);
        if (!ws) return false;
        esp_transport_ws_config_t options{};
        options.ws_path = "/ws/rfc6455";
        options.sub_protocol = "remotecontrol";
        detail = "WSS kapcsolat vagy tanúsítvány ellenőrzése";
        if (esp_transport_ws_set_config(ws, &options) != ESP_OK ||
            esp_transport_connect(ws, ip, active.server.port, ioTimeout) != 0) return false;
        lastRx = millis();
        return true;
    }

    bool send(String command) {
        // IDF masks client frames in-place, including the caller's payload.
        auto opcode = static_cast<ws_transport_opcodes_t>(WS_TRANSPORT_OPCODES_TEXT | WS_TRANSPORT_OPCODES_FIN);
        return command.length() && esp_transport_ws_send_raw(ws,opcode,command.begin(),command.length(),ioTimeout)
                                     == static_cast<int>(command.length());
    }

    bool usable() const { return net.load() && generation == networkGeneration.load(); }
    uint32_t lastRx{};
    JsonDocument reply;
    int replyCode{};

    // -1 means disconnected/invalid data, 0 means no reply, 1 means a complete JSON reply.
    int receive(uint32_t wait) {
        char chunk[384];
        int ready = esp_transport_poll_read(ws, wait);
        if (ready <= 0) return ready;
        int n = esp_transport_read(ws, chunk, sizeof(chunk), 2000);
        if (n <= 0) return n;
        lastRx = millis();
        int length = esp_transport_ws_get_read_payload_len(ws);
        if (length < 0) return -1;
        auto r = stream.feed(reinterpret_cast<uint8_t*>(chunk), n, unsigned(length),
                             esp_transport_ws_get_read_opcode(ws),
                             esp_transport_ws_get_fin_flag(ws), stageValue);
        if (r == LoxoneWire::Result::Error) return -1;
        if (r == LoxoneWire::Result::Values) acceptTable();
        if (r != LoxoneWire::Result::Reply) return 0;
        reply.clear();
        if (deserializeJson(reply,stream.reply(),stream.size())) return -1;
        JsonVariantConst ll = reply["LL"];
        auto code = ll["Code"].isNull() ? ll["code"] : ll["Code"];
        replyCode = code.is<const char*>() ? atoi(code.as<const char*>()) : code.as<int>();
        return replyCode > 0 ? 1 : -1;
    }

    // One command may be outstanding. Interleaved value tables are still consumed.
    bool request(const String& command) {
        replyCode = 0;
        if (!send(command)) return false;
        uint32_t start = millis();
        while (usable() && millis() - start < ioTimeout) {
            int r = receive(100);
            if (r != 0) return r > 0 && replyCode == 200;
        }
        return false;
    }

private:
    uint32_t generation = networkGeneration.load();
    esp_transport_handle_t tls{}, ws{};
    LoxoneWire::Stream stream;
};

struct Token {
    char text[1536]{};
    time_t renewAt{};
    void forget() { mbedtls_platform_zeroize(text,sizeof(text)); renewAt = 0; }
    bool remember(JsonVariantConst result) {
        const char* t = result["token"] | "";
        size_t n = strlen(t);
        if (!n || n >= sizeof(text)) return false;
        memcpy(text,t,n+1);
        time_t until = (result["validUntil"] | int64_t(0)) + int64_t(1230768000);
        time_t now = time(nullptr);
        renewAt = until > now + 600 ? until - 300 : now + 300;
        return true;
    }
};

bool tokenCommand(Session& session, Token& token, const char* verb) {
    if (!session.request("jdev/sys/getkey")) return false;
    JsonVariantConst value = session.reply["LL"]["value"];
    char hash[65];
    const char* key = value.is<const char*>() ? value.as<const char*>() : (value["key"] | "");
    if (!keyed(value["hashAlg"] | "SHA1",key,token.text,hash)) return false;
    String command = String(verb) + "/" + hash + "/" + urlPart(active.server.user);
    return session.request(command);
}

bool login(Session& session, Token& token) {
    if (*token.text) {
        if (tokenCommand(session,token,"authwithtoken")) return true;
        if (!session.replyCode) return false;
        token.forget();
    }
    const String userPath = urlPart(active.server.user);
    if (!session.request("jdev/sys/getkey2/" + userPath)) return false;
    JsonVariantConst value = session.reply["LL"]["value"];
    const char* alg = value["hashAlg"] | "";
    const char* salt = value["salt"] | "";
    auto md = digestFor(alg);
    if (!md || !*salt || strlen(salt)>128) return false;
    char salted[260], passHash[65], input[132], hash[65];
    uint8_t digest[32];
    int n = snprintf(salted,sizeof(salted),"%s:%s",active.server.password,salt);
    bool ok = n > 0 && size_t(n) < sizeof(salted) &&
        !mbedtls_md(md,reinterpret_cast<uint8_t*>(salted),n,digest);
    if (ok) {
        hex(digest,mbedtls_md_get_size(md),passHash,true);
        snprintf(input,sizeof(input),"%s:%s",active.server.user,passHash);
        ok = keyed(alg,value["key"] | "",input,hash);
    }
    mbedtls_platform_zeroize(salted,sizeof(salted));
    mbedtls_platform_zeroize(passHash,sizeof(passHash));
    mbedtls_platform_zeroize(input,sizeof(input));
    mbedtls_platform_zeroize(digest,sizeof(digest));
    uint8_t mac[6];
    if (!ok || esp_efuse_mac_get_default(mac) != ESP_OK) return false;
    char id[48];
    snprintf(id,sizeof(id),"fe32be01-490d-4200-8062%02x%02x%02x%02x%02x%02x",
             mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
    return session.request(String("jdev/sys/getjwt/")+hash+"/"+userPath+"/4/"+id+"/ZoleeEBUS")
        && token.remember(session.reply["LL"]["value"]);
}

void resetSamples() {
    portENTER_CRITICAL(&lock);
    for (auto& s : slots) {
        s.command = {};
        s.sampled = s.dirty = false;
    }
    portEXIT_CRITICAL(&lock);
}

bool relay(Session& session, size_t i) {
    Slot& s = slots[i];
    portENTER_CRITICAL(&lock);
    bool due = s.dirty && millis() - s.sampleTime < 15000;
    double value = s.output;
    portEXIT_CRITICAL(&lock);
    if (!due) return true;
    char number[32], uuid[37];
    snprintf(number,sizeof(number),"%.8g",value);
    const char* action = active.points[i].action;
    // The Miniserver uses an undivided final 16-digit UUID group.
    size_t at=0;
    for (size_t j=0; action[j]; ++j)
        if (!(j==23 && action[j]=='-')) uuid[at++]=action[j];
    uuid[at]=0;
    bool ok = session.request(String("jdev/sps/io/")+uuid+"/"+number);
    if (!ok && (session.replyCode==0 || session.replyCode==401)) return false;
    if (!ok) detail = "A Miniserver elutasított egy párosított virtuális bemenetet";
    // A definitive command error is retried on a changed value or reconnect.
    portENTER_CRITICAL(&lock);
    if (s.output == value) s.dirty = false;
    portEXIT_CRITICAL(&lock);
    return true;
}

bool run(Session& session, Token& token) {
    if (!session.open()) return false;
    detail = "Miniserver-hitelesítés";
    if (!login(session,token)) return false;
    detail = "Miniserver állapotfeliratkozás";
    if (!session.request("jdev/sps/enablebinstatusupdate")) return false;
    live = true;
    detail = "Kapcsolódva";
    uint32_t heartbeat = millis();
    size_t next = 0;
    while (session.usable()) {
        int result = session.receive(40);
        if (result < 0 || millis() - session.lastRx > 45000) break;
        if (time(nullptr) >= token.renewAt) {
            if (!tokenCommand(session,token,"jdev/sys/refreshjwt") ||
                !token.remember(session.reply["LL"]["value"])) {
                token.forget();
                break;
            }
        }
        if (millis() - heartbeat >= 15000) {
            if (!session.send("keepalive")) break;
            heartbeat = millis();
        }
        // Round-robin, at most one synchronous acknowledgment per iteration.
        if (!relay(session,next)) break;
        next = (next+1)%MaxPoints;
    }
    detail = "Megszakadt a Miniserver-kapcsolat";
    return true;
}

void worker(void*) {
    Token token;
    uint32_t backoff = 2000;
    for (;;) {
        if (!net.load() || time(nullptr) < 1704067200) {
            detail = net.load() ? "Időszinkronra vár a WSS hitelesítéshez" : "Hálózatra vár";
            vTaskDelay(pdMS_TO_TICKS(250));
            continue;
        }
        resetSamples();
        for (auto& s : slots) s.staged = false;
        std::unique_ptr<Session> session(new (std::nothrow) Session());
        if (session && run(*session,token)) backoff = 2000;
        live = false;
        resetSamples();
        session.reset();
        uint32_t start = millis();
        while (net.load() && millis() - start < backoff) vTaskDelay(pdMS_TO_TICKS(100));
        backoff = std::min(backoff*2,uint32_t(30000));
    }
}

// Compact one NVS blob. Most installations have only a few mappings. A single
// replace also keeps server credentials and corresponding mappings together.
constexpr size_t maxKeyBytes = 32;
constexpr size_t packedLimit = sizeof(Config) + MaxPoints * maxKeyBytes + 8;
void defaults(Config& c) {
    memset(&c,0,sizeof(c));
    c.server.port = 443;
}

template <class C, class Fn>
bool visitServer(C& c, Fn f) {
    return f(c.server.host) && f(c.server.user) && f(c.server.password) && f(c.server.ca);
}

template <class Fn>
bool encode(const Config& c, Fn write) {
    if (!visitServer(c,write)) return false;
    for (size_t i = 0; i < MaxPoints && i < AdapterPoints::count(); ++i) {
        const auto& m = c.points[i];
        if (!*m.state && !*m.action) continue;
        const char* key = AdapterPoints::point(i).key;
        if (!*key || strlen(key) >= maxKeyBytes || !write(key) || !write(m.state) || !write(m.action))
            return false;
    }
    return true;
}
} // namespace

bool valid(const Config& c, const char** reason) {
    if (reason) *reason=nullptr;
    if (!visitServer(c,[](const auto& field){return terminated(field,sizeof(field));})) return false;
    if (c.server.host[0]) {
        if (!c.server.port || !*c.server.user || !*c.server.password ||
            !strstr(c.server.ca,"-----BEGIN CERTIFICATE-----") ||
            !strstr(c.server.ca,"-----END CERTIFICATE-----")) return false;
        for (const char* p=c.server.host; *p; ++p)
            if (!isalnum(static_cast<unsigned char>(*p)) && *p!='.' && *p!='-') return false;
    }
    uint8_t uuid[16];
    bool programSource = false;
    for (size_t i = 0; i < MaxPoints; ++i) {
        const Mapping& point = c.points[i];
        if (!terminated(point.state,sizeof(point.state)) || !terminated(point.action,sizeof(point.action))) return false;
        if (!*point.state && !*point.action) continue;
        if (i >= AdapterPoints::count() || (*point.state && !AdapterPoints::point(i).writable)) return false;
        if (*point.action && !AdapterPoints::hasFeedback(i)) return false;
        if (*point.state && !parseUuid(point.state,uuid)) return false;
        if (*point.action && !parseUuid(point.action,uuid)) return false;
        if (*point.state && Boiler::isProgramControl(i)) {
            if (programSource) {
                if (reason) *reason="Az üzemmódhoz egy parancsforrást válassz: a kazán üzemmódját vagy a korábbi be/ki kapcsolót.";
                return false;
            }
            programSource = true;
        }
    }
    return true;
}

bool load(Config& c) {
    defaults(c);
    Preferences nvs;
    if (!nvs.begin("loxone",false)) return false;
    if (!nvs.isKey("config")) return true;
    size_t len = nvs.getBytesLength("config");
    if (len < 3 || len > packedLimit) return false;
    std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[len]);
    if (!buffer || nvs.getBytes("config",buffer.get(),len)!=len || buffer[0]!=2) return false;
    c.server.port = buffer[1] | (uint16_t(buffer[2])<<8);
    size_t offset=3;
    auto nextField = [&](auto& field){
        size_t remaining=len-offset;
        auto* src=reinterpret_cast<const char*>(buffer.get()+offset);
        size_t n=strnlen(src,remaining);
        if (n==remaining || n>=sizeof(field)) return false;
        memcpy(field,src,n+1);
        offset+=n+1;
        return true;
    };
    bool ok = visitServer(c,nextField);
    // Persist stable catalog keys. New firmware can reorder, add, or retire points.
    while (ok && offset < len) {
        char key[maxKeyBytes]{};
        Mapping m{};
        ok = nextField(key) && *key && nextField(m.state) && nextField(m.action);
        if (!ok) break;
        for (size_t i = 0; i < MaxPoints && i < AdapterPoints::count(); ++i) {
            if (strcmp(AdapterPoints::point(i).key,key)) continue;
            if (c.points[i].state[0] || c.points[i].action[0]) { ok = false; break; }
            if (!AdapterPoints::point(i).writable) m.state[0] = 0;
            if (!AdapterPoints::hasFeedback(i)) m.action[0] = 0;
            c.points[i] = m;
            break;
        }
    }
    ok = ok && offset==len && valid(c);
    mbedtls_platform_zeroize(buffer.get(),len);
    if (!ok) defaults(c);
    return ok;
}

bool save(const Config& c) {
    if (!valid(c)) return false;
    size_t len=3;
    if (!encode(c,[&](const char* field){ len+=strlen(field)+1; return true; })) return false;
    std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[len]);
    if (!buffer) return false;
    buffer[0]=2; buffer[1]=uint8_t(c.server.port); buffer[2]=uint8_t(c.server.port>>8);
    size_t offset=3;
    encode(c,[&](const char* field){
        size_t n=strlen(field)+1;
        memcpy(buffer.get()+offset,field,n);
        offset+=n;
        return true;
    });
    Preferences nvs;
    bool ok=nvs.begin("loxone",false) && nvs.putBytes("config",buffer.get(),len)==len;
    mbedtls_platform_zeroize(buffer.get(),len);
    return ok;
}

void begin(const Config& config) {
    if (workerTask || !valid(config) || !*config.server.host) return;
    active=config;
    bool any=false;
    for (size_t i=0;i<MaxPoints;++i) {
        slots[i].hasState=*active.points[i].state && parseUuid(active.points[i].state,slots[i].uuid);
        slots[i].displayGate=i==AdapterPoints::displayActiveIndex();
        any |= slots[i].hasState || *active.points[i].action;
    }
    if (!any) { detail="Nincs párosított érték"; return; }
    if (xTaskCreate(worker,"loxone",8192,nullptr,1,&workerTask)!=pdPASS)
        detail="Nincs memória a Loxone-kapcsolathoz";
}
void tick(bool up) {
    if (net.exchange(up) && !up) {
        ++networkGeneration;
        live=false;
        resetSamples();
    }
}
void publish(uint8_t point,double value) {
    if (!live.load() || point>=MaxPoints || !*active.points[point].action || !std::isfinite(value)) return;
    Slot& s=slots[point];
    portENTER_CRITICAL(&lock);
    if (!s.sampled || s.output!=value) s.dirty=true;
    s.output=value; s.sampled=true; s.sampleTime=millis();
    portEXIT_CRITICAL(&lock);
}
bool takeChange(uint8_t& point,double& value) {
    if (!net.load() || !live.load()) return false;
    bool found=false;
    portENTER_CRITICAL(&lock);
    for (size_t i=0;i<MaxPoints;++i) {
        if (!slots[i].command.pending) continue;
        slots[i].command.pending=false; point=i; value=slots[i].command.input; found=true;
        break;
    }
    portEXIT_CRITICAL(&lock);
    return found;
}
bool connected() { return live.load(); }
const char* status() { return detail.load(); }
} // namespace Loxone
