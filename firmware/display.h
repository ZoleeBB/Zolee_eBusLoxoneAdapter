#pragma once
#include <cstdint>
namespace AdapterDisplay {
bool configured();
uint8_t brightness();
bool save(bool enabled, uint8_t percent);
void begin();
bool running();
bool active();
void setActive(bool on);
void pause(bool suspended);
void tick(bool loxoneLive);
const char* status();
}
