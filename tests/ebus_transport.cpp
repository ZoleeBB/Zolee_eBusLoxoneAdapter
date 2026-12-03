// The simulation build directly includes the adapter to attach a virtual wire
// without making its internal controller accessible to production code.
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <ebus/virtual_bus.hpp>
#include "../firmware/ebus_transport.cpp"

using namespace std::chrono_literals;

static EbusResult awaitResult() {
  EbusResult frame;
  for (int i = 0; i < 400; ++i) {
    if (ebusTake(frame)) return frame;
    std::this_thread::sleep_for(10ms);
  }
  std::abort();
}

int main() {
  assert(ebusBegin());
  auto &wire = controller().getVirtualBus();

  // An otherwise idle bus requires AUTO-SYN before arbitration can proceed.
  wire.addSlaveReaction(0x31, "08070400", "0a57464742000102030405");
  assert(ebusRequest(8, 7, 4, nullptr, 0));
  const auto id = awaitResult();
  assert(id.ok && id.replyLength == 10 && id.reply[0] == 0x57);

  // The M-M callback must return the logical payload, even when octets need
  // escaping. A raw wire image includes CRC and would look like a failed write.
  const uint8_t bytes[] = {0, 0xa9, 0xaa};
  wire.addAckReaction(0x31, "0350230300a9aa");
  assert(ebusRequest(3, 0x50, 0x23, bytes, sizeof(bytes)));
  const auto success = awaitResult();
  assert(success.ok && success.replyLength == 0 && success.requestLength == sizeof(bytes));
  assert(std::memcmp(success.request, bytes, sizeof(bytes)) == 0);

  wire.addNakReaction(0x31, "0350230300a9aa", 4);
  assert(ebusRequest(3, 0x50, 0x23, bytes, sizeof(bytes)));
  assert(!awaitResult().ok);
  ebusCancel();
  controller().stop();
}
