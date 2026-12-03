#include "ebus_transport.h"

#include <ZoleeEbus.h>
#include <array>
#include <chrono>
#include <cstring>
#include <mutex>

namespace {
using Clock = std::chrono::steady_clock;
ebus::Controller &controller() {
  static ebus::Controller instance;
  return instance;
}

std::mutex guard;
uint8_t masterAddress;
bool started, conflict;
uint32_t session;
Clock::time_point submitted;
EbusResult request, result;
bool completed;
std::array<EbusResult, 8> passive;
size_t readIndex, count;

bool decode(const ebus::ProtocolInfo &info, EbusResult &frame) {
  const auto m = info.master_view;
  const auto s = info.slave_view;
  if (info.is_error || m.size() < 5 || m[4] > sizeof(frame.request) ||
      m.size() != 5u + m[4]) return false;
  if (!s.empty() && (s[0] > sizeof(frame.reply) || s.size() != 1u + s[0])) return false;
  frame.ok = true;
  frame.source = m[0];
  frame.destination = m[1];
  frame.primary = m[2];
  frame.secondary = m[3];
  frame.requestLength = m[4];
  std::memcpy(frame.request, m.data() + 5, frame.requestLength);
  if (!s.empty()) {
    frame.replyLength = s[0];
    std::memcpy(frame.reply, s.data() + 1, frame.replyLength);
  }
  return true;
}

void onProtocol(const ebus::ProtocolInfo &info) {
  std::lock_guard<std::mutex> lock(guard);
  EbusResult frame;
  if (info.session_id != 0) {
    if (info.session_id != session || completed) return;
    if (decode(info, frame) && frame.source == request.source &&
        frame.destination == request.destination && frame.primary == request.primary &&
        frame.secondary == request.secondary && frame.requestLength == request.requestLength &&
        std::memcmp(frame.request, request.request, frame.requestLength) == 0) {
      result = frame;
    } else {
      result = request;  // ok stays false, including timeout/CRC/NAK.
    }
    completed = true;
  } else if (info.message_type == ebus::MessageType::passive && !info.is_error) {
    if (!info.master_view.empty() && info.master_view[0] == masterAddress) conflict = true;
    if (!decode(info, frame)) return;
    if (count == passive.size()) {
      readIndex = (readIndex + 1) % passive.size();
      --count;
    }
    passive[(readIndex + count++) % passive.size()] = frame;
  }
}
}  // namespace

bool ebusBegin(uint8_t ownAddress) {
  if (started) return ownAddress == masterAddress;
  if (!ebus::isMaster(ownAddress)) return false;
  masterAddress = ownAddress;
  ebus::EbusConfig cfg;
#if !EBUS_SIMULATION
  cfg.bus.uart_port = 1;
  cfg.bus.rx_pin = 14;
  cfg.bus.tx_pin = 15;
#endif
  cfg.runtime.address = ownAddress;
  cfg.runtime.bus.syn_gen = false;
  cfg.runtime.system_response = false;
  cfg.runtime.system_inquiry = false;
  cfg.runtime.device.scan_on_startup = false;
  cfg.runtime.network.enable_server = false;
  cfg.runtime.scheduler.max_attempts = 1;
  if (!controller().configure(cfg)) return false;
  controller().setProtocolCallback(&onProtocol);
  started = controller().start();
  return started;
}

bool ebusRequest(uint8_t destination, uint8_t primary, uint8_t secondary,
                 const uint8_t *data, uint8_t length) {
  const bool wolfWrite = destination == 0x03 && primary == 0x50 && secondary == 0x23;
  if (!started || (!ebus::isSlave(destination) && !wolfWrite) || length > sizeof(request.request) ||
      (length && !data)) return false;
  std::lock_guard<std::mutex> lock(guard);
  if (session || conflict) return false;
  std::array<uint8_t, 4 + sizeof(request.request)> bytes = {destination, primary, secondary, length};
  if (length) std::memcpy(bytes.data() + 4, data, length);
  // The other master's traffic postpones auto-SYN. A boiler without another
  // master needs these idle symbols before this stick can arbitrate.
  controller().setSynGeneration(true);
  session = controller().enqueue(1, {bytes.data(), static_cast<size_t>(4 + length)});
  if (!session) return false;
  request = {};
  request.source = masterAddress;
  request.destination = destination;
  request.primary = primary;
  request.secondary = secondary;
  request.requestLength = length;
  if (length) std::memcpy(request.request, data, length);
  completed = false;
  submitted = Clock::now();
  return true;
}

bool ebusTake(EbusResult &out) {
  std::lock_guard<std::mutex> lock(guard);
  if (!session) return false;
  if (completed) {
    out = result;
  } else if (conflict || Clock::now() - submitted >= std::chrono::seconds(3)) {
    controller().cancel(session);
    out = request;
  } else {
    return false;
  }
  completed = false;
  session = 0;
  return true;
}

bool ebusPassive(EbusResult &out) {
  std::lock_guard<std::mutex> lock(guard);
  if (!count) return false;
  out = passive[readIndex];
  readIndex = (readIndex + 1) % passive.size();
  --count;
  return true;
}

void ebusCancel() {
  std::lock_guard<std::mutex> lock(guard);
  if (session) controller().cancel(session);
  if (started) controller().setSynGeneration(false);
  session = 0;
  completed = false;
}

bool ebusAddressConflict() {
  std::lock_guard<std::mutex> lock(guard);
  return conflict;
}
