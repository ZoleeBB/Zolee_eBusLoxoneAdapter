#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

#ifndef OTA_RECEIVER_HOST_TEST
#include <esp_app_format.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#endif

namespace AdapterOta::detail {
constexpr char kMagic[] = "Zolee-eBUS-C6-v1";
constexpr char kMarker[16] = "ZEBUS-REL-C6-v1";

struct ReleaseIdentity {
    char target[16];
    uint32_t version;
};
static_assert(sizeof(ReleaseIdentity) == 20);

struct Envelope {
    char magic[16];
    uint32_t version;
    uint32_t length;
    uint8_t digest[32];
};
static_assert(sizeof(Envelope) == 56 && sizeof(kMagic) == 17);

class Receiver {
public:
    bool feed(const uint8_t *bytes, size_t count, uint32_t installed, uint32_t failedBuild,
              uint32_t expectedRelease = 0, uint32_t expectedPackageSize = 0) {
        if (headerBytes < sizeof(header)) {
            const size_t n = std::min(count, sizeof(header) - headerBytes);
            memcpy(reinterpret_cast<uint8_t *>(&header) + headerBytes, bytes, n);
            headerBytes += n;
            bytes += n;
            count -= n;
            if (headerBytes < sizeof(header)) return true;
            if (memcmp(header.magic, kMagic, sizeof(header.magic)) != 0)
                return fail("Másik eszközhöz tartozó vagy hibás OTA fájl");
            if (header.version == 0) return fail("Érvénytelen kiadásszám");
            if (expectedRelease && header.version != expectedRelease)
                return fail("A kiadásszám nem egyezik a közzétett csomagéval");
            if (expectedPackageSize &&
                (expectedPackageSize < sizeof(header) || header.length != expectedPackageSize - sizeof(header)))
                return fail("A firmware mérete nem egyezik a közzétett csomagéval");
            if (header.version == failedBuild) {
                current = true;
                return fail("Ezt a kiadást a rendszer már visszaállította");
            }
            if (header.version <= installed) {
                current = true;
                return fail("A telepített verzió azonos vagy újabb");
            }
            slot = esp_ota_get_next_update_partition(nullptr);
            if (!slot || header.length < 256 || header.length > slot->size)
                return fail("A firmware mérete hibás");
            memcpy(marker, kMarker, sizeof(kMarker));
            memcpy(marker + sizeof(kMarker), &header.version, sizeof(header.version));
        }
        if (count > header.length - received) return fail("Túl hosszú firmware");
        if (received < sizeof(imageHeader)) {
            const size_t n = std::min(count, sizeof(imageHeader) - received);
            memcpy(reinterpret_cast<uint8_t *>(&imageHeader) + received, bytes, n);
            received += n;
            bytes += n;
            count -= n;
            if (received < sizeof(imageHeader)) return true;
            if (imageHeader.magic != ESP_IMAGE_HEADER_MAGIC || imageHeader.chip_id != ESP_CHIP_ID_ESP32C6)
                return fail("A firmware nem ESP32-C6 alkalmazás");
            if (esp_ota_begin(slot, OTA_WITH_SEQUENTIAL_WRITES, &handle) != ESP_OK)
                return fail("Az OTA partíció nem nyitható meg");
            active = true;
            mbedtls_sha256_init(&sha);
            if (mbedtls_sha256_starts(&sha, 0) != 0 ||
                !write(reinterpret_cast<const uint8_t *>(&imageHeader), sizeof(imageHeader)))
                return fail("A firmware írása sikertelen");
        }
        if (count && !write(bytes, count)) return fail("A firmware írása sikertelen");
        received += count;
        return true;
    }

    bool finish() {
        if (!active || received != header.length || !foundMarker)
            return fail("Hiányos vagy eltérő célú firmware");
        uint8_t digest[32];
        if (mbedtls_sha256_finish(&sha, digest) != 0 || memcmp(digest, header.digest, sizeof(digest)) != 0)
            return fail("Eltérő SHA-256, frissítés megszakítva");
        // esp_ota_end consumes the handle even if image verification fails.
        const esp_err_t valid = esp_ota_end(handle);
        active = false;
        mbedtls_sha256_free(&sha);
        if (valid != ESP_OK || esp_ota_set_boot_partition(slot) != ESP_OK)
            return fail("A firmware ellenőrzése vagy aktiválása sikertelen");
        return true;
    }

    void reset() {
        if (active) {
            esp_ota_abort(handle);
            mbedtls_sha256_free(&sha);
        }
        *this = Receiver{};
    }

    uint32_t release() const { return header.version; }
    const char *reason = "";
    bool current = false;

private:
    bool fail(const char *description) {
        reason = description;
        return false;
    }

    bool write(const uint8_t *bytes, size_t count) {
        // Recognize an identity even if it straddles two HTTP chunks.
        for (size_t i = 0; i < count && !foundMarker; i++) {
            if (bytes[i] == marker[matched]) {
                foundMarker = ++matched == sizeof(marker);
            } else {
                matched = bytes[i] == marker[0] ? 1 : 0;
            }
        }
        return mbedtls_sha256_update(&sha, bytes, count) == 0 &&
               esp_ota_write(handle, bytes, count) == ESP_OK;
    }

    Envelope header{};
    esp_image_header_t imageHeader{};
    const esp_partition_t *slot = nullptr;
    mbedtls_sha256_context sha{};
    esp_ota_handle_t handle{};
    uint8_t marker[sizeof(ReleaseIdentity)]{};
    size_t matched = 0, headerBytes = 0, received = 0;
    bool foundMarker = false, active = false;
};

} // namespace AdapterOta::detail
