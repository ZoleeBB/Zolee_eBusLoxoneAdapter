#include "ota.h"
#include "ota_receiver.h"
#include "ota_release.h"

#include <Arduino.h>
#include <Preferences.h>
#include <atomic>
#include <ctime>
#include <cstring>
#include <memory>
#include <new>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>

#ifndef ZOLEE_RELEASE_NUMBER
#define ZOLEE_RELEASE_NUMBER 0U
#endif

// The stock Arduino hook otherwise confirms the app before setup() has run.
extern "C" bool verifyRollbackLater() { return true; }

namespace AdapterOta {
namespace {
constexpr char kLegacyReleaseUrl[] =
    "https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest/download/zolee-ebus-c6.ota";
using detail::HostedRelease;
using detail::Receiver;
// The packager checks this exact in-image identity against the OTA envelope.
const volatile detail::ReleaseIdentity kBuild = {"ZEBUS-REL-C6-v1", ZOLEE_RELEASE_NUMBER};

enum class Owner { Idle, Web, Network, Reboot };
std::atomic<Owner> owner{Owner::Idle};
std::atomic<const char *> message{"Készenlét"};
uint32_t rebootAt;
uint32_t lastPollMs;
uint32_t lastAttemptMs;
uint32_t lastWebData;
std::atomic<uint32_t> checkedDate{0};
uint32_t checkingDate;
uint32_t validateAt;
std::atomic<bool> pendingValidation{false};
uint32_t failedBuild = 0;

Receiver receiver;

bool feed(const uint8_t *data, size_t size, const HostedRelease *release = nullptr) {
    if (receiver.feed(data, size, version(), failedBuild,
                      release ? release->version : 0, release ? release->size : 0)) return true;
    message.store(receiver.reason);
    return false;
}

bool finish() {
    if (!receiver.finish()) {
        message.store(receiver.reason);
        return false;
    }
    Preferences prefs;
    if (prefs.begin("ota", false)) {
        prefs.putUInt("candidate", receiver.release());
        prefs.end();
    }
    message.store("Frissítés kész, újraindítás");
    rebootAt = millis() + 1500;
    owner.store(Owner::Reboot);
    return true;
}

bool due(uint32_t now, uint32_t when) {
    return static_cast<int32_t>(now - when) >= 0;
}

void remember(uint32_t day) {
    checkedDate.store(day);
    Preferences prefs;
    if (prefs.begin("ota", false)) {
        prefs.putUInt("date", day);
        prefs.end();
    }
}

bool allowedLegacyUrl(const String &url) {
    return url.startsWith("https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/") ||
           url.startsWith("https://release-assets.githubusercontent.com/") ||
           url.startsWith("https://objects.githubusercontent.com/");
}

esp_err_t responseHeader(esp_http_client_event_t *event) {
    if (event->event_id == HTTP_EVENT_ON_HEADER &&
        strcasecmp(event->header_key, "Location") == 0 && strlen(event->header_value) <= 3072) {
        *static_cast<String *>(event->user_data) = event->header_value;
    }
    return ESP_OK;
}

struct HttpResponse {
    esp_http_client_handle_t http = nullptr;
    int64_t length = -1;
    int code = 0;

    HttpResponse(const char *url, String *location = nullptr) {
        esp_http_client_config_t config{};
        config.url = url;
        config.crt_bundle_attach = esp_crt_bundle_attach;
        config.timeout_ms = 8000;
        config.disable_auto_redirect = true;
        if (location) {
            config.event_handler = responseHeader;
            config.user_data = location;
            config.buffer_size = 4096; // GitHub CDN redirect header includes a signed URL.
        }
        http = esp_http_client_init(&config);
        if (!http || esp_http_client_open(http, 0) != ESP_OK) return;
        length = esp_http_client_fetch_headers(http);
        code = esp_http_client_get_status_code(http);
    }

