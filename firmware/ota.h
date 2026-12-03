#pragma once

#include <stddef.h>
#include <stdint.h>

namespace AdapterOta {
void begin();
void tick(bool connected, bool nightlyEnabled);
bool updating();
const char *status();
uint32_t version();

// Web handlers must authenticate before accepting any bytes.
bool startUpload();
bool writeUpload(const uint8_t *data, size_t length);
bool finishUpload();
void abortUpload();
}
