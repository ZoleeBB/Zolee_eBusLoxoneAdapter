#pragma once

#include <cstdint>

struct EbusResult {
  bool ok = false;
  uint8_t source = 0, destination = 0, primary = 0, secondary = 0;
  uint8_t requestLength = 0, replyLength = 0;
  uint8_t request[16] = {}, reply[16] = {};
};

// Call once during setup, before another driver claims the GPIO ISR service.
bool ebusBegin(uint8_t ownAddress = 0x31);
// Single outstanding master/slave telegram. Caller handles application policy.
bool ebusRequest(uint8_t destination, uint8_t primary, uint8_t secondary,
                 const uint8_t *data, uint8_t length);
bool ebusTake(EbusResult &out);
bool ebusPassive(EbusResult &out);
void ebusCancel();
bool ebusAddressConflict();