    ~HttpResponse() { if (http) esp_http_client_cleanup(http); }
    HttpResponse(const HttpResponse &) = delete;
    HttpResponse &operator=(const HttpResponse &) = delete;
};

enum class ManifestResult { Ready, Unavailable, Invalid };

ManifestResult fetchHostedRelease(HostedRelease &release) {
    HttpResponse response(detail::kManifestUrl);
    // Temporary hosting failures or a not-yet-deployed endpoint may use the old source.
    if (response.code <= 0 || response.code == 404 ||
        (response.code >= 500 && response.code <= 599)) return ManifestResult::Unavailable;
    if (response.code != 200 || response.length > static_cast<int64_t>(detail::kMaxManifestBytes))
        return ManifestResult::Invalid;

    std::unique_ptr<char[]> json(new (std::nothrow) char[detail::kMaxManifestBytes + 1]);
    if (!json) return ManifestResult::Invalid;
    size_t read = 0;
    const uint32_t deadline = millis() + 20000;
    while (!due(millis(), deadline)) {
        const int n = esp_http_client_read(response.http, json.get() + read,
            detail::kMaxManifestBytes + 1 - read);
        if (n < 0) return ManifestResult::Unavailable;
        if (n == 0) {
            if (!esp_http_client_is_complete_data_received(response.http)) return ManifestResult::Unavailable;
            return detail::parseHostedRelease(json.get(), read, release)
                ? ManifestResult::Ready : ManifestResult::Invalid;
        }
        read += static_cast<size_t>(n);
        if (read > detail::kMaxManifestBytes) return ManifestResult::Invalid;
    }
    return ManifestResult::Unavailable;
}

class DownloadDigest {
public:
    DownloadDigest() { mbedtls_sha256_init(&sha); }
    ~DownloadDigest() { mbedtls_sha256_free(&sha); }
    bool start() { return mbedtls_sha256_starts(&sha, 0) == 0; }
    bool add(const uint8_t *bytes, size_t size) { return mbedtls_sha256_update(&sha, bytes, size) == 0; }
    bool matches(const uint8_t *expected) {
        uint8_t buffer[32];
        return mbedtls_sha256_finish(&sha, buffer) == 0 &&
            memcmp(buffer, expected, sizeof(buffer)) == 0;
    }
private:
    mbedtls_sha256_context sha;
};

void downloadRelease(const HttpResponse &response, const HostedRelease *release = nullptr) {
    DownloadDigest digest;
    if (release && ((response.length > 0 && response.length != release->size) || !digest.start())) {
        message.store("A csomag közzétett mérete vagy ellenőrzőösszege hibás");
        return;
    }
    size_t read = 0;
    uint8_t buffer[1536];
    const uint32_t deadline = millis() + 5 * 60 * 1000;
    while (!due(millis(), deadline)) {
        const int n = esp_http_client_read(response.http, reinterpret_cast<char *>(buffer), sizeof(buffer));
        if (n <= 0) {
            if (n != 0 || !esp_http_client_is_complete_data_received(response.http)) {
                message.store("Megszakadt a letöltés");
            } else if (release && (read != release->size || !digest.matches(release->digest))) {
                message.store("A letöltött csomag nem egyezik az ellenőrzőösszeggel");
            } else {
                finish();
            }
            if (owner.load() == Owner::Reboot) remember(checkingDate);
            return;
        }
        const auto size = static_cast<size_t>(n);
        if (release && (size > release->size - read || !digest.add(buffer, size))) {
            message.store("A csomag nagyobb a közzétett méretnél vagy nem ellenőrizhető");
            return;
        }
        read += size;
        if (!feed(buffer, size, release)) {
            if (receiver.current) remember(checkingDate);
            return;
        }
    }
    message.store("Letöltési időtúllépés");
}

void checkLegacyRelease() {
    String url = kLegacyReleaseUrl;
    for (unsigned hop = 0; hop < 5 && allowedLegacyUrl(url); ++hop) {
        String location;
        HttpResponse response(url.c_str(), &location);
        if (response.code == 301 || response.code == 302 || response.code == 303 ||
            response.code == 307 || response.code == 308) {
            if (url.startsWith("https://github.com/") && location.startsWith("/") && !location.startsWith("//"))
                location = String("https://github.com") + location;
            url = location;
            continue;
        }
        if (response.code != 200) break;
        downloadRelease(response);
        return;
    }
    message.store("A Zolee és a tartalék GitHub-frissítési csatorna nem érhető el");
}

void checkRelease() {
    HostedRelease release;
    switch (fetchHostedRelease(release)) {
    case ManifestResult::Unavailable:
        checkLegacyRelease();
        return;
    case ManifestResult::Invalid:
        message.store("A Zolee frissítési jegyzéke hibás");
        return;
    case ManifestResult::Ready:
        break;
    }
    if (release.version == failedBuild) {
        message.store("Ezt a kiadást a rendszer már visszaállította");
        remember(checkingDate);
        return;
    }
    if (release.version <= version()) {
        message.store("A telepített verzió azonos vagy újabb");
        remember(checkingDate);
        return;
    }
    HttpResponse response(release.url);
    if (response.code != 200) {
        message.store("A közzétett Zolee frissítőcsomag nem érhető el");
        return;
    }
    downloadRelease(response, &release);
}

void worker(void *) {
    checkRelease();
    receiver.reset();
    Owner expected = Owner::Network;
    owner.compare_exchange_strong(expected, Owner::Idle);
    vTaskDelete(nullptr);
}
}

bool updating() { return pendingValidation || owner.load() != Owner::Idle; }
uint32_t version() { return kBuild.version; }
const char *status() { return message.load(); }

void begin() {
    Preferences prefs;
    if (prefs.begin("ota", true)) {
        checkedDate.store(prefs.getUInt("date", 0));
        const uint32_t candidate = prefs.getUInt("candidate", 0);
        if (candidate > version() && esp_ota_get_last_invalid_partition()) failedBuild = candidate;
        prefs.end();
    }
    esp_ota_img_states_t state;
    pendingValidation = esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
                        state == ESP_OTA_IMG_PENDING_VERIFY;
    validateAt = millis() + 30000;
}

void tick(bool connected, bool nightlyEnabled) {
    const uint32_t now = millis();
    if (pendingValidation) {
        if (due(now, validateAt)) {
            Preferences prefs;
            if (prefs.begin("ota", false) && esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
                prefs.remove("candidate");
                prefs.end();
                pendingValidation = false;
            } else {
                message.store("Az indítási ellenőrzés sikertelen, visszaállítás");
                esp_ota_mark_app_invalid_rollback_and_reboot();
                validateAt = now + 30000;
            }
        }
        return;
    }
    const Owner state = owner.load();
    if (state == Owner::Reboot) {
        if (due(now, rebootAt)) ESP.restart();
        return;
    }
    if (state == Owner::Web && now - lastWebData > 60000) {
        abortUpload();
        return;
    }
    if (state != Owner::Idle || !nightlyEnabled || !connected || now - lastPollMs < 1000) return;
    lastPollMs = now;
    const time_t epoch = time(nullptr);
    struct tm local{};
    if (!localtime_r(&epoch, &local) || local.tm_year < 124 || local.tm_hour != 0) return;
    const uint32_t today = (local.tm_year + 1900) * 1000 + local.tm_yday + 1;
    if (today == checkedDate.load() ||
        (checkingDate == today && now - lastAttemptMs < 15 * 60 * 1000)) return;
    Owner expected = Owner::Idle;
    if (!owner.compare_exchange_strong(expected, Owner::Network)) return;
    lastAttemptMs = now;
    checkingDate = today;
    message.store("Zolee firmware-kiadás ellenőrzése");
    if (xTaskCreate(worker, "nightly_ota", 12288, nullptr, 1, nullptr) != pdPASS) {
        message.store("Nincs elegendő szabad memória");
        owner.store(Owner::Idle);
    }
}

bool startUpload() {
    if (pendingValidation) return false;
    Owner expected = Owner::Idle;
    if (!owner.compare_exchange_strong(expected, Owner::Web)) return false;
    receiver.reset();
    lastWebData = millis();
    message.store("Firmware feltöltése");
    return true;
}

bool writeUpload(const uint8_t *data, size_t length) {
    if (owner.load() != Owner::Web) return false;
    lastWebData = millis();
    if (feed(data, length)) return true;
    receiver.reset();
    owner.store(Owner::Idle);
    return false;
}

bool finishUpload() {
    if (owner.load() != Owner::Web) return false;
    if (finish()) return true;
    receiver.reset();
    owner.store(Owner::Idle);
    return false;
}

void abortUpload() {
    if (owner.load() == Owner::Web) {
        receiver.reset();
        message.store("Feltöltés megszakítva");
        owner.store(Owner::Idle);
    }
}
}
