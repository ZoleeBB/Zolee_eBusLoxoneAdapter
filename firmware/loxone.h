#pragma once

#include <stddef.h>
#include <stdint.h>

namespace Loxone {
constexpr size_t MaxPoints = 32;

struct Settings {
    char host[128];
    char user[65];
    char password[129];
    char ca[4097];
    uint16_t port;
};

struct Mapping {
    char state[37];  // Miniserver numeric state UUID → boiler command or display active level
    char action[37]; // boiler sample or adapter uptime → Miniserver virtual input action UUID
};

struct Config {
    Settings server;
    Mapping points[MaxPoints];
};

bool valid(const Config& config, const char** reason = nullptr);
bool load(Config& config);
bool save(const Config& config);
// Copies the configuration. Saved changes take effect after restart.
void begin(const Config& config);
void tick(bool networkUp);
void publish(uint8_t point, double value);
bool takeChange(uint8_t& point, double& value);
bool connected();
const char* status();
}
