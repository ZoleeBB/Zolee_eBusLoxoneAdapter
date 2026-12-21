#pragma once
#include <IPAddress.h>
namespace AdapterModbus {
void configure(IPAddress client, bool remoteDisplay);
void tick(bool online);
bool live();
const char* status();
}
