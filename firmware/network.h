#pragma once
#include <Arduino.h>
#include <IPAddress.h>

namespace AdapterNet {
void begin(bool displayOwnsSpi = false);
void tick();
bool connected();
bool provisioning();
bool wired();
String address();
String apName();
bool isPortalClient(IPAddress localAddress);

String scanNetworksJson();
bool tryCredentials(const String &ssid, const String &password);
String provisionStatus();
String addressSettingsJson();
bool resetSettings();
bool saveAddress(bool dhcp, const String &ip, const String &gateway, const String &mask,
                 const String &dns, const String &ntp, bool publicNtp);
}
