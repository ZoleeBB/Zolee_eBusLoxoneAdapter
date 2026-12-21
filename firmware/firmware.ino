#include <Arduino.h>
#include <esp_task_wdt.h>

#include "adapter_points.h"
#include "display.h"
#include "modbus.h"
#include "network.h"
#include "ota.h"
#include "web.h"

namespace { bool watchdogActive; }

void setup() {
  Serial.begin(115200);
  Boiler::begin();
  const bool displayEnabled = AdapterDisplay::configured();
  AdapterNet::begin(displayEnabled);
  AdapterOta::begin();
  AdapterWeb::begin();
  if (displayEnabled) AdapterDisplay::begin();
  // Preserve the pinned C6 core's idle-task policy. Only a completed loop feeds this task.
  const esp_task_wdt_config_t config{120000, 0, true};
  esp_err_t err=esp_task_wdt_reconfigure(&config);
  if (err==ESP_ERR_INVALID_STATE) err=esp_task_wdt_init(&config);
  if (err==ESP_OK) err=esp_task_wdt_add(nullptr);
  watchdogActive=err==ESP_OK;
  if (!watchdogActive) Serial.printf("Loop watchdog: %s\n",esp_err_to_name(err));
}

void loop() {
  AdapterNet::tick();
  AdapterWeb::tick();
  const bool online = AdapterNet::connected();
  AdapterOta::tick(online, AdapterWeb::nightlyEnabled());
  const bool updating = AdapterOta::updating();
  if (updating) Boiler::cancelScan("A kézi kiolvasás firmware-frissítés miatt megszakadt.");
  if (AdapterDisplay::running()) AdapterDisplay::pause(updating);
  AdapterModbus::tick(online && !updating);
  Boiler::tick();
  if (!updating && AdapterDisplay::running()) AdapterDisplay::tick(AdapterModbus::live());
  if (watchdogActive) esp_task_wdt_reset();
  delay(2);
}
