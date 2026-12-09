#include "../firmware/ota_release.h"

#include <cassert>
#include <cstring>
#include <string>

using namespace AdapterOta::detail;

std::string asset(const char *tag, const char *name = kAssetName, const char *digestPrefix = "sha256:",
                  const char *size = "4096", const char *origin = kAssetRoot) {
    return std::string("{\"name\":\"") + name + "\",\"browser_download_url\":\"" + origin +
        tag + "/" + name + "\",\"size\":" + size + ",\"digest\":\"" + digestPrefix +
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"}";
}

std::string manifest(const char *tag, const std::string &assets) {
    return std::string("{\"tag_name\":\"") + tag + "\",\"ignored\":false,\"assets\":[" + assets + "]}";
}

bool parse(const std::string &json, HostedRelease &out) {
    return parseHostedRelease(json.data(), json.size(), out);
}

int main() {
    HostedRelease release;
    auto good = manifest("v1.0.21", asset("v1.0.21") + "," + asset("v1.0.21", "SHA256SUMS"));
    assert(parse(good, release));
    assert(release.version == 21 && release.size == 4096);
    assert(release.digest[0] == 0x01 && release.digest[31] == 0xef);
    assert(std::strcmp(release.url, "https://zolee.hu/firmware/ebus-loxone-adapter/releases/v1.0.21/zolee-ebus-c6.ota") == 0);
    for (const char *tag : {"v1.0.0", "v1.0.021", "v1.0.-1", "v1.0.4294967296",
                           "v1.0.21-beta", "v1.0.21/", "v1.0.1\\u0000", "v2.0.1"})
        assert(!parse(manifest(tag, asset(tag)), release));
    assert(parse(manifest("v1.0.4294967295", asset("v1.0.4294967295")), release));
    assert(!parse(manifest("v1.0.21", asset("v1.0.20")), release));
    assert(!parse(manifest("v1.0.21", asset("v1.0.21", "SHA256SUMS")), release));
    assert(!parse(manifest("v1.0.21", asset("v1.0.21") + "," + asset("v1.0.21")), release));
    assert(!parse(manifest("v1.0.21", asset("v1.0.21", kAssetName, "sha1:")), release));
    assert(!parse(manifest("v1.0.21", asset("v1.0.21", kAssetName, "sha256:z")), release));
    for (const char *size : {"311", "2097152", "4096.5", "\"4096\"", "-4096", "4294967296"})
        assert(!parse(manifest("v1.0.21", asset("v1.0.21", kAssetName, "sha256:", size)), release));
    assert(!parse(manifest("v1.0.21", asset("v1.0.21", kAssetName, "sha256:", "4096",
        "https://zolee.hu.evil.invalid/firmware/ebus-loxone-adapter/releases/")), release));
    assert(!parse(manifest("v1.0.21", asset("v1.0.21", kAssetName, "sha256:", "4096",
        "http://zolee.hu/firmware/ebus-loxone-adapter/releases/")), release));
    assert(!parse(good.substr(0, good.size() - 2), release));
    assert(!parse(good + std::string(kMaxManifestBytes, ' '), release));
    assert(!parse(good + std::string(1, '\0'), release));
}
