#pragma once

#include "boiler.h"
#include <esp_timer.h>

namespace AdapterPoints {
inline size_t uptimeIndex() { return Boiler::count(); }
inline size_t count() { return Boiler::count()+1; }
inline const Boiler::Point& point(size_t index) {
  static constexpr Boiler::Point uptime{"uptime","Adapter üzemideje","perc",false};
  return index==uptimeIndex()?uptime:Boiler::point(index);
}
inline uint32_t uptimeMinutes() { return esp_timer_get_time()/60000000LL; }
}
