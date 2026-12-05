#pragma once

#include "boiler.h"
#include <esp_timer.h>

namespace AdapterPoints {
inline size_t uptimeIndex() { return Boiler::count(); }
inline size_t displayActiveIndex() { return Boiler::count()+1; }
inline size_t count() { return Boiler::count()+2; }
inline bool hasFeedback(size_t index) { return index<=uptimeIndex(); }
inline const Boiler::Point& point(size_t index) {
  static constexpr Boiler::Point uptime{"uptime","Adapter üzemideje","perc",false};
  static constexpr Boiler::Point display{"display_active","Kijelző aktív","",true};
  if (index==displayActiveIndex()) return display;
  return index==uptimeIndex()?uptime:Boiler::point(index);
}
inline uint32_t uptimeMinutes() { return esp_timer_get_time()/60000000LL; }
}
