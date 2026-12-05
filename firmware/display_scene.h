#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <climits>

namespace RoundPanel {
enum Field { Program, Operating, Flow, FlowTarget, ReturnTemp, Outdoor, Tank, TankSet,
             Pressure, Flame, Modulation, Flue, Pump, PumpSpeed, Thermostat, Fault, FieldCount };
constexpr int Missing=INT_MIN;
struct Snapshot {
  bool ebus=false, loxone=false;
  // Temperatures in tenths of a degree, pressure in hundredths of a bar.
  std::array<int,FieldCount> values;
  Snapshot() { values.fill(Missing); }
};
enum class Theme : uint8_t { Heating, Water, Idle, Off, Pending, Offline };
struct Rect { int16_t x=0,y=0,w=0,h=0; };
struct Stamp {
  int16_t x,y;
  uint16_t color;
  uint8_t mask, width, group;
};
struct Scene {
  Theme theme=Theme::Offline;
  uint8_t tile=0, segments=0, count=0;
  Stamp stamps[128];
};
struct Changes {
  Rect areas[68];
  uint8_t count=0;
};
constexpr int Side=360;
// All memory belongs to the caller. Unchanged scenes yield no transfer rectangles.
void compose(const Snapshot& values, Scene& scene);
void changes(const Scene* previous, const Scene& scene, Changes& result);
void render(const Scene& scene, Rect clip, uint16_t* pixels);
}
