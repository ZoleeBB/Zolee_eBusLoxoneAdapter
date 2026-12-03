#include <Arduino.h>
#include <memory>
#include <new>
#include <mbedtls/platform_util.h>

#include "boiler.h"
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

void configureLoxone() {
  // The PEM and mappings together exceed the default loop stack.
  std::unique_ptr<Loxone::Config> config(new (std::nothrow) Loxone::Config{});
  if (!config || !Loxone::load(*config) || Boiler::count() > Loxone::MaxPoints) return;
  for (size_t i = 0; i < Boiler::count(); ++i) {
    links[i].telemetry = config->points[i].action[0] != 0;
    links[i].commands = config->points[i].state[0] != 0 && Boiler::point(i).writable;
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
      Boiler::command(point, requested);
    }
  }
  Boiler::tick();
  if (live && millis() - lastPublish >= 250) {
    lastPublish = millis();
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
  AdapterNet::begin();
  AdapterOta::begin();
  configureLoxone();
  AdapterWeb::begin();
}

void loop() {
  AdapterNet::tick();
  AdapterWeb::tick();
  const bool online = AdapterNet::connected();
  AdapterOta::tick(online, AdapterWeb::nightlyEnabled());
  const bool updating = AdapterOta::updating();
  if (updating) Boiler::cancelScan("A kézi kiolvasás firmware-frissítés miatt megszakadt.");
  serviceBridge(online && !updating);
  delay(2);
}
