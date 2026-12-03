#pragma once

#include <stddef.h>

namespace Boiler {
struct Point {
  const char* key;
  const char* label;
  const char* unit;
  bool writable;
};

// Methods run in the Arduino loop. Keep keys stable across firmware releases.
size_t count();
const Point& point(size_t index);
bool isProgramControl(size_t index);
void begin();
void tick();
void setLinked(size_t index, bool telemetry, bool commands);
bool read(size_t index, float& value);
// Accepted changes are checked against the live boiler and then read back.
bool command(size_t index, double value);
void cancelCommands();
const char* status();
}
