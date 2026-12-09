// Use OpenSSL SHA-256 on the host and a mock inactive flash partition.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <openssl/sha.h>

using Buffer = std::vector<uint8_t>;
struct __attribute__((packed)) esp_image_header_t {
    uint8_t magic, metadata[11];
    uint16_t chip_id;
    uint8_t remaining[10];
};
constexpr int ESP_IMAGE_HEADER_MAGIC = 0xe9, ESP_CHIP_ID_ESP32C6 = 13;
constexpr int ESP_OK = 0, OTA_WITH_SEQUENTIAL_WRITES = -1;
using esp_ota_handle_t = int;
using esp_err_t = int;
struct esp_partition_t { size_t size = 0x1f0000; } partition;
Buffer writes;
bool selected, active, invalidApp;
const esp_partition_t *esp_ota_get_next_update_partition(void *) { return &partition; }
int esp_ota_begin(const esp_partition_t *, int, int *out) {
    assert(!active); *out = 42; active = true; writes.clear(); return ESP_OK;
}
int esp_ota_write(int handle, const uint8_t *bytes, size_t size) {
    assert(handle == 42 && active); writes.insert(writes.end(), bytes, bytes + size); return ESP_OK;
}
int esp_ota_end(int handle) {
    assert(handle == 42 && active); active = false; return invalidApp ? -1 : ESP_OK;
}
int esp_ota_abort(int handle) { assert(handle == 42 && active); active = false; return ESP_OK; }
int esp_ota_set_boot_partition(const esp_partition_t *) { selected = true; return ESP_OK; }
using mbedtls_sha256_context = SHA256_CTX;
void mbedtls_sha256_init(SHA256_CTX *) {}
void mbedtls_sha256_free(SHA256_CTX *) {}
int mbedtls_sha256_starts(SHA256_CTX *s, int) { return !SHA256_Init(s); }
int mbedtls_sha256_update(SHA256_CTX *s, const uint8_t *bytes, size_t size) {
    return !SHA256_Update(s, bytes, size);
}
int mbedtls_sha256_finish(SHA256_CTX *s, uint8_t *out) { return !SHA256_Final(out, s); }

#define OTA_RECEIVER_HOST_TEST
#include "../firmware/ota_receiver.h"

using namespace AdapterOta::detail;
Buffer makePackage(uint32_t version = 6) {
    Buffer payload(1024);
    payload[0] = 0xe9;
    payload[12] = 13;
    memcpy(payload.data() + 487, kMarker, 16);
    memcpy(payload.data() + 503, &version, 4);
    Envelope header{};
    memcpy(header.magic, kMagic, 16);
    header.length = payload.size();
    header.version = version;
    SHA256(payload.data(), payload.size(), header.digest);
    Buffer all(sizeof(header));
    memcpy(all.data(), &header, sizeof(header));
    all.insert(all.end(), payload.begin(), payload.end());
    return all;
}

bool receive(const Buffer &bytes, size_t chunk, uint32_t quarantined = 0,
             uint32_t expectedRelease = 0, uint32_t expectedPackageSize = 0) {
    Receiver receiver;
    selected = false;
    bool ok = true;
    for (size_t pos = 0; ok && pos < bytes.size(); pos += chunk)
        ok = receiver.feed(bytes.data() + pos, std::min(chunk, bytes.size() - pos), 5, quarantined,
                           expectedRelease, expectedPackageSize);
    if (ok) ok = receiver.finish();
    receiver.reset();
    assert(selected == ok && !active);
    return ok;
}

int main() {
    const auto good = makePackage();
    for (size_t chunk = 1; chunk <= good.size(); ++chunk) {
        assert(receive(good, chunk));
        assert(writes == Buffer(good.begin() + sizeof(Envelope), good.end()));
    }
    for (size_t end = 0; end < good.size(); ++end)
        assert(!receive(Buffer(good.begin(), good.begin() + end), 7));
    assert(!receive(makePackage(5), 14) && !receive(makePackage(1), 5) && !receive(makePackage(0), 11));
    for (auto offset : {0, 25, 55, 56, 68, 700}) {
        auto wrong = good; wrong[offset] ^= 3; assert(!receive(wrong, 3));
    }
    auto longFile = good; longFile.push_back(4); assert(!receive(longFile, 15));
    auto other = good; other[56 + 490] ^= 55;
    SHA256(other.data() + 56, other.size() - 56, other.data() + 24);
    assert(!receive(other, 31) && !receive(good, 42, 6));
    assert(receive(good, 7, 0, 6, good.size()));
    assert(!receive(good, 7, 0, 7, good.size()));
    assert(!receive(good, 7, 0, 5, good.size()));
    assert(!receive(good, 7, 0, 6, good.size() + 1));
    assert(!receive(good, 7, 0, 6, good.size() - 1));
    assert(!receive(good, 7, 0, 6, sizeof(Envelope) - 1));
    invalidApp = true; assert(!receive(good, 37));
}
