#pragma once
namespace AdapterDisplay {
bool configured();
bool save(bool enabled);
void begin();
bool running();
void pause(bool suspended);
void tick(bool loxoneLive);
const char* status();
}
