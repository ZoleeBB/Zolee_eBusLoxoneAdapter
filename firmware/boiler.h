#pragma once

#include <stddef.h>
#include <stdint.h>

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
// Local read-only consumers share the scheduler and cache with paired telemetry.
void setLocalReadMask(uint32_t mask);
bool readLocal(size_t index, float& value);
bool responding();
enum class ScanState : uint8_t { Idle, Running, Complete, Failed };
enum class ScanValue : uint8_t { Pending, Available, Unavailable };
struct ScanInfo {
  ScanState state;
  size_t finished;
  const char* message;
  uint32_t startedAt;
};
// One RAM-only snapshot, independent of Loxone mappings. Repeated starts while
// running share the same scan. Cancellation reasons must have static lifetime.
bool startScan();
void cancelScan(const char* reason);
ScanInfo scanInfo();
ScanValue scanValue(size_t index, float& value);
// Accepted changes are checked against the live boiler and then read back.
uint16_t commandResult();
unsigned wireScale(size_t index);
bool legalCommand(size_t index,double value);
bool command(size_t index, double value);
void cancelCommands();
const char* status();
}
