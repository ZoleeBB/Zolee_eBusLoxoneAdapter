#include "ota.h"
#include "ota_receiver.h"

#include <Arduino.h>
#include <Preferences.h>
#include <atomic>
#include <ctime>
#include <cstring>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>

#ifndef ZOLEE_RELEASE_NUMBER
#define ZOLEE_RELEASE_NUMBER 0U
#endif

// The stock Arduino hook otherwise confirms the app before setup() has run.
extern "C" bool verifyRollbackLater() { return true; }

namespace AdapterOta {
namespace {
constexpr char kReleaseUrl[] =
    "https://github.com/ZoleeBB/Zolee_eBusLoxoneAdapter/releases/latest/download/zolee-ebus-c6.ota";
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

bool feed(const uint8_t *data, size_t size) {
    if (receiver.feed(data, size, version(), failedBuild)) return true;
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

bool allowedUrl(const String &url) {
    return url.startsWith("https://github.com/") ||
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

void checkRelease() {
    String url = kReleaseUrl;
    for (unsigned hop = 0; hop < 5 && allowedUrl(url); ++hop) {
        String location;
        esp_http_client_config_t config{};
        config.url = url.c_str();
        config.crt_bundle_attach = esp_crt_bundle_attach;
        config.timeout_ms = 8000;
        config.disable_auto_redirect = true;
        config.event_handler = responseHeader;
        config.user_data = &location;
        config.buffer_size = 4096; // GitHub CDN redirect header includes a signed URL.
        esp_http_client_handle_t http = esp_http_client_init(&config);
        if (!http) break;
        if (esp_http_client_open(http, 0) != ESP_OK) {
            esp_http_client_cleanup(http);
            break;
        }
        esp_http_client_fetch_headers(http);
        const int statusCode = esp_http_client_get_status_code(http);
        if (statusCode == 301 || statusCode == 302 || statusCode == 303 ||
            statusCode == 307 || statusCode == 308) {
            esp_http_client_cleanup(http);
            if (url.startsWith("https://github.com/") && location.startsWith("/") && !location.startsWith("//"))
                location = String("https://github.com") + location;
            url = location;
            continue;
        }
        if (statusCode != 200) {
            esp_http_client_cleanup(http);
            break;
        }
        uint8_t buffer[1536];
        const uint32_t deadline = millis() + 5 * 60 * 1000;
        while (!due(millis(), deadline)) {
            const int n = esp_http_client_read(http, reinterpret_cast<char *>(buffer), sizeof(buffer));
            if (n <= 0) {
                if (n == 0 && esp_http_client_is_complete_data_received(http)) {
                    finish();
                } else {
                    message.store("Megszakadt a letöltés");
                }
                break;
            }
            if (!feed(buffer, n)) break;
        }
        if (due(millis(), deadline) && owner.load() != Owner::Reboot) message.store("Letöltési időtúllépés");
        esp_http_client_cleanup(http);
        if (receiver.current || owner.load() == Owner::Reboot) remember(checkingDate);
        return;
    }
    message.store("A GitHub kiadás nem érhető el");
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
    message.store("GitHub kiadás ellenőrzése");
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
