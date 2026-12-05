#include <Arduino.h>
#include <esp_task_wdt.h>
#include <memory>
#include <new>
#include <mbedtls/platform_util.h>

#include "adapter_points.h"
#include "display.h"
#include "loxone.h"
#include "network.h"
#include "ota.h"
#include "web.h"

namespace {
struct Link {
  bool telemetry;
  bool commands;
};
Link links[Loxone::MaxPoints]{};
bool linkedSession;
uint32_t lastPublish;
bool watchdogActive;

void configureLoxone() {
  // The PEM and mappings together exceed the default loop stack.
  std::unique_ptr<Loxone::Config> config(new (std::nothrow) Loxone::Config{});
  if (!config || !Loxone::load(*config) || AdapterPoints::count() > Loxone::MaxPoints) return;
  for (size_t i = 0; i < AdapterPoints::count(); ++i) {
    links[i].telemetry = config->points[i].action[0] != 0;
    links[i].commands = config->points[i].state[0] != 0 && AdapterPoints::point(i).writable;
  }
  Loxone::begin(*config);
  mbedtls_platform_zeroize(config.get(), sizeof(*config));
}

void serviceBridge(bool online) {
  Loxone::tick(online);
  const bool live = online && Loxone::connected();
  if (live != linkedSession) {
    if (!live) Boiler::cancelCommands();
    for (size_t i = 0; i < Boiler::count() && i < Loxone::MaxPoints; ++i) {
      Boiler::setLinked(i, live && links[i].telemetry, live && links[i].commands);
    }
    linkedSession = live;
  }

  if (live) {
    uint8_t point;
    double requested;
    // Keep serving the network and the bus even during a burst of state changes.
    for (size_t i = 0; i < Loxone::MaxPoints && Loxone::takeChange(point, requested); ++i) {
      if (point == AdapterPoints::displayActiveIndex()) {
        if (links[point].commands) AdapterDisplay::setActive(requested == 1.0);
      } else if (point < Boiler::count()) {
        Boiler::command(point, requested);
      }
    }
  }
  Boiler::tick();
  if (live && millis() - lastPublish >= 250) {
    lastPublish = millis();
    const size_t uptime=AdapterPoints::uptimeIndex();
    if (uptime<Loxone::MaxPoints && links[uptime].telemetry)
      Loxone::publish(uptime, AdapterPoints::uptimeMinutes());
    for (size_t i = 0; i < Boiler::count() && i < Loxone::MaxPoints; ++i) {
      float measured;
      if (links[i].telemetry && Boiler::read(i, measured)) {
        Loxone::publish(i, measured);
      }
    }
  }
}
}

void setup() {
  Serial.begin(115200);
  Boiler::begin();
  const bool displayEnabled = AdapterDisplay::configured();
  AdapterNet::begin(displayEnabled);
  AdapterOta::begin();
  configureLoxone();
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
  serviceBridge(online && !updating);
  if (!updating && AdapterDisplay::running()) AdapterDisplay::tick(linkedSession);
  if (watchdogActive) esp_task_wdt_reset();
  delay(2);
}
