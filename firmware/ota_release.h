#pragma once

#include <ArduinoJson.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string_view>

namespace AdapterOta::detail {
constexpr char kManifestUrl[] = "https://zolee.hu/firmware/ebus-loxone-adapter/stable.json";
constexpr char kAssetRoot[] = "https://zolee.hu/firmware/ebus-loxone-adapter/releases/";
constexpr char kAssetName[] = "zolee-ebus-c6.ota";
constexpr size_t kMaxManifestBytes = 8192;
constexpr uint32_t kMaxAssetBytes = 0x1f0000 + 56;

struct HostedRelease {
    uint32_t version = 0;
    uint32_t size = 0;
    uint8_t digest[32]{};
    char url[160]{};
};

inline bool parseReleaseTag(std::string_view tag, uint32_t &out) {
    constexpr std::string_view prefix = "v1.0.";
    if (tag.substr(0, prefix.size()) != prefix) return false;
    tag.remove_prefix(prefix.size());
    if (tag.empty() || tag.size() > 10 || tag.front() == '0') return false;
    uint32_t version = 0;
    for (const char digit : tag) {
        if (digit < '0' || digit > '9') return false;
        const auto n = static_cast<uint32_t>(digit - '0');
        if (version > (std::numeric_limits<uint32_t>::max() - n) / 10) return false;
        version = version * 10 + n;
    }
    out = version;
    return true;
}

inline int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

inline bool parseDigest(std::string_view digest, uint8_t (&out)[32]) {
    constexpr std::string_view prefix = "sha256:";
    if (digest.size() != prefix.size() + 64 || digest.substr(0, prefix.size()) != prefix) return false;
    digest.remove_prefix(prefix.size());
    for (size_t i = 0; i < sizeof(out); ++i) {
        const int hi = hexDigit(digest[i * 2]), lo = hexDigit(digest[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<uint8_t>(hi * 16 + lo);
    }
    return true;
}

inline std::string_view jsonText(ArduinoJson::JsonVariantConst value) {
    const auto text = value.as<ArduinoJson::JsonString>();
    return text ? std::string_view(text.c_str(), text.size()) : std::string_view{};
}

inline bool parseHostedRelease(const char *data, size_t length, HostedRelease &out) {
    if (!data || length == 0 || length > kMaxManifestBytes || std::memchr(data, 0, length))
        return false;
    ArduinoJson::JsonDocument filter;
    filter["tag_name"] = true;
    filter["assets"][0]["name"] = true;
    filter["assets"][0]["browser_download_url"] = true;
    filter["assets"][0]["size"] = true;
    filter["assets"][0]["digest"] = true;
    ArduinoJson::JsonDocument json;
    if (ArduinoJson::deserializeJson(json, data, length,
            ArduinoJson::DeserializationOption::Filter(filter),
            ArduinoJson::DeserializationOption::NestingLimit(6))) return false;

    const auto tag = jsonText(json["tag_name"]);
    HostedRelease release;
    if (!parseReleaseTag(tag, release.version)) return false;
    const int written = std::snprintf(release.url, sizeof(release.url), "%s%.*s/%s",
        kAssetRoot, static_cast<int>(tag.size()), tag.data(), kAssetName);
    if (written <= 0 || static_cast<size_t>(written) >= sizeof(release.url)) return false;

    bool found = false;
    for (ArduinoJson::JsonObjectConst asset : json["assets"].as<ArduinoJson::JsonArrayConst>()) {
        if (jsonText(asset["name"]) != kAssetName) continue;
        if (found || jsonText(asset["browser_download_url"]) != release.url || !asset["size"].is<uint32_t>())
            return false;
        release.size = asset["size"].as<uint32_t>();
        if (release.size < 256 + 56 || release.size > kMaxAssetBytes ||
            !parseDigest(jsonText(asset["digest"]), release.digest)) return false;
        found = true;
    }
    if (found) out = release;
    return found;
}
}
